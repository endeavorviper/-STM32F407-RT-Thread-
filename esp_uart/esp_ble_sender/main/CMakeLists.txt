idf_component_register(SRCS "hello_world_main.c"
                            "glove_imu.c"
                            "mouse_packet.c"
                            "pressure_sensor.c"
                    PRIV_REQUIRES bt nvs_flash esp_adc esp_driver_i2c bmi270
                    INCLUDE_DIRS "")
