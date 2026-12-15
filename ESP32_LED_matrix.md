# ESP32_LED_matrix

WLED v16.0.1 on a classic ESP32 DevKit (ESP32-D0WDQ6, 4 MB) driving three 8×8 WS2812B
panels side by side (24 wide × 8 tall). Controlled from the WLED app on a phone.

The rest of this repository is upstream WLED (`upstream` = github.com/wled/WLED). Local
changes are this file, `platformio_override.ini`, the usermods `presence_indicator`,
`season_greeting`, `weather_page`, `indoor_page`, `auto_return` and `wifi_keeper` (in
`usermods/`),
`tools/matrix/`, and one patch to WLED itself: `wled00/button.cpp`, behind
`WLED_DISABLE_BUTTON_FACTORY_RESET` (see Hardware and pins).

## What it shows

- **Auto** (preset 10, the boot preset): a playlist cycling through
  - **Date** (5 s): DD | MM | YY, one pair per panel: amber | magenta | cyan;
  - **Time** (5 s): HH | MM | SS: green | blue | yellow. Each page leads with its own
    colour (amber, green), so the date can't be mistaken for the time;
  - **Weather** (5 s): on the left panel an icon for the next hour's forecast (sun or
    moon, partly cloudy, cloud, fog, falling rain or snow, thunder); on the right two
    the temperature now, e.g. `-5°`, ice blue below 0, white, yellow from 10, orange
    from 20;
  - **Indoor** (6 s, *not in the loop until the DHT22 is wired*, see Indoor sensor):
    a house and the room temperature for 3 s, then a drop and the humidity, green when
    comfortable (19–23 °C, 30–60 %), blue when cold or damp, orange when warm or dry;
  - **Animation** (5 s): one of 8 non-audio 2D effects (IDs 176–183) with a random
    palette, re-rolled each round;
  - **Greeting** (~10 s): one line scrolling across all three panels in the 8 px font,
    the letters fading from one colour at the top to another at the bottom. The page
    ends when the text has scrolled through once (15 s cap).
- **Back to Auto**: when someone picks an effect or another preset in the app, the
  panels go back to the Auto cycle 10 minutes after the last change (every change
  restarts the 10 minutes). Panels switched off stay off; switching them on starts the
  10 minutes.
- **The GPIO12 button**: a short press goes back to the Auto cycle at normal brightness,
  at once. Holding it 1 s dims everything to **night mode**, which stays until the next
  short press (a reboot also ends it).
- **Presence marker**: the bottom row of the panels lights (dim white) while the radar
  sensor detects someone. It is an overlay, so it shows on top of anything (on the
  greeting it covers the tails of g, j, p, y) and never touches presets or the playlist.

Time comes from NTP, time zone CET/CEST. Until the clock has the correct time (just after
boot, or without internet) the Date and Time pages are skipped, and the greeting is a
plain "God Jul". The Weather page is skipped while there is no weather (no internet yet,
or nothing new for 3 hours), and the Indoor page while the sensor doesn't answer (none
fitted, or no good reading for 3 minutes).

### WiFi networks

Add networks in Config → WiFi Setup (up to 3; the board joins the strongest it can see,
preferring the first unless another is 10 dB stronger). The `wifi_keeper` usermod keeps a
copy of them (names and passwords) in the ESP32's NVS flash, which a file-system wipe
doesn't touch, and puts them back at boot if WLED's list is ever empty: after a factory
reset the board rejoins WiFi by itself. Removing a network in the app removes it from the
copy too. To drop the copy itself:

```bash
python3 tools/matrix/wled_serial.py '{"WiFiKeeper":{"forget":true}}'
```

Only a full flash erase (`esptool erase_flash`) clears it for good.

### Weather

From [Open-Meteo](https://open-meteo.com) (free, no key), every 15 minutes, over plain
HTTP (public data; TLS would cost ~40 KB of the heap WLED needs). The download runs in its
own task, so the clock never stalls on the network. The location is, in order: the
usermod's own setting, WLED's latitude/longitude (Config → Time & Macros, the same one
sunrise/sunset presets use), or Trondheim.

```bash
cd tools/matrix
python3 wled_serial.py '{"Weather":{"code":71,"temp":-12}}'   # preview: snow, -12
python3 wled_serial.py '{"Weather":{"code":-1}}'              # back to the real weather
python3 wled_serial.py '{"Weather":{"lat":63.43,"lon":10.40}}' # set the location (saved)
```

Codes are WMO weather codes as Open-Meteo uses them; `"day":0` previews the night icons.
The pixel art is text in `usermods/weather_page/weather_art.h`; after editing it, check it
with `python3 usermods/weather_page/preview_art.py`.

### Indoor sensor

A DHT22 / AM2302 on GPIO26, read by the `indoor_page` usermod every 30 s. Its readings
show in the app's Info page under **Indoor**, along with "no sensor answering on GPIO26"
until one is connected. WLED's own `DHT` usermod isn't used: it doesn't reserve its pin,
gives up for good after 10 minutes without a reading (so a sensor plugged in later goes
unseen until a reboot), and keeps its values to itself.

The page is built but **not in the Auto loop** yet. Once the sensor is wired and Info
shows a reading, set `INDOOR_IN_LOOP = True` in `tools/matrix/setup_presets.py` and run
it again: the page then follows Weather, indoors right after outdoors.

```bash
cd tools/matrix
python3 wled_serial.py '{"ps":16}'                          # show the page by hand
python3 wled_serial.py '{"Indoor":{"temp":21.5,"hum":38}}'  # preview without a sensor
python3 wled_serial.py '{"Indoor":{"preview":false}}'       # back to the sensor
```

The icons and the percent sign are in `usermods/indoor_page/indoor_art.h` (digits are the
weather page's); check them with `python3 usermods/indoor_page/preview_art.py`.

### The greeting calendar

First match wins (`usermods/season_greeting/greeting_calendar.h`):

| Dates | Text | Colours (top → bottom) |
|-------|------|------------------------|
| no correct time | God Jul | white → red |
| 26–31 Dec | Happy new year | white → gold |
| 1 Nov – 25 Dec | God Jul 2026 | white → red |
| January | Happy new year 2027 | white → gold |
| Palm Sunday – Easter Monday | Happy Easter 2027! | yellow → orange |
| 17 May | Gratulerer med dagen! | red → blue |
| 25–31 Oct | Happy Halloween! | orange → purple |
| February | God vinter 2027! | white → ice blue |
| March – May | Happy spring 2027! | yellow → green |
| June – August | God sommer 2027! | yellow → orange-red |
| September – October | Happy autumn 2027! | amber → red |

The year comes from the clock. The fonts are ASCII only, hence English where the
Norwegian word needs å or ø. Check the rules on the PC after changing them:

```bash
cd usermods/season_greeting
g++ -std=c++17 -Wall -o /tmp/greeting_test test_calendar.cpp && /tmp/greeting_test
```

Preview another date on the panels (not saved; a reboot clears it):

```bash
cd tools/matrix
python3 wled_serial.py '{"Greeting":{"date":"0517"}}'   # as on 17 May
python3 wled_serial.py '{"Greeting":{"notime":true}}'   # as without internet
python3 wled_serial.py '{"Greeting":{"date":"","notime":false}}'   # back to today
```

The scroll can't be timed to exactly 10 s. The text only moves on a frame (~23 ms), so each
pixel lasts a whole number of frames, and the usermod picks the count that comes closest:
every greeting above takes 8.8–11.4 s. The Info page shows the last pass, e.g.
`God Jul 2026 | pass 10.7 s, page 10.7 s, 5 frames/px`.

## Hardware and pins

A one-page manual of the pins and buttons is in [PINS_AND_BUTTONS.md](PINS_AND_BUTTONS.md).

| GPIO | Use |
|------|-----|
| 13 | WS2812B data in, panel 0 (left) → 1 → 2 |
| 27 | Radar presence sensor OUT (3.3 V high = present). Wire it **directly**: a divider drops the high level below the ESP32's 2.5 V threshold and the input flickers. |
| 12 | Button to go back to the Auto cycle, wired to GND. Read by the `auto_return` usermod, **not** set up as a WLED button: leave it out of LED Preferences → Buttons. **Strapping pin**: never pull it to 3.3 V, or the board won't boot while it's held. |
| 0 | BOOT button = WLED button #0. Hold 5 s or longer opens the WiFi AP. Stock WLED **factory-resets** on a 10 s hold; this build doesn't (`WLED_DISABLE_BUTTON_FACTORY_RESET`): on 14 Dec the GPIO12 button sat in slot #0 and holding it erased every setting and preset. A deliberate factory reset is still in Settings → Security & Updates. |
| 14, 15, 32 | Kept free: the audioreactive usermod claims them (I2S mic SCK/WS/SD) at boot, even while disabled. |
| 26 | DHT22 / AM2302 data (`indoor_page` usermod). Power the sensor from **3V3**, not 5 V: its pull-up resistor ties the data line to its own supply. A bare 4-leg sensor needs 10 kΩ from data to VCC; the modules have it. |

All panels: 1st LED bottom-left, vertical columns, not serpentine. X offsets 0 / 8 / 16.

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
  - Buttons: only #0, GPIO 0 (the BOOT button, WLED's default). Not GPIO12.
- **2D Configuration**: 3 panels, each 8×8, Bottom + Left, Vertical, no serpentine,
  X 0 / 8 / 16, Y 0.
  - The first build stacked the panels (X 0, Y 0 / 8 / 16). With that setting the date and
    time still read correctly side by side, because each panel only draws its own two
    digits, but anything spanning panels (the greeting, the animations) breaks.
- **Time & Macros**:
  - NTP on, time zone CET/CEST.
- **Usermods → Presence**: enabled, pin 27.
- **Usermods → AutoReturn**: enabled, preset 10, minutes 10 (the defaults).
- **Usermods → Weather**: enabled, preset 15, lat/lon 0 = WLED's location or Trondheim
  (the defaults).
- **Usermods → Indoor**: enabled, pin 26, preset 16 (the defaults).
- **Usermods → Greeting**: enabled, greeting-preset 14, date-preset 11, time-preset 12
  (the defaults).

## Recreating the presets

Presets live in the board's file system, not in this repo. After an erase, or on a new
board, make the settings above, then run:

```bash
cd tools/matrix && python3 setup_presets.py
```

It reads the matrix size from the board and lays the pages out along its long side.

`tools/matrix/wled_serial.py` sends any WLED JSON state command over USB serial. It holds
DTR and RTS high, so opening the port doesn't reset the board. That is handy when the PC
isn't on the board's WiFi. Don't poll it more than every few seconds while watching the
panels: each status reply holds WLED's loop up for ~170 ms and visibly slows the effects.
