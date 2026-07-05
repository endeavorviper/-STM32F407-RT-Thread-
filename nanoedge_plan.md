# NanoEdge AI Integration Plan

## Current Decision

NanoEdge AI will run on the STM32F407 relay side, not on either ESP32-C3.

ESP32-C3 sender and receiver should stay responsible for:

- sensor sampling
- BLE transport
- UART bridge
- simple packet validation

STM32F407 + RT-Thread should be responsible for:

- packet parsing
- pressure/IMU window buffering
- NanoEdge inference
- gesture state machine
- USB HID mouse output

## Why Not Train Yet

Current hardware is not complete:

- Only one pressure sensor is available.
- The planned BMI270 IMU has not been validated on the glove yet.
- Four-finger pressure values are not available.

Training now would produce a model for the wrong sensor layout. The correct
next step is to define the data format and collection workflow first.

## Sensor Inputs

First formal NanoEdge input window should use these channels:

```text
0  accel_x
1  accel_y
2  accel_z
3  gyro_x
4  gyro_y
5  gyro_z
6  pressure_index
7  pressure_middle
8  pressure_ring
9  pressure_little
```

Pressure values should be normalized before training and inference:

```text
pressure_norm = clamp(pressure_mv, 0, 3300) / 3300.0
```

IMU values should use the same units in data collection and firmware:

```text
accel: g
gyro: dps
```

Current live BLE/UART packet carries fixed-point IMU values:

```text
acc_g = accel_mg / 1000.0
gyro_dps = gyro_dps10 / 10.0
```

Keep this conversion identical in CSV collection, replay, and STM32 inference.

## Sampling Plan

Recommended first version:

```text
sample rate: 50 Hz
window length: 32 samples
window duration: 640 ms
window step: 8 to 16 samples
```

Why:

- 50 Hz is enough for hand gesture classification.
- 32 samples keeps RAM and inference cost reasonable on STM32F407.
- 640 ms captures short click/gesture intent without feeling too slow.

Memory estimate for one float window:

```text
10 channels * 32 samples * 4 bytes = 1280 bytes
```

This is acceptable for STM32F407.

## First Gesture Classes

Do not start with too many classes. First training set should include:

```text
0 idle
1 invalid_noise
2 left_click_intent
3 right_click_intent
4 drag_hold_intent
5 wheel_mode_or_scroll
```

Important:

- `idle` and `invalid_noise` are required so the model is not forced to emit
  mouse actions for every window.
- Direct pressure threshold logic should still handle final click safety.
- NanoEdge should suggest an intent; the gesture FSM should decide the final HID action.

## Data Collection Format

Use CSV first. One row per sample:

```text
timestamp_ms,seq,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps,p0_mv,p1_mv,p2_mv,p3_mv,label
```

Example label values:

```text
idle
invalid_noise
left_click_intent
right_click_intent
drag_hold_intent
wheel_mode
```

Keep the channel order exactly the same during:

- CSV collection
- NanoEdge Studio training
- STM32 firmware inference

## Data Collection Workflow

1. Flash ESP sender firmware that prints or transmits sensor samples.
2. Keep the receiver/STM32 link running.
3. Capture CSV logs for each label.
4. Collect at least 1 to 2 minutes per class for the first experiment.
5. Include multiple people if possible.
6. Include weak/strong presses and natural mistakes.
7. Train in NanoEdge Studio with the exact channel order.
8. Export the C library for Cortex-M4 hard-float settings.
9. Integrate the library into STM32 RT-Thread.
10. Replay recorded CSV data before testing live gestures.

## STM32 RT-Thread Integration Point

Current relay firmware already has:

```text
uart_rx -> pkt_mq -> hid_out
```

NanoEdge should be inserted between packet parsing and final gesture/HID output:

```text
uart_rx thread
  -> packet_event_t
  -> pkt_mq

hid_out or future ai_infer thread
  -> sensor window update
  -> NanoEdge classification
  -> gesture FSM voting/cooldown
  -> USB HID output
```

Recommended later refactor:

```text
uart_rx thread, priority 8
sensor_window thread, priority 9
ai_infer thread, priority 11
hid_out thread, priority 10
mouse_mon thread, priority 24
```

For now, keep NanoEdge out of the firmware until sensor data is stable.

## Safety Rules

Never map one NanoEdge classification directly to a click.

Use:

- confidence threshold
- repeated window voting
- cooldown after click
- pressure confirmation for click/drag
- timeout release
- little-finger safety release

Suggested first policy:

```text
action is valid only if:
  same class appears in 2 of last 3 windows
  confidence >= chosen threshold
  pressure state agrees with the action
```

## Firmware ABI Checklist

When exporting NanoEdge library, match:

- target CPU: Arm Cortex-M4
- FPU: FPv4-SP-D16
- float ABI: hard
- compiler family: GCC / arm-none-eabi
- optimization compatible with current RT-Thread project
- endianness: little-endian

Current STM32 build uses:

```text
-mcpu=cortex-m4
-mthumb
-mfloat-abi=hard
-mfpu=fpv4-sp-d16
```

## Acceptance Test Later

Before live demo, verify:

- no action while idle for at least 60 seconds
- no stuck mouse button after BLE/UART timeout
- left click works with pressure confirmation
- right click works with pressure confirmation
- drag releases on pressure release
- wheel action does not trigger clicks
- inference does not block UART receive
- `mouse_mon` latency max remains acceptable during live use
