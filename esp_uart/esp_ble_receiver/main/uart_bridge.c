#include "uart_bridge.h"

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"

#define STM_UART_PORT           UART_NUM_1

static const char *TAG = "uart_bridge";

void uart_bridge_init(void)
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

    ESP_LOGI(TAG, "UART1 ready: TX=GPIO%d RX=GPIO%d baud=%d",
             STM_UART_TX_GPIO, STM_UART_RX_GPIO, STM_UART_BAUD_RATE);
}

int uart_bridge_write_packet(const uint8_t *packet, uint16_t len)
{
    return uart_write_bytes(STM_UART_PORT, packet, len);
}
