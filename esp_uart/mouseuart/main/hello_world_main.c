/*
 * ESP32-C3 UART1 fake packet sender for STM32F407 relay bring-up.
 *
 * Wiring:
 *   ESP32-C3 GPIO0 / UART1 TX -> STM32 PA10 / USART1 RX
 *   ESP32-C3 GPIO1 / UART1 RX <- STM32 PA9  / USART1 TX
 *   ESP32-C3 GND              -> STM32 GND
 */

#include <stdint.h>
#include <stdio.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define STM_UART_PORT              UART_NUM_1
#define STM_UART_TX_GPIO           0
#define STM_UART_RX_GPIO           1
#define STM_UART_BAUD_RATE         115200

#define FAKE_PACKET_PERIOD_MS      2000
#define FAKE_PACKET_LEN            5
#define FAKE_PACKET_MAGIC          0xA5

static const char *TAG = "mouse_uart";

static uint8_t fake_seq;

static uint8_t packet_checksum(const uint8_t *buf)
{
    return (uint8_t)(buf[0] ^ buf[1] ^ buf[2] ^ buf[3]);
}

static void make_fake_packet(uint8_t *buf)
{
    int8_t dx = (fake_seq & 1U) ? 12 : -12;
    int8_t dy = (fake_seq & 2U) ? 5 : -5;

    buf[0] = FAKE_PACKET_MAGIC;
    buf[1] = fake_seq;
    buf[2] = (uint8_t)dx;
    buf[3] = (uint8_t)dy;
    buf[4] = packet_checksum(buf);

    fake_seq++;
}

static void stm_uart_init(void)
{
    const uart_config_t uart_config = {
        .baud_rate = STM_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(STM_UART_PORT, 256, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(STM_UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(STM_UART_PORT,
                                 STM_UART_TX_GPIO,
                                 STM_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));
}

void app_main(void)
{
    uint8_t packet[FAKE_PACKET_LEN];

    stm_uart_init();
    ESP_LOGI(TAG, "UART1 ready: TX=GPIO%d RX=GPIO%d baud=%d",
             STM_UART_TX_GPIO, STM_UART_RX_GPIO, STM_UART_BAUD_RATE);

    while (1)
    {
        make_fake_packet(packet);

        int written = uart_write_bytes(STM_UART_PORT, packet, sizeof(packet));
        ESP_LOGI(TAG, "sent %d bytes: %02X %02X %02X %02X %02X",
                 written,
                 packet[0],
                 packet[1],
                 packet[2],
                 packet[3],
                 packet[4]);

        vTaskDelay(pdMS_TO_TICKS(FAKE_PACKET_PERIOD_MS));
    }
}
