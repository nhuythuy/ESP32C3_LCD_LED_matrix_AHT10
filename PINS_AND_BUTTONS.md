# LED matrix clock: pins and buttons

A short manual. The full project notes are in [ESP32_LED_matrix.md](ESP32_LED_matrix.md).

## Wiring (ESP32 DevKit)

| GPIO | Connected to | Notes |
|------|--------------|-------|
| 13 | WS2812B panel data in | Panels sit side by side: panel 0 on the left → 1 → 2 (24×8). |
| 27 | Radar sensor OUT | Wire it directly, without a divider. High (3.3 V) means someone is present. |
| 12 | Loop button, other leg to **GND** | Uses the internal pull-up. **Never connect it to 3.3 V**: GPIO12 is a strapping pin, and the board won't boot if it's pulled high. Leave it out of WLED's button settings. |
| 0 | BOOT button on the board | WLED button #0. |
| 14 / 15 / 32 | Reserved for an I2S microphone (INMP441 or MS3625) | SCK / WS / SD. Wire the mic's VDD to 3V3 and its GND and L/R to GND. Don't use these pins for anything else. |
| 26 | DHT22 / AM2302 OUT | Indoor temperature and humidity. Power the sensor from **3V3**, not 5 V. Mount it 10–20 cm from the board and panels, which warm it. |
| 21 / 22 | Free | Kept for I2C (SDA / SCL). |
| 5V / GND | Panels and radar power | All of it comes from one PC USB port. |

Power limits:

- WLED's current limit is **450 mA** and brightness is 90.
- Don't raise the limit while the panels run from USB.
- Don't set the limit below about 320 mA, or the panels go dark.

## Loop button (GPIO12)

| Press | Result |
|-------|--------|
| Short press | Returns to the clock loop (Date → Time → Weather → Animation → Greeting) at normal brightness. This also switches the panels back on. |
| Hold 1 s | **Night mode**: brightness 40, and it stays dim on every page. A short press ends it. So does a restart. |

## BOOT button (GPIO0, on the board)

| Press | Result |
|-------|--------|
| Short press (or double) | Panels on / off. |
| Hold 0.6 s | Random colour (not useful on the clock pages). |
| Hold 5 s, then release | Opens the setup WiFi **WLED-AP** (default password `wled1234`). Join it and browse to 4.3.2.1. |

Holding the BOOT button longer does **not** factory-reset this build. To reset on purpose, use
Settings → Security & Updates.

## What happens on its own

- **Back to the loop**: if someone picks a pattern in the WLED app, the clock returns to
  the loop 10 minutes after the last change.
  - If the panels were switched off, they stay off. When they're switched on again, the
    10 minutes start over.
- **Saved WiFi networks**: the board keeps its own copy of every WiFi network you add.
  - If the settings are ever wiped, the networks come back at the next start.
  - To clear the copy, send `{"WiFiKeeper":{"forget":true}}`.
- **No WiFi**: the board opens WLED-AP by itself so you can set it up.
