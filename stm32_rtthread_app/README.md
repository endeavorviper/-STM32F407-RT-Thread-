# STM32 RT-Thread Application Snapshot

This directory is a lightweight snapshot of the application-layer files from:

```text
D:\RT-ThreadStudio\workspace\mouse\applications
```

It is kept in this repository so the GitHub project contains the current relay-side application logic without committing the full RT-Thread Studio workspace, generated build output, or vendor libraries.

## Contents

```text
applications/
  main.c / main.h-level includes
  mouse_packet.c/.h
  pressure_gesture.c/.h
  usb_hid_mouse.c/.h
  board_indicators.c/.h
  nanoedge/NanoEdgeAI.h
```

`nanoedge/NanoEdgeAI.h` records the generated NanoEdge interface and signal shape. The generated static library is intentionally not stored here; rebuild or export it from NanoEdge Studio when setting up a fresh RT-Thread Studio workspace.

## Current Build Note

The working RT-Thread Studio project still lives in:

```text
D:\RT-ThreadStudio\workspace\mouse
```

Known-good STM32 build command:

```powershell
$gcc='D:\RT-ThreadStudio\repo\Extract\ToolChain_Support_Packages\ARM\GNU_Tools_for_ARM_Embedded_Processors\5.4.1\bin'
$make='D:\RT-ThreadStudio\platform\env_released\env\tools\BuildTools\2.12-20190422-1053\bin'
$env:PATH="$gcc;$make;$env:PATH"
cd D:\RT-ThreadStudio\workspace\mouse\Debug
make -j20 all
```

The latest local build produced:

```text
D:\RT-ThreadStudio\workspace\mouse\Debug\rtthread.bin
```

## Runtime Logs

STM32 application logs are printed through USART1 and can be shown by the ESP receiver monitor after flashing the current receiver firmware. Example prefix:

```text
uart_bridge: stm32: imu_mouse state=horizontal
uart_bridge: stm32: imu_mouse neai_observe class=move_horizontal conf=997 current_mode=horizontal
```
