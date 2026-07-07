#ifndef APPLICATIONS_USB_HID_MOUSE_H
#define APPLICATIONS_USB_HID_MOUSE_H

#include <rtthread.h>
#include <rtdevice.h>

#define USB_HID_MOUSE_LEFT      0x01
#define USB_HID_MOUSE_RIGHT     0x02
#define USB_HID_MOUSE_MIDDLE    0x04

rt_device_t usb_hid_mouse_find_and_open(rt_device_t hid);
void usb_hid_mouse_send(rt_device_t hid,
                        rt_uint8_t buttons,
                        rt_int8_t x,
                        rt_int8_t y,
                        rt_int8_t wheel);
void usb_hid_mouse_release_all(rt_device_t hid);

#endif
