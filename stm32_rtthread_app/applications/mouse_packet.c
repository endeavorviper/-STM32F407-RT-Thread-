#include "mouse_packet.h"

rt_uint8_t mouse_packet_checksum(const rt_uint8_t *buf)
{
    rt_uint8_t checksum = 0;
    rt_uint8_t i;

    for (i = 0; i < MOUSE_PACKET_LEN - 1; i++)
    {
        checksum ^= buf[i];
    }

    return checksum;
}

rt_uint8_t mouse_packet_parse(const rt_uint8_t *buf, mouse_packet_t *packet)
{
    rt_uint8_t i;

    if (buf[0] != MOUSE_PACKET_MAGIC)
    {
        return 0;
    }

    if (buf[MOUSE_PACKET_LEN - 1] != mouse_packet_checksum(buf))
    {
        return 0;
    }

    packet->seq = buf[1];

    for (i = 0; i < MOUSE_PACKET_IMU_AXES; i++)
    {
        rt_uint8_t offset = 2 + i * 2;
        packet->accel_mg[i] = (rt_int16_t)((rt_uint16_t)buf[offset] |
                                           ((rt_uint16_t)buf[offset + 1] << 8));
    }

    for (i = 0; i < MOUSE_PACKET_IMU_AXES; i++)
    {
        rt_uint8_t offset = 8 + i * 2;
        packet->gyro_dps10[i] = (rt_int16_t)((rt_uint16_t)buf[offset] |
                                             ((rt_uint16_t)buf[offset + 1] << 8));
    }

    for (i = 0; i < MOUSE_PACKET_CHANNELS; i++)
    {
        rt_uint8_t offset = 14 + i * 2;
        packet->pressure_mv[i] = (rt_uint16_t)buf[offset] |
                                 ((rt_uint16_t)buf[offset + 1] << 8);
    }

    packet->pressed_mask = buf[22];

    return 1;
}
