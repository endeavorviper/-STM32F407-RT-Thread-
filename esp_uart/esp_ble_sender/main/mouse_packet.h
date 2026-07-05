#ifndef MOUSE_PACKET_H
#define MOUSE_PACKET_H

#include <stdbool.h>
#include <stdint.h>

#define MOUSE_PACKET_MAGIC      0xA7
#define MOUSE_PACKET_CHANNELS   4
#define MOUSE_PACKET_IMU_AXES   3
#define MOUSE_PACKET_LEN        24

typedef struct {
    uint8_t seq;
    int16_t accel_mg[MOUSE_PACKET_IMU_AXES];
    int16_t gyro_dps10[MOUSE_PACKET_IMU_AXES];
    uint16_t pressure_mv[MOUSE_PACKET_CHANNELS];
    uint8_t pressed_mask;
} mouse_packet_t;

uint8_t mouse_packet_checksum(const uint8_t *buf);
void mouse_packet_encode(const mouse_packet_t *packet, uint8_t *buf);
bool mouse_packet_is_valid(const uint8_t *buf, uint16_t len);

#endif
