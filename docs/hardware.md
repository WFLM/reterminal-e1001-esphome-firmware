# reTerminal E1001 hardware

The package `packages/e1001.yaml` configures all of this; the table is for
reference and for adapting the config.

| Function | Pin | Notes |
|----------|-----|-------|
| SPI clock | GPIO7 | e-paper bus |
| SPI MOSI | GPIO9 | e-paper bus |
| E-paper CS | GPIO10 | |
| E-paper DC | GPIO11 | data/command |
| E-paper reset | GPIO12 | |
| E-paper busy | GPIO13 | inverted (high = idle) |
| Green button | GPIO3 | input pull-up, inverted; full refresh. A strapping pin: ESPHome prints a harmless warning about it |
| Right button | GPIO4 | input pull-up, inverted; next page |
| Left button | GPIO5 | input pull-up, inverted; previous page |
| Battery voltage | GPIO1 | ADC, 12 dB attenuation, behind a 1:2 divider (the reading is multiplied by 2) |
| Battery measurement enable | GPIO21 | switched on for ~100 ms around each measurement |
| Buzzer | GPIO45 | MLT-8530, a passive magnetic buzzer (resonance 2.7 kHz, rated at least 80 dB at 10 cm); driven by LEDC at 2.7 kHz. A strapping pin, so the warning is silenced |
| Green LED | GPIO6 | inverted; on the edge of the back, between the power switch and the USB-C port. The red charge LED is not controlled by the firmware |
| I2C SDA | GPIO19 | SHT4x temperature and humidity sensor; also on the expansion header |
| I2C SCL | GPIO20 | same bus |
| Serial log | UART0 | the USB-C port, through a USB-to-UART chip |

ESPHome warns that GPIO19 and GPIO20 belong to the USB-Serial-JTAG interface. The
E1001 does not use that interface, so the warning is harmless.

Board: ESP32-S3 (`esp32-s3-devkitc-1`, Arduino framework) with octal PSRAM at
80 MHz. The two 800×480 frames (the current one and the one on the panel, 96 KB
each) live in PSRAM.

Panel: 7.5" 800×480 e-paper with a UC8179 controller, used in 4-gray mode
for full refreshes, black/white for partial refreshes of values, and 4-gray
for partial refreshes of images (see [Gray window waveform](#gray-window-waveform)).

## Battery level

The battery is measured once a minute (second 55, just before the display
update) and at boot. The voltage maps to a percentage through this curve,
clamped to 0–100 %:

| Voltage | 3.27 | 3.30 | 3.41 | 3.49 | 3.58 | 3.68 | 3.75 | 3.80 | 3.85 | 3.91 | 3.96 | 4.07 |
|---------|------|------|------|------|------|------|------|------|------|------|------|------|
| Percent | 0 | 5 | 10 | 20 | 30 | 40 | 50 | 60 | 70 | 80 | 90 | 100 |

At 1 % or less the display switches to the dead-battery screen; it leaves
that screen at 3 % or more.

## Gray window waveform

A changed image is refreshed in 4 grays inside its window only. The
controller's built-in (OTP) 4-gray waveform can do that, but it swings VCOM,
the electrode shared by all pixels, so every such refresh leaves a light gray
haze over the whole screen, more with each one.

The firmware therefore loads its own waveform from registers
(`components/reterminal_e1001/gray_lut.h`):

- VCOM stays at its DC level (`0x82` = `0x1C`) in every phase, so pixels
  outside the window are not disturbed.
- Each pixel goes through the same phases; only the levels differ by target:
  1. a shake: towards black, then towards white, 10 frames each, 3 times;
  2. a drive towards black, sized per target (see below);
  3. a drive to white, 30 frames;
  4. a push towards black: 5 frames for light gray, 9 for dark gray, 20 for
     black, and 1 for white, so that it matches the white of a full refresh.
- Every pixel gets as many frames towards black as towards white (60 each).
  Without this balance a residual charge builds up and later shows as
  speckle, even after full refreshes.

The table is original work for this project. It was tuned on the device by
drawing the four gray levels side by side with the same bands drawn by a full
OTP refresh, until they matched. One window takes about 3 s.

Known limit: the gray levels in a window may show a slight speckle that a full
refresh does not have. The next full refresh removes it. Shorter or pulsed
pushes and lower drive voltages made it worse or did not help.
