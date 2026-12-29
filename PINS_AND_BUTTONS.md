# LED matrix clock (ESP32-C3): pins and buttons

A short manual. The full project notes are in
[ESP32C3_LCD_LED_matrix_AHT10.md](ESP32C3_LCD_LED_matrix_AHT10.md).

## Wiring (ESP32-C3 board with the 0.42" OLED)

![Wiring of the board, panels, AHT10, presence sensor and buttons](docs/WIRING.svg)

| GPIO | Connected to | Notes |
|------|--------------|-------|
| 10 | WS2812B panel data in | Panels side by side, panel 0 on the left: four (32×8) or three (24×8). Three needs `{"Matrix":{"panels":3}}` once. |
| 5 | I2C SDA: OLED (on the board) + AHT10 SDA | The AHT10 shares the OLED's bus. |
| 6 | I2C SCL: OLED (on the board) + AHT10 SCL | |
| 9 | BOOT button on the board; an external one in parallel (if fitted): GPIO9 → button → GND | WLED button #0. Never hold it while the board powers up or resets (strapping pin). |
| 4 | Presence sensor OUT (if fitted): radar or SR602 PIR | Directly, no divider. Lights the four corners green while someone is there, and 30 s after. Sensor VCC → 5V. |
| 3 | Loop button (if fitted) → GND | Then `{"AutoReturn":{"pin":3}}` once. |
| 8 | The board's own LED | Unused. |
| 3V3 / GND | AHT10 VIN / GND | Mount the sensor away from the board and panels, which warm it. |
| 5V / GND | Panels' power (and the radar's) | All of it comes from one PC USB port. |

Free: GPIO0, 1, 7, 20, 21. Never use GPIO12–17: those are the flash pins.

Power: the panels run at **brightness 8** with WLED's current limit at **400 mA**.

- Don't set the limit below about 380 mA (320 mA with three panels), or the panels go dark.
- Don't raise either much while the panels run from USB.

## BOOT button (GPIO9, on the board)

While the little OLED is dark (5 minutes after it was last woken), the first press only
wakes it for another 5 minutes, however long it's held. Nothing else happens. While it's lit:

| Press | Result |
|-------|--------|
| Short press (or double) | Panels on / off. Also keeps the OLED lit another 5 minutes. |
| Hold 0.6 s | Random colour (not useful on the clock pages). |
| Hold 5 s, then release | Opens the setup WiFi **WLED-AP** (default password `wled1234`). Join it and browse to 4.3.2.1. |

Holding the BOOT button longer does **not** factory-reset this build. To reset on purpose, use
Settings → Security & Updates.

**An external BOOT button** (say, on the case) is wired in parallel with the one on the board:
one terminal to **GPIO9**, the other to **GND**. No resistor is needed, because the pin already
has a pull-up. It then does exactly what the board's button does.

Don't hold either one while the board powers up or resets. GPIO9 is a strapping pin: held low
at that moment, it starts the chip's flashing mode instead of the clock. Release it, and
press the board's reset, or unplug and replug it.

## Loop button (GPIO3, if fitted)

Wire a push button from **GPIO3** to **GND**, then send `{"AutoReturn":{"pin":3}}` once (it's
saved). The pin's own pull-up is enough on short wires. On a long cable, add a 10 kΩ resistor
from GPIO3 to 3V3, so that interference can't register as a press.

A short press goes back to the Auto cycle at normal brightness; holding it 1 s dims
everything to night mode until the next short press. Without the button, night mode is a
JSON command: `python3 tools/matrix/wled_serial.py '{"AutoReturn":{"night":true}}'`
(`false` ends it). Between 22:00 and 7:00 the panels are dimmed anyway, and a short press
doesn't change that.

## What happens on its own

- **Back to the loop**: if someone picks a pattern in the WLED app, the clock returns to
  the loop 10 minutes after the last change.
  - If the panels were switched off, they stay off. When they're switched on again, the
    10 minutes start over.
- **Dimmed at night**: from 22:00 to 7:00 every page is shown at brightness 2 instead of 8,
  except the New Year countdown and fireworks, which run at 20. The hours and the brightness are in
  Config → Usermods → AutoReturn.
- **MQTT reports**: temperature, humidity and human_detected go to the HiveMQ broker every
  5 minutes, and at once when someone comes or leaves. Topic: `nodes/<MAC address>/data`.
- **Built-in WiFi networks**: the firmware carries a list of known networks (see the
  project notes), so a new board joins one of them with no setup.
- **Saved WiFi networks**: the board keeps its own copy of every WiFi network you add.
  - If the settings are ever wiped, the networks come back at the next start.
  - To clear the copy, send `{"WiFiKeeper":{"forget":true}}`.
- **No WiFi**: the board opens WLED-AP by itself so you can set it up. The OLED lights up
  by itself and shows it.
