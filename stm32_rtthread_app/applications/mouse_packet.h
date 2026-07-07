#ifndef APPLICATIONS_MOUSE_PACKET_H
#define APPLICATIONS_MOUSE_PACKET_H

#include <rtthread.h>

#define MOUSE_PACKET_MAGIC      0xA7
#define MOUSE_PACKET_CHANNELS   4
#define MOUSE_PACKET_IMU_AXES   3
#define MOUSE_PACKET_LEN        24

typedef struct
{
    rt_uint8_t seq;
    rt_int16_t accel_mg[MOUSE_PACKET_IMU_AXES];
    rt_int16_t gyro_dps10[MOUSE_PACKET_IMU_AXES];
    rt_uint16_t pressure_mv[MOUSE_PACKET_CHANNELS];
    rt_uint8_t pressed_mask;
} mouse_packet_t;

rt_uint8_t mouse_packet_checksum(const rt_uint8_t *buf);
rt_uint8_t mouse_packet_parse(const rt_uint8_t *buf, mouse_packet_t *packet);

#endif
