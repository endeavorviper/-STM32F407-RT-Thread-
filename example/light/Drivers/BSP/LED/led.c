#include "./BSP/LED/led.h"

/**
 * @brief   初始化LED
 * @param   无
 * @retval  无
 */
void led_init(void)
{
    GPIO_InitTypeDef gpio_init_struct = {0};

    /* 使能GPIO端口时钟 */
    LED2_GPIO_CLK_ENABLE();
    LED3_GPIO_CLK_ENABLE();

    /* 配置LED2控制引脚 */
    gpio_init_struct.Pin = LED2_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init_struct.Pull = GPIO_NOPULL;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED2_GPIO_PORT, &gpio_init_struct);

    /* 配置LED3控制引脚 */
    gpio_init_struct.Pin = LED3_GPIO_PIN;
    gpio_init_struct.Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init_struct.Pull = GPIO_NOPULL;
    gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED3_GPIO_PORT, &gpio_init_struct);

    /* 熄灭LED2、LED3 */
    LED2(0);
    LED3(0);
}