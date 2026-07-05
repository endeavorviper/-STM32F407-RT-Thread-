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

static const char *TAG = "ble_receiver";

static uint8_t own_addr_type;
static uint16_t current_conn_handle = INVALID_CONN_HANDLE;
static uint16_t svc_start_handle;
static uint16_t svc_end_handle;
static uint16_t chr_val_handle;
static uint16_t cccd_handle;
static bool connecting;
static bool subscribed;

static const ble_uuid128_t mouse_svc_uuid =
    BLE_UUID128_INIT(0x2d, 0x71, 0xa2, 0x59, 0xb4, 0x58, 0xc8, 0x12,
                     0x99, 0x99, 0x43, 0x95, 0x12, 0x2f, 0x46, 0x59);

static const ble_uuid128_t mouse_chr_uuid =
    BLE_UUID128_INIT(0x00, 0x00, 0x00, 0x00, 0x11, 0x11, 0x11, 0x11,
                     0x22, 0x22, 0x22, 0x22, 0x33, 0x33, 0x33, 0x33);

void ble_store_config_init(void);

static void start_scan(void);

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

static void subscribe_task(void *arg)
{
    (void)arg;

    vTaskDelay(pdMS_TO_TICKS(100));

    if (current_conn_handle != INVALID_CONN_HANDLE &&
        chr_val_handle != 0 &&
        !subscribed) {
        cccd_handle = chr_val_handle + 1;
        ESP_LOGI(TAG, "using CCCD handle=%u", cccd_handle);
        subscribe_to_notifications();
    }

    vTaskDelete(NULL);
}

static int chr_disc_cb(uint16_t conn_handle,
                       const struct ble_gatt_error *error,
                       const struct ble_gatt_chr *chr,
                       void *arg)
{
    (void)arg;

    if (error->status == 0 && chr != NULL) {
        chr_val_handle = chr->val_handle;
        cccd_handle = 0;
        ESP_LOGI(TAG, "found notify characteristic, value handle=%u", chr_val_handle);
        return 0;
    }

    if (error->status == BLE_HS_EDONE) {
        if (chr_val_handle == 0) {
            ESP_LOGE(TAG, "notify characteristic not found");
            ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
            return 0;
        }

        xTaskCreate(subscribe_task, "ble_subscribe", 4096, NULL, 5, NULL);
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
        ESP_LOGI(TAG, "found service, start=%u end=%u", svc_start_handle, svc_end_handle);

        int rc = ble_gattc_disc_chrs_by_uuid(conn_handle, svc_start_handle,
                                             svc_end_handle, &mouse_chr_uuid.u,
                                             chr_disc_cb, NULL);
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
        return;
    }

    int rc = os_mbuf_copydata(event->notify_rx.om, 0, len, packet);
    if (rc != 0) {
        ESP_LOGE(TAG, "notification copy failed, rc=%d", rc);
        return;
    }

    if (!mouse_packet_is_valid(packet, len)) {
        ESP_LOGW(TAG, "packet checksum invalid, not forwarding");
        return;
    }

    mouse_packet_t decoded;
    mouse_packet_decode(packet, &decoded);
    ESP_LOGI(TAG,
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

    int written = uart_bridge_write_packet(packet, sizeof(packet));
    ESP_LOGI(TAG, "forwarded to STM32, bytes=%d", written);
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
    nvs_init_or_erase();

    ESP_ERROR_CHECK(nimble_port_init());
    ESP_ERROR_CHECK(ble_att_set_preferred_mtu(BLE_PREFERRED_MTU));

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();

    nimble_port_freertos_init(host_task);
}
