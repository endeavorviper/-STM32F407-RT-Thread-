#include "mouse_packet.h"

uint8_t mouse_packet_checksum(const uint8_t *buf)
{
    uint8_t checksum = 0;

    for (uint8_t i = 0; i < MOUSE_PACKET_LEN - 1; i++) {
        checksum ^= buf[i];
    }

    return checksum;
}

bool mouse_packet_is_valid(const uint8_t *buf, uint16_t len)
{
    return len == MOUSE_PACKET_LEN &&
           buf[0] == MOUSE_PACKET_MAGIC &&
           buf[MOUSE_PACKET_LEN - 1] == mouse_packet_checksum(buf);
}

void mouse_packet_decode(const uint8_t *buf, mouse_packet_t *packet)
{
    packet->seq = buf[1];

    for (uint8_t i = 0; i < MOUSE_PACKET_IMU_AXES; i++) {
        uint8_t offset = 2 + i * 2;
        packet->accel_mg[i] = (int16_t)((uint16_t)buf[offset] |
                                        ((uint16_t)buf[offset + 1] << 8));
    }

    for (uint8_t i = 0; i < MOUSE_PACKET_IMU_AXES; i++) {
        uint8_t offset = 8 + i * 2;
        packet->gyro_dps10[i] = (int16_t)((uint16_t)buf[offset] |
                                          ((uint16_t)buf[offset + 1] << 8));
    }

    for (uint8_t i = 0; i < MOUSE_PACKET_CHANNELS; i++) {
        uint8_t offset = 14 + i * 2;
        packet->pressure_mv[i] = (uint16_t)buf[offset] |
                                 ((uint16_t)buf[offset + 1] << 8);
    }

    packet->pressed_mask = buf[22];
}
