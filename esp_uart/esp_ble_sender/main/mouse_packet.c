#include "mouse_packet.h"

uint8_t mouse_packet_checksum(const uint8_t *buf)
{
    uint8_t checksum = 0;

    for (uint8_t i = 0; i < MOUSE_PACKET_LEN - 1; i++) {
        checksum ^= buf[i];
    }

    return checksum;
}

void mouse_packet_encode(const mouse_packet_t *packet, uint8_t *buf)
{
    buf[0] = MOUSE_PACKET_MAGIC;
    buf[1] = packet->seq;

    for (uint8_t i = 0; i < MOUSE_PACKET_IMU_AXES; i++) {
        uint8_t offset = 2 + i * 2;
        uint16_t value = (uint16_t)packet->accel_mg[i];
        buf[offset] = (uint8_t)(value & 0xFF);
        buf[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    }

    for (uint8_t i = 0; i < MOUSE_PACKET_IMU_AXES; i++) {
        uint8_t offset = 8 + i * 2;
        uint16_t value = (uint16_t)packet->gyro_dps10[i];
        buf[offset] = (uint8_t)(value & 0xFF);
        buf[offset + 1] = (uint8_t)((value >> 8) & 0xFF);
    }

    for (uint8_t i = 0; i < MOUSE_PACKET_CHANNELS; i++) {
        uint8_t offset = 14 + i * 2;
        buf[offset] = (uint8_t)(packet->pressure_mv[i] & 0xFF);
        buf[offset + 1] = (uint8_t)((packet->pressure_mv[i] >> 8) & 0xFF);
    }

    buf[22] = packet->pressed_mask;
    buf[23] = mouse_packet_checksum(buf);
}

bool mouse_packet_is_valid(const uint8_t *buf, uint16_t len)
{
    return len == MOUSE_PACKET_LEN &&
           buf[0] == MOUSE_PACKET_MAGIC &&
           buf[MOUSE_PACKET_LEN - 1] == mouse_packet_checksum(buf);
}
