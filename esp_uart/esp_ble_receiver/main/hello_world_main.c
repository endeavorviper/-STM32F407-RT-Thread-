/*
 * ESP32-C3 BLE receiver and UART1 bridge for STM32F407.
 *
 * BLE central:
 *   scans for MOUSE_BLE_TX, connects, subscribes to sensor notifications.
 *
 * UART bridge:
 *   ESP32-C3 GPIO0 / UART1 TX -> STM32 PA10 / USART1 RX
 *   ESP32-C3 GPIO1 / UART1 RX <- STM32 PA9  / USART1 TX
 *   ESP32-C3 GND              -> STM32 GND
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/ble_uuid.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "os/os_mbuf.h"

#include "mouse_packet.h"
#include "uart_bridge.h"

#define BLE_DEVICE_NAME             "MOUSE_BLE_TX"
#define INVALID_CONN_HANDLE         0xFFFF
#define BLE_PREFERRED_MTU           64
#define STATUS_SUMMARY_MS           2000
#define CSV_CAPTURE_ENABLE          0
#define CSV_CAPTURE_FINGER_CONTROL  0
#define CSV_CAPTURE_CONSUME_FINGER  0
#define STATUS_OBSERVE_IMU_TOGGLE   1

#define CSV_CAPTURE_FINGER          3
#define FINGER_RING                 2
#define FINGER_LITTLE               0
#define PRESSURE_PRESS_MV           600
#define PRESSURE_RELEASE_MV         250
#define IMU_TOGGLE_PRESS_MV         450
#define IMU_TOGGLE_RELEASE_MV       350
#define CSV_CAPTURE_TOGGLE_HOLD_MS  900
#define CSV_CAPTURE_TOGGLE_COOLDOWN_MS 1500
#define CSV_CAPTURE_QUEUE_DEPTH     32
#define CSV_CAPTURE_TASK_STACK      4096
#define CSV_CAPTURE_TASK_PRIO       3

#define IMU_ARM_CALIB_FRAMES        4
#define IMU_ARM_STILL_GYRO_DPS10    800
#define IMU_ACC_MAG_TARGET_MG       1000
#define IMU_ACC_MAG_TOL_MG          220
#define IMU_ORIENT_FLAT_Z_MG        650
#define IMU_ORIENT_VERTICAL_Z_MG    620
#define IMU_ORIENT_PLANE_G_MG       550
#define IMU_ORIENT_STABLE_FRAMES    2

typedef enum {
    IMU_CURSOR_MODE_HORIZONTAL = 0,
    IMU_CURSOR_MODE_VERTICAL = 1,
} imu_cursor_mode_t;

typedef enum {
    IMU_STATUS_UNKNOWN = 0,
    IMU_STATUS_OFF,
    IMU_STATUS_ARMING,
    IMU_STATUS_HORIZONTAL,
    IMU_STATUS_VERTICAL,
} imu_status_t;

typedef struct {
    mouse_packet_t packet;
    imu_status_t imu_status;
    uint32_t t_ms;
} csv_capture_sample_t;

static const char *TAG = "ble_receiver";

static uint8_t own_addr_type;
static uint16_t current_conn_handle = INVALID_CONN_HANDLE;
static uint16_t svc_start_handle;
static uint16_t svc_end_handle;
static uint16_t chr_val_handle;
static uint16_t chr_dsc_end_handle;
static uint16_t cccd_handle;
static bool connecting;
static bool subscribed;
static bool status_imu_active = true;
static bool status_imu_arming = true;
static bool status_gravity_ready;
static bool status_little_down;
static uint8_t status_arm_samples;
static imu_cursor_mode_t status_cursor_mode = IMU_CURSOR_MODE_HORIZONTAL;
static imu_cursor_mode_t status_cursor_candidate = IMU_CURSOR_MODE_HORIZONTAL;
static uint8_t status_cursor_candidate_frames;
static imu_status_t status_imu_state = IMU_STATUS_UNKNOWN;
static uint32_t status_rx_packets;
static uint32_t status_bad_packets;
static TickType_t status_last_summary_tick;
static bool csv_capture_active;
static bool csv_capture_index_down;
static bool csv_capture_index_toggle_done;
static TickType_t csv_capture_index_down_tick;
static TickType_t csv_capture_last_toggle_tick;
static QueueHandle_t csv_capture_queue;

static const ble_uuid128_t mouse_svc_uuid =
    BLE_UUID128_INIT(0x2d, 0x71, 0xa2, 0x59, 0xb4, 0x58, 0xc8, 0x12,
                     0x99, 0x99, 0x43, 0x95, 0x12, 0x2f, 0x46, 0x59);

static const ble_uuid128_t mouse_chr_uuid =
    BLE_UUID128_INIT(0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11,
                     0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x33, 0x33);

void ble_store_config_init(void);

static void start_scan(void);

static int32_t abs_i32(int32_t value)
{
    return value < 0 ? -value : value;
}

static const char *imu_status_name(imu_status_t status)
{
    switch (status) {
    case IMU_STATUS_OFF:
        return "off";
    case IMU_STATUS_ARMING:
        return "arming";
    case IMU_STATUS_HORIZONTAL:
        return "horizontal";
    case IMU_STATUS_VERTICAL:
        return "vertical";
    default:
        return "unknown";
    }
}

static void status_set(imu_status_t status)
{
    if (status_imu_state == status) {
        return;
    }

    status_imu_state = status;
    ESP_LOGI(TAG, "imu_status=%s", imu_status_name(status));
}

static void status_arm_begin(void)
{
    status_gravity_ready = false;
    status_imu_arming = true;
    status_arm_samples = 0;
    status_cursor_candidate = status_cursor_mode;
    status_cursor_candidate_frames = 0;
    status_set(IMU_STATUS_ARMING);
}

static void status_stop(void)
{
    status_gravity_ready = false;
    status_imu_arming = false;
    status_arm_samples = 0;
    status_cursor_candidate_frames = 0;
    status_set(IMU_STATUS_OFF);
}

static void status_reset(void)
{
    status_imu_active = true;
    status_imu_arming = true;
    status_gravity_ready = false;
    status_little_down = false;
    status_arm_samples = 0;
    status_cursor_mode = IMU_CURSOR_MODE_HORIZONTAL;
    status_cursor_candidate = IMU_CURSOR_MODE_HORIZONTAL;
    status_cursor_candidate_frames = 0;
    status_imu_state = IMU_STATUS_UNKNOWN;
    status_rx_packets = 0;
    status_bad_packets = 0;
    status_last_summary_tick = xTaskGetTickCount();
    csv_capture_active = true;
    csv_capture_index_down = false;
    csv_capture_index_toggle_done = false;
    csv_capture_index_down_tick = 0;
    csv_capture_last_toggle_tick = 0;
    if (csv_capture_queue != NULL) {
        xQueueReset(csv_capture_queue);
    }
    status_set(IMU_STATUS_ARMING);
#if CSV_CAPTURE_ENABLE
    printf("CSV_EVENT,capture,on,%lu,%s\n",
           (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS),
           imu_status_name(status_imu_state));
    printf("CSV_HEADER,t_ms,seq,ax,ay,az,gx,gy,gz,p0,p1,p2,p3,mask,imu_status\n");
#endif
}

static bool acc_magnitude_trusted(const mouse_packet_t *packet)
{
    int64_t ax = packet->accel_mg[0];
    int64_t ay = packet->accel_mg[1];
    int64_t az = packet->accel_mg[2];
    int64_t mag_sq = ax * ax + ay * ay + az * az;
    int64_t low = IMU_ACC_MAG_TARGET_MG - IMU_ACC_MAG_TOL_MG;
    int64_t high = IMU_ACC_MAG_TARGET_MG + IMU_ACC_MAG_TOL_MG;

    return mag_sq >= low * low && mag_sq <= high * high;
}

static int32_t raw_gyro_activity_dps10(const mouse_packet_t *packet)
{
    return abs_i32(packet->gyro_dps10[0]) +
           abs_i32(packet->gyro_dps10[1]) +
           abs_i32(packet->gyro_dps10[2]);
}

static imu_cursor_mode_t status_detect_mode(const mouse_packet_t *packet)
{
    int32_t ax = abs_i32(packet->accel_mg[0]);
    int32_t ay = abs_i32(packet->accel_mg[1]);
    int32_t az = abs_i32(packet->accel_mg[2]);
    int32_t plane_g = ax > ay ? ax : ay;

    if (status_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL) {
        if (az <= IMU_ORIENT_VERTICAL_Z_MG &&
            plane_g >= IMU_ORIENT_PLANE_G_MG) {
            return IMU_CURSOR_MODE_VERTICAL;
        }
        return IMU_CURSOR_MODE_HORIZONTAL;
    }

    if (az >= IMU_ORIENT_FLAT_Z_MG) {
        return IMU_CURSOR_MODE_HORIZONTAL;
    }

    return IMU_CURSOR_MODE_VERTICAL;
}

static void status_arm_update(const mouse_packet_t *packet)
{
    if (!status_imu_arming) {
        return;
    }

    if (!acc_magnitude_trusted(packet) ||
        raw_gyro_activity_dps10(packet) > IMU_ARM_STILL_GYRO_DPS10) {
        status_arm_samples = 0;
        return;
    }

    status_arm_samples++;
    if (status_arm_samples < IMU_ARM_CALIB_FRAMES) {
        return;
    }

    status_cursor_mode = status_detect_mode(packet);
    status_cursor_candidate = status_cursor_mode;
    status_cursor_candidate_frames = 0;
    status_imu_arming = false;
    status_gravity_ready = true;
    status_set(status_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL ?
               IMU_STATUS_HORIZONTAL : IMU_STATUS_VERTICAL);
}

static void status_mode_update(const mouse_packet_t *packet)
{
    imu_cursor_mode_t detected;

    if (!status_gravity_ready) {
        return;
    }

    detected = status_detect_mode(packet);
    if (detected == status_cursor_mode) {
        status_cursor_candidate = detected;
        status_cursor_candidate_frames = 0;
        return;
    }

    if (detected != status_cursor_candidate) {
        status_cursor_candidate = detected;
        status_cursor_candidate_frames = 1;
        return;
    }

    if (status_cursor_candidate_frames < IMU_ORIENT_STABLE_FRAMES) {
        status_cursor_candidate_frames++;
    }

    if (status_cursor_candidate_frames >= IMU_ORIENT_STABLE_FRAMES) {
        status_cursor_mode = detected;
        status_cursor_candidate_frames = 0;
        status_set(status_cursor_mode == IMU_CURSOR_MODE_HORIZONTAL ?
                   IMU_STATUS_HORIZONTAL : IMU_STATUS_VERTICAL);
    }
}

#if STATUS_OBSERVE_IMU_TOGGLE
static void status_handle_toggle(const mouse_packet_t *packet)
{
    bool ring_now = packet->pressure_mv[FINGER_RING] >= PRESSURE_PRESS_MV;
    bool little_now = packet->pressure_mv[FINGER_LITTLE] >= IMU_TOGGLE_PRESS_MV;

    if (!status_little_down && little_now && !ring_now) {
        status_little_down = true;
        status_imu_active = !status_imu_active;
        if (status_imu_active) {
            status_arm_begin();
        } else {
            status_stop();
        }
    } else if (status_little_down &&
               packet->pressure_mv[FINGER_LITTLE] <= IMU_TOGGLE_RELEASE_MV) {
        status_little_down = false;
    }
}
#endif

static void status_print_summary(const mouse_packet_t *packet)
{
    TickType_t now = xTaskGetTickCount();

    if ((now - status_last_summary_tick) * portTICK_PERIOD_MS < STATUS_SUMMARY_MS) {
        return;
    }

    status_last_summary_tick = now;
    ESP_LOGI(TAG,
             "status rx=%lu bad=%lu imu=%s seq=%u acc=%d,%d,%d gyro10=%d,%d,%d p=%u,%u,%u,%u",
             (unsigned long)status_rx_packets,
             (unsigned long)status_bad_packets,
             imu_status_name(status_imu_state),
             packet->seq,
             packet->accel_mg[0],
             packet->accel_mg[1],
             packet->accel_mg[2],
             packet->gyro_dps10[0],
             packet->gyro_dps10[1],
             packet->gyro_dps10[2],
             packet->pressure_mv[0],
             packet->pressure_mv[1],
             packet->pressure_mv[2],
             packet->pressure_mv[3]);
}

#if CSV_CAPTURE_ENABLE && CSV_CAPTURE_FINGER_CONTROL
static void csv_capture_set_active(bool active)
{
    uint32_t t_ms;

    if (csv_capture_active == active) {
        return;
    }

    csv_capture_active = active;
    t_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

    if (csv_capture_queue != NULL) {
        xQueueReset(csv_capture_queue);
    }

    printf("CSV_EVENT,capture,%s,%lu,%s\n",
           active ? "on" : "off",
           (unsigned long)t_ms,
           imu_status_name(status_imu_state));

    if (active) {
        printf("CSV_HEADER,t_ms,seq,ax,ay,az,gx,gy,gz,p0,p1,p2,p3,mask,imu_status\n");
    }
}
#endif

static void csv_capture_handle_index_toggle(const mouse_packet_t *packet)
{
#if CSV_CAPTURE_ENABLE && CSV_CAPTURE_FINGER_CONTROL
    bool index_pressed = packet->pressure_mv[CSV_CAPTURE_FINGER] >= PRESSURE_PRESS_MV;
    bool index_released = packet->pressure_mv[CSV_CAPTURE_FINGER] <= PRESSURE_RELEASE_MV;
    TickType_t now = xTaskGetTickCount();
    uint32_t held_ms;
    uint32_t cooldown_ms;

    if (!csv_capture_index_down && index_pressed) {
        csv_capture_index_down = true;
        csv_capture_index_toggle_done = false;
        csv_capture_index_down_tick = now;
    }

    held_ms = (uint32_t)((now - csv_capture_index_down_tick) * portTICK_PERIOD_MS);
    cooldown_ms = (uint32_t)((now - csv_capture_last_toggle_tick) * portTICK_PERIOD_MS);

    if (csv_capture_index_down && !csv_capture_index_toggle_done &&
        held_ms >= CSV_CAPTURE_TOGGLE_HOLD_MS &&
        cooldown_ms >= CSV_CAPTURE_TOGGLE_COOLDOWN_MS) {
        csv_capture_index_toggle_done = true;
        csv_capture_last_toggle_tick = now;
        csv_capture_set_active(!csv_capture_active);
    }

    if (csv_capture_index_down && index_released) {
        csv_capture_index_down = false;
        csv_capture_index_toggle_done = false;
    }
#else
    (void)packet;
#endif
}

static void csv_capture_print_sample(const mouse_packet_t *packet)
{
#if CSV_CAPTURE_ENABLE
    csv_capture_sample_t sample;

    if (!csv_capture_active || csv_capture_queue == NULL) {
        return;
    }

    sample.packet = *packet;
    sample.imu_status = status_imu_state;
    sample.t_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    (void)xQueueSend(csv_capture_queue, &sample, 0);
#else
    (void)packet;
#endif
}

#if CSV_CAPTURE_ENABLE
static void csv_capture_task(void *param)
{
    csv_capture_sample_t sample;

    (void)param;

    while (1) {
        if (xQueueReceive(csv_capture_queue, &sample, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        printf("CSV,%lu,%u,%d,%d,%d,%d,%d,%d,%u,%u,%u,%u,%u,%s\n",
               (unsigned long)sample.t_ms,
               sample.packet.seq,
               sample.packet.accel_mg[0],
               sample.packet.accel_mg[1],
               sample.packet.accel_mg[2],
               sample.packet.gyro_dps10[0],
               sample.packet.gyro_dps10[1],
               sample.packet.gyro_dps10[2],
               sample.packet.pressure_mv[0],
               sample.packet.pressure_mv[1],
               sample.packet.pressure_mv[2],
               sample.packet.pressure_mv[3],
               sample.packet.pressed_mask,
               imu_status_name(sample.imu_status));
    }
}
#endif

static void csv_capture_init(void)
{
#if CSV_CAPTURE_ENABLE
    BaseType_t task_ok;

    csv_capture_queue = xQueueCreate(CSV_CAPTURE_QUEUE_DEPTH, sizeof(csv_capture_sample_t));
    if (csv_capture_queue == NULL) {
        ESP_LOGE(TAG, "CSV capture queue create failed");
        return;
    }

    task_ok = xTaskCreate(csv_capture_task,
                          "csv_capture",
                          CSV_CAPTURE_TASK_STACK,
                          NULL,
                          CSV_CAPTURE_TASK_PRIO,
                          NULL);
    if (task_ok != pdPASS) {
        ESP_LOGE(TAG, "CSV capture task create failed");
        vQueueDelete(csv_capture_queue);
        csv_capture_queue = NULL;
    }
#endif
}

static void packet_clear_pressure_channel(uint8_t *packet, uint8_t channel)
{
#if CSV_CAPTURE_ENABLE && CSV_CAPTURE_CONSUME_FINGER
    uint8_t offset;

    if (channel >= MOUSE_PACKET_CHANNELS) {
        return;
    }

    offset = (uint8_t)(14 + channel * 2);
    packet[offset] = 0;
    packet[offset + 1] = 0;
    packet[22] &= (uint8_t)~(1U << channel);
    packet[MOUSE_PACKET_LEN - 1] = mouse_packet_checksum(packet);
#else
    (void)packet;
    (void)channel;
#endif
}

static void status_update(const mouse_packet_t *packet)
{
    status_rx_packets++;
#if STATUS_OBSERVE_IMU_TOGGLE
    status_handle_toggle(packet);
#endif
    csv_capture_handle_index_toggle(packet);

    if (status_imu_active) {
        if (!status_gravity_ready && !status_imu_arming) {
            status_arm_begin();
        }
        status_arm_update(packet);
        status_mode_update(packet);
    }

    csv_capture_print_sample(packet);
    status_print_summary(packet);
}

static bool adv_name_matches(const struct ble_gap_disc_desc *disc)
{
    struct ble_hs_adv_fields fields;
    int rc = ble_hs_adv_parse_fields(&fields, disc->data, disc->length_data);
    if (rc != 0 || fields.name == NULL) {
        return false;
    }

    return fields.name_len == strlen(BLE_DEVICE_NAME) &&
           memcmp(fields.name, BLE_DEVICE_NAME, fields.name_len) == 0;
}

static int subscribe_write_cb(uint16_t conn_handle,
                              const struct ble_gatt_error *error,
                              struct ble_gatt_attr *attr,
                              void *arg)
{
    (void)attr;
    (void)arg;

    if (error->status == 0) {
        subscribed = true;
        ESP_LOGI(TAG, "subscribed, conn_handle=%u", conn_handle);
    } else {
        ESP_LOGE(TAG, "subscribe failed, status=%d", error->status);
    }

    return 0;
}

static void subscribe_to_notifications(void)
{
    uint8_t value[2] = {1, 0};
    int rc;

    if (cccd_handle == 0) {
        ESP_LOGE(TAG, "CCCD handle not found");
        return;
    }

    rc = ble_gattc_write_flat(current_conn_handle, cccd_handle,
                              value, sizeof(value), subscribe_write_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "subscribe write start failed, rc=%d", rc);
    }
}

static int dsc_disc_cb(uint16_t conn_handle,
                       const struct ble_gatt_error *error,
                       uint16_t chr_val_handle,
                       const struct ble_gatt_dsc *dsc,
                       void *arg)
{
    (void)conn_handle;
    (void)chr_val_handle;
    (void)arg;

    if (error->status == 0 && dsc != NULL) {
        /* CCCD UUID: 0x2902 */
        if (ble_uuid_u16(&dsc->uuid.u) == 0x2902) {
            cccd_handle = dsc->handle;
            ESP_LOGI(TAG, "found CCCD descriptor, handle=%u", cccd_handle);
        }
        return 0;
    }

    if (error->status == BLE_HS_EDONE) {
        if (cccd_handle != 0) {
            subscribe_to_notifications();
        } else {
            ESP_LOGE(TAG, "CCCD descriptor not found");
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
    } else {
        ESP_LOGE(TAG, "descriptor discovery failed, status=%d", error->status);
    }

    return 0;
}

static int chr_disc_cb(uint16_t conn_handle,
                       const struct ble_gatt_error *error,
                       const struct ble_gatt_chr *chr,
                       void *arg)
{
    (void)arg;

    if (error->status == 0 && chr != NULL) {
        if (chr_val_handle != 0 &&
            chr_dsc_end_handle == 0 &&
            chr->def_handle > chr_val_handle) {
            chr_dsc_end_handle = (uint16_t)(chr->def_handle - 1);
            return 0;
        }

        if (chr_val_handle == 0 &&
            ble_uuid_cmp(&chr->uuid.u, &mouse_chr_uuid.u) == 0) {
            chr_val_handle = chr->val_handle;
            chr_dsc_end_handle = 0;
            cccd_handle = 0;
            ESP_LOGI(TAG, "found notify characteristic, value handle=%u", chr_val_handle);
        }
        return 0;
    }

    if (error->status == BLE_HS_EDONE) {
        if (chr_val_handle == 0) {
            ESP_LOGE(TAG, "notify characteristic not found");
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            return 0;
        }

        if (chr_dsc_end_handle == 0) {
            chr_dsc_end_handle = svc_end_handle;
        }

        if (chr_dsc_end_handle <= chr_val_handle) {
            ESP_LOGE(TAG, "invalid descriptor range: value=%u end=%u",
                     chr_val_handle, chr_dsc_end_handle);
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            return 0;
        }

        /* discover descriptors to find the real CCCD handle */
        int rc = ble_gattc_disc_all_dscs(conn_handle, chr_val_handle,
                                         chr_dsc_end_handle,
                                         dsc_disc_cb, NULL);
        if (rc != 0) {
            ESP_LOGE(TAG, "descriptor discovery start failed, rc=%d", rc);
        }
    } else {
        ESP_LOGE(TAG, "characteristic discovery failed, status=%d", error->status);
    }

    return 0;
}

static int svc_disc_cb(uint16_t conn_handle,
                       const struct ble_gatt_error *error,
                       const struct ble_gatt_svc *service,
                       void *arg)
{
    (void)arg;

    if (error->status == 0 && service != NULL) {
        svc_start_handle = service->start_handle;
        svc_end_handle = service->end_handle;
        chr_val_handle = 0;
        chr_dsc_end_handle = 0;
        ESP_LOGI(TAG, "found service, start=%u end=%u", svc_start_handle, svc_end_handle);

        int rc = ble_gattc_disc_all_chrs(conn_handle, svc_start_handle,
                                         svc_end_handle, chr_disc_cb, NULL);
        if (rc != 0) {
            ESP_LOGE(TAG, "characteristic discovery start failed, rc=%d", rc);
        }
        return 0;
    }

    if (error->status == BLE_HS_EDONE && svc_start_handle == 0) {
        ESP_LOGE(TAG, "service not found");
        ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    } else if (error->status != BLE_HS_EDONE) {
        ESP_LOGE(TAG, "service discovery failed, status=%d", error->status);
    }

    return 0;
}

static void discover_sender_service(uint16_t conn_handle)
{
    svc_start_handle = 0;
    svc_end_handle = 0;
    chr_val_handle = 0;
    chr_dsc_end_handle = 0;
    cccd_handle = 0;
    subscribed = false;

    int rc = ble_gattc_disc_svc_by_uuid(conn_handle, &mouse_svc_uuid.u,
                                        svc_disc_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "service discovery start failed, rc=%d", rc);
    }
}

static int mtu_exchange_cb(uint16_t conn_handle,
                           const struct ble_gatt_error *error,
                           uint16_t mtu,
                           void *arg)
{
    (void)arg;

    if (error->status == 0) {
        ESP_LOGI(TAG, "MTU exchanged, mtu=%u", mtu);
    } else {
        ESP_LOGW(TAG, "MTU exchange failed, status=%d; trying service discovery anyway",
                 error->status);
    }

    discover_sender_service(conn_handle);
    return 0;
}

static void handle_notification(const struct ble_gap_event *event)
{
    uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
    uint8_t packet[MOUSE_PACKET_LEN];

    if (event->notify_rx.attr_handle != chr_val_handle) {
        ESP_LOGW(TAG, "notification from unknown attr=%u", event->notify_rx.attr_handle);
        return;
    }

    if (len != MOUSE_PACKET_LEN) {
        ESP_LOGW(TAG, "bad notification len=%u", len);
        status_bad_packets++;
        return;
    }

    int rc = os_mbuf_copydata(event->notify_rx.om, 0, len, packet);
    if (rc != 0) {
        ESP_LOGE(TAG, "notification copy failed, rc=%d", rc);
        return;
    }

    if (!mouse_packet_is_valid(packet, len)) {
        ESP_LOGW(TAG, "packet checksum invalid, not forwarding");
        status_bad_packets++;
        return;
    }

    mouse_packet_t decoded;
    mouse_packet_decode(packet, &decoded);
    status_update(&decoded);
    packet_clear_pressure_channel(packet, CSV_CAPTURE_FINGER);

    int written = uart_bridge_write_packet(packet, sizeof(packet));
    if (written != sizeof(packet)) {
        ESP_LOGW(TAG, "forwarded to STM32, bytes=%d/%u", written, (unsigned)sizeof(packet));
    }

    ESP_LOGD(TAG,
             "rx seq=%u acc[mg]=%d,%d,%d gyro[dps10]=%d,%d,%d p=%u,%u,%u,%u mask=0x%02X",
             decoded.seq,
             decoded.accel_mg[0],
             decoded.accel_mg[1],
             decoded.accel_mg[2],
             decoded.gyro_dps10[0],
             decoded.gyro_dps10[1],
             decoded.gyro_dps10[2],
             decoded.pressure_mv[0],
             decoded.pressure_mv[1],
             decoded.pressure_mv[2],
             decoded.pressure_mv[3],
             decoded.pressed_mask);

    ESP_LOGD(TAG, "forwarded to STM32, bytes=%d", written);
}

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_DISC:
        if (connecting || current_conn_handle != INVALID_CONN_HANDLE) {
            return 0;
        }

        if (!adv_name_matches(&event->disc)) {
            return 0;
        }

        ESP_LOGI(TAG, "found %s, connecting", BLE_DEVICE_NAME);
        connecting = true;
        ble_gap_disc_cancel();

        int rc = ble_gap_connect(own_addr_type, &event->disc.addr, 30000,
                                 NULL, gap_event_cb, NULL);
        if (rc != 0) {
            connecting = false;
            ESP_LOGE(TAG, "connect start failed, rc=%d", rc);
            start_scan();
        }
        return 0;

    case BLE_GAP_EVENT_CONNECT:
        connecting = false;
        if (event->connect.status == 0) {
            current_conn_handle = event->connect.conn_handle;
            ESP_LOGI(TAG, "connected, conn_handle=%u", current_conn_handle);
            status_reset();
            int rc = ble_gattc_exchange_mtu(current_conn_handle,
                                            mtu_exchange_cb,
                                            NULL);
            if (rc != 0) {
                ESP_LOGW(TAG, "MTU exchange start failed, rc=%d; discovering service now", rc);
                discover_sender_service(current_conn_handle);
            }
        } else {
            ESP_LOGW(TAG, "connect failed, status=%d", event->connect.status);
            current_conn_handle = INVALID_CONN_HANDLE;
            start_scan();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected, reason=%d", event->disconnect.reason);
        connecting = false;
        subscribed = false;
        current_conn_handle = INVALID_CONN_HANDLE;
        status_stop();
        start_scan();
        return 0;

    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (!connecting && current_conn_handle == INVALID_CONN_HANDLE) {
            ESP_LOGI(TAG, "scan complete, restarting");
            start_scan();
        }
        return 0;

    case BLE_GAP_EVENT_NOTIFY_RX:
        handle_notification(event);
        return 0;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "mtu update=%u", event->mtu.value);
        return 0;

    default:
        return 0;
    }
}

static void start_scan(void)
{
    struct ble_gap_disc_params disc_params;
    int rc;

    memset(&disc_params, 0, sizeof(disc_params));
    disc_params.filter_duplicates = 1;
    disc_params.passive = 0;
    disc_params.itvl = 0;
    disc_params.window = 0;
    disc_params.filter_policy = BLE_HCI_SCAN_FILT_NO_WL;
    disc_params.limited = 0;

    rc = ble_gap_disc(own_addr_type, BLE_HS_FOREVER, &disc_params,
                      gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "scan start failed, rc=%d", rc);
        return;
    }

    ESP_LOGI(TAG, "scanning for %s", BLE_DEVICE_NAME);
}

static void on_sync(void)
{
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    assert(rc == 0);
    start_scan();
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void nvs_init_or_erase(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
}

void app_main(void)
{
    uart_bridge_init();
    csv_capture_init();
    nvs_init_or_erase();

    ESP_ERROR_CHECK(nimble_port_init());
    ESP_ERROR_CHECK(ble_att_set_preferred_mtu(BLE_PREFERRED_MTU));

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();

    nimble_port_freertos_init(host_task);
}
