# Glove Protocol Reference

## Packet Requirements

The BLE payload must include enough metadata to distinguish real motion from transport jitter:

- Magic/frame header.
- Protocol version.
- Sequence number.
- Sampling timestamp from glove.
- Sensor samples.
- Battery/status fields.
- CRC.

Recommended binary packet:

```c
#define GLOVE_PROTO_MAGIC 0x4753u /* "GS" */
#define GLOVE_PROTO_VERSION 1u

typedef struct
{
    uint16_t magic;
    uint8_t  version;
    uint8_t  flags;
    uint16_t sequence;
    uint32_t timestamp_ms;

    int16_t flex[5];
    int16_t pressure[2];
    int16_t accel[3];
    int16_t gyro[3];

    uint16_t battery_mv;
    uint16_t crc16;
} glove_packet_t;
```

Keep field endianness explicit. Use little-endian for STM32-to-STM32/module links unless the BLE module protocol requires otherwise.

## Parser Behavior

The relay parser should:

1. Search for `magic`.
2. Verify `version`.
3. Wait for a complete fixed-size packet or length-prefixed frame.
4. Validate CRC before exposing data.
5. Track sequence gaps, duplicates, and timestamp jumps.
6. Resync after malformed bytes without clearing unrelated buffered data.
7. Emit timeout/disconnect events when packets stop.

Do not let malformed or stale packets generate mouse actions.

## CRC

Prefer CRC-16/CCITT-FALSE or another explicitly named CRC. Store its parameters in code comments or constants:

- Polynomial.
- Initial value.
- Reflected or not.
- Final XOR.
- Covered byte range.

## BLE Module Interface

For STM32F407 relay:

- Prefer BLE module over UART with DMA for first hardware bring-up.
- Use SPI only if the module and board routing are already proven.
- Keep AT-command/control mode separate from binary data mode.
- Add a command or shell readout for RSSI, connection state, packet rate, sequence gaps, and CRC failures.

## Data Collection Compatibility

CSV rows for NanoEdge training/replay should include:

```text
label,sequence,timestamp_ms,flex0,flex1,flex2,flex3,flex4,pressure0,pressure1,accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,battery_mv
```

The inference code must use the same channel order as the training/export scripts.
