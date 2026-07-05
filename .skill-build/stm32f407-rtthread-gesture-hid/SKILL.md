---
name: stm32f407-rtthread-gesture-hid
description: Build, review, debug, or scaffold firmware for the user's STM32F407 + RT-Thread wireless gesture mouse project using a BLE sensor glove, wired relay receiver, ST NanoEdge AI gesture inference, gesture state machine, and USB HID mouse output. Use for RT-Thread BSP/threading, STM32F407 USB OTG FS HID, BLE UART/SPI packet protocols, sensor windows, NanoEdge AI static library integration, embedded AI data collection/replay, latency/power/reliability checks, and project-specific architecture decisions.
---

# STM32F407 RT-Thread Gesture HID

## Core Stance

Treat the system as two firmware targets:

- **Glove firmware**: sensors -> preprocessing -> BLE notification.
- **Relay firmware**: BLE module -> RT-Thread pipeline -> NanoEdge AI -> gesture FSM -> USB HID mouse.

Assume STM32F407 is the wired relay MCU unless the user says otherwise. STM32F407 has no BLE radio, so require an external BLE module or coprocessor on UART/SPI for the relay. Do not recommend USB BLE dongles for the first version because USB Host and BLE stack complexity is high.

## Workflow

1. Identify the current task: architecture, BSP/config, BLE protocol, NanoEdge AI integration, HID, debugging, data collection, or validation.
2. Inspect the existing project before editing. Prefer existing RT-Thread, Keil MDK, CubeMX, SCons, or Makefile patterns.
3. Load only the relevant reference:
   - `references/architecture.md` for module boundaries, thread model, and directory layout.
   - `references/protocol.md` for glove packet format, CRC, timestamps, and parser behavior.
   - `references/nanoedge-ai.md` for model integration, ABI checks, windows, confidence, and replay.
   - `references/usb-hid.md` for HID descriptors, reports, safety release, and debug composite mode.
   - `references/validation.md` for acceptance criteria and fault diagnostics.
4. Keep firmware changes narrow. In ISR/DMA callbacks, only enqueue bytes or signal work; run parsing, inference, and USB output in threads.
5. Preserve safety behavior: on BLE timeout, USB disconnect, watchdog reset, model error, or parser desync, release all mouse buttons and return to idle.
6. Verify with at least one of: build output, static project scan, replay test, unit test, descriptor inspection, or a written validation checklist when hardware is unavailable.
7. After every project edit, stop and report the modified locations for user approval before making the next edit batch.

## User Approval Gate

After modifying any project file, report the change set and wait for the user's approval before continuing with another edit batch. Include:

- Absolute file path.
- Function, section, symbol, or approximate line number changed.
- Short reason for the change.
- Verification already performed or why verification is blocked.

Use this format:

```text
Approval needed:
- File: C:\path\to\file.c
  Location: function_or_section, around line N
  Change: concise summary
  Verification: build/test/static check result
```

Do not continue with additional code edits until the user approves, unless the user explicitly asked for fully autonomous changes in that turn. Reading files, running non-destructive checks, and explaining findings can continue without approval.

## Architecture Defaults

Prefer this relay-side RT-Thread flow:

```text
BLE UART/SPI ISR or DMA
  -> byte ringbuffer
  -> ble_rx thread
  -> packet parser
  -> sensor window
  -> ai_infer thread
  -> gesture_fsm thread
  -> hid_mouse thread
  -> USB HID report
```

Use direct IMU processing for continuous cursor movement. Use NanoEdge AI mainly for discrete gestures such as idle, left click, right click, drag hold, wheel mode, mode switch, and invalid action. Do not convert a single classification result directly into a click; require voting, confidence thresholds, hysteresis, and cooldowns.

## Required Project Knowledge

- Match NanoEdge AI library ABI to the STM32F407 toolchain: Cortex-M4, FPU setting, float ABI, endianness, and optimization expectations.
- Keep training data channel order identical to firmware inference channel order.
- Include idle and invalid/noise classes so the classifier is not forced to emit mouse actions for every sample.
- Use packet sequence and timestamp to separate BLE jitter/loss from real motion.
- For first demos, prefer HID-only USB output. During development, HID + CDC composite can be useful for diagnostics if enumeration remains stable.
- For Keil MDK + RT-Thread work, also use the `keil-mdk` skill when project files, encoding, `.uvprojx`, `.uvoptx`, or RT-Thread Keil conventions are involved.

## Useful Script

Run `scripts/check_gesture_project.py <project-root>` to scan an existing firmware tree for project-specific risk signals: protocol fields, RT-Thread objects, NanoEdge symbols, HID safety release, and common ABI/config clues. Treat the output as triage, not proof of correctness.

## Output Expectations

When answering design questions, state the recommended path and the main risks. When editing code, include the verification performed and any hardware assumptions. When hardware is unavailable, provide host-side replay or static validation steps that the user can run later on the board.
