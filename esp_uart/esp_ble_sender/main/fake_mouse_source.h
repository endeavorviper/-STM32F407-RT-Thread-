#ifndef FAKE_MOUSE_SOURCE_H
#define FAKE_MOUSE_SOURCE_H

#include "mouse_packet.h"

#define FAKE_MOUSE_PERIOD_MS    50

void fake_mouse_source_next(mouse_packet_t *packet);

#endif
