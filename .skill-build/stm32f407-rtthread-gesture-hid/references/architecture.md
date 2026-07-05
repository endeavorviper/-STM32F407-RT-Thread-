# Architecture Reference

## Hardware Bill of Materials

**Confirmed hardware modules:**

| Component | Model | Role |
| --- | --- | --- |
| Glove MCU | ESP32-C3 经典版 | Sensor acquisition, BLE transmitter |
| Relay MCU | STM32F407VET6 核心板 | RT-Thread host, NanoEdge AI, USB HID mouse |
| BLE Module | QLW-MOD01 (nRF52832) | BLE receiver on relay side, UART/SPI interface to STM32F407 |

**Interface connections:**
- ESP32-C3 → QLW-MOD01: BLE wireless link (glove transmits sensor data packets)
- QLW-MOD01 → STM32F407: UART or SPI (binary packet stream)
- STM32F407 → Host PC: USB OTG FS (HID mouse device)

## Firmware Split

Use two firmware targets unless the hardware says otherwise:

- Glove firmware: ADC flex sensors, pressure sensors, IMU, battery measurement, BLE notifications.
- Relay firmware: STM32F407 + RT-Thread, external BLE module by UART/SPI, NanoEdge AI, USB HID mouse.

The relay should not own sensor drivers unless sensors are physically attached to it. The glove should not own USB HID.

## Relay Directory Shape

Prefer a shape similar to:

```text
applications/
  app_main.c
  app_ble_rx.c
  app_sensor_pipeline.c
  app_motion_control.c
  app_ai_inference.c
  app_gesture_fsm.c
  app_usb_hid.c
  app_diagnostics.c
components/
  glove_protocol/
  sensor_window/
  gesture_engine/
  nanoedge_ai/
drivers/
  drv_ble_module.c
  drv_usb_hid.c
tests/
  protocol_test.c
  gesture_fsm_test.c
  recorded_data_replay.c
```

Adapt to the repo's existing layout instead of forcing this shape.

## RT-Thread Thread Model

Recommended relay threads:

| Thread | Responsibility | Notes |
| --- | --- | --- |
| `ble_rx` | Move bytes from UART/SPI ringbuffer into parser | Signal from ISR/DMA only |
| `packet_parser` | Frame sync, CRC, sequence, timestamp checks | Can be merged into `ble_rx` for small projects |
| `sensor_pipeline` | Calibration, normalization, windowing | Keep channel order explicit |
| `ai_infer` | NanoEdge init/classification and timing | Never run in ISR |
| `gesture_fsm` | Voting, thresholds, hysteresis, click/drag state | Owns safety state |
| `hid_mouse` | Rate-limit and send HID reports | Releases buttons on fault |
| `diagnostics` | Statistics, shell commands, optional CDC log | Disable or reduce for release |

Use `rt_ringbuffer`, message queues, events, semaphores, and static buffers. Avoid dynamic allocation in the hot path after initialization.

## Continuous Control vs AI Classification

Use IMU-derived continuous motion for cursor movement:

```text
gyro/orientation -> zero-bias removal -> dead zone -> nonlinear gain -> dx/dy clamp
```

Use NanoEdge AI for discrete gestures:

```text
flex + pressure + IMU window -> classification -> gesture FSM -> buttons/wheel/mode
```

This reduces cursor jitter and avoids forcing a classifier to output per-frame movement.

## State Machine Requirements

The gesture FSM should implement:

- Multi-window voting or stability count.
- Per-class confidence thresholds.
- Enter/exit hysteresis.
- Click cooldown.
- Long-press and drag-hold ownership.
- BLE disconnect handling.
- Invalid/noise class fallback to idle.
- Release-all-buttons on reset, timeout, USB suspend, and model error.

Never map one isolated classifier output directly to a click.

## RT-Thread Configuration Checks

For STM32F407 relay firmware, inspect:

- Clock tree and SysTick/RT-Thread tick rate.
- UART/SPI DMA and interrupt priorities.
- USB OTG FS device enablement.
- Heap size and thread stack high-water marks.
- FinSH/MSH shell availability during development.
- Watchdog policy and fault logs.
- Toolchain FPU settings (`-mcpu=cortex-m4`, `-mfpu=fpv4-sp-d16`, `-mfloat-abi=hard` or project-consistent equivalent).

For Keil projects, preserve `.uvprojx` structure and source encoding. Use the `keil-mdk` skill for project file edits.
