#ifndef UART_BRIDGE_H
#define UART_BRIDGE_H

#include <stdint.h>

#define STM_UART_TX_GPIO        0
#define STM_UART_RX_GPIO        1
#define STM_UART_BAUD_RATE      115200

void uart_bridge_init(void);
int uart_bridge_write_packet(const uint8_t *packet, uint16_t len);

#endif
