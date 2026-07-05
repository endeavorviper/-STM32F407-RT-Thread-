# USB HID Reference

## Report Shape

Use standard relative mouse reports for broad OS compatibility:

```c
typedef struct
{
    uint8_t buttons;
    int8_t  x;
    int8_t  y;
    int8_t  wheel;
} hid_mouse_report_t;
```

Clamp `x`, `y`, and `wheel` to the descriptor's signed range. Send no more often than the chosen USB/report cadence needs.

## Button Bits

Use stable bit definitions:

```c
#define HID_MOUSE_LEFT   0x01u
#define HID_MOUSE_RIGHT  0x02u
#define HID_MOUSE_MIDDLE 0x04u
```

The gesture FSM should own button state. The HID layer should expose `move`, `set_buttons`, `click`, and `release_all` style operations without deciding gestures.

## Safety Behavior

Always send a release-all report when:

- BLE disconnects or times out.
- Parser reports repeated invalid packets.
- AI inference fails or confidence remains unsafe.
- USB resumes from suspend.
- Firmware is entering reset if there is a clean shutdown path.
- Mode changes out of drag/hold.

On startup, initialize button state to released before sending movement.

## Development vs Demo USB

Development:

- HID + CDC composite can simplify logs and raw data capture.
- Watch for Windows enumeration/cache issues after descriptor changes.

Demo/release:

- Prefer HID-only for a clean driverless mouse experience.
- Keep diagnostics available through RT-Thread shell over UART if possible.

## Descriptor Checks

Inspect or test:

- VID/PID/product strings are project-appropriate.
- HID report descriptor matches the C report struct.
- Endpoint max packet size is enough for report size.
- USB OTG FS device clock and interrupt priorities are configured.
- Suspend/resume does not leave buttons pressed.

RT-Thread's USB stack or CherryUSB templates may provide HID mouse examples. Use the template that matches the repository's RT-Thread version rather than mixing stacks casually.
