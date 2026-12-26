# LED matrix clock (ESP32-C3): pins and buttons

A short manual. The full project notes are in
[ESP32C3_LCD_LED_matrix_AHT10.md](ESP32C3_LCD_LED_matrix_AHT10.md).

## Wiring (ESP32-C3 board with the 0.42" OLED)

![Wiring of the board, panels, AHT10, presence sensor and loop button](WIRING.svg)

| GPIO | Connected to | Notes |
|------|--------------|-------|
| 10 | WS2812B panel data in | Panels side by side, panel 0 on the left: four (32×8) or three (24×8). Three needs `{"Matrix":{"panels":3}}` once. |
| 5 | I2C SDA: OLED (on the board) + AHT10 SDA | The AHT10 shares the OLED's bus. |
| 6 | I2C SCL: OLED (on the board) + AHT10 SCL | |
| 9 | BOOT button on the board | WLED button #0. |
| 4 | Presence sensor OUT (if fitted): radar or SR602 PIR | Directly, no divider. Lights the four corners green while someone is there, and 30 s after. Sensor VCC → 5V. |
| 3 | Loop button (if fitted) → GND | Then `{"AutoReturn":{"pin":3}}` once. |
| 8 | The board's own LED | Unused. |
| 3V3 / GND | AHT10 VIN / GND | Mount the sensor away from the board and panels, which warm it. |
| 5V / GND | Panels' power (and the radar's) | All of it comes from one PC USB port. |

Free: GPIO0, 1, 7, 20, 21. Never use GPIO12–17: those are the flash pins.

Power: the panels run at **brightness 20** with WLED's current limit at **400 mA**.

- Don't set the limit below about 380 mA (320 mA with three panels), or the panels go dark.
- Don't raise either much while the panels run from USB.

## BOOT button (GPIO9, on the board)

| Press | Result |
|-------|--------|
| Short press (or double) | Panels on / off. |
| Hold 0.6 s | Random colour (not useful on the clock pages). |
| Hold 5 s, then release | Opens the setup WiFi **WLED-AP** (default password `wled1234`). Join it and browse to 4.3.2.1. |

Holding the BOOT button longer does **not** factory-reset this build. To reset on purpose, use
Settings → Security & Updates.

## Loop button (GPIO3, if fitted)

A short press goes back to the Auto cycle at normal brightness; holding it 1 s dims
everything to night mode until the next short press. Without the button, night mode is a
JSON command: `python3 tools/matrix/wled_serial.py '{"AutoReturn":{"night":true}}'`
(`false` ends it).

## What happens on its own

- **Back to the loop**: if someone picks a pattern in the WLED app, the clock returns to
  the loop 10 minutes after the last change.
  - If the panels were switched off, they stay off. When they're switched on again, the
    10 minutes start over.
- **Built-in WiFi networks**: the firmware carries a list of known networks (see the
  project notes), so a new board joins one of them with no setup.
- **Saved WiFi networks**: the board keeps its own copy of every WiFi network you add.
  - If the settings are ever wiped, the networks come back at the next start.
  - To clear the copy, send `{"WiFiKeeper":{"forget":true}}`.
- **No WiFi**: the board opens WLED-AP by itself so you can set it up. The OLED shows it.
