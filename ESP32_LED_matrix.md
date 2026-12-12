# ESP32_LED_matrix

WLED v16.0.1 on a classic ESP32 DevKit (ESP32-D0WDQ6, 4 MB) driving three stacked 8×8
WS2812B panels (8 wide × 24 tall). Controlled from the WLED app on a phone.

The rest of this repository is upstream WLED (`upstream` = github.com/wled/WLED). Local
changes are this file, `platformio_override.ini`, `usermods/presence_indicator/` and
`tools/matrix/`.

## What it shows

- **Auto** (preset 10, the boot preset): a playlist cycling every 5 s through
  - **Date**: DD / MM / YY, one pair per panel, amber;
  - **Time**: HH / MM / SS, green;
  - **Animation**: one of 8 non-audio 2D effects (IDs 176–183) with a random palette,
    re-rolled each round.
- **Presence marker**: the bottom row of every panel lights (dim white) while the radar
  sensor detects someone. It is an overlay, so it shows on top of anything and never
  touches presets or the playlist.

Time comes from NTP, time zone CET/CEST.

## Hardware and pins

| GPIO | Use |
|------|-----|
| 13 | WS2812B data in, panel 0 (top) → 1 → 2 |
| 27 | Radar presence sensor OUT (3.3 V high = present). Wire it **directly**: a divider drops the high level below the ESP32's 2.5 V threshold and the input flickers. |
| 12 | Button to restore the Auto cycle (button #1, wired to GND). **Strapping pin**: never pull it to 3.3 V, or the board won't boot while it's held. |
| 0 | BOOT button = WLED button #0. Hold 5 s opens the WiFi AP, hold 10 s **factory-resets** WLED. |
| 14, 15, 32 | Kept free: the audioreactive usermod claims them (I2S mic SCK/WS/SD) at boot, even while disabled. |

All panels: 1st LED bottom-left, vertical columns, not serpentine. Y offsets 0 / 8 / 16.

### Power

The panels and the sensor run off the ESP32 board's 5 V pin, i.e. one PC USB port
(500 mA for USB 2.0). WLED's current limit is **450 mA**. WLED reserves 120 mA for the ESP32
and counts 1 mA per LED of standby current (192 mA), which leaves about 138 mA for lit
pixels.

- Don't set the limit below 120 + LED count. WLED then forces brightness to minimum and the
  panels look dark.
- Don't raise the limit or turn it off while the panels run off USB.
- Brightness 90 keeps the busiest clock digits under the limit. Above that, the limiter
  dims the whole display a little each time the seconds change.

## Build and flash

```bash
pio run -e esp32dev_matrix               # build
pio run -e esp32dev_matrix -t upload     # flash (settings and presets are kept)
```

`platformio_override.ini` gives the build a private PlatformIO core
(`~/.platformio-wled`). WLED uses Tasmota's fork of the espressif32 platform. Installed into
the shared `~/.platformio`, it outranks and overwrites the stock platform the other ESP32
projects use. The override also sets the first-boot defaults (GPIO13, 64 LEDs, 250 mA).
Those only apply after a full flash erase; the settings below then have to be made again.

## Settings made in the app (stored on the board)

- **LED Preferences**:
  - Length 192.
  - Maximum PSU Current 450 mA.
  - mA/LED 55.
  - Button #1: GPIO 12, type Pushbutton, internal pull-up on.
- **2D Configuration**: 3 panels, each 8×8, Bottom + Left, Vertical, no serpentine, X 0,
  Y 0 / 8 / 16.
- **Time & Macros**:
  - NTP on, time zone CET/CEST.
  - Button 1 short / long / double press → preset "Auto".
- **Usermods → Presence**: enabled, pin 27.

## Recreating the presets

Presets live in the board's file system, not in this repo. After an erase, or on a new
board, make the settings above, then run:

```bash
cd tools/matrix && python3 setup_presets.py
```

`tools/matrix/wled_serial.py` sends any WLED JSON state command over USB serial. It holds
DTR and RTS high, so opening the port doesn't reset the board. That is handy when the PC
isn't on the board's WiFi.
