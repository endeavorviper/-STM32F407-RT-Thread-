#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/delay/delay.h"
#include "./SYSTEM/usart/usart.h"
#include "./BSP/LED/led.h"

#define FAKE_PACKET_LEN         5U
#define FAKE_PACKET_MAGIC       0xA5U

typedef struct
{
    uint8_t seq;
    int8_t dx;
    int8_t dy;
} fake_packet_t;

static uint8_t fake_rx_buf[FAKE_PACKET_LEN];
static volatile fake_packet_t last_packet = {0};
static volatile uint32_t parsed_ok_count = 0;
static volatile uint32_t parsed_err_count = 0;

static uint8_t packet_checksum(const uint8_t *buf)
{
    return (uint8_t)(buf[0] ^ buf[1] ^ buf[2] ^ buf[3]);
}

static uint8_t uart_read_byte(uint8_t *ch)
{
    if (HAL_UART_Receive(&g_uart1_handle, ch, 1, 10) == HAL_OK)
    {
        return 1;
    }

    return 0;
}

static uint8_t receive_uart_packet(uint8_t *buf)
{
    uint8_t ch;
    uint8_t index = 0;

    while (1)
    {
        if (uart_read_byte(&ch) == 0)
        {
            continue;
        }

        if ((index == 0) && (ch != FAKE_PACKET_MAGIC))
        {
            continue;
        }

        buf[index++] = ch;

        if (index >= FAKE_PACKET_LEN)
        {
            return 1;
        }
    }
}

static uint8_t parse_fake_packet(const uint8_t *buf, fake_packet_t *packet)
{
    if ((buf == NULL) || (packet == NULL))
    {
        return 0;
    }

    if (buf[0] != FAKE_PACKET_MAGIC)
    {
        return 0;
    }

    if (buf[4] != packet_checksum(buf))
    {
        return 0;
    }

    packet->seq = buf[1];
    packet->dx = (int8_t)buf[2];
    packet->dy = (int8_t)buf[3];
    return 1;
}

static void indicate_parse_ok(void)
{
    uint8_t i;

    LED3(0);

    for (i = 0; i < 3; i++)
    {
        LED2(1);
        delay_ms(250);

        LED2(0);
        delay_ms(250);
    }
}

static void indicate_parse_error(void)
{
    uint8_t i;

    for (i = 0; i < 3; i++)
    {
        LED2(0);
        LED3(1);
        delay_ms(200);
        LED2(0);
        LED3(0);
        delay_ms(200);
    }
}

int main(void)
{
    fake_packet_t packet = {0};

    HAL_Init();
    sys_stm32_clock_init(336, 8, 2, 7);
    delay_init(168);
    led_init();
    usart_init(115200);
    HAL_UART_AbortReceive_IT(&g_uart1_handle);
    __HAL_UART_DISABLE_IT(&g_uart1_handle, UART_IT_RXNE);

    LED2(0);
    LED3(0);

    while (1)
    {
        if (receive_uart_packet(fake_rx_buf) &&
            parse_fake_packet(fake_rx_buf, &packet))
        {
            last_packet = packet;
            parsed_ok_count++;
            indicate_parse_ok();
        }
        else
        {
            parsed_err_count++;
            indicate_parse_error();
        }
    }
}
