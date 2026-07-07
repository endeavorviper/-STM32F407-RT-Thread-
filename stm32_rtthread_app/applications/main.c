/*
 * Copyright (c) 2006-2026, RT-Thread Development Team
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Change Logs:
 * Date           Author       Notes
 * 2026-06-26     RT-Thread    first version
 */

#include <rtthread.h>
#include <rtdevice.h>

#include "board_indicators.h"
#include "mouse_packet.h"
#include "pressure_gesture.h"
#include "usb_hid_mouse.h"

#define UART_DEVICE_NAME        "uart1"
#define UART_READ_TIMEOUT_MS    300
#define PACKET_MQ_DEPTH         8
#define UART_RX_THREAD_PRIO     8
#define HID_THREAD_PRIO         10
#define MONITOR_THREAD_PRIO     24
#define THREAD_TIMESLICE        10

typedef struct
{
    mouse_packet_t packet;
    rt_tick_t rx_tick;
    rt_uint8_t timeout;
} packet_event_t;

static rt_device_t g_uart;
static rt_device_t g_hid;
static struct rt_messagequeue g_packet_mq;
static rt_uint8_t g_packet_mq_pool[(sizeof(packet_event_t) + sizeof(void *)) * PACKET_MQ_DEPTH];

static struct rt_thread g_uart_rx_thread;
static rt_uint8_t g_uart_rx_stack[1024];
static struct rt_thread g_hid_thread;
static rt_uint8_t g_hid_stack[1024];
static struct rt_thread g_monitor_thread;
static rt_uint8_t g_monitor_stack[768];

static volatile rt_uint32_t g_rx_packets;
static volatile rt_uint32_t g_parse_errors;
static volatile rt_uint32_t g_mq_drops;
static volatile rt_uint32_t g_timeouts;
static volatile rt_uint32_t g_actions;
static volatile rt_uint32_t g_latency_last_ms;
static volatile rt_uint32_t g_latency_max_ms;
static volatile rt_int16_t g_last_accel_mg[MOUSE_PACKET_IMU_AXES];
static volatile rt_int16_t g_last_gyro_dps10[MOUSE_PACKET_IMU_AXES];

static rt_uint8_t receive_uart_packet(rt_device_t uart, rt_uint8_t *buf)
{
    rt_uint8_t ch;
    rt_uint8_t index = 0;
    rt_uint32_t idle_ms = 0;

    while (1)
    {
        if (rt_device_read(uart, 0, &ch, 1) != 1)
        {
            rt_thread_mdelay(5);
            idle_ms += 5;
            if (idle_ms >= UART_READ_TIMEOUT_MS)
            {
                return 0;
            }
            continue;
        }

        idle_ms = 0;

        if (index == 0 && ch != MOUSE_PACKET_MAGIC)
        {
            continue;
        }

        buf[index++] = ch;

        if (index >= MOUSE_PACKET_LEN)
        {
            return 1;
        }
    }
}

static rt_uint32_t ticks_to_ms(rt_tick_t ticks)
{
    return (rt_uint32_t)(ticks * 1000 / RT_TICK_PER_SECOND);
}

static void latency_record(rt_tick_t rx_tick)
{
    rt_uint32_t latency_ms = ticks_to_ms(rt_tick_get() - rx_tick);

    g_latency_last_ms = latency_ms;
    if (latency_ms > g_latency_max_ms)
    {
        g_latency_max_ms = latency_ms;
    }
}

static void uart_rx_entry(void *parameter)
{
    rt_device_t uart = (rt_device_t)parameter;
    rt_uint8_t rx_buf[MOUSE_PACKET_LEN];
    packet_event_t event;

    while (1)
    {
        if (receive_uart_packet(uart, rx_buf) &&
            mouse_packet_parse(rx_buf, &event.packet))
        {
            event.timeout = 0;
            event.rx_tick = rt_tick_get();
            g_last_accel_mg[0] = event.packet.accel_mg[0];
            g_last_accel_mg[1] = event.packet.accel_mg[1];
            g_last_accel_mg[2] = event.packet.accel_mg[2];
            g_last_gyro_dps10[0] = event.packet.gyro_dps10[0];
            g_last_gyro_dps10[1] = event.packet.gyro_dps10[1];
            g_last_gyro_dps10[2] = event.packet.gyro_dps10[2];
            g_rx_packets++;

            if (rt_mq_send(&g_packet_mq, &event, sizeof(event)) != RT_EOK)
            {
                g_mq_drops++;
            }
        }
        else
        {
            event.timeout = 1;
            event.rx_tick = rt_tick_get();
            g_timeouts++;
            if (rt_mq_send(&g_packet_mq, &event, sizeof(event)) != RT_EOK)
            {
                g_mq_drops++;
            }
        }
    }
}

static void hid_entry(void *parameter)
{
    packet_event_t event;

    (void)parameter;
    pressure_gesture_init();

    while (1)
    {
        if (rt_mq_recv(&g_packet_mq,
                       &event,
                       sizeof(event),
                       RT_WAITING_FOREVER) != RT_EOK)
        {
            continue;
        }

        if (event.timeout)
        {
            pressure_gesture_release(g_hid);
            board_indicate_waiting();
            continue;
        }

        g_hid = usb_hid_mouse_find_and_open(g_hid);
        if (g_hid == RT_NULL)
        {
            continue;
        }

        if (pressure_gesture_process(g_hid, &event.packet))
        {
            g_actions++;
            latency_record(event.rx_tick);
            board_indicate_packet_ok();
        }
    }
}

static void monitor_entry(void *parameter)
{
    (void)parameter;

    while (1)
    {
        rt_thread_mdelay(5000);
        rt_kprintf("mouse_rt rx=%u drop=%u timeout=%u action=%u latency=%u/%u ms acc=%d,%d,%d gyro10=%d,%d,%d\n",
                   g_rx_packets,
                   g_mq_drops,
                   g_timeouts,
                   g_actions,
                   g_latency_last_ms,
                   g_latency_max_ms,
                   g_last_accel_mg[0],
                   g_last_accel_mg[1],
                   g_last_accel_mg[2],
                   g_last_gyro_dps10[0],
                   g_last_gyro_dps10[1],
                   g_last_gyro_dps10[2]);
    }
}

static rt_uint8_t app_start_threads(void)
{
    if (rt_thread_init(&g_uart_rx_thread,
                       "uart_rx",
                       uart_rx_entry,
                       g_uart,
                       g_uart_rx_stack,
                       sizeof(g_uart_rx_stack),
                       UART_RX_THREAD_PRIO,
                       THREAD_TIMESLICE) != RT_EOK)
    {
        return 0;
    }

    if (rt_thread_init(&g_hid_thread,
                       "hid_out",
                       hid_entry,
                       RT_NULL,
                       g_hid_stack,
                       sizeof(g_hid_stack),
                       HID_THREAD_PRIO,
                       THREAD_TIMESLICE) != RT_EOK)
    {
        return 0;
    }

    if (rt_thread_init(&g_monitor_thread,
                       "mouse_mon",
                       monitor_entry,
                       RT_NULL,
                       g_monitor_stack,
                       sizeof(g_monitor_stack),
                       MONITOR_THREAD_PRIO,
                       THREAD_TIMESLICE) != RT_EOK)
    {
        return 0;
    }

    rt_thread_startup(&g_uart_rx_thread);
    rt_thread_startup(&g_hid_thread);
    rt_thread_startup(&g_monitor_thread);

    return 1;
}

int main(void)
{
    struct serial_configure config = RT_SERIAL_CONFIG_DEFAULT;

    board_indicators_init();
    board_indicate_boot();

    rt_thread_mdelay(1500);
    g_hid = usb_hid_mouse_find_and_open(RT_NULL);

    g_uart = rt_device_find(UART_DEVICE_NAME);
    if (g_uart == RT_NULL)
    {
        while (1)
        {
            board_indicate_packet_error();
            rt_thread_mdelay(1000);
        }
    }

    config.baud_rate = BAUD_RATE_115200;
    config.data_bits = DATA_BITS_8;
    config.stop_bits = STOP_BITS_1;
    config.parity = PARITY_NONE;
    rt_device_control(g_uart, RT_DEVICE_CTRL_CONFIG, &config);
    rt_device_set_rx_indicate(g_uart, RT_NULL);

    if (rt_mq_init(&g_packet_mq,
                   "pkt_mq",
                   g_packet_mq_pool,
                   sizeof(packet_event_t),
                   sizeof(g_packet_mq_pool),
                   RT_IPC_FLAG_FIFO) != RT_EOK)
    {
        while (1)
        {
            board_indicate_packet_error();
            rt_thread_mdelay(1000);
        }
    }

    if (!app_start_threads())
    {
        while (1)
        {
            board_indicate_packet_error();
            rt_thread_mdelay(1000);
        }
    }

    while (1)
    {
        rt_thread_mdelay(1000);
    }
}
