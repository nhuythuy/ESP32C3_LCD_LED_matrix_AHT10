# LED matrix clock (ESP32-C3): pins and buttons

A short manual. The full project notes are in
[ESP32C3_LCD_LED_matrix_AHT10.md](ESP32C3_LCD_LED_matrix_AHT10.md).

## Wiring (ESP32-C3 board with the 0.42" OLED)

| GPIO | Connected to | Notes |
|------|--------------|-------|
| 10 | WS2812B panel data in | Four panels side by side: panel 0 on the left → 1 → 2 → 3 (32×8). |
| 5 | I2C SDA: OLED (on the board) + AHT10 SDA | The AHT10 shares the OLED's bus. |
| 6 | I2C SCL: OLED (on the board) + AHT10 SCL | |
| 9 | BOOT button on the board | WLED button #0. |
| 8 | The board's own LED | Unused. |
| 3V3 / GND | AHT10 VIN / GND | Mount the sensor away from the board and panels, which warm it. |
| 5V / GND | Panels' power | All of it comes from one PC USB port. |

Free: GPIO0, 1, 3, 4, 7, 20, 21. GPIO3 is the one to use if the loop button comes back
(pin → button → GND). Never use GPIO12–17: those are the flash pins.

Power: the panels run at **brightness 20** with WLED's current limit at **400 mA**.

- Don't set the limit below about 380 mA, or the panels go dark.
- Don't raise either much while the panels run from USB.

## BOOT button (GPIO9, on the board)

| Press | Result |
|-------|--------|
| Short press (or double) | Panels on / off. |
| Hold 0.6 s | Random colour (not useful on the clock pages). |
| Hold 5 s, then release | Opens the setup WiFi **WLED-AP** (default password `wled1234`). Join it and browse to 4.3.2.1. |

Holding the BOOT button longer does **not** factory-reset this build. To reset on purpose, use
Settings → Security & Updates.

There is no loop button on this board yet. Night mode is a JSON command for now:
`python3 tools/matrix/wled_serial.py '{"AutoReturn":{"night":true}}'` (`false` ends it).

## What happens on its own

- **Back to the loop**: if someone picks a pattern in the WLED app, the clock returns to
  the loop 10 minutes after the last change.
  - If the panels were switched off, they stay off. When they're switched on again, the
    10 minutes start over.
- **Saved WiFi networks**: the board keeps its own copy of every WiFi network you add.
  - If the settings are ever wiped, the networks come back at the next start.
  - To clear the copy, send `{"WiFiKeeper":{"forget":true}}`.
- **No WiFi**: the board opens WLED-AP by itself so you can set it up. The OLED shows it.
