/*
 * ESP32-C3 BLE fake packet sender.
 *
 * Role:
 *   BLE peripheral named MOUSE_BLE_TX.
 *   Notifies sensor packets with BMI270 IMU and pressure values.
 */

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_hs_mbuf.h"
#include "host/ble_store.h"
#include "host/ble_uuid.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "glove_imu.h"
#include "mouse_packet.h"
#include "pressure_sensor.h"

#define BLE_DEVICE_NAME             "MOUSE_BLE_TX"
#define INVALID_CONN_HANDLE         0xFFFF
#define PRESSURE_NOTIFY_PERIOD_MS   50
#define BLE_PREFERRED_MTU           64

static const char *TAG = "ble_sender";

static uint8_t last_packet[MOUSE_PACKET_LEN] = {MOUSE_PACKET_MAGIC};
static uint16_t notify_attr_handle;
static uint16_t current_conn_handle = INVALID_CONN_HANDLE;
static bool notify_enabled;
static bool imu_ready;
static uint8_t own_addr_type;
static uint8_t tx_seq;

static int16_t clamp_i16(int32_t value)
{
    if (value > INT16_MAX) {
        return INT16_MAX;
    }

    if (value < INT16_MIN) {
        return INT16_MIN;
    }

    return (int16_t)value;
}

/* NaN, Infinity, and out-of-range values are unsafe for float-to-int casts. */
static int32_t safe_float_to_i32(float f)
{
    if (!isfinite(f)) {
        return 0;
    }

    if ((double)f >= 2147483647.0) {
        return INT32_MAX;
    }

    if ((double)f <= -2147483648.0) {
        return INT32_MIN;
    }

    return (int32_t)f;
}

static void fill_imu_fields(mouse_packet_t *packet)
{
    glove_imu_sample_t imu;
    esp_err_t ret;

    if (!imu_ready) {
        return;
    }

    ret = glove_imu_read(&imu);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "BMI270 read failed: %s", esp_err_to_name(ret));
        return;
    }

    packet->accel_mg[0] = clamp_i16(safe_float_to_i32(imu.ax_g * 1000.0f));
    packet->accel_mg[1] = clamp_i16(safe_float_to_i32(imu.ay_g * 1000.0f));
    packet->accel_mg[2] = clamp_i16(safe_float_to_i32(imu.az_g * 1000.0f));
    packet->gyro_dps10[0] = clamp_i16(safe_float_to_i32(imu.gx_dps * 10.0f));
    packet->gyro_dps10[1] = clamp_i16(safe_float_to_i32(imu.gy_dps * 10.0f));
    packet->gyro_dps10[2] = clamp_i16(safe_float_to_i32(imu.gz_dps * 10.0f));
}

static const ble_uuid128_t mouse_svc_uuid =
    BLE_UUID128_INIT(0x2d, 0x71, 0xa2, 0x59, 0xb4, 0x58, 0xc8, 0x12,
                     0x99, 0x99, 0x43, 0x95, 0x12, 0x2f, 0x46, 0x59);

static const ble_uuid128_t mouse_chr_uuid =
    BLE_UUID128_INIT(0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11,
                     0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x33, 0x33);

void ble_store_config_init(void);

static int gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)arg;

    if (attr_handle != notify_attr_handle) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        return os_mbuf_append(ctxt->om, last_packet, sizeof(last_packet)) == 0 ?
               0 : BLE_ATT_ERR_INSUFFICIENT_RES;

    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

static const struct ble_gatt_svc_def gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &mouse_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &mouse_chr_uuid.u,
                .access_cb = gatt_access_cb,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &notify_attr_handle,
            },
            {0},
        },
    },
    {0},
};

static void start_advertising(void);

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            current_conn_handle = event->connect.conn_handle;
            notify_enabled = false;
            ESP_LOGI(TAG, "connected, conn_handle=%u", current_conn_handle);
        } else {
            ESP_LOGW(TAG, "connect failed, status=%d", event->connect.status);
            start_advertising();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected, reason=%d", event->disconnect.reason);
        current_conn_handle = INVALID_CONN_HANDLE;
        notify_enabled = false;
        start_advertising();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == notify_attr_handle) {
            notify_enabled = event->subscribe.cur_notify;
            ESP_LOGI(TAG, "notify %s", notify_enabled ? "enabled" : "disabled");
        }
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ESP_LOGI(TAG, "advertising complete, restarting");
        start_advertising();
        return 0;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "mtu update=%u", event->mtu.value);
        return 0;

    default:
        return 0;
    }
}

static void start_advertising(void)
{
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    const char *name = BLE_DEVICE_NAME;
    int rc;

    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (const uint8_t *)name;
    fields.name_len = (uint8_t)strlen(name);
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv fields failed, rc=%d", rc);
        return;
    }

    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, gap_event_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv start failed, rc=%d", rc);
        return;
    }

    ESP_LOGI(TAG, "advertising as %s", BLE_DEVICE_NAME);
}

static void on_sync(void)
{
    int rc = ble_hs_id_infer_auto(0, &own_addr_type);
    assert(rc == 0);
    start_advertising();
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void notify_task(void *param)
{
    (void)param;
    esp_err_t ret = pressure_sensor_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "pressure sensor init failed: %s", esp_err_to_name(ret));
    }

    ret = glove_imu_init();
    if (ret == ESP_OK) {
        imu_ready = true;
    } else {
        imu_ready = false;
        ESP_LOGW(TAG, "BMI270 init failed: %s. Sending zero IMU fields.",
                 esp_err_to_name(ret));
    }

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(PRESSURE_NOTIFY_PERIOD_MS));

        if (current_conn_handle == INVALID_CONN_HANDLE || !notify_enabled) {
            ESP_LOGI(TAG, "waiting for BLE connection and notify subscription");
            continue;
        }

        mouse_packet_t packet;
        pressure_sample_set_t pressures;
        memset(&packet, 0, sizeof(packet));
        fill_imu_fields(&packet);

        ret = pressure_sensor_read_all(&pressures);
        packet.seq = tx_seq++;
        if (ret == ESP_OK) {
            for (uint8_t i = 0; i < MOUSE_PACKET_CHANNELS; i++) {
                packet.pressure_mv[i] = (uint16_t)pressures.channel[i].mv;
            }
            packet.pressed_mask = pressures.pressed_mask;
        } else {
            ESP_LOGW(TAG, "pressure read failed: %s, sending empty packet",
                     esp_err_to_name(ret));
        }

        mouse_packet_encode(&packet, last_packet);

        struct os_mbuf *om = ble_hs_mbuf_from_flat(last_packet, sizeof(last_packet));
        if (om == NULL) {
            ESP_LOGE(TAG, "notify mbuf allocation failed");
            continue;
        }

        int rc = ble_gatts_notify_custom(current_conn_handle, notify_attr_handle, om);
        if (rc != 0) {
            ESP_LOGE(TAG, "notify failed, rc=%d", rc);
            continue;
        }

        ESP_LOGI(TAG,
                 "notify: seq=%u acc[mg]=%d,%d,%d gyro[dps10]=%d,%d,%d p=%u,%u,%u,%u mask=0x%02X",
                 packet.seq,
                 packet.accel_mg[0],
                 packet.accel_mg[1],
                 packet.accel_mg[2],
                 packet.gyro_dps10[0],
                 packet.gyro_dps10[1],
                 packet.gyro_dps10[2],
                 packet.pressure_mv[0],
                 packet.pressure_mv[1],
                 packet.pressure_mv[2],
                 packet.pressure_mv[3],
                 packet.pressed_mask);
    }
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
    int rc;

    nvs_init_or_erase();

    ESP_ERROR_CHECK(nimble_port_init());
    ESP_ERROR_CHECK(ble_att_set_preferred_mtu(BLE_PREFERRED_MTU));

    ble_svc_gap_init();
    ble_svc_gatt_init();

    rc = ble_gatts_count_cfg(gatt_svcs);
    assert(rc == 0);

    rc = ble_gatts_add_svcs(gatt_svcs);
    assert(rc == 0);

    rc = ble_svc_gap_device_name_set(BLE_DEVICE_NAME);
    assert(rc == 0);

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();

    nimble_port_freertos_init(host_task);

    xTaskCreate(notify_task, "ble_notify", 4096, NULL, 5, NULL);
}
