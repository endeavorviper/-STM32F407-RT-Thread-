#include <stdio.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PRESSURE_ADC_UNIT           ADC_UNIT_1
#define PRESSURE_ADC_CHANNEL        ADC_CHANNEL_1
#define PRESSURE_ADC_GPIO           1
#define PRESSURE_ADC_ATTEN          ADC_ATTEN_DB_12
#define PRESSURE_SAMPLE_PERIOD_MS   100

static const char *TAG = "pressure_adc";

static bool adc_calibration_init(adc_cali_handle_t *out_handle)
{
    adc_cali_handle_t handle = NULL;
    esp_err_t ret = ESP_FAIL;
    bool calibrated = false;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    if (!calibrated) {
        adc_cali_curve_fitting_config_t cali_config = {
            .unit_id = PRESSURE_ADC_UNIT,
            .chan = PRESSURE_ADC_CHANNEL,
            .atten = PRESSURE_ADC_ATTEN,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
        };
        ret = adc_cali_create_scheme_curve_fitting(&cali_config, &handle);
        if (ret == ESP_OK) {
            calibrated = true;
        }
    }
#endif

#if ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    if (!calibrated) {
        adc_cali_line_fitting_config_t cali_config = {
            .unit_id = PRESSURE_ADC_UNIT,
            .atten = PRESSURE_ADC_ATTEN,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
        };
        ret = adc_cali_create_scheme_line_fitting(&cali_config, &handle);
        if (ret == ESP_OK) {
            calibrated = true;
        }
    }
#endif

    *out_handle = handle;
    if (calibrated) {
        ESP_LOGI(TAG, "ADC calibration enabled");
    } else {
        ESP_LOGW(TAG, "ADC calibration unavailable, using raw-to-3.3V estimate");
    }

    return calibrated;
}

void app_main(void)
{
    adc_oneshot_unit_handle_t adc_handle;
    adc_cali_handle_t cali_handle = NULL;
    bool calibrated;
    int raw;
    int mv;

    ESP_LOGI(TAG, "RP-C7.6-ST pressure sensor voltage test");
    ESP_LOGI(TAG, "Input: ESP32-C3 GPIO%d = ADC1_CH%d, max voltage must be <= 3.3V",
             PRESSURE_ADC_GPIO, PRESSURE_ADC_CHANNEL);

    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = PRESSURE_ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc_handle));

    adc_oneshot_chan_cfg_t chan_config = {
        .atten = PRESSURE_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle,
                                               PRESSURE_ADC_CHANNEL,
                                               &chan_config));

    calibrated = adc_calibration_init(&cali_handle);

    while (1) {
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, PRESSURE_ADC_CHANNEL, &raw));

        if (calibrated) {
            ESP_ERROR_CHECK(adc_cali_raw_to_voltage(cali_handle, raw, &mv));
        } else {
            mv = raw * 3300 / 4095;
        }

        float voltage = mv / 1000.0f;
        float percent = (voltage / 3.3f) * 100.0f;

        ESP_LOGI(TAG, "gpio=%d raw=%4d voltage=%4d mV (%.3f V) percent=%.1f%%",
                 PRESSURE_ADC_GPIO, raw, mv, voltage, percent);

        vTaskDelay(pdMS_TO_TICKS(PRESSURE_SAMPLE_PERIOD_MS));
    }
}
