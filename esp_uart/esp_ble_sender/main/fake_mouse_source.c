#include "fake_mouse_source.h"

#include <string.h>

static uint8_t fake_seq;

void fake_mouse_source_next(mouse_packet_t *packet)
{
    memset(packet, 0, sizeof(*packet));
    packet->seq = fake_seq;
    /* simulate a gentle horizontal sway */
    packet->accel_mg[0] = ((fake_seq / 40U) & 1U) ? -50 : 50;
    packet->accel_mg[1] = 0;
    packet->accel_mg[2] = 1000;  /* ~1g on Z */
    packet->gyro_dps10[0] = 0;
    packet->gyro_dps10[1] = 0;
    packet->gyro_dps10[2] = ((fake_seq / 40U) & 1U) ? -100 : 100;
    packet->pressure_mv[0] = 0;
    packet->pressure_mv[1] = 0;
    packet->pressure_mv[2] = 0;
    packet->pressure_mv[3] = 0;
    packet->pressed_mask = 0;
    fake_seq++;
}
