# ESP32-C3 BMI270 IMU Test

This is a standalone test program for the Bosch BMI270 module used by the glove side.

Default wiring:

```text
BMI270 3.3V -> ESP32-C3 3.3V
BMI270 GND  -> ESP32-C3 GND
BMI270 SCL  -> ESP32-C3 GPIO4
BMI270 SDA  -> ESP32-C3 GPIO5
BMI270 INT  -> not connected
BMI270 GND2 -> optional GND
```

Serial output baud rate: `115200`.

Expected boot log:

```text
I2C device found at 0x68
BMI270 ready: addr=0x68 chip_id=0x24 ...
CSV: ms,ax_g,ay_g,az_g,gx_dps,gy_dps,gz_dps
```

When the module is still, one accelerometer axis should be close to `+1 g` or `-1 g`,
depending on its orientation. When the module is rotated, gyro values should briefly
move away from zero.
