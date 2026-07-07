#include "usb_hid_mouse.h"

#include <rtthread.h>

#define HID_DEVICE_NAME         "hidd"
#define HID_REPORT_ID_MOUSE     6

typedef struct
{
    rt_uint8_t buttons;
    rt_int8_t x;
    rt_int8_t y;
    rt_int8_t wheel;
} hid_mouse_report_t;

void usb_hid_mouse_send(rt_device_t hid,
                        rt_uint8_t buttons,
                        rt_int8_t x,
                        rt_int8_t y,
                        rt_int8_t wheel)
{
    hid_mouse_report_t report;
    rt_size_t written;

    if (hid == RT_NULL)
    {
        return;
    }

    report.buttons = buttons;
    report.x = x;
    report.y = y;
    report.wheel = wheel;

    written = rt_device_write(hid, HID_REPORT_ID_MOUSE, &report, sizeof(report));
    if (written != sizeof(report))
    {
        rt_kprintf("hid write fail: wrote %d/%d\n", (int)written, (int)sizeof(report));
    }
}

void usb_hid_mouse_release_all(rt_device_t hid)
{
    usb_hid_mouse_send(hid, 0, 0, 0, 0);
}

rt_device_t usb_hid_mouse_find_and_open(rt_device_t hid)
{
    if (hid != RT_NULL)
    {
        return hid;
    }

    hid = rt_device_find(HID_DEVICE_NAME);
    if (hid != RT_NULL)
    {
        rt_err_t err = rt_device_open(hid, RT_DEVICE_FLAG_RDWR);
        if (err != RT_EOK)
        {
            rt_kprintf("hid open fail: %d\n", err);
            return RT_NULL;
        }
        usb_hid_mouse_release_all(hid);
    }

    return hid;
}
