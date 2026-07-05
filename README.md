# 基于 STM32F407 的无线手势鼠标及 RT-Thread 实时调度优化

本项目是一个无线手势鼠标原型，围绕 STM32F407、RT-Thread、ESP32-C3、BMI270 六轴 IMU 和多路压力传感器实现低延迟鼠标控制。系统通过手套端采集手部动作和按压意图，经 BLE 与 UART 中继传到 STM32F407，再由 STM32 侧完成数据解析、手势状态机、实时调度优化和 USB HID 鼠标输出。

## 项目特点

- STM32F407VET6 作为 USB HID 鼠标输出和实时控制核心。
- ESP32-C3 手套端采集 BMI270 IMU 与压力传感器数据。
- ESP32-C3 接收端通过 BLE 接收手套数据，并通过 UART1 转发给 STM32。
- RT-Thread 侧使用 `uart_rx`、`hid_out`、`mouse_mon` 等线程与消息队列解耦输入、处理和诊断任务。
- 支持压力按键映射：左键、右键、滚轮、拖拽、安全释放/模式控制。
- 已规划 NanoEdge AI 集成路径，用于后续离散手势意图识别。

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
├── protocol.md                # 当前通信协议与传感器字段
├── progress.md                # 项目阶段进度记录
├── nanoedge_plan.md           # NanoEdge AI 后续集成方案
├── bmi270_xy_plane_air_mouse_dynamic_gravity.md
│                               # BMI270 平面鼠标算法说明
├── findings.md                # 硬件资料与原理图核对记录
└── task_plan.md               # 阶段计划与完成状态
```

说明：STM32 RT-Thread 主工程在开发阶段位于 RT-Thread Studio 工作区中，当前仓库保留了硬件验证工程、ESP-IDF 工程、通信协议、算法方案和完整进度记录。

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

仍在完善：

- 最终四指压力手套的整体验证。
- IMU 鼠标控制手感、漂移抑制和坐标映射调参。
- NanoEdge AI 数据采集、训练、导出和 STM32 侧集成。
- README、演示步骤、固件版本与最终交付材料整理。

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

RT-Thread Studio 工程负责最终 HID 输出、压力手势状态机、IMU 鼠标控制和实时调度优化。构建时需注意使用项目兼容的 ARM GCC 5.4.1 工具链；若 RT-Thread Studio 重新生成构建文件，需要确认新增的应用层 `.c` 文件被包含进 `Debug/applications/subdir.mk`。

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

