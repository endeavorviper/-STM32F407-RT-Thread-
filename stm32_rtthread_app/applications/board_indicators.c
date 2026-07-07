#include <rtthread.h>
#include <rtdevice.h>
#include <board.h>

#include "board_indicators.h"

#define LED2_PIN    GET_PIN(A, 6)
#define LED3_PIN    GET_PIN(A, 7)

static void led2_on(void)
{
    rt_pin_write(LED2_PIN, PIN_LOW);
}

static void led2_off(void)
{
    rt_pin_write(LED2_PIN, PIN_HIGH);
}

static void led3_on(void)
{
    rt_pin_write(LED3_PIN, PIN_LOW);
}

static void led3_off(void)
{
    rt_pin_write(LED3_PIN, PIN_HIGH);
}

void board_indicators_init(void)
{
    rt_pin_mode(LED2_PIN, PIN_MODE_OUTPUT);
    rt_pin_mode(LED3_PIN, PIN_MODE_OUTPUT);

    led2_off();
    led3_off();
}

void board_indicate_boot(void)
{
    led2_on();
    led3_on();
    rt_thread_mdelay(300);
    led2_off();
    led3_off();
    rt_thread_mdelay(300);
}

void board_indicate_waiting(void)
{
    led2_off();
    led3_on();
    /* no delay: LED stays on until next call (~50ms) */
}

void board_indicate_packet_ok(void)
{
    led3_off();
    led2_on();
    /* no delay: LED stays on until next call (~50ms) */
}

void board_indicate_packet_error(void)
{
    rt_uint8_t i;

    for (i = 0; i < 3; i++)
    {
        led2_off();
        led3_on();
        rt_thread_mdelay(200);

        led2_off();
        led3_off();
        rt_thread_mdelay(200);
    }
}
