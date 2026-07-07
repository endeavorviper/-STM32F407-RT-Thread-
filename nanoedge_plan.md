# NanoEdge AI Integration Plan

## Current Status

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
- gesture state machine and confidence/voting policy
- USB HID mouse output

Current implemented artifacts:

- IMU-only raw dataset collected on 2026-07-07.
- Windowed NanoEdge Studio import files generated with 16 samples, stride 4.
- NanoEdge Studio classifier exported for Cortex-M4 hard-float.
- STM32 application source snapshot added under `stm32_rtthread_app/`.
- ESP receiver can show STM32 text logs in `idf.py monitor`.

Current STM32 log example:

```text
imu_mouse neai_init=0 len=16 axes=6 classes=6
imu_mouse neai_observe class=move_horizontal conf=997 current_mode=horizontal
```

## Sensor Inputs

The current IMU-only experiment uses these channels:

```text
0  accel_x
1  accel_y
2  accel_z
3  gyro_x
4  gyro_y
5  gyro_z
```

Current scaling:

```text
accel_g = accel_mg / 1000.0
gyro_dps = gyro_dps10 / 10.0
```

Later pressure-aware experiments can append:

```text
pressure_norm = clamp(pressure_mv, 0, 3300) / 3300.0
```

Keep this conversion identical in CSV collection, replay, and STM32 inference.

## Sampling Plan

Current collected data is about 20 Hz because the live BLE notification period is 50 ms.

Current NanoEdge import baseline:

```text
sample rate: about 20 Hz
window length: 16 samples
window duration: about 0.8 s
window step: 4 samples
classification step: about 0.2 s
channels: 6
features per signal line: 96
```

Why:

- 16 samples keeps transition windows usable with the current short transition recordings.
- Stride 4 gives readable logs without flooding the serial bridge.
- The exported classifier is small enough for the STM32F407 build.

Memory estimate for one float window:

```text
6 channels * 16 samples * 4 bytes = 384 bytes
```

This is acceptable for STM32F407.

## Current Classes

```text
transition_v2h
transition_h2v
move_vertical
move_horizontal
idle_vertical
idle_horizontal
```

Raw and processed data:

```text
data/raw/
data/processed/
data/processed/nanoedge_import_w16_s4_physical_sample_major/
```

## Data Collection Format

Use CSV first. One row per sample:

```text
session,label,trial,host_time_iso,host_time_ms,source_t_ms,seq,ax,ay,az,gx,gy,gz,imu_status
```

Current labels:

```text
idle_horizontal
move_horizontal
idle_vertical
move_vertical
transition_h2v
transition_v2h
```

Keep the channel order exactly the same during:

- CSV collection
- NanoEdge Studio training
- STM32 firmware inference

## Data Collection Workflow

Current script flow:

```powershell
python tools\record_receiver_csv.py --label move_horizontal --port COMx
python tools\prepare_nanoedge_windows.py --window-size 16 --stride 4
```

NanoEdge Studio import:

```text
data/processed/nanoedge_import_w16_s4_physical_sample_major/
```

Each class is imported as a separate numeric-only CSV file.

Next collection improvement:

- add longer idle sessions
- add more users and wrist strap tightness variation
- repeat horizontal/vertical movement at slow, normal, and fast speeds
- capture more transition attempts from both directions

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
  -> confidence/stability observation
  -> gesture FSM voting/cooldown policy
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

The current application keeps the classification call inside `pressure_gesture.c`
and prints a compact log through `rt_kprintf`.

## Safety Rules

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
