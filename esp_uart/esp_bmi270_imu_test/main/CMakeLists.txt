idf_component_register(SRCS "imu_bmi270_test_main.c"
                    PRIV_REQUIRES esp_driver_i2c esp_timer bmi270
                    INCLUDE_DIRS ".")
