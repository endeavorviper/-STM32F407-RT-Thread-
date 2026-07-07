# 基于 STM32F407 的无线手势鼠标及 RT-Thread 实时调度优化

本项目是一个无线手势鼠标原型，围绕 STM32F407、RT-Thread、ESP32-C3、BMI270 六轴 IMU 和多路压力传感器实现低延迟鼠标控制。系统通过手套端采集手部动作和按压意图，经 BLE 与 UART 中继传到 STM32F407，再由 STM32 侧完成数据解析、手势状态机、实时调度优化和 USB HID 鼠标输出。

## 项目特点

- STM32F407VET6 作为 USB HID 鼠标输出和实时控制核心。
- ESP32-C3 手套端采集 BMI270 IMU 与压力传感器数据。
- ESP32-C3 接收端通过 BLE 接收手套数据，并通过 UART1 转发给 STM32。
- RT-Thread 侧使用 `uart_rx`、`hid_out`、`mouse_mon` 等线程与消息队列解耦输入、处理和诊断任务。
- 支持压力按键映射：左键、右键、滚轮、拖拽、安全释放/模式控制。
- 已完成首版 IMU-only 数据集、NanoEdge Studio 导入文件和 STM32 侧分类日志输出。
- ESP 接收端支持状态摘要、CSV 采集脚本配套，以及 STM32 USART1 文本日志转发。

## 系统链路

```text
BMI270 IMU + 四路压力传感器
  -> ESP32-C3 手套端
  -> BLE Notify
  -> ESP32-C3 接收端
  -> UART1, 115200 8N1
  -> STM32F407 + RT-Thread
  -> USB HID Mouse
  -> PC
```

当前验证链路使用 24 字节实时传感器包，协议细节见 [protocol.md](protocol.md)。

## 硬件组成

- STM32F407VET6 开发板
- 两块 ESP32-C3 开发板
- Bosch BMI270 六轴 IMU
- RP-C7.6-ST / RP-C5-ST 薄膜压力传感器
- 四通道线性电压转换模块
- USB HID 连接线、UART 连接线、共地线

关键接线记录：

- ESP32-C3 接收端 `GPIO0/TX` -> STM32 `PA10/USART1_RX`
- ESP32-C3 接收端 `GPIO1/RX` <- STM32 `PA9/USART1_TX`
- ESP32-C3 与 STM32 必须共地
- BMI270 默认接手套端 ESP32-C3：`SCL=GPIO4`、`SDA=GPIO5`

## 仓库结构

```text
.
├── esp_uart/
│   ├── esp_ble_sender/        # ESP32-C3 手套端 BLE 发送工程
│   ├── esp_ble_receiver/      # ESP32-C3 BLE 接收 + UART 转发工程
│   ├── esp_pressure_adc_test/ # 压力传感器 ADC 测试工程
│   ├── esp_bmi270_imu_test/   # BMI270 独立测试工程
│   └── mouseuart/             # 早期 UART 链路验证工程
├── example/light/             # STM32 Keil 最小硬件验证工程
├── stm32_rtthread_app/        # STM32 RT-Thread 应用层源码快照
├── data/
│   ├── raw/                   # 2026-07-07 IMU 原始采集 CSV
│   └── processed/             # NanoEdge 窗口化/分类别导入文件
├── tools/                     # CSV 采集与 NanoEdge 窗口生成脚本
├── protocol.md                # 当前通信协议与传感器字段
├── progress.md                # 项目阶段进度记录
├── nanoedge_plan.md           # NanoEdge AI 后续集成方案
├── bmi270_xy_plane_air_mouse_dynamic_gravity.md
│                               # BMI270 平面鼠标算法说明
├── findings.md                # 硬件资料与原理图核对记录
└── task_plan.md               # 阶段计划与完成状态
```

说明：STM32 RT-Thread 主工程在开发阶段位于 `D:\RT-ThreadStudio\workspace\mouse`。仓库中的 `stm32_rtthread_app/` 是当前应用层源码快照，用于同步 GitHub；完整 RT-Thread Studio 工作区、生成的 `Debug/` 目录和 NanoEdge 静态库仍在本机工作区中管理。

## 当前完成度

已完成或基本打通：

- STM32 板载 LED、USART1 和基础硬件引脚确认。
- ESP32-C3 UART 到 STM32 USART1 的数据链路验证。
- ESP32-C3 BLE sender / receiver 分离工程。
- 压力传感器 ADC 采集、BLE 传输、UART 转发和 STM32 HID 输出。
- 四路压力传感器数据包框架。
- BMI270 IMU 数据采集与 24 字节实时传感器包。
- RT-Thread 线程与消息队列结构，用于输入、HID 输出和监控任务解耦。
- IMU 鼠标控制方向、灵敏度和交互方式的多轮测试版本。
- ESP 接收端可在 monitor 中显示 `imu_status`、定期状态摘要和 STM32 回传日志。
- 2026-07-07 首版 IMU-only 数据集、窗口化脚本和 NanoEdge Studio 分类别导入文件。
- STM32 侧已接入 NanoEdge 分类日志路径，可输出类别、置信度和当前模式用于联调观察。

仍在完善：

- 最终四指压力手套的整体验证。
- IMU 鼠标控制手感、漂移抑制和坐标映射调参。
- 继续扩充不同佩戴、不同速度和更长时间静止场景下的数据。
- 演示步骤、固件版本与最终交付材料整理。

## 构建与测试

### ESP32-C3 工程

在 ESP-IDF 环境中分别进入对应工程构建：

```powershell
cd esp_uart\esp_ble_sender
idf.py set-target esp32c3
idf.py build
```

```powershell
cd esp_uart\esp_ble_receiver
idf.py set-target esp32c3
idf.py build
```

接收端烧录和监控：

```powershell
cd esp_uart\esp_ble_receiver
idf.py build flash monitor
```

当前接收端 monitor 中会看到两类关键日志：

```text
ble_receiver: imu_status=horizontal
uart_bridge: stm32: imu_mouse state=horizontal
uart_bridge: stm32: imu_mouse neai_observe class=move_horizontal conf=997 current_mode=horizontal
```

测试工程：

```powershell
cd esp_uart\esp_pressure_adc_test
idf.py set-target esp32c3
idf.py build
```

```powershell
cd esp_uart\esp_bmi270_imu_test
idf.py set-target esp32c3
idf.py build
```

### STM32 验证工程

Keil 最小验证工程：

```text
example/light/Projects/MDK-ARM/atk_f407.uvprojx
```

用于验证 LED、USART1、UART 数据包接收等基础硬件链路。

### STM32 RT-Thread 主工程

RT-Thread Studio 工程负责最终 HID 输出、压力手势状态机、IMU 鼠标控制和实时调度优化。当前应用层源码快照见 [stm32_rtthread_app/](stm32_rtthread_app/)。

本机主工程路径：

```text
D:\RT-ThreadStudio\workspace\mouse
```

构建时需注意使用项目兼容的 ARM GCC 5.4.1 工具链；若 RT-Thread Studio 重新生成构建文件，需要确认新增的应用层 `.c` 文件被包含进 `Debug/applications/subdir.mk`。

常用命令：

```powershell
$gcc='D:\RT-ThreadStudio\repo\Extract\ToolChain_Support_Packages\ARM\GNU_Tools_for_ARM_Embedded_Processors\5.4.1\bin'
$make='D:\RT-ThreadStudio\platform\env_released\env\tools\BuildTools\2.12-20190422-1053\bin'
$env:PATH="$gcc;$make;$env:PATH"
cd D:\RT-ThreadStudio\workspace\mouse\Debug
make -j20 all
```

输出固件：

```text
D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin
```

## 通信协议摘要

当前实时传感器包：

```text
magic: 0xA7
length: 24 bytes
fields:
  seq
  accel_x/y/z, int16, mg
  gyro_x/y/z, int16, dps * 10
  pressure0..pressure3, uint16, mV
  pressed_mask
  xor checksum
```

更完整的字段定义、阈值和历史协议兼容说明见 [protocol.md](protocol.md)。

## IMU 数据集与 NanoEdge 文件

当前首版数据集位于 [data/](data/)：

- [data/raw/](data/raw/)：ESP receiver monitor 采集到的原始 IMU CSV。
- [data/processed/](data/processed/)：固定窗口展开后的训练文件和调试文件。
- [data/processed/nanoedge_import_w16_s4_physical_sample_major/](data/processed/nanoedge_import_w16_s4_physical_sample_major/)：NanoEdge Studio 逐类别导入文件。
- [data/dataset_manifest.md](data/dataset_manifest.md)：采集日期、类别含义、行数和窗口参数说明。

当前 IMU-only 类别：

```text
idle_horizontal
move_horizontal
idle_vertical
move_vertical
transition_h2v
transition_v2h
```

采集与处理脚本：

```powershell
python tools\record_receiver_csv.py --label move_horizontal --port COMx
python tools\prepare_nanoedge_windows.py --window-size 16 --stride 4
```

窗口格式：

```text
16 samples * 6 axes = 96 columns
sample-major order: ax, ay, az, gx, gy, gz repeated per sample
accel scale: mg / 1000.0
gyro scale: dps10 / 10.0
```

## 实时调度设计

STM32 RT-Thread 侧当前设计方向：

```text
uart_rx thread, priority 8
  -> UART 接收、包重同步、校验、时间戳
  -> pkt_mq

hid_out thread, priority 10
  -> 压力/IMU 手势状态机
  -> USB HID 鼠标报告
  -> 超时安全释放

mouse_mon thread, priority 24
  -> 低优先级诊断统计
```

该结构用于减少输入阻塞、隔离日志输出，并为后续 NanoEdge AI 推理线程预留扩展空间。

## 参考文档

- [protocol.md](protocol.md)：通信协议、压力传感器映射和 RT-Thread 调度说明。
- [progress.md](progress.md)：完整阶段进度与硬件测试记录。
- [nanoedge_plan.md](nanoedge_plan.md)：NanoEdge AI 数据采集、训练和固件集成计划。
- [bmi270_xy_plane_air_mouse_dynamic_gravity.md](bmi270_xy_plane_air_mouse_dynamic_gravity.md)：BMI270 动态重力补偿和平面鼠标算法说明。
- [findings.md](findings.md)：原理图、数据手册和硬件事实核对记录。
