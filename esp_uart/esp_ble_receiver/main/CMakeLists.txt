idf_component_register(SRCS "hello_world_main.c"
                            "mouse_packet.c"
                            "uart_bridge.c"
                    PRIV_REQUIRES bt nvs_flash esp_driver_uart
                    INCLUDE_DIRS "")
