#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "bmi270.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define BMI270_TEST_I2C_PORT        I2C_NUM_0
#define BMI270_TEST_SCL_GPIO        GPIO_NUM_4
#define BMI270_TEST_SDA_GPIO        GPIO_NUM_5
#define BMI270_TEST_SAMPLE_MS       100
#define BMI270_TEST_PROBE_TIMEOUT   50

static const char *TAG = "bmi270_test";

static i2c_master_bus_handle_t s_i2c_bus;
static bmi270_handle_t *s_bmi270;

static void scan_i2c_bus(void)
{
    int found = 0;

    ESP_LOGI(TAG, "I2C scan start, SCL=GPIO%d SDA=GPIO%d",
             BMI270_TEST_SCL_GPIO, BMI270_TEST_SDA_GPIO);

    for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
        if (i2c_master_probe(s_i2c_bus, addr, BMI270_TEST_PROBE_TIMEOUT) == ESP_OK) {
            ESP_LOGI(TAG, "I2C device found at 0x%02X", addr);
            found++;
        }
    }

    if (found == 0) {
        ESP_LOGW(TAG, "no I2C device found; check 3.3V/GND/SCL/SDA wiring");
        ESP_LOGW(TAG, "attempting I2C bus reset...");
        esp_err_t ret = i2c_master_bus_reset(s_i2c_bus);
        ESP_LOGW(TAG, "bus reset returned: %s", esp_err_to_name(ret));
    }
}

static esp_err_t create_bmi270_auto_addr(uint8_t *used_addr)
{
    const uint8_t addrs[] = {
        BMI270_I2C_ADDRESS_L,
        BMI270_I2C_ADDRESS_H,
    };

    for (size_t i = 0; i < sizeof(addrs); i++) {
        const bmi270_driver_config_t driver_config = {
            .addr = addrs[i],
            .interface = BMI270_USE_I2C,
            .i2c_bus = s_i2c_bus,
        };

        esp_err_t ret = bmi270_create(&driver_config, &s_bmi270);
        if (ret == ESP_OK) {
            *used_addr = addrs[i];
            return ESP_OK;
        }

        ESP_LOGW(TAG, "BMI270 create failed at 0x%02X: %s",
                 addrs[i], esp_err_to_name(ret));
    }

    return ESP_ERR_NOT_FOUND;
}

static esp_err_t bmi270_test_init(uint8_t *used_addr)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = BMI270_TEST_I2C_PORT,
        .sda_io_num = BMI270_TEST_SDA_GPIO,
        .scl_io_num = BMI270_TEST_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,
        .flags = {
            .enable_internal_pullup = true,
            .allow_pd = false,
        },
    };

    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &s_i2c_bus),
                        TAG, "I2C bus init failed");

    scan_i2c_bus();

    ESP_RETURN_ON_ERROR(create_bmi270_auto_addr(used_addr),
                        TAG, "BMI270 not found at 0x68 or 0x69");

    uint8_t chip_id = 0;
    ESP_RETURN_ON_ERROR(bmi270_get_chip_id(s_bmi270, &chip_id),
                        TAG, "BMI270 chip id read failed");

    if (chip_id != BMI270_CHIP_ID) {
        ESP_LOGE(TAG, "unexpected chip id 0x%02X, expected 0x%02X",
                 chip_id, BMI270_CHIP_ID);
        return ESP_ERR_INVALID_RESPONSE;
    }

    const bmi270_config_t config = {
        .acce_odr = BMI270_ACC_ODR_100_HZ,
        .acce_range = BMI270_ACC_RANGE_4_G,
        .gyro_odr = BMI270_GYR_ODR_100_HZ,
        .gyro_range = BMI270_GYR_RANGE_1000_DPS,
    };

    ESP_RETURN_ON_ERROR(bmi270_start(s_bmi270, &config),
                        TAG, "BMI270 measurement start failed");

    vTaskDelay(pdMS_TO_TICKS(80));

    ESP_LOGI(TAG, "BMI270 ready: addr=0x%02X chip_id=0x%02X acc=+-4g gyro=+-1000dps odr=100Hz",
             *used_addr, chip_id);
    return ESP_OK;
}

static void bmi270_test_deinit(void)
{
    if (s_bmi270 != NULL) {
        (void)bmi270_stop(s_bmi270);
        (void)bmi270_delete(s_bmi270);
        s_bmi270 = NULL;
    }

    if (s_i2c_bus != NULL) {
        (void)i2c_del_master_bus(s_i2c_bus);
        s_i2c_bus = NULL;
    }
}

void app_main(void)
{
    uint8_t used_addr = 0;
    esp_err_t ret = bmi270_test_init(&used_addr);

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "BMI270 test init failed: %s", esp_err_to_name(ret));
        bmi270_test_deinit();
        return;
    }

    ESP_LOGI(TAG, "CSV: ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps");

    while (true) {
        float ax_g = 0.0f;
        float ay_g = 0.0f;
        float az_g = 0.0f;
        float gx_dps = 0.0f;
        float gy_dps = 0.0f;
        float gz_dps = 0.0f;
        uint32_t timestamp_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

        ret = bmi270_get_acce_data(s_bmi270, &ax_g, &ay_g, &az_g);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "accel read failed: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(BMI270_TEST_SAMPLE_MS));
            continue;
        }

        ret = bmi270_get_gyro_data(s_bmi270, &gx_dps, &gy_dps, &gz_dps);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "gyro read failed: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(BMI270_TEST_SAMPLE_MS));
            continue;
        }

        printf("%" PRIu32 ",%.4f,%.4f,%.4f,%.2f,%.2f,%.2f\r\n",
               timestamp_ms, ax_g, ay_g, az_g, gx_dps, gy_dps, gz_dps);

        vTaskDelay(pdMS_TO_TICKS(BMI270_TEST_SAMPLE_MS));
    }
}
