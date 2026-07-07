#ifndef APPLICATIONS_BOARD_INDICATORS_H
#define APPLICATIONS_BOARD_INDICATORS_H

void board_indicators_init(void);
void board_indicate_boot(void);
void board_indicate_waiting(void);
void board_indicate_packet_ok(void);
void board_indicate_packet_error(void);

#endif
