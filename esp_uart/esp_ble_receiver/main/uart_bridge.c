#include "uart_bridge.h"

#include <stdbool.h>
#include <stddef.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define STM_UART_PORT           UART_NUM_1
#define STM_UART_RX_BUF_SIZE    1024
#define STM_LOG_READ_CHUNK      64
#define STM_LOG_LINE_MAX        160
#define STM_LOG_TASK_STACK      3072
#define STM_LOG_TASK_PRIO       4
#define STM_LOG_READ_TIMEOUT_MS 200

static const char *TAG = "uart_bridge";
static bool stm_log_task_started;

static void stm_log_emit(char *line, size_t len)
{
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) {
        len--;
    }

    if (len == 0) {
        return;
    }

    line[len] = '\0';
    ESP_LOGI(TAG, "stm32: %s", line);
}

static void stm_log_task(void *param)
{
    uint8_t rx[STM_LOG_READ_CHUNK];
    char line[STM_LOG_LINE_MAX];
    size_t line_len = 0;

    (void)param;

    while (1) {
        int len = uart_read_bytes(STM_UART_PORT,
                                  rx,
                                  sizeof(rx),
                                  pdMS_TO_TICKS(STM_LOG_READ_TIMEOUT_MS));

        for (int i = 0; i < len; i++) {
            char ch = (char)rx[i];

            if (ch == '\n') {
                stm_log_emit(line, line_len);
                line_len = 0;
                continue;
            }

            if (ch == '\r') {
                continue;
            }

            if (line_len + 1 >= sizeof(line)) {
                stm_log_emit(line, line_len);
                line_len = 0;
            }

            line[line_len++] = (ch >= 32 && ch <= 126) ? ch : '?';
        }
    }
}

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

    ESP_ERROR_CHECK(uart_driver_install(STM_UART_PORT, STM_UART_RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(STM_UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(STM_UART_PORT,
                                 STM_UART_TX_GPIO,
                                 STM_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "UART1 ready: TX=GPIO%d RX=GPIO%d baud=%d",
             STM_UART_TX_GPIO, STM_UART_RX_GPIO, STM_UART_BAUD_RATE);

    if (!stm_log_task_started) {
        BaseType_t ok = xTaskCreate(stm_log_task,
                                    "stm_log",
                                    STM_LOG_TASK_STACK,
                                    NULL,
                                    STM_LOG_TASK_PRIO,
                                    NULL);
        if (ok == pdPASS) {
            stm_log_task_started = true;
        } else {
            ESP_LOGE(TAG, "STM32 log task create failed");
        }
    }
}

int uart_bridge_write_packet(const uint8_t *packet, uint16_t len)
{
    return uart_write_bytes(STM_UART_PORT, packet, len);
}
