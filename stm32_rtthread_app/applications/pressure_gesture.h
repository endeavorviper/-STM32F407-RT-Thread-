#ifndef APPLICATIONS_PRESSURE_GESTURE_H
#define APPLICATIONS_PRESSURE_GESTURE_H

#include <rtthread.h>
#include <rtdevice.h>

#include "mouse_packet.h"

typedef enum
{
    PRESSURE_TEST_LEFT_CLICK = 0,
    PRESSURE_TEST_RIGHT_CLICK,
    PRESSURE_TEST_WHEEL_DOWN,
    PRESSURE_TEST_DRAG_HOLD,
    PRESSURE_TEST_SAFETY_RELEASE,
    PRESSURE_TEST_MOVE_RIGHT
} pressure_test_role_t;

void pressure_gesture_init(void);
rt_uint8_t pressure_gesture_process(rt_device_t hid, const mouse_packet_t *packet);
void pressure_gesture_release(rt_device_t hid);

#endif
