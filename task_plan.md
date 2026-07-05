# STM32F407VE Mouse Project Plan

## Goal
把 `C:\Users\li\Desktop\mouse` 工作区内的硬件资料、例程和后续固件步骤整理成可追踪记录。所有硬件结论必须以原理图为主，并用例程/数据手册交叉确认，避免引脚或接口读错。

## Current Phase
Phase 12

## Work Order
1. 确认板载 LED。
2. 跑串口。
3. 做 STM32 接收假数据。
4. 回 RT-Thread Studio。

## Phases

### Phase 1: 资料读取与硬件事实确认
- [x] 识别工作区内硬件资料和例程。
- [x] 读取并渲染原理图。
- [x] 用标准例程交叉确认 LED 和 USART1。
- [x] 用数据手册交叉确认芯片封装、PA6/PA7/PA9/PA10 和 USART1 功能。
- **Status:** complete

### Phase 2: 板载 LED 最小验证
- [x] 基于原理图确认 LED 极性和有效电平。
- [x] 基于 `example\呼吸灯` 验证 `LED2=PA6`、`LED3=PA7`。
- [x] 用户实测：下载后按 `RST`，D2/D3 可以闪烁。
- **Status:** complete

### Phase 3: 串口验证
- [x] 确认使用 USART1: `PA9=TX`、`PA10=RX`。
- [x] 确认板上 `USB SLAVE` 是 STM32 USB 设备口，不等于 USB-TTL。
- [ ] 连接外部 USB-TTL 后验证 `115200 8N1` 收发。
- **Status:** deferred
- **Reason:** 当前找不到 USB-TTL，按原方案先不绕到 USB CDC，串口实物测试等 USB-TTL 可用后再做。

### Phase 4: STM32 接收假数据
- [x] 定义假数据包格式：`0xA5, seq, dx, dy, xor_checksum`。
- [x] 在 `example\呼吸灯\User\main.c` 内实现假接收、解析和计数。
- [x] 用 D2/D3 显示解析结果。
- [x] 用户在板上重新编译、下载、按 `RST` 后确认现象正常。
- **Status:** complete

### Phase 5: 回到 RT-Thread Studio
- [x] 将已验证的 LED 和假数据接收路径迁移到 RT-Thread Studio。
- [x] 保留硬件引脚映射不变：`D2=PA6`、`D3=PA7`、`USART1 PA9/PA10`。
- [x] 用户在板上下载 RT-Thread 工程后确认现象正常。
- **Status:** complete

### Phase 6: 真正输入源与后续链路
- [ ] 找到或准备 USB-TTL，补做 USART1 收发验证。
- [ ] 将假数据源替换为真实串口/外部模块输入。
- [ ] 规划并验证 ESP32-C3 到 STM32F407 的 UART 链路。
- [ ] 如使用两个 ESP32-C3，验证手套端 ESP32-C3 与接收端 ESP32-C3 的 BLE 通信。
- [ ] 再进入 BLE/手势鼠标/USB HID 后续链路。
- **Status:** pending

## Confirmed Hardware Facts
- MCU: `STM32F407VET6`。
- D2 / LED2: `PA6`，低电平点亮，高电平熄灭。
- D3 / LED3: `PA7`，低电平点亮，高电平熄灭。
- USART1: `PA9 = TX`，`PA10 = RX`。
- USB SLAVE: STM32 USB device 口，不是 USB-TTL 串口模块。

## Decisions Made
| Decision | Rationale |
|----------|-----------|
| 按 LED -> 串口 -> STM32 假数据接收 -> RT-Thread Studio 的顺序推进 | 先验证最小硬件链路，再迁移到复杂工程。 |
| 没有 USB-TTL 时，不把 USB SLAVE 临时改成 USB CDC | 避免引入 USB 协议栈和 Keil 工程改动，保持原方案稳定。 |
| 当前用 D2/D3 观察假数据解析结果 | 不依赖串口终端，也能确认 STM32 端解析逻辑在跑。 |

## Notes
- 后续凡是涉及硬件引脚，先重新核对 `findings.md`。
- Keil 工程文件 `.uvprojx/.uvoptx/.uvguix.*` 不直接手改。
- `example\呼吸灯\User\main.c` 是 GBK/CP936 源码，修改时保留编码。

### Phase 19: BMI270 dynamic-gravity XY-plane cursor algorithm
- [x] Fix the algorithm document so single-pose accelerometer samples are not treated as accelerometer bias.
- [x] Document dynamic gravity tracking with gyro prediction plus trusted low-dynamic accelerometer correction.
- [x] Locate the current STM32 RT-Thread IMU/HID implementation in `D:\RT-ThreadStudio\workspace`.
- [x] Implement the dynamic-gravity XY-plane cursor path behind the existing IMU mouse gate.
- [x] Build or statically verify the STM32 firmware.
- [x] Update `progress.md` with modified files and verification result.
- **Status:** fallback_build_passed, hardware_test_pending

### Phase 7: STM32 / ESP firmware structure landing
- [x] Refactor STM32 RT-Thread app into packet, HID mouse, board indicator, and main orchestration modules.
- [x] Keep the validated V1 packet path unchanged: ESP BLE -> ESP UART1 -> STM32 USART1 -> USB HID mouse.
- [x] Refactor ESP BLE sender into fake source and packet modules.
- [x] Refactor ESP BLE receiver into packet validation and UART bridge modules.
- [x] Build STM32 RT-Thread firmware.
- [x] Build ESP BLE sender firmware.
- [x] Build ESP BLE receiver firmware.
- [x] Update protocol.md and progress.md.
- **Status:** complete

### Phase 8: Glove-side BMI270 IMU bring-up
- [x] Confirm first glove version removes flex/bend sensors.
- [x] Confirm glove sensors: Bosch BMI270 six-axis IMU plus pressure sensor input.
- [x] Add ESP-IDF BMI270 dependency to sender project.
- [x] Add glove_imu module for BMI270 I2C init and accel/gyro sampling.
- [x] Keep fake BLE mouse packet path running when BMI270 is not connected.
- [x] Build ESP BLE sender firmware after IMU code changes.
- [x] Update protocol.md and progress.md.
- **Status:** complete

### Phase 9: Pressure sensor data capture
- [x] Record RP-C7.6-ST pressure sensor specs from PDF and supplied images.
- [x] Record RP-C5-ST backup/second sensor purchase.
- [x] Record 4-channel linear voltage conversion module purchase.
- [x] Update protocol.md with force/resistance table and first firmware use.
- [x] Update progress.md with source file path and SHA256.
- **Status:** complete

### Phase 11: Pressure over BLE to STM32 HID test
- [x] Update ESP sender to read GPIO1 pressure voltage.
- [x] Update BLE packet to carry pressure_mv and pressed state.
- [x] Update ESP receiver to forward the 8-byte pressure packet over UART1.
- [x] Update STM32 parser and HID output for pressure press/release.
- [x] Build ESP sender, ESP receiver, and STM32 firmware.
- [x] Update protocol.md and progress.md.
- **Status:** complete

### Phase 12: Single pressure sensor mouse function tests
- [x] Keep ESP sender reading the one available pressure sensor on GPIO1 / ADC1_CH1.
- [x] Move temporary mouse function mapping to STM32 `pressure_gesture` module.
- [x] Verify left click with the pressure sensor.
- [x] Verify right click with the pressure sensor.
- [x] Verify wheel-down with the pressure sensor.
- [x] Verify left-button hold / drag behavior.
- [x] Decide drag should be merged into index-finger left-button logic, not kept as a separate finger.
- [x] Prepare safety release / mode-key test for little-finger behavior.
- [x] Decide final four-pressure mapping:
  - Index finger: left click plus hold/drag.
  - Middle finger: right click.
  - Ring finger: wheel down.
  - Little finger: safety/mode.
  - Ring + little combination: wheel up.
- [x] Record build-system trap: RT-Thread Studio may regenerate `Debug\applications\subdir.mk` and drop new `.c` files; verify `pressure_gesture.c` is included and rebuilt after role changes.
- **Status:** complete for current one-sensor stage

### Phase 13: RT-Thread real-time scheduling optimization
- [x] Refactor STM32 single-loop app into RT-Thread worker threads.
- [x] Add `uart_rx` high-priority thread for USART1 packet receive and parsing.
- [x] Add `hid_out` thread for pressure gesture state machine and USB HID output.
- [x] Add `mouse_mon` low-priority monitor thread for diagnostic counters.
- [x] Add RT-Thread message queue `pkt_mq` between UART receive and HID output.
- [x] Add packet timestamping with `rt_tick_get()`.
- [x] Add basic latency counters: latest action latency and maximum action latency.
- [x] Keep timeout safety release behavior after refactor.
- [x] Build STM32 firmware after refactor.
- [x] Update protocol.md and progress.md with scheduling design.
- **Status:** build_passed, hardware_test_pending

### Phase 14: Four-pressure framework and formal index-finger logic
- [x] Upgrade ESP sender packet from one pressure channel to four pressure channels.
- [x] Use packet magic `0xA6` and 12-byte frame.
- [x] Map current single GPIO1 sensor into channel 0 as temporary index-finger input.
- [x] Upgrade ESP receiver validation/decode/logging for the 12-byte four-channel packet.
- [x] Upgrade STM32 packet parser for four pressure channels and pressed mask.
- [x] Replace one-role pressure test logic with four-finger pressure state machine.
- [x] Implement formal index-finger left-button logic:
  - short press -> left click on release.
  - hold longer than 600 ms -> left button down / drag.
  - release -> left button release.
- [x] Keep middle/ring/little mappings ready for future channels.
- [x] Build ESP sender, ESP receiver, and STM32 firmware.
- **Status:** build_passed, hardware_test_pending

### Phase 15: NanoEdge AI preparation
- [x] Decide NanoEdge runs on STM32F407 relay side.
- [x] Decide not to train a model until four pressure channels and IMU data are stable.
- [x] Define first NanoEdge input channel order.
- [x] Define first sampling window: 50 Hz, 32 samples, 10 channels.
- [x] Define first gesture classes.
- [x] Define CSV data collection format.
- [x] Define STM32 RT-Thread integration point.
- [x] Define safety rules: voting, confidence threshold, pressure confirmation, cooldown, timeout release.
- [x] Define Cortex-M4 hard-float ABI checklist.
- [x] Create `nanoedge_plan.md`.
- **Status:** documented
