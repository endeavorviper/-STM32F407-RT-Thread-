# Progress Log

## Session: 2026-06-26

### Phase 1: 资料读取与硬件事实确认
- **Status:** complete
- 读取工作区资料：原理图、STM32F407VET6 数据手册、STM32F4xx 标准例程。
- 渲染并检查原理图。
- 交叉确认：
  - MCU 是 `STM32F407VET6`。
  - D2/LED2 是 `PA6`，低电平点亮。
  - D3/LED3 是 `PA7`，低电平点亮。
  - USART1 是 `PA9=TX`、`PA10=RX`。

### Phase 2: 板载 LED 最小验证
- **Status:** complete
- 检查 `example\呼吸灯`。
- 确认 LED BSP 已经匹配原理图：`LED2=PA6`，`LED3=PA7`。
- 用户实测：原例程/LED 代码下载后按板上 `RST` 可以闪烁，LED 基础链路通过。

### Phase 3: 串口验证
- **Status:** deferred
- 已确认 USART1 引脚：
  - `PA9 = USART1_TX`
  - `PA10 = USART1_RX`
- 用户当前找不到 USB-TTL。
- 已判断板上 `USB SLAVE` 是 STM32 USB 设备口，不是 USB-TTL。
- 决定按原方案推进：先不改 USB CDC，串口硬件实测等 USB-TTL 可用后再做。

### Phase 4: STM32 接收假数据
- **Status:** complete
- 当前代码文件：
  - `C:\Users\li\Desktop\mouse\example\呼吸灯\User\main.c`
- 当前实现：
  - 每 2000 ms 生成一个 5 字节假数据包。
  - 数据格式：`0xA5, seq, dx, dy, xor_checksum`。
  - 校验通过后保存到 `last_packet`。
  - 成功计数：`parsed_ok_count++`。
  - 失败计数：`parsed_err_count++`。
- 当前预期 LED 现象：
  - 每 2 秒触发一次显示。
  - 成功解析时，D2/D3 交替亮两轮，然后一起亮一下，再一起灭。
  - 如果出现解析错误，D2/D3 会快速一起闪 3 次。
- 当前代码不依赖：
  - USB-TTL。
  - `printf`。
  - `usart_init`。
  - 串口终端。
- 板上验证：
  - 用户反馈“没问题”，说明假数据生成、解析、LED 可视化链路已跑通。

## Next Hardware Action
1. 回到 RT-Thread Studio。
2. 建立或打开 STM32F407VET6 对应工程。
3. 先迁移已验证的最小链路：D2/D3、假数据包格式、解析函数、LED 可视化结果。
4. 保持硬件映射不变：`D2=PA6`、`D3=PA7`、`USART1 PA9/PA10`。

## If It Fails
- 如果编译失败：看 `C:\Users\li\Desktop\mouse\example\呼吸灯\Projects\MDK-ARM\Output\atk_f407.build_log.htm`。
- 如果下载成功但不亮：先按 `RST`，再确认 Keil 编译的是当前 `User\main.c`。
- 如果 D2/D3 快速三连闪：说明假数据解析进入错误分支，需要重新查包格式或 checksum。

## Current Position
- LED：已通过。
- 串口：因缺 USB-TTL 暂缓。
- 假数据接收：已通过板上验证。
- RT-Thread Studio：当前下一步。

### Phase 5: RT-Thread Studio 工程创建与首次编译
- **Status:** in_progress
- 工程路径：`D:\RT-ThreadStudio\workspace\mouse`。
- 用户创建工程时已选择：`STM32F407VE`、`UART1`、`PA9`、`PA10`、`SWD`。
- 首次编译错误：`drivers/drv_usart.c` 使用 `cfg->flowcontrol`，但当前 RT-Thread 4.0.3 的 `struct serial_configure` 没有该成员。
- 已做最小兼容修改：在 `drivers/drv_usart.c` 的 `stm32_configure` 中固定 `HwFlowCtl = UART_HWCONTROL_NONE`。
- 下一步：用户在 RT-Thread Studio 中重新 Build，确认是否还有后续错误。

### Phase 5: RT-Thread Studio 首次编译通过
- **Status:** in_progress
- 用户反馈修复 `drv_usart.c` 后已没有编译错误。
- 已检查 `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`：当前包含 D2/D3、假数据包、解析函数和 LED 可视化逻辑。
- 下一步：在 RT-Thread Studio 中下载到 STM32F407VET6 板，按 `RST` 观察 D2/D3 是否出现交替亮 + 一起亮的成功灯效。

### Phase 5: RT-Thread Studio 板上验证通过
- **Status:** complete
- 用户反馈 RT-Thread 工程下载后 D2/D3 现象正常。
- 结论：
  - RT-Thread Studio 工程芯片选择可用：`STM32F407VE`。
  - GPIO 映射可用：`D2=PA6`、`D3=PA7`，低电平点亮。
  - `applications/main.c` 中的假数据生成、解析和 LED 可视化链路在 RT-Thread 下已跑通。
  - 串口硬件验证仍因缺 USB-TTL 暂缓。
- 下一阶段：
  - 优先补 USART1 真实收发，或在找到外部模块后把假数据源换成真实输入。

### Phase 6: ESP32-C3 / BLE 规划复查
- **Status:** planning
- 已搜索当前工作区：未找到独立的 ESP32-C3 通信方案文档。
- 已读取项目架构/协议参考：
  - STM32F407 本身无 BLE，relay 侧应使用外部 BLE 模块或协处理器。
  - 首版推荐外部 BLE 模块通过 UART 接 STM32F407，SPI 只在模块和板级连线已证明时使用。
  - 如果使用两个 ESP32-C3，推荐手套端 ESP32-C3 通过 BLE 发数据，接收端 ESP32-C3 收 BLE 后通过 UART 发给 STM32F407。
- 已将 ESP32-C3 / BLE 路线补充到 `findings.md` 和 `task_plan.md`。

### Phase 6: ESP32-C3 在线资料读取
- **Status:** planning
- 用户提供资料：
  - `https://www.bilibili.com/opus/1014689047381016585`
  - `https://wiki.luatos.com/chips/esp32c3/index.html`
- 已读取 LuatOS ESP32-C3 wiki 和 Bilibili 操作页。
- 初步硬件结论：
  - ESP32C3-CORE 支持 `UART0~UART1`，下载口是 `UART0`。
  - `U0_TX=GPIO21`、`U0_RX=GPIO20`。
  - 可优先考虑 `UART1` 与 STM32 通信：`IO00/GPIO0=UART1_TX`，`IO01/GPIO1=UART1_RX`。
  - 经典款需要 CH343 驱动；新款 USB 直连会占用 `GPIO18/19`，项目中应避开这两个脚。
  - 下一步需要用户确认手上 ESP32-C3 是经典款还是新款，并按丝印确认可接线引脚。

### Phase 6: ESP-IDF 工程 sdkconfig 故障修复
- **Status:** fixed
- ESP 工程路径：`C:\Users\li\Desktop\mouse\esp_uart\mouseuart`。
- SDK 配置打不开的直接原因：`build\CMakeCache.txt` 是从 `D:\Espressif\frameworks\esp-idf-v5.4\examples\get-started\hello_world` 生成的旧缓存，和当前工程源目录不匹配。
- 已将旧 `build` 目录移动备份为 `build.bad-cache-20260627-112405`，没有删除。
- 重新设置目标为 `esp32c3` 并生成干净 `build` 成功。
- 额外发现：普通 PowerShell 环境缺少 ESP-IDF 工具 PATH，需要包含 CMake、Ninja、riscv32-esp-elf 和 IDF Python 环境。

### Phase 6: ESP32-C3 UART1 假数据发送程序
- **Status:** build_passed
- 修改文件：`C:\Users\li\Desktop\mouse\esp_uart\mouseuart\main\hello_world_main.c`。
- 修改内容：ESP32-C3 使用 `UART1`，`GPIO0=TX`、`GPIO1=RX`、`115200 8N1`，每 2 秒发送 5 字节假数据包 `A5 seq dx dy xor_checksum`。
- 修改文件：`C:\Users\li\Desktop\mouse\esp_uart\mouseuart\main\CMakeLists.txt`。
- 修改内容：添加 `esp_driver_uart` 组件依赖。
- 验证：`idf.py build` 通过，生成 `build\mouseuart.bin`。
- 当前烧录参数：`esp32c3`、`flash_mode=dio`、`flash_size=4MB`、`flash_freq=80m`。
- 下一步：烧录 ESP32-C3，先看 USB 日志口是否每 2 秒打印一次 sent 5 bytes；再接 STM32 UART 联调。

### Phase 6: STM32 UART1 receives ESP32-C3 test packets
- **Status:** build_passed
- Modified file: `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`.
- STM32 input source changed from internal fake packet generation to `uart1` receive.
- Packet format remains 5 bytes: `0xA5, seq, dx, dy, xor_checksum`.
- UART settings matched to ESP32-C3 sender: `115200 8N1`.
- Parser resyncs on `0xA5`, collects 5 bytes, validates XOR checksum, then uses existing D2/D3 LED indication.
- Added `rt_device_set_rx_indicate(uart, RT_NULL)` to reduce FinSH/MSH shell stealing bytes from `uart1` during this bring-up.
- Build verification passed using RT-Thread Studio GCC 5.4.1 toolchain from `D:\RT-ThreadStudio\repo\Extract\ToolChain_Support_Packages\ARM\GNU_Tools_for_ARM_Embedded_Processors\5.4.1\bin`.
- Build output: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.elf` and `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin` regenerated; size `text=53452 data=1808 bss=3328 dec=58588`.
- Hardware test next: flash STM32, keep ESP32-C3 sender running, wire `ESP GPIO0/TX -> STM32 PA10/RX`, `ESP GPIO1/RX <- STM32 PA9/TX`, and common `GND`. Do not connect STM32 J6 `5V` as a signal.

### Phase 6: STM32 LED indication simplified for UART test
- **Status:** build_passed
- Modified file: `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`.
- Successful packet indication changed to D2-only blink, D3 kept off, for easier observation.
- Error indication changed to D3-only fast blink.
- Build verification passed with RT-Thread Studio ARM GCC 5.4.1; `rtthread.bin` regenerated. Size `text=53412 data=1808 bss=3328 dec=58548`.
- Download issue observed from user screenshot: PyOCD exits after about 64703 ms with `AssertionError` during CMSIS-DAP backend open. This is a debugger connection/configuration failure or timeout, not firmware size.

### Phase 6: Keil fallback for STM32 UART packet test
- **Status:** source_updated
- RT-Thread Studio DAP/PyOCD still fails at `pywinusb_backend.py` with `AssertionError`; DAP is visible as UID `0602A0002016`, but PyOCD cannot open it for flashing.
- Switched first hardware test back to Keil example project: `C:\Users\li\Desktop\mouse\example\light\Projects\MDK-ARM\atk_f407.uvprojx`.
- Modified file: `C:\Users\li\Desktop\mouse\example\light\User\main.c`.
- Keil example now initializes `USART1` at `115200 8N1`, receives binary packets `A5 seq dx dy xor_checksum`, and uses LED indication:
  - valid packet: D2-only blink
  - error packet: D3-only blink
  - no packet: no blink
- Keil project file was not edited. Existing project already includes `Drivers\SYSTEM\usart\usart.c`.
- Verification: local Keil command-line tool `UV4.exe/UV4.com` was not found, so build must be verified in Keil GUI with Rebuild.

### Phase 6: RT-Thread UART packet test observability update
- **Status:** build_passed
- User confirmed Keil UART packet test works on hardware, proving ESP32-C3 UART1 to STM32F407 USART1 wiring and packet format are good.
- RT-Thread image flashed successfully with new PyOCD 0.44.1, but no LED activity was observed after reset.
- Modified file: `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`.
- Added startup blink: D2 and D3 together once after `main()` starts.
- Added waiting indication: D3 short blink once per second when no UART packet is received.
- Kept valid packet indication as D2-only blink.
- Build verification passed with RT-Thread Studio ARM GCC 5.4.1; `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin` regenerated. Size `text=53504 data=1808 bss=3328 dec=58640`.

### Phase 7: ESP32-C3 BLE sender/receiver split
- **Status:** build_passed
- Created ESP-IDF project: `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender`.
- Created ESP-IDF project: `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver`.
- Both projects were copied from `mouseuart` without old `build` caches.
- Sender role: BLE peripheral named `MOUSE_BLE_TX`; sends 5-byte notifications every 2 seconds: `A5 seq dx dy xor_checksum`.
- Receiver role: BLE central; scans for `MOUSE_BLE_TX`, connects, subscribes to notifications, validates the 5-byte packet, and forwards valid packets to STM32 through UART1.
- Receiver UART wiring stays: ESP32-C3 `GPIO0/TX -> STM32 PA10/RX`, ESP32-C3 `GPIO1/RX <- STM32 PA9/TX`, and common `GND`.
- Added `sdkconfig.defaults` to both projects for ESP32-C3, 160 MHz CPU, DIO flash, 80 MHz flash, 4 MB flash, BLE-only NimBLE.
- Removed copied stale `sdkconfig` and `sdkconfig.old` from both new projects so ESP-IDF regenerates config from BLE defaults.
- Build verification passed:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin`
- Note: ESP-IDF v5.4 warns that `BTDM_CTRL_MODE_*` defaults are unknown on this target/config path; build still passes and NimBLE BLE is enabled.
- Next hardware test: flash sender to ESP board A and receiver to ESP board B, watch receiver USB logs for scan/connect/subscribe/rx, then connect receiver UART1 to STM32 and observe D2 blink.

### Phase 7: STM32 and ESP architecture refactor
- Status: build_passed
- Date: 2026-06-28
- STM32 RT-Thread project refactored at `D:\RT-ThreadStudio\workspace\mouse\applications`.
- STM32 modules added: `mouse_packet.*`, `usb_hid_mouse.*`, `board_indicators.*`.
- STM32 `main.c` now keeps only UART receive/orchestration while preserving the validated V1 packet, D2/D3 indication, UART1 115200 8N1, and USB HID mouse behavior.
- STM32 build passed with RT-Thread Studio ARM GCC 5.4.1. Output: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, size text=85084 data=1976 bss=10580 dec=97640.
- ESP sender refactored at `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main`.
- ESP sender modules added: `mouse_packet.*`, `fake_mouse_source.*`; behavior remains 50 ms notify, 40 packets right then 40 packets left, dy=0.
- ESP receiver refactored at `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main`.
- ESP receiver modules added: `mouse_packet.*`, `uart_bridge.*`; UART bridge remains GPIO0 TX to STM32 PA10 RX, GPIO1 RX from STM32 PA9 TX, 115200 8N1.
- ESP sender build passed with ESP-IDF 5.4. Output: `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`.
- ESP receiver build passed with ESP-IDF 5.4. Output: `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin`.
- `protocol.md` updated with current V1 packet and planned V2 sensor/NanoEdge direction.

### Phase 8: Glove-side BMI270 IMU decision and bring-up code
- Status: build_passed
- Date: 2026-06-29
- Hardware decision updated: first glove version will not use flex/bend sensors.
- Glove sensors now planned as Bosch BMI270 six-axis IMU plus pressure sensor input.
- BMI270 will be connected to the glove-side ESP32-C3. Default code pins: SCL=GPIO4, SDA=GPIO5, I2C=400 kHz, 3.3 V only.
- ESP sender project updated at `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender`.
- Added `main\idf_component.yml` with dependency `espressif/bmi270`.
- Added `main\glove_imu.h` and `main\glove_imu.c`.
- `glove_imu` initializes BMI270 over I2C, accepts either low or high I2C address, checks chip ID, configures accel 100 Hz +/-4 g and gyro 100 Hz +/-1000 dps, and reads accel/gyro samples.
- `hello_world_main.c` now starts an `imu_task` that logs BMI270 samples every 200 ms after successful init. If BMI270 is not connected, fake BLE packets keep running.
- Build passed with ESP-IDF 5.4. Output: `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`.

### Phase 9: Pressure sensor data recorded
- Status: documented
- Date: 2026-06-29
- Source PDF: `C:\Users\li\Documents\xwechat_files\wxid_e787jo74hu9722_5b40\msg\attach\9e20f478899dc29eb19741386f9343c8\2026-06\Rec\a35645a904081cad\F\0\RP-C7.6-ST TDS CN REV D.pdf`.
- Source PDF SHA256: `3EA621D80392A2473DCAE633529B3F69D2503B6663C51F1DCF947CC063019F87`.
- Primary pressure sensor: RP-C7.6-ST / FSR400-compatible, 7.6 mm outer diameter, short tail.
- Key specs from PDF: thickness 0.3 mm, trigger force 30 g, pressure range 30 g to 1.5 kg, unpressed resistance greater than 10 Mohm, trigger resistance below 200 kohm at 30 g reference, response time less than 10 ms, operating temperature -40 C to +85 C, lifetime more than 1,000,000 presses.
- Image data also records RP-C7.6-ST: sensing area 6.6 mm, pin pitch 2.54 mm, size about 22 mm x 7.6 mm, pin length 5 mm.
- User also ordered RP-C5-ST: 5 mm short-tail sensor, listed range 30 g to 1 kg.
- User ordered a 4-channel linear voltage conversion module for resistive force sensors.
- Pressure data should be used first for click/press threshold and hysteresis, then later included as a NanoEdge input feature.
- `protocol.md` updated with pressure sensor specs, R-vs-force chart points, and curve-fit references.

### Phase 10: ESP32-C3 pressure ADC test firmware
- Status: build_passed
- Date: 2026-06-30
- Created standalone ESP-IDF test project: `C:\Users\li\Desktop\mouse\esp_uart\esp_pressure_adc_test`.
- Purpose: read pressure conversion module output on ESP32-C3 `GPIO1` and print real-time voltage over serial monitor.
- ESP32-C3 mapping confirmed from ESP-IDF headers: `GPIO1 = ADC1_CHANNEL_1`.
- ADC config: ADC unit 1, channel 1, 12 dB attenuation, default bit width, sample period 100 ms.
- Firmware prints raw ADC value, calibrated mV when calibration is available, voltage in V, and percent of 3.3 V.
- Build passed with ESP-IDF 5.4. Output: `C:\Users\li\Desktop\mouse\esp_uart\esp_pressure_adc_test\build\esp_pressure_adc_test.bin`.

### Phase 11: Pressure value over BLE to STM32 HID test
- Status: build_passed
- Date: 2026-06-30
- User verified pressure ADC test on ESP32-C3 GPIO1, with voltage rising from about 50-100 mV idle to about 2.99 V when pressed.
- Updated ESP BLE sender to read pressure conversion module on GPIO1/ADC1_CH1 and send an 8-byte BLE packet.
- Current packet: `A5 seq pressure_lo pressure_hi pressed dx dy xor`.
- Sender threshold defaults: press at 800 mV, release at 500 mV.
- Sender sends `pressed=1` and `dx=2` when pressed, otherwise `pressed=0` and `dx=0`.
- Updated ESP BLE receiver to validate/decode the 8-byte packet and forward it over UART1 to STM32.
- Updated STM32 RT-Thread parser to accept the 8-byte pressure packet.
- STM32 maps `pressed=1` to USB HID left mouse button down, and releases on `pressed=0` or UART timeout.
- Builds passed:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin`
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`

### Phase 11 follow-up: RT-Thread Studio link list fix
- Status: fixed
- Date: 2026-06-30
- User build failed in RT-Thread Studio because regenerated `Debug\applications\subdir.mk` listed only `../applications/main.c`.
- Linker error symbols: `board_indicators_init`, `mouse_packet_parse`, `usb_hid_mouse_find_and_open`, etc.
- Fixed generated build list at `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk`.
- Added application objects: `board_indicators.o`, `mouse_packet.o`, `usb_hid_mouse.o`.
- Rebuilt successfully with `mingw32-make -C D:\RT-ThreadStudio\workspace\mouse\Debug -j20 all`.
- Note: if RT-Thread Studio regenerates `subdir.mk` after Clean/Refresh and the same link errors return, repeat the source-list fix or add these `.c` files through the Studio project source settings.

### Phase 12: Single pressure sensor function test mode
- Status: build_passed
- Date: 2026-06-30
- Current available pressure hardware: one sensor connected to ESP32-C3 GPIO1 / ADC1_CH1.
- User wants to test all mouse functions one at a time using this one sensor before enabling the future four-sensor glove.
- Updated ESP sender at `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\hello_world_main.c`.
- ESP sender now defaults to sending real GPIO1 pressure mV and pressed state only; `dx=0`, `dy=0`.
- Preserved previous sender-side single-event movement demo behind `PRESSURE_SINGLE_EVENT_TEST`.
- Added STM32 files:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.h`
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- STM32 test role defaults to `PRESSURE_TEST_LEFT_CLICK`.
- Available STM32 test roles: left click, right click, wheel down, drag hold, safety release, move right.
- Current temporary thresholds: press at 600 mV, release at 250 mV, long press at 600 ms.
- Updated `D:\RT-ThreadStudio\workspace\mouse\applications\main.c` to call the pressure gesture module instead of hard-coding HID actions.
- Updated generated build list `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk` to include `pressure_gesture.c`.
- Builds passed:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin`
- Next test: flash STM32 and ESP sender, keep ESP receiver firmware as-is unless reflashing is convenient, then press the GPIO1 sensor and verify left-click behavior.

### Phase 12 follow-up: right-click test build trap
- Status: fixed
- Date: 2026-06-30
- User reported right-click role still behaved like left-click.
- Root cause: after changing `PRESSURE_TEST_ROLE` to `PRESSURE_TEST_RIGHT_CLICK`, RT-Thread Studio generated build files had dropped `pressure_gesture.c` from `Debug\applications\subdir.mk`, so the previously built left-click object was still being linked/flashed.
- Verified by timestamps: source was newer than `Debug\applications\pressure_gesture.o` and `Debug\rtthread.bin`.
- Re-added `pressure_gesture.c` to `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk`.
- Forced rebuild by removing stale `pressure_gesture.o`, `pressure_gesture.d`, `rtthread.elf`, and `rtthread.bin`.
- Confirmed rebuild log compiles `../applications/pressure_gesture.c`.
- Confirmed new timestamps for:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\pressure_gesture.o`
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`
- Next test: flash the regenerated STM32 binary and test desktop/folder right-click again.

### Phase 12 function test: wheel down
- Status: build_passed
- Date: 2026-06-30
- User confirmed `PRESSURE_TEST_RIGHT_CLICK` passes hardware test.
- Updated `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`.
- Current test role: `PRESSURE_TEST_WHEEL_DOWN`.
- Expected behavior: one press sends one wheel-down HID event; holding longer than 600 ms repeats wheel-down every 180 ms.
- Verified `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk` includes `pressure_gesture.c`.
- Forced rebuild by removing stale pressure gesture object and STM32 output binary.
- Build passed and generated:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\pressure_gesture.o`, timestamp 2026-06-30 20:48:09
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, timestamp 2026-06-30 20:48:09
- Next test: flash STM32 and test wheel behavior in a scrollable window.

### Phase 12 function test: drag hold
- Status: build_passed
- Date: 2026-06-30
- User confirmed `PRESSURE_TEST_WHEEL_DOWN` passes hardware test.
- Updated `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`.
- Current test role: `PRESSURE_TEST_DRAG_HOLD`.
- Expected behavior: press sensor sends left button down and holds it; release sensor sends all buttons released.
- Verified `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk` includes `pressure_gesture.c`.
- Forced rebuild by removing stale pressure gesture object and STM32 output binary.
- Build passed and generated:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\pressure_gesture.o`, timestamp 2026-06-30 20:52:32
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, timestamp 2026-06-30 20:52:32
- Next test: flash STM32 and test dragging a desktop icon, selected text, or file item.

### Phase 12 function test: safety release
- Status: build_passed
- Date: 2026-06-30
- User confirmed drag hold works, but decided it should be merged into the index-finger left-click function instead of staying a separate finger function.
- Formal pressure mapping decision updated:
  - Index finger: left click plus hold/drag.
  - Middle finger: right click.
  - Ring finger: wheel down.
  - Little finger: safety/mode key.
  - Ring + little combination: wheel up.
- Updated `C:\Users\li\Desktop\mouse\protocol.md` with the planned four-finger mapping.
- Updated `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`.
- Current test role: `PRESSURE_TEST_SAFETY_RELEASE`.
- Expected behavior: pressing the sensor sends HID release-all, useful as a stuck-button recovery.
- Verified `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\subdir.mk` includes `pressure_gesture.c`.
- Forced rebuild by removing stale pressure gesture object and STM32 output binary.
- Build passed and generated:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\applications\pressure_gesture.o`, timestamp 2026-06-30 21:02:04
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, timestamp 2026-06-30 21:02:04
- Next test: flash STM32 and verify the safety release event, mainly by checking it does not create unwanted click/scroll movement and can clear held-button state.

### Phase 12 checkpoint: one-sensor mouse function stage paused
- Status: checkpoint
- Date: 2026-06-30
- Current hardware constraint: only one pressure sensor is available, wired to ESP32-C3 GPIO1 / ADC1_CH1.
- Completed hardware tests with the one sensor:
  - Left click: passed.
  - Right click: passed after fixing stale STM32 build output.
  - Wheel down: passed.
  - Drag hold: passed, but decided to merge it into the index-finger left-button behavior rather than keep it as a separate finger function.
  - Safety release: current firmware is built for this role and is acceptable as the little-finger fallback/mode concept.
- Current STM32 test firmware role: `PRESSURE_TEST_SAFETY_RELEASE`.
- Current STM32 binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, timestamp 2026-06-30 21:02:04.
- Current four-finger design target:
  - Index finger: short press left click; hold left-button drag; release left button.
  - Middle finger: right click.
  - Ring finger: wheel down.
  - Little finger: safety/mode key.
  - Ring + little combination: wheel up.
- Current protocol remains the 8-byte single-pressure packet for testing.
- Next implementation stage after more sensors arrive: upgrade ESP sender packet to carry GPIO0..GPIO3 ADC values, forward through the same BLE receiver, and implement a four-channel STM32 pressure gesture state machine.

### Phase 13: RT-Thread scheduling optimization refactor
- Status: build_passed
- Date: 2026-06-30
- Motivation: align the project with the RT-Thread standard-version race topic and make "real-time scheduling optimization" visible in firmware, not just in the project description.
- Reference direction: RT-Thread official thread and message-queue model.
- Modified `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`.
- Replaced the previous single while-loop with three RT-Thread threads:
  - `uart_rx`, priority 8: reads USART1 packets from ESP32-C3 receiver, parses checksum, timestamps valid packets.
  - `hid_out`, priority 10: receives packet events through a message queue, runs the pressure gesture state machine, writes USB HID reports, and handles timeout release events.
  - `mouse_mon`, priority 24: low-priority monitor that prints rx/drop/timeout/action/latency statistics every 5 seconds.
- Added RT-Thread message queue `pkt_mq` with depth 8 to decouple UART receive from HID output.
- Added `packet_event_t` with `mouse_packet_t`, receive tick, and timeout flag.
- Added counters: rx packets, message-queue drops, timeouts, HID actions, latest latency, maximum latency.
- Kept safety behavior: timeout events and safety release role release all HID mouse buttons.
- Current STM32 firmware still uses the single pressure packet and current test role `PRESSURE_TEST_SAFETY_RELEASE`.
- Build passed:
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`
  - timestamp 2026-06-30 21:19:32
  - size 88340 bytes
- Next hardware test: flash STM32 and verify the same pressure sensor behavior still works after thread refactor. If a serial console is available later, observe `mouse_rt rx/drop/timeout/action/latency` logs.

### Phase 14: Four-pressure framework and formal index-finger logic
- Status: build_passed
- Date: 2026-06-30
- Goal: prepare for four pressure sensors while only one GPIO1 sensor is currently available.
- Protocol upgraded from the old 8-byte single-pressure frame to a 12-byte four-pressure frame.
- Current frame: `A6 seq p0_lo p0_hi p1_lo p1_hi p2_lo p2_hi p3_lo p3_hi pressed_mask xor`.
- ESP sender changes:
  - Updated `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\mouse_packet.h`.
  - Updated `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\mouse_packet.c`.
  - Updated `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\hello_world_main.c`.
  - Removed `fake_mouse_source.c` from sender `main\CMakeLists.txt`.
  - Current single GPIO1 / ADC1_CH1 pressure value is mapped into channel 0.
  - Channels 1..3 are sent as 0 until more sensors arrive.
- ESP receiver changes:
  - Updated `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\mouse_packet.h`.
  - Updated `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\mouse_packet.c`.
  - Updated receiver log/decode in `hello_world_main.c`.
  - Receiver still only validates and forwards packets over UART1.
- STM32 changes:
  - Updated `D:\RT-ThreadStudio\workspace\mouse\applications\mouse_packet.h`.
  - Updated `D:\RT-ThreadStudio\workspace\mouse\applications\mouse_packet.c`.
  - Replaced temporary one-role pressure tester with a four-finger pressure state machine in `pressure_gesture.c`.
- Formal pressure mapping implemented in STM32:
  - Channel 0 / index finger: short press left click; hold over 600 ms left-button drag; release releases left button.
  - Channel 1 / middle finger: right click.
  - Channel 2 / ring finger: wheel down; hold repeats.
  - Channel 3 / little finger: safety release if alone.
  - Ring + little: wheel up direction.
- Builds passed:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin`
  - `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`, timestamp 2026-06-30 21:46:07, size 89024 bytes.
- Important test note: because the packet magic and length changed, sender ESP, receiver ESP, and STM32 must all be reflashed together.
- Next hardware test: flash all three devices and verify channel 0 index-finger behavior with the current GPIO1 sensor:
  - short press and release -> left click.
  - hold over 600 ms -> left button drag.
  - release -> left button release.

### Phase 15: NanoEdge AI preparation
- Status: documented
- Date: 2026-06-30
- Created `C:\Users\li\Desktop\mouse\nanoedge_plan.md`.
- Decision: NanoEdge AI will run on the STM32F407 relay side, not on ESP32-C3.
- Decision: do not train or integrate NanoEdge yet because the full sensor set is not ready.
- Defined first NanoEdge input channel order:
  - accel_x, accel_y, accel_z
  - gyro_x, gyro_y, gyro_z
  - pressure_index, pressure_middle, pressure_ring, pressure_little
- Defined first sampling plan:
  - 50 Hz sample rate
  - 32 samples per window
  - 640 ms window duration
  - 8 to 16 sample step
  - about 1280 bytes per float window
- Defined first classes:
  - idle
  - invalid_noise
  - left_click_intent
  - right_click_intent
  - drag_hold_intent
  - wheel_mode_or_scroll
- Defined CSV collection format:
  - `timestamp_ms,seq,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,p0_mv,p1_mv,p2_mv,p3_mv,label`
- Defined later RT-Thread integration direction:
  - current: `uart_rx -> pkt_mq -> hid_out`
  - later: add sensor window and AI inference stage before gesture FSM/HID output.
- Defined safety rules:
  - NanoEdge classification must not directly emit HID click.
  - Use voting, confidence threshold, pressure confirmation, cooldown, timeout release, and little-finger safety release.
- Recorded ABI checklist for STM32F407:
  - Cortex-M4
  - FPv4-SP-D16
  - hard-float
  - GCC arm-none-eabi
  - little-endian
- Next NanoEdge action after hardware arrives: collect real CSV data before training.

### Phase 16: BMI270 IMU arrival and standalone ESP32-C3 test
- Status: implemented
- Date: 2026-07-02
- Hardware received: Bosch BMI270 six-axis IMU module.
- Module pin order from provided material:
  - 3.3V
  - GND
  - SCL
  - SDA
  - INT
  - GND
- Module notes:
  - I2C interface.
  - Default I2C address from module material: `0x68`.
  - Driver also tries `0x69` as a fallback.
  - INT is not used for the first test and can be left floating.
- Created standalone ESP-IDF test project:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_bmi270_imu_test`
- Default ESP32-C3 test wiring:
  - BMI270 3.3V -> ESP32-C3 3.3V
  - BMI270 GND -> ESP32-C3 GND
  - BMI270 SCL -> ESP32-C3 GPIO4
  - BMI270 SDA -> ESP32-C3 GPIO5
  - BMI270 INT -> not connected
- Test program behavior:
  - Scans I2C bus.
  - Initializes BMI270 through the Espressif BMI270 driver component.
  - Checks chip ID `0x24`.
  - Starts BMI270 at 100 Hz, accelerometer +/-4 g, gyroscope +/-1000 dps.
  - Prints CSV-style serial rows:
    - `ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps`
- Build result:
  - Passed with ESP-IDF 5.4.
  - Output binary: `C:\Users\li\Desktop\mouse\esp_uart\esp_bmi270_imu_test\build\esp_bmi270_imu_test.bin`
  - App size reported by build: `0x35c60` bytes.
- Next hardware test:
  - Flash `esp_bmi270_imu_test`.
  - Confirm I2C scan finds `0x68`.
  - Confirm one accelerometer axis is close to +/-1 g while still.
  - Rotate the module and confirm gyro values change briefly.

### Phase 17: BMI270 IMU + four-pressure live packet
- Status: implemented
- Date: 2026-07-02
- Goal: move from pressure-only BLE/UART packets to a combined sensor packet while preserving the existing pressure HID behavior.
- Protocol upgraded from `0xA6`, 12 bytes to `0xA7`, 24 bytes.
- Current packet fields:
  - `seq`
  - BMI270 accelerometer X/Y/Z as signed `mg`
  - BMI270 gyroscope X/Y/Z as signed `dps * 10`
  - pressure channels `p0..p3` as unsigned `mV`
  - `pressed_mask`
  - XOR checksum
- ESP sender changes:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\mouse_packet.h`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\mouse_packet.c`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\hello_world_main.c`
  - Sender now initializes BMI270 in the BLE notify task and fills IMU fields in each 50 ms notification.
  - If BMI270 init/read fails, pressure packets still continue with zero IMU fields.
- ESP receiver changes:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\mouse_packet.h`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\mouse_packet.c`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\hello_world_main.c`
  - Receiver validates and logs IMU + pressure, then forwards the same 24 bytes to STM32 over UART1.
- STM32 changes:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\mouse_packet.h`
  - `D:\RT-ThreadStudio\workspace\mouse\applications\mouse_packet.c`
  - `D:\RT-ThreadStudio\workspace\mouse\applications\main.c`
  - STM32 parser now accepts the 24-byte packet and stores the latest IMU values for monitoring.
  - Existing pressure gesture state machine remains the active HID control path.
- Important test note:
  - Sender ESP, receiver ESP, and STM32 must all be reflashed together.
  - Expected behavior after flashing: pressure mouse behavior remains as before; logs additionally show `acc[mg]` and `gyro[dps10]`.

### Phase 17 follow-up: BLE MTU and four-pressure ADC enable
- Status: build_passed
- Date: 2026-07-03
- User observed receiver log `bad notification len=20` after flashing ESP sender/receiver.
- Root cause: BLE default ATT MTU leaves only 20 bytes payload, while the current sensor packet is 24 bytes.
- ESP BLE fix:
  - Sender and receiver now set preferred MTU to 64.
  - Receiver actively starts GATT MTU exchange after connection before service discovery.
- Four-pressure sensor update:
  - ESP sender now reads GPIO0, GPIO1, GPIO2, GPIO3 as ADC1_CH0..CH3.
  - Packet mapping is GPIO0 -> p0/index, GPIO1 -> p1/middle, GPIO2 -> p2/ring, GPIO3 -> p3/little.
  - Each channel has independent press/release hysteresis.
- Modified files:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\pressure_sensor.h`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\pressure_sensor.c`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\main\hello_world_main.c`
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\main\hello_world_main.c`
- Build verification:
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_sender\build\esp_ble_sender.bin` passed.
  - `C:\Users\li\Desktop\mouse\esp_uart\esp_ble_receiver\build\esp_ble_receiver.bin` passed.
- STM32 packet format did not change in this follow-up, so STM32 does not need to be rebuilt just for the MTU fix.

### Phase 18: IMU cursor direction test
- Status: build_passed
- Date: 2026-07-03
- Goal: add a conservative STM32-side test path to verify which BMI270 gyro axis should map to HID mouse `dx/dy`.
- Modified file:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- Current test mapping:
  - `gyro_y -> dx`
  - `-gyro_x -> dy`
- Current HID meaning:
  - `dx > 0`: cursor moves right
  - `dx < 0`: cursor moves left
  - `dy > 0`: cursor moves down
  - `dy < 0`: cursor moves up
- Current conservative parameters:
  - dead zone: `80 dps10` = `8 dps`
  - scale: `100 dps10` per HID step = `10 dps` per step
  - max step per packet: `+/-10`
- Pressure button logic remains enabled.
- If index-finger drag hold is active, IMU movement keeps the left button bit held while moving.
- Build verification:
  - STM32 RT-Thread build passed.
  - New binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
- Next test:
  - Flash STM32 only.
  - Keep the two ESP boards on the current 24-byte packet firmware.
  - Rotate the glove/IMU right, left, up, and down, then record whether cursor direction matches expectation.

### Phase 18 follow-up: little-finger gated IMU mouse
- Status: build_passed
- Date: 2026-07-03
- User mounted the BMI270 module on the back/wrist area of the glove.
- Observed direction with the previous always-on IMU test:
  - wrist up -> cursor up
  - wrist down -> cursor down
  - wrist clockwise -> cursor left
  - wrist counterclockwise -> cursor right
- Interaction decision:
  - IMU cursor movement should happen only while the little-finger pressure sensor is pressed.
  - Releasing the little finger stops IMU cursor movement.
  - Index, middle, and ring functions remain active.
  - Ring + little remains reserved for wheel up, so IMU movement is suppressed while ring is pressed.
- Algorithm note:
  - Current implementation is a conservative air-mouse projection using gyro, not true accelerometer double-integration displacement.
  - True 2D translation from BMI270 alone is expected to drift quickly, so it is deferred until the gated gyro control is usable.
- Modified file:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- Build verification:
  - STM32 RT-Thread build passed.
  - New binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.

### Phase 18 follow-up 2: acceleration-plane mouse test
- Status: build_passed
- Date: 2026-07-03
- User clarified the desired control is not angular-rate air mouse control, but motion projected on the tangent plane of the wrist/back-of-hand module.
- Implementation changed from gyro-driven cursor to acceleration-driven gated cursor.
- Current algorithm:
  - When little finger is first pressed, record current `accel_mg[0..2]` as the base gravity/posture reference.
  - While little finger remains pressed and ring finger is not pressed:
    - compute relative acceleration from the base reference.
    - use X/Y plane components as the first test projection.
    - apply dead zone.
    - integrate into a damped velocity.
    - convert velocity to HID `dx/dy`.
  - When little finger is released or ring finger is pressed, clear active state and velocity.
- Current parameters:
  - acceleration dead zone: `90 mg`
  - acceleration scale: `45 mg` per velocity increment
  - velocity damping: `0.7` per packet
  - max HID step: `+/-25`
  - max internal velocity: `+/-80`
- Current mapping:
  - relative `accel_y` -> `dx`
  - relative `accel_x` -> `-dy`
- Ring + little still suppresses cursor movement and remains available for wheel up.
- Modified file:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- Build verification:
  - STM32 RT-Thread build passed.
  - New binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
- Risk note:
  - This is not true drift-free displacement; it is a damped acceleration-to-velocity cursor test.
  - True position from BMI270 acceleration alone will drift quickly, so this version prioritizes controllable feel.

### Phase 18 follow-up 3: revert to gated gyro air mouse
- Status: build_passed
- Date: 2026-07-03
- User feedback: acceleration-plane mouse feel was not good enough for current demo use.
- Reverted STM32 cursor movement from acceleration-plane algorithm back to gyro air-mouse mapping.
- Kept the improved interaction gate:
  - little finger alone pressed -> IMU cursor movement enabled.
  - little finger released -> IMU cursor movement disabled.
  - ring + little -> wheel up, cursor movement suppressed.
- Current mapping:
  - `gyro_y -> dx`
  - `-gyro_x -> dy`
- Current parameters:
  - dead zone: `50 dps10` = `5 dps`
  - scale: `35 dps10` per HID step = `3.5 dps` per step
  - max step: `+/-25`
- Modified file:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- Build verification:
  - STM32 RT-Thread build passed.
  - New binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.

### Phase 18 follow-up 4: toggle gyro mouse mode and higher gain
- Status: build_passed
- Date: 2026-07-03
- User requested larger cursor displacement and a more usable little-finger control method.
- Interaction changed:
  - little finger press edge toggles IMU mouse mode on/off.
  - little finger does not need to be held continuously.
  - ring + little still suppresses cursor movement and remains available for wheel up.
- Precision/usability improvement:
  - Added small gyro remainder accumulators for X/Y so sub-step motion is not discarded every packet.
  - This improves low-speed response compared with pure integer division.
- Current gyro cursor parameters:
  - dead zone: `40 dps10` = `4 dps`
  - scale: `25 dps10` per HID step = `2.5 dps` per step
  - max step: `+/-35`
- Current mapping:
  - `gyro_y -> dx`
  - `-gyro_x -> dy`
- Modified file:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
- Build verification:
  - STM32 RT-Thread build passed.
  - New binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.

### Phase 19: dynamic-gravity XY-plane cursor implementation
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User requested revising the dynamic-gravity BMI270 XY-plane algorithm and starting STM32 implementation.
- Algorithm document updated:
  - `C:\Users\li\Desktop\mouse\bmi270_xy_plane_air_mouse_dynamic_gravity.md`
  - Fixed the single-pose calibration error: static accelerometer mean is no longer treated as accelerometer bias.
  - Documented that accelerometer bias should remain zero unless a six-face calibration exists.
  - Documented gyro gravity-update sign as a hardware verification item.
  - Added Z-axis linear acceleration rejection/attenuation as a non-ideal plane-motion guard.
- STM32 implementation updated:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Replaced the previous gated gyro cursor path with an integer dynamic-gravity XY-plane path.
  - When little-finger mode toggles on, current accelerometer vector initializes the gravity estimate and current gyro initializes gyro bias.
  - While active, gyro predicts the gravity vector in mg units, and trusted low-dynamic accelerometer samples slowly correct it.
  - Cursor output uses linear acceleration projected onto the sensor X/Y plane with damping, dead zone, Z-axis rejection, and gyro activity rejection.
  - Existing interaction rules remain:
    - little finger toggles IMU mouse mode.
    - ring finger suppresses cursor movement and remains available for wheel behavior.
    - index-finger hold keeps left button down while cursor moves.
- Build notes:
  - `mingw32-make -C Debug all` failed when PATH used RT-Thread Studio's newer `platform\env_released` ARM GCC because of `sigval/sigevent/siginfo_t` libc header conflicts.
  - Build passed after using the project-compatible toolchain:
    `D:\RT-ThreadStudio\repo\Extract\ToolChain_Support_Packages\ARM\GNU_Tools_for_ARM_Embedded_Processors\5.4.1\bin`
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
- Hardware test checklist:
  - Flash STM32 only.
  - Keep the current A7/24-byte ESP sender and receiver firmware.
  - Toggle IMU mouse mode with little finger.
  - First test with the wrist module held still: cursor should not drift much.
  - Move the wrist/module in its surface plane: cursor should respond to local X/Y motion.
  - Deliberately shake along the module Z direction: cursor should be suppressed or strongly reduced.
  - Slowly roll/pitch the wrist without intentional plane movement: cursor should move less than with the static-gravity version.
  - If roll/pitch makes drift worse, flip `IMU_GRAVITY_GYRO_SIGN` in `pressure_gesture.c` from `-1` to `1` and rebuild.

### Phase 19 emergency fallback: restore stable HID behavior
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User reported that after flashing the dynamic-gravity build, all mouse functions stopped responding, while sensor values were still visible.
- Diagnosis:
  - UART/BLE packet input is likely still healthy because sensor values are visible.
  - Failure is therefore most likely in the STM32 gesture/HID output path, not in BMI270 reading.
  - The dynamic-gravity implementation was too aggressive for direct insertion into `handle_imu_mouse()` and made the per-packet HID hot path fragile.
- Mitigation applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Restored the active IMU cursor output path to the previous stable gated gyro mapping.
  - Kept the little-finger toggle, ring suppression, and index hold/drag behavior.
  - Left dynamic-gravity helper code in the file for later isolation behind a safer experimental switch; it is currently unused by the HID path.
- Build verification:
  - Built with project-compatible ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - Compiler warnings remain for unused dynamic-gravity helper functions; these do not block the fallback build.
- Next hardware test:
  - Flash STM32 with the new fallback binary.
  - Confirm pressure functions are restored first.
  - Then confirm little-finger IMU mouse toggle works as before.

### Phase 19 dynamic-gravity retest build
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User clarified the previous no-response issue was caused by the USB cable not being connected, and requested testing the dynamic-gravity algorithm again.
- Change applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Reconnected `handle_imu_mouse()` to the dynamic-gravity XY-plane acceleration path.
  - Little-finger toggle, ring suppression, and index hold/drag behavior remain unchanged.
- Build verification:
  - Built with ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - One warning remains for unused gyro fallback helper; it is not on the active dynamic-gravity path.
- Test notes:
  - Make sure STM32 USB device cable is connected before testing HID.
  - Toggle IMU mode with the little finger, then hold the wrist module still briefly so the current acceleration vector initializes gravity.
  - If roll/pitch compensation feels inverted or worse, flip `IMU_GRAVITY_GYRO_SIGN`.

### Phase 19 dynamic-gravity retest: index/little swapped and IMU default on
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User requested swapping the index-finger and little-finger roles and enabling IMU mouse mode by default for focused dynamic-gravity testing.
- Change applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Logical index finger now uses pressure channel 3.
  - Logical little finger now uses pressure channel 0.
  - IMU mouse mode initializes as enabled in `pressure_gesture_init()`.
  - Dynamic-gravity XY-plane path remains active in `handle_imu_mouse()`.
- Build verification:
  - Built with ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - One warning remains for unused gyro fallback helper; it is not used in this dynamic-gravity test build.

### Phase 19 hybrid elbow/wrist mapping test
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User reported that the dynamic-gravity build moves the cursor even when the wrist is still.
- New control target:
  - Wrist IMU vertical up/down movement maps to screen up/down.
  - Wrist sensor rotation/swing around the elbow joint maps to screen left/right.
- Change applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Disabled dynamic gravity update in the active HID path.
  - Horizontal cursor movement now uses `gyro_y` relative to the activation-time gyro bias.
  - Vertical cursor movement now uses `accel_x` relative to the activation-time acceleration baseline, passed through the existing damped velocity path.
  - IMU remains enabled by default, and index/little channel swap remains active.
- Build verification:
  - Built with ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - One warning remains for unused dynamic-gravity helper; it is not used in this hybrid test build.
- Test notes:
  - If vertical movement is inverted, flip the sign at `dy = -plane_acc_to_step(...)`.
  - If horizontal elbow swing is inverted, flip the sign of `dx`.

### Phase 19 axis-corrected hybrid mapping from user screenshot
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User provided annotated module placement screenshot:
  - Board-plane tangential direction points clockwise in the horizontal plane.
  - Board-plane normal direction points toward the elbow rotation center.
  - Vertical up/down is perpendicular to that horizontal board plane.
- Change applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Horizontal cursor movement now uses `gyro_z` relative to activation-time gyro bias, corresponding to rotation around the board-normal/vertical axis.
  - Vertical cursor movement now uses `accel_z` relative to activation-time acceleration baseline, corresponding to motion perpendicular to the board plane.
  - Added comments documenting the user-defined mounting frame.
- Build verification:
  - Built with ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - Warning remains for unused dynamic-gravity helper; it is not used in this axis-corrected hybrid build.
- Test notes:
  - If vertical up moves cursor down, flip `dy` sign.
  - If clockwise/tangential swing moves cursor left when it should move right, flip `dx` sign.

### Phase 19 axis-corrected hybrid mapping: direction and vertical sensitivity fix
- Status: build_passed, hardware_test_pending
- Date: 2026-07-03
- User reported:
  - Horizontal movement is reversed.
  - Vertical movement has no visible response.
- Change applied:
  - `D:\RT-ThreadStudio\workspace\mouse\applications\pressure_gesture.c`
  - Flipped horizontal `dx` sign.
  - Added a vertical-only acceleration mapping with lower dead zone and higher gain:
    - `IMU_VERTICAL_DEADZONE_MG = 20`
    - `IMU_VERTICAL_SCALE_MG = 12`
    - `IMU_VERTICAL_STEP_DIV = 3`
  - Vertical mapping still uses `accel_z` relative to activation baseline.
- Build verification:
  - Built with ARM GCC 5.4.1.
  - `mingw32-make -C Debug all` passed.
  - Output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.
  - Warnings remain for unused dynamic-gravity/general plane helpers; they are not used in this test build.

### Phase 20 two-mode gyro air-mouse baseline and NanoEdge dataset
- Status: hardware_test_passed, dataset_committed
- Date: 2026-07-07
- Final tested cursor interaction for this stage:
  - Horizontal wrist posture maps gyro motion to screen left/right.
  - Vertical wrist posture maps the same gyro-based motion path to screen up/down.
  - Little/index pressure roles and default IMU enable behavior were tested on hardware.
- ESP receiver updates:
  - Added status summary output for packet count, IMU state estimate, latest IMU values, and pressure values.
  - Added USART1 RX text bridge so STM32 `rt_kprintf` logs appear in ESP monitor with `stm32:` prefix.
  - Disabled continuous CSV printing by default; data capture now uses the host-side recorder script.
- Data collection:
  - Recorded IMU-only labels: `idle_horizontal`, `move_horizontal`, `idle_vertical`, `move_vertical`, `transition_h2v`, `transition_v2h`.
  - Raw files stored under `data/raw/`.
  - Processed NanoEdge import files stored under `data/processed/nanoedge_import_w16_s4_physical_sample_major/`.
  - Window baseline: 16 samples, stride 4, sample-major order, six axes.
- Tools added:
  - `tools/record_receiver_csv.py`
  - `tools/prepare_nanoedge_windows.py`
- STM32 build verification:
  - Built with ARM GCC 5.4.1.
  - `make -j20 all` passed from `D:\RT-ThreadStudio\workspace\mouse\Debug`.
  - Latest local output binary: `D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin`.

### Phase 21 GitHub documentation and source snapshot sync
- Status: pushed_to_github
- Date: 2026-07-07
- GitHub sync includes:
  - ESP sender/receiver firmware updates.
  - IMU dataset manifest, raw CSV files, processed windows, and NanoEdge import files.
  - Capture and window-preparation scripts.
  - NanoEdge supplementary report document.
  - `stm32_rtthread_app/` lightweight application-layer snapshot from the RT-Thread Studio workspace.
- Documentation updated:
  - `README.md`
  - `protocol.md`
  - `nanoedge_plan.md`
  - `progress.md`
