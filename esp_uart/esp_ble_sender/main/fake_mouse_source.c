#include "fake_mouse_source.h"

static uint8_t fake_seq;

void fake_mouse_source_next(mouse_packet_t *packet)
{
    packet->seq = fake_seq;
    packet->pressure_mv = 0;
    packet->pressed = false;
    packet->dx = ((fake_seq / 40U) & 1U) ? -8 : 8;
    packet->dy = 0;
    fake_seq++;
}
