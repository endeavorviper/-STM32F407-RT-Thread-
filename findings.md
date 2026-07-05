# Findings

## Requirements
- 用户要求读取 `C:\Users\li\Desktop\mouse` 工作区资料。
- 硬件资料不能读错，尤其是板载 LED、串口和后续 STM32 接收假数据相关信息。
- 需要记录当前工作进度。
- 已指定推进顺序：先确认板载 LED；下一步 2 跑串口；下一步 3 做 STM32 接收假数据；下一步 4 再回 RT-Thread Studio。

## Source Files
| File | Role | SHA256 / Notes |
|------|------|----------------|
| `C:\Users\li\Desktop\mouse\stm32f407ve原理图.pdf` | 板级连接依据 | SHA256 `53C8F66A448D12BA5F7C273750B9F62EC044A70A3E624760CF6E8E2905C62F60`; 1 page; rendered to `C:\Users\li\Desktop\mouse\tmp\pdfs\schematic-1.png`. |
| `C:\Users\li\Desktop\mouse\stm32f407vet6数据手册.pdf` | MCU 引脚/封装交叉确认 | SHA256 `77FEF4D73FA61D5980422F135AE76452ED0308C6A7159ED6BD6BE4FEFE9EB4D1`; 167 pages; metadata title shows ALLDATASHEET mirror of STM32F405xx/STM32F407xx datasheet. |
| `C:\Users\li\Desktop\mouse\STM32F4xx标准例程` | 例程交叉确认 | Contains `例程1 跑马灯实验` and `例程3 串口实验`. |

## Hardware Findings
| Item | Confirmed Value | Evidence |
|------|-----------------|----------|
| MCU | `STM32F407VET6` | 原理图中心 U2.1/U2.2 标注；数据手册包含 STM32F407VE 系列。 |
| LED0 / D2 | `PA6`, active low | 原理图 `LED&KEY`: `D2` 上端接 `VCC`，经 `R13 510R` 到 `PA6`; 跑马灯例程低电平点亮。 |
| LED1 / D3 | `PA7`, active low | 原理图 `LED&KEY`: `D3` 上端接 `VCC`，经 `R14 510R` 到 `PA7`; 跑马灯例程低电平点亮。 |
| USART1 connector | `J6`: `PA10`, `PA9`, `GND`, `5V` | 原理图 `USART1` 区域显示 J6 4-pin: pin 1 `5V`, pin 2 `GND`, pin 3 `PA10`, pin 4 `PA9`. |
| USART1 TX/RX MCU function | `PA9 = USART1_TX`, `PA10 = USART1_RX` | 数据手册 pin table and bootloader note; 串口例程 `GPIO_PinAFConfig(GPIOA, GPIO_PinSource9/10, GPIO_AF_USART1)`. |
| Reset | `RST` key to GND, with pull-up network | 原理图 `RST` 区域：`R6 10K` to VCC, `C6 100NF` to GND, reset key to GND. |
| User keys | `K0=PE4`, `K1=PE3`, `K-UP=PA0` | 原理图 `LED&KEY` 区域。 |
| SWD/JTAG | `PA13 = JTMS/SWDIO`, `PA14 = JTCK/SWCLK`, `PA15`, `PB3`, `PB4`, `RST` | 原理图 `JTAG` 区域 and MCU labels. |

## Standard Example Findings
- `C:\Users\li\Desktop\mouse\STM32F4xx标准例程\1，STM32F4xx标准例程\例程1 跑马灯实验\HARDWARE\LED\led.c`
  - `LED_Init()` enables `GPIOA`.
  - Configures `GPIO_Pin_6 | GPIO_Pin_7` as push-pull outputs.
  - Calls `GPIO_SetBits(GPIOA, GPIO_Pin_6 | GPIO_Pin_7)` and comments indicate high means LED off.
- `C:\Users\li\Desktop\mouse\STM32F4xx标准例程\1，STM32F4xx标准例程\例程1 跑马灯实验\USER\main.c`
  - Alternates `GPIO_ResetBits(GPIOA, GPIO_Pin_6)` and `GPIO_ResetBits(GPIOA, GPIO_Pin_7)`, confirming low-active LEDs.
- `C:\Users\li\Desktop\mouse\STM32F4xx标准例程\1，STM32F4xx标准例程\例程3 串口实验\SYSTEM\usart\usart.c`
  - Enables `GPIOA` and `USART1`.
  - Maps `GPIOA9` and `GPIOA10` to `GPIO_AF_USART1`.
  - Configures `GPIO_Pin_9 | GPIO_Pin_10` as alternate function.
- `C:\Users\li\Desktop\mouse\STM32F4xx标准例程\1，STM32F4xx标准例程\例程3 串口实验\USER\main.c`
  - Calls `uart_init(115200)`.
  - Echoes received bytes after CRLF completion.

## Technical Decisions
| Decision | Rationale |
|----------|-----------|
| LED validation uses `PA6/PA7`, active low | 原理图和跑马灯例程一致。 |
| 串口验证使用 `USART1 PA9/PA10` | 原理图 J6、标准例程和数据手册三者一致。 |
| 后续假数据先通过 USART1 输入 | 串口链路最容易观察、可复用标准例程接收中断。 |

## Issues Encountered
| Issue | Resolution |
|-------|------------|
| 原理图 PDF 文本抽取质量一般，局部网络名不适合单独作为依据 | 渲染为 PNG 并目视检查，文本抽取只用于定位。 |
| `pdftoppm/pdfinfo` 对部分中文/字体有 warning 或 timeout，但仍给出页数并成功渲染原理图 | 使用渲染结果和 `pdfplumber` 文本抽取交叉确认。 |
| `rg` 输出中文路径时出现 mojibake | 后续引用中文路径使用 PowerShell `-LiteralPath` 和绝对路径，避免依赖 garbled 输出。 |

## Open Questions
- 实物板上 `J6` 的丝印方向需要上板确认，软件结论只能确认网络名：`PA9/PA10/GND/5V`。
- USB 转串口模块连接时，需要确认电平为 3.3V TTL；J6 有 `5V` 电源脚，不应把 5V 当作信号电平。
- 如果后续使用外部 BLE 模块，需确认它接哪一路 UART/SPI；目前只确认了板载 USART1 调试口。

## ESP32-C3 / BLE Planning Notes
- 当前工作区未找到本地 ESP32-C3 原始资料文件；用户后续提供了在线资料链接：
  - LuatOS ESP32-C3 wiki: `https://wiki.luatos.com/chips/esp32c3/index.html`
  - Bilibili 操作视频页: `https://www.bilibili.com/opus/1014689047381016585`
- 项目架构参考建议：STM32F407 作为有线 relay MCU，本身不带 BLE，需要外部 BLE 模块或协处理器。
- 首版硬件联调优先路线：ESP32-C3 通过 UART 接 STM32F407，而不是让 STM32 做 USB/BLE 复杂栈。
- 如果做无线手套链路，推荐结构是：
  - 手套端 ESP32-C3 采集或转发传感器数据，并通过 BLE 发送。
  - 接收端 ESP32-C3 作为 BLE Central/Client 接收手套数据。
  - 接收端 ESP32-C3 再通过 UART 把二进制数据包发给 STM32F407。
  - STM32F407 在 RT-Thread 中负责 packet parser、NanoEdge AI、gesture FSM、USB HID mouse。
- STM32 与接收端 ESP32-C3 的 UART 接线原则：
  - STM32 `PA9/USART1_TX` -> ESP32-C3 `RX`
  - STM32 `PA10/USART1_RX` <- ESP32-C3 `TX`
  - `GND` 必须共地
  - 信号必须是 3.3V TTL，不能把 J6 的 `5V` 当信号接入 ESP32-C3
- LuatOS ESP32-C3 wiki 初步读取结论：
  - ESP32C3-CORE 开发板支持 `UART0~UART1`，其中下载口为 `UART0`。
  - 引脚表中 `U0_TX=GPIO21`、`U0_RX=GPIO20`。
  - 引脚表中 `IO00/GPIO0` 可复用 `UART1_TX/ADC_0`，`IO01/GPIO1` 可复用 `UART1_RX/ADC_1`。
  - Type-C 供电是调试优先推荐方式，也可用 `5V/GND` 或 `3V3/GND` 排针供电。
  - 经典款带 TTL 串口转 USB，需要 CH343 驱动；新款 USB 直连烧录会占用 `GPIO18/19`，应避免把它们用于本项目 UART 数据链路。
  - 板载 LED: `D4=IO12`、`D5=IO13`，高电平有效。
- 待用户实物确认：
  - 手上的 ESP32-C3 是经典款还是新款。
  - 板上丝印是否能直接找到 `IO0`、`IO1`、`GND`、`3V3/5V`。
- 协议规划应从当前假数据包升级到正式手套包：magic、version、sequence、timestamp、sensor samples、battery/status、CRC。

## Visual Findings
- 原理图 `LED&KEY` 区域：`D2` 与 `D3` 上端接 `VCC`，下端分别经过 `R13/R14 510R` 接 `PA6/PA7`，所以 MCU 输出低电平时 LED 亮。
- 原理图 `USART1` 区域：`J6` 是 4-pin 连接器，标出 `5V`、`GND`、`PA10`、`PA9`。
- 原理图 `STM32F407VE` 区域：`PA6` package pin 31, `PA7` package pin 32, `PA9` package pin 68, `PA10` package pin 69 as shown in schematic symbol.
