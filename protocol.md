# Mouse Link Protocol

Current validated chain:

```text
ESP32-C3 sender -> BLE notify -> ESP32-C3 receiver -> UART1 -> STM32F407 -> USB HID mouse
```

## UART Packet V1

Current live sensor packet length: 24 bytes.

```text
byte0   magic        0xA7
byte1   seq          uint8, increments each packet
byte2   ax low       int16 accel X, little-endian, mg
byte3   ax high
byte4   ay low       int16 accel Y, little-endian, mg
byte5   ay high
byte6   az low       int16 accel Z, little-endian, mg
byte7   az high
byte8   gx low       int16 gyro X, little-endian, dps * 10
byte9   gx high
byte10  gy low       int16 gyro Y, little-endian, dps * 10
byte11  gy high
byte12  gz low       int16 gyro Z, little-endian, dps * 10
byte13  gz high
byte14  p0 low       pressure channel 0, little-endian mV
byte15  p0 high
byte16  p1 low       pressure channel 1, little-endian mV
byte17  p1 high
byte18  p2 low       pressure channel 2, little-endian mV
byte19  p2 high
byte20  p3 low       pressure channel 3, little-endian mV
byte21  p3 high
byte22  pressed_mask bit0..bit3 show thresholded channel state
byte23  checksum     xor of byte0..byte22
```

Rules:

- UART baud rate: 115200, 8 data bits, no parity, 1 stop bit.
- BLE preferred MTU: 64, required because the live sensor notification is 24 bytes.
- ESP32-C3 receiver UART1 TX GPIO0 connects to STM32 PA10 USART1 RX.
- ESP32-C3 receiver UART1 RX GPIO1 connects to STM32 PA9 USART1 TX.
- GND must be shared.
- STM32 releases all HID mouse buttons and sends zero movement when packets time out.

Current pressure sender:

- Reads pressure conversion module outputs on ESP32-C3 GPIO0, GPIO1, GPIO2, GPIO3.
- Mapping: GPIO0 -> p0/index, GPIO1 -> p1/middle, GPIO2 -> p2/ring, GPIO3 -> p3/little.
- GPIO0..GPIO3 are ESP32-C3 ADC1 channel 0..3.
- Reads BMI270 over I2C on ESP32-C3 GPIO4/GPIO5.
- Sends accelerometer as signed mg and gyroscope as signed dps * 10.
- Sends one BLE notification every 50 ms.
- Press threshold default: 800 mV.
- Release threshold default: 500 mV.
- STM32 owns all mouse function mapping.

Current receiver diagnostics:

- Validates each 24-byte BLE notification before forwarding it to STM32.
- Tracks `rx`, `bad`, `imu_status`, latest sequence, IMU values, and pressure values.
- Prints a compact status summary about every 2 seconds.
- Reads STM32 USART1 TX on ESP32-C3 `GPIO1/RX` and forwards text logs into ESP monitor.
- Default CSV capture printing is disabled in firmware; use `tools/record_receiver_csv.py` when collecting datasets.

Example monitor lines:

```text
I (...) ble_receiver: imu_status=horizontal
I (...) ble_receiver: status rx=120 bad=0 imu=horizontal seq=42 acc=...
I (...) uart_bridge: stm32: imu_mouse state=horizontal
I (...) uart_bridge: stm32: imu_mouse neai_observe class=move_horizontal conf=997 current_mode=horizontal
```

Single-sensor function test mode:

- Only one pressure sensor is currently available.
- It is connected to ESP32-C3 GPIO1 / ADC1_CH1.
- ESP sender places this one pressure value into channel 0, the future index-finger channel.
- Current STM32 threshold defaults: press at 600 mV, release at 250 mV.
- STM32 now runs the four-finger pressure state machine even though only channel 0 has real data.

Planned four-finger pressure mapping:

```text
Index finger: left mouse button
  short press -> left click
  hold -> left button hold / drag
  release -> left button release

Middle finger: right mouse button
  short press -> right click

Ring finger: wheel down
  short press -> wheel down once
  hold -> repeated wheel down

Little finger: mode/safety key
  alone -> release all mouse buttons / safety recovery
  little + ring -> wheel up
```

Conversion for later NanoEdge use on STM32:

```text
acc_g = accel_mg / 1000.0
gyro_dps = gyro_dps10 / 10.0
pressure_norm = clamp(pressure_mv, 0, 3300) / 3300.0
```

Compatibility note:

- The earlier pressure-only packet was `0xA6`, 12 bytes.
- The earlier single-pressure packet was 8 bytes.
- Current sender, receiver, and STM32 firmware must be flashed together because packet magic and length are now `0xA7`, 24 bytes.

## Planned Sensor Packet V2

V1 is intentionally tiny and should stay as the link-test protocol. When the
teammate sensor side is ready, add a second packet format instead of changing
V1 in place.

Recommended V2 frame:

```text
byte0   magic0       0xAA
byte1   magic1       0x55
byte2   version      0x02
byte3   type         0x01 sensor sample, 0x02 mouse command, 0x03 status
byte4   seq          uint8
byte5   len          payload byte count
byte6.. payload      little-endian fields
last    checksum     xor of all previous bytes, or replace with CRC16 later
```

Sensor payload direction:

```text
timestamp_ms uint32
accel_x/y/z int16
gyro_x/y/z int16
pressure0..pressure1 int16
battery_mv uint16
status uint16
```

Current sensor decision:

- No flex/bend sensors in the first hardware version.
- Glove IMU: Bosch BMI270 six-axis IMU.
- Glove click intent: pressure sensor input.
- BMI270 is connected to the glove-side ESP32-C3, not directly to STM32.
- First wiring default: `BMI270 SCL -> ESP32-C3 GPIO4`, `BMI270 SDA -> ESP32-C3 GPIO5`, `3.3V`, `GND`.
- First IMU setting target: I2C 400 kHz, 100 Hz sample rate, accel +/-4 g, gyro +/-1000 dps.

Pressure sensor decision:

- Force sensor type: resistive flexible thin-film pressure sensor.
- Primary ordered sensor: RP-C7.6-ST / FSR400-compatible short-tail, 7.6 mm outer diameter.
- Primary sensor pressure range: 30 g to 1.5 kg.
- Sensing area diameter: about 6.6 mm.
- Sensor thickness: about 0.3 mm.
- Unpressed resistance: greater than 10 Mohm.
- Trigger reference: 30 g, default resistance below 200 kohm when triggered.
- Response time: less than 10 ms.
- Lifetime reference: more than 1,000,000 presses.
- Also ordered: RP-C5-ST, 5 mm short-tail, listed range 30 g to 1 kg.
- Conversion module: 4-channel linear voltage conversion module for resistive force sensors.
- First use: pressure value is for click/press intent, not continuous cursor movement.
- Firmware should treat pressure as a threshold/hysteresis input first, then later as a NanoEdge feature.

RP-C7.6-ST reference data from supplied chart:

```text
force_g: 100  200  300  400  500  600  700  800  900  1000 1100 1200 1300 1400 1500
res_kohm: 13.3 8.15 5.5 4.51 3.98 3.42 3.12 2.8167 2.61 2.44 2.295 2.1833 2.102 2.0243 1.9333
inv_res: 0.075 0.123 0.182 0.222 0.251 0.292 0.321 0.355 0.383 0.410 0.436 0.458 0.476 0.494 0.517
```

Chart fit references:

```text
R ~= 336.04 * F^-0.712, R^2 = 0.996
1/R ~= 0.0003 * F + 0.0876, R^2 = 0.9765
```

STM32 processing direction:

```text
UART bytes
-> packet parser
-> sensor calibration/window
-> NanoEdge AI classification/logging
-> gesture FSM with stability thresholds and cooldowns
-> USB HID mouse report
```

Current RT-Thread scheduling implementation:

```text
uart_rx thread, priority 8
  reads USART1 bytes, resynchronizes packet magic, parses checksum
  timestamps valid packets with rt_tick_get()
  sends packet_event_t to pkt_mq

hid_out thread, priority 10
  waits on pkt_mq
  runs pressure_gesture state machine
  writes USB HID mouse reports
  records action latency from UART receive tick to HID action

mouse_mon thread, priority 24
  low-priority diagnostics
  prints rx/drop/timeout/action/latency statistics every 5 s
```

RT-Thread optimization points used in the relay firmware:

- Message queue decouples UART receive from HID gesture output.
- Higher-priority receive and HID threads protect the input path from monitor/log work.
- UART timeout is converted into an event handled by the HID thread, keeping HID state updates in one place.
- Safety behavior remains: timeout or little-finger safety action releases all mouse buttons.
- Latency metrics: latest action latency and maximum action latency in milliseconds.

NanoEdge should live on the STM32 relay side, not in the two ESP BLE bridge
programs. The ESP sender/receiver should stay responsible for transport and
simple validation until the sensor protocol is stable.

## IMU Dataset Export

The first IMU-only dataset is stored under:

```text
data/raw/
data/processed/
```

The NanoEdge Studio import folder is:

```text
data/processed/nanoedge_import_w16_s4_physical_sample_major/
```

Import shape:

```text
window length: 16 samples
stride: 4 samples
axis count: 6
line width: 96 numeric columns
order: ax, ay, az, gx, gy, gz repeated sample by sample
scale: accel_mg / 1000.0, gyro_dps10 / 10.0
```
