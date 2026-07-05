# Validation Reference

## Acceptance Criteria

Track these as project gates:

| Area | Acceptance Signal |
| --- | --- |
| USB compatibility | Enumerates as a standard mouse on Windows/Linux |
| BLE reliability | Sequence gaps, CRC failures, packet rate, and disconnects are visible |
| Safety | Any disconnect/fault releases all buttons |
| AI quality | Confusion matrix includes idle/invalid and reports false-click rate |
| Real-time | End-to-end sample-to-HID latency is measured |
| Memory | Thread stack peaks, heap use, window buffers, and model size are known |
| Stability | Long-run test, reconnect test, USB re-enumeration test |
| Reproducibility | RT-Thread version, toolchain, FPU ABI, and model version are recorded |

## Debug Counters

Expose counters through FinSH/MSH, CDC, UART log, or a debug command:

- RX bytes.
- Valid packets.
- CRC failures.
- Sequence gaps/duplicates.
- Timestamp jumps.
- BLE timeout count.
- Inference calls and max inference time.
- Class histogram.
- FSM transitions.
- HID reports sent.
- Release-all events.

## Hardware Bring-Up Order

1. Confirm USB HID static movement/click test.
2. Confirm BLE module transparent RX with sequence/CRC counters.
3. Confirm packet parser using synthetic frames.
4. Confirm sensor window and replay from recorded CSV.
5. Integrate NanoEdge AI and verify one known sample path.
6. Enable FSM and click cooldown.
7. Tune movement gain/dead zone.
8. Run disconnect and fault safety tests.

## Common Failure Modes

- F407 expected to provide BLE directly: it cannot; add external BLE hardware.
- AI library ABI mismatch: link errors or hard fault after classification call.
- Missing timestamp: BLE jitter looks like gesture motion.
- No idle/invalid class: classifier turns noise into clicks.
- ISR does too much: USB/BLE jitter and missed deadlines.
- HID report and descriptor mismatch: OS enumerates but movement/buttons fail.
- Drag state lacks release path: stuck mouse button after disconnect.
- Training channel order differs from firmware: apparently random classifications.
