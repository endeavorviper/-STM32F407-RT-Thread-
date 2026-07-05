#ifndef GLOVE_IMU_H
#define GLOVE_IMU_H

#include <stdint.h>

#include "esp_err.h"

#define GLOVE_IMU_I2C_SCL_GPIO      4
#define GLOVE_IMU_I2C_SDA_GPIO      5
#define GLOVE_IMU_I2C_FREQ_HZ       400000

typedef struct {
    uint32_t timestamp_ms;
    float ax_g;
    float ay_g;
    float az_g;
    float gx_dps;
    float gy_dps;
    float gz_dps;
} glove_imu_sample_t;

esp_err_t glove_imu_init(void);
esp_err_t glove_imu_read(glove_imu_sample_t *sample);
void glove_imu_deinit(void);

#endif
