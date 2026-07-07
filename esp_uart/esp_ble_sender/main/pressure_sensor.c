#include "pressure_sensor.h"

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

#define PRESSURE_ADC_UNIT              ADC_UNIT_1
#define PRESSURE_ADC_ATTEN             ADC_ATTEN_DB_12

static const char *TAG = "pressure";
const int pressure_adc_gpio[PRESSURE_SENSOR_CHANNELS] = {0, 1, 2, 3};
static const adc_channel_t s_adc_channels[PRESSURE_SENSOR_CHANNELS] = {
    ADC_CHANNEL_0,
    ADC_CHANNEL_1,
    ADC_CHANNEL_2,
    ADC_CHANNEL_3,
};

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali[PRESSURE_SENSOR_CHANNELS];
static bool s_initialized;
static bool s_calibrated[PRESSURE_SENSOR_CHANNELS];
static bool s_pressed[PRESSURE_SENSOR_CHANNELS];

static bool adc_calibration_init(adc_channel_t channel, adc_cali_handle_t *out_handle)
{
    adc_cali_handle_t handle = NULL;
    esp_err_t ret = ESP_FAIL;
    bool calibrated = false;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    if (!calibrated) {
        adc_cali_curve_fitting_config_t cali_config = {
            .unit_id = PRESSURE_ADC_UNIT,
            .chan = channel,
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
    return calibrated;
}

esp_err_t pressure_sensor_init(void)
{
    adc_oneshot_chan_cfg_t chan_config = {
        .atten = PRESSURE_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    if (s_initialized) {
        return ESP_OK;
    }

    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = PRESSURE_ADC_UNIT,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &s_adc));

    for (uint8_t i = 0; i < PRESSURE_SENSOR_CHANNELS; i++) {
        ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc,
                                                   s_adc_channels[i],
                                                   &chan_config));
        s_calibrated[i] = adc_calibration_init(s_adc_channels[i], &s_cali[i]);
    }

    s_initialized = true;

    ESP_LOGI(TAG, "GPIO0..GPIO3 ready as ADC1_CH0..CH3, press=%dmV release=%dmV",
             PRESSURE_DEFAULT_PRESS_MV,
             PRESSURE_DEFAULT_RELEASE_MV);
    return ESP_OK;
}

static esp_err_t pressure_sensor_read_channel(uint8_t index, pressure_sample_t *sample)
{
    int raw;
    int mv;
    esp_err_t ret;

    if (!s_initialized || sample == NULL || index >= PRESSURE_SENSOR_CHANNELS) {
        return ESP_ERR_INVALID_STATE;
    }

    ret = adc_oneshot_read(s_adc, s_adc_channels[index], &raw);
    if (ret != ESP_OK) {
        return ret;
    }

    if (s_calibrated[index]) {
        ret = adc_cali_raw_to_voltage(s_cali[index], raw, &mv);
        if (ret != ESP_OK) {
            return ret;
        }
    } else {
        mv = (raw * 3300 + 2047) / 4095;
    }

    if (!s_pressed[index] && mv >= PRESSURE_DEFAULT_PRESS_MV) {
        s_pressed[index] = true;
    } else if (s_pressed[index] && mv <= PRESSURE_DEFAULT_RELEASE_MV) {
        s_pressed[index] = false;
    }

    sample->raw = raw;
    sample->mv = mv;
    sample->pressed = s_pressed[index];

    return ESP_OK;
}

esp_err_t pressure_sensor_read(pressure_sample_t *sample)
{
    return pressure_sensor_read_channel(1, sample);
}

esp_err_t pressure_sensor_read_all(pressure_sample_set_t *samples)
{
    esp_err_t ret;

    if (samples == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    samples->pressed_mask = 0;

    for (uint8_t i = 0; i < PRESSURE_SENSOR_CHANNELS; i++) {
        ret = pressure_sensor_read_channel(i, &samples->channel[i]);
        if (ret != ESP_OK) {
            return ret;
        }

        if (samples->channel[i].pressed) {
            samples->pressed_mask |= (uint8_t)(1U << i);
        }
    }

    return ESP_OK;
}
