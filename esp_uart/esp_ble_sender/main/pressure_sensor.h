#ifndef PRESSURE_SENSOR_H
#define PRESSURE_SENSOR_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#define PRESSURE_SENSOR_CHANNELS       4
#define PRESSURE_DEFAULT_PRESS_MV      800
#define PRESSURE_DEFAULT_RELEASE_MV    500

extern const int pressure_adc_gpio[PRESSURE_SENSOR_CHANNELS];

typedef struct {
    int raw;
    int mv;
    bool pressed;
} pressure_sample_t;

typedef struct {
    pressure_sample_t channel[PRESSURE_SENSOR_CHANNELS];
    uint8_t pressed_mask;
} pressure_sample_set_t;

esp_err_t pressure_sensor_init(void);
esp_err_t pressure_sensor_read(pressure_sample_t *sample);
esp_err_t pressure_sensor_read_all(pressure_sample_set_t *samples);

#endif
