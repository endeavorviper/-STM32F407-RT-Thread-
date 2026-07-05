#include "glove_imu.h"

#include "bmi270.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

#define GLOVE_IMU_I2C_PORT          I2C_NUM_0
#define GLOVE_IMU_GLITCH_IGNORE     7

static const char *TAG = "glove_imu";

static i2c_master_bus_handle_t s_i2c_bus;
static bmi270_handle_t *s_bmi270;
static bool s_started;

static esp_err_t create_bmi270_at_addr(uint8_t addr)
{
    const bmi270_driver_config_t driver_config = {
        .addr = addr,
        .interface = BMI270_USE_I2C,
        .i2c_bus = s_i2c_bus,
    };

    return bmi270_create(&driver_config, &s_bmi270);
}

esp_err_t glove_imu_init(void)
{
    esp_err_t ret;
    uint8_t chip_id = 0;

    if (s_started) {
        return ESP_OK;
    }

    const i2c_master_bus_config_t bus_config = {
        .i2c_port = GLOVE_IMU_I2C_PORT,
        .sda_io_num = (gpio_num_t)GLOVE_IMU_I2C_SDA_GPIO,
        .scl_io_num = (gpio_num_t)GLOVE_IMU_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = GLOVE_IMU_GLITCH_IGNORE,
        .flags.enable_internal_pullup = true,
    };

    ret = i2c_new_master_bus(&bus_config, &s_i2c_bus);
    ESP_RETURN_ON_ERROR(ret, TAG, "I2C bus init failed");

    ret = create_bmi270_at_addr(BMI270_I2C_ADDRESS_L);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "BMI270 not found at 0x%02X, trying 0x%02X",
                 BMI270_I2C_ADDRESS_L, BMI270_I2C_ADDRESS_H);
        ret = create_bmi270_at_addr(BMI270_I2C_ADDRESS_H);
    }
    ESP_GOTO_ON_ERROR(ret, fail, TAG, "BMI270 create failed");

    ret = bmi270_get_chip_id(s_bmi270, &chip_id);
    ESP_GOTO_ON_ERROR(ret, fail, TAG, "BMI270 chip id read failed");
    if (chip_id != BMI270_CHIP_ID) {
        ESP_LOGE(TAG, "unexpected BMI270 chip id=0x%02X", chip_id);
        ret = ESP_ERR_NOT_FOUND;
        goto fail;
    }

    const bmi270_config_t imu_config = {
        .acce_odr = BMI270_ACC_ODR_100_HZ,
        .acce_range = BMI270_ACC_RANGE_4_G,
        .gyro_odr = BMI270_GYR_ODR_100_HZ,
        .gyro_range = BMI270_GYR_RANGE_1000_DPS,
    };

    ret = bmi270_start(s_bmi270, &imu_config);
    ESP_GOTO_ON_ERROR(ret, fail, TAG, "BMI270 start failed");

    s_started = true;
    ESP_LOGI(TAG, "BMI270 ready, chip_id=0x%02X, I2C SCL=GPIO%d SDA=GPIO%d",
             chip_id, GLOVE_IMU_I2C_SCL_GPIO, GLOVE_IMU_I2C_SDA_GPIO);
    return ESP_OK;

fail:
    glove_imu_deinit();
    return ret;
}

esp_err_t glove_imu_read(glove_imu_sample_t *sample)
{
    esp_err_t ret;

    if (!s_started || sample == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    ret = bmi270_get_acce_data(s_bmi270,
                               &sample->ax_g,
                               &sample->ay_g,
                               &sample->az_g);
    ESP_RETURN_ON_ERROR(ret, TAG, "BMI270 accel read failed");

    ret = bmi270_get_gyro_data(s_bmi270,
                               &sample->gx_dps,
                               &sample->gy_dps,
                               &sample->gz_dps);
    ESP_RETURN_ON_ERROR(ret, TAG, "BMI270 gyro read failed");

    sample->timestamp_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
    return ESP_OK;
}

void glove_imu_deinit(void)
{
    if (s_bmi270 != NULL) {
        if (s_started) {
            bmi270_stop(s_bmi270);
        }
        bmi270_delete(s_bmi270);
        s_bmi270 = NULL;
    }

    if (s_i2c_bus != NULL) {
        i2c_del_master_bus(s_i2c_bus);
        s_i2c_bus = NULL;
    }

    s_started = false;
}
