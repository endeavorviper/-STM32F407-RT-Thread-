#ifndef __LED_H
#define __LED_H

#include "./SYSTEM/sys/sys.h"

/* 原理图：LED2 -> PA6, LED3 -> PA7，3V3 侧上拉，低电平点亮 */
#define LED2_GPIO_PORT          GPIOA
#define LED2_GPIO_PIN           GPIO_PIN_6
#define LED2_GPIO_CLK_ENABLE()  do { __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)
#define LED3_GPIO_PORT          GPIOA
#define LED3_GPIO_PIN           GPIO_PIN_7
#define LED3_GPIO_CLK_ENABLE()  do { __HAL_RCC_GPIOA_CLK_ENABLE(); } while (0)

/* IO操作：低电平点亮 */
#define LED2(x)                 do { (x) ?                                                              \
                                    HAL_GPIO_WritePin(LED2_GPIO_PORT, LED2_GPIO_PIN, GPIO_PIN_RESET):    \
                                    HAL_GPIO_WritePin(LED2_GPIO_PORT, LED2_GPIO_PIN, GPIO_PIN_SET);      \
                                } while (0)
#define LED3(x)                 do { (x) ?                                                              \
                                    HAL_GPIO_WritePin(LED3_GPIO_PORT, LED3_GPIO_PIN, GPIO_PIN_RESET):    \
                                    HAL_GPIO_WritePin(LED3_GPIO_PORT, LED3_GPIO_PIN, GPIO_PIN_SET);      \
                                } while (0)
#define LED2_TOGGLE()           do { HAL_GPIO_TogglePin(LED2_GPIO_PORT, LED2_GPIO_PIN); } while (0)
#define LED3_TOGGLE()           do { HAL_GPIO_TogglePin(LED3_GPIO_PORT, LED3_GPIO_PIN); } while (0)

/* 函数声明 */
void led_init(void);

#endif