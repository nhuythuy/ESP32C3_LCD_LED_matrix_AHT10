# ESP32C3_LCD_LED_matrix_AHT10

WLED v16.0.1 on an ESP32-C3 board with a 0.42" 72×40 OLED, driving 8×8 WS2812B panels side
by side, with an AHT10 temperature/humidity sensor. Controlled from the WLED app on a phone,
or over USB serial.

One firmware runs two boards (see [Two boards, one firmware](#two-boards-one-firmware)):
the first with four panels (32×8), and the classic ESP32_LED_matrix's three panels (24×8)
with its radar, once its ESP32 is replaced by a C3.

It is a copy of [ESP32_LED_matrix](../ESP32_LED_matrix) (classic ESP32, three panels, made
2026-12-23 from its `indoor-page` branch), adapted to this board. The rest of this
repository is upstream WLED (`upstream` = github.com/wled/WLED). Local changes are this
file, `PINS_AND_BUTTONS.md`, `platformio_override.ini`, the usermods `season_greeting`,
`weather_page`, `indoor_page`, `clock_page`, `moon_page`, `new_year`, `auto_return`,
`wifi_keeper`, `oled_status`, `matrix_layout`, `mqtt_report`, `presence_indicator` in `usermods/`, `tools/matrix/`, and one patch to
WLED itself: `wled00/button.cpp`, behind `WLED_DISABLE_BUTTON_FACTORY_RESET`.

The copy has its own GitHub repo as `origin` (github.com/nhuythuy/ESP32C3_LCD_LED_matrix_AHT10),
so nothing can be pushed into ESP32_LED_matrix's repo by mistake.

## What it shows

### On the LED matrix

- **Auto** (preset 10, the boot preset): a playlist cycling through
  - **Date** (5 s): DD | MM | YY: amber | magenta | cyan;
  - **Time** (5 s): HH | MM | SS: green | blue | yellow. Each page leads with its own
    colour (amber, green), so the date can't be mistaken for the time. Both are drawn in
    the weather page's 4×7 digits, standing still: see [Date and time](#date-and-time);
  - **Weather** (5 s): on the left panel an icon for the next hour's forecast (sun or
    moon, partly cloudy, cloud, fog, falling rain or snow, thunder); right of it the
    temperature now, e.g. `-5°`, ice blue below 0, white, yellow from 10, orange from 20
    (the `°` always pink: see the note below the list);
  - **Moon** (5 s): tonight's moon, 8×8, and how much of it is lit, e.g. `97%`: see
    [Moon](#moon);
  - **Indoor** (5 s): the AHT10's temperature and humidity side by side, e.g. `22°  45%`,
    each field its own colour: temperature orange, humidity blue (units pink);
  - **Animation** (5 s): one of 8 non-audio 2D effects (IDs 176–183) with a random
    palette, re-rolled each round;
  - **Fireworks** (10 s): rockets bursting into sparks, the same as after midnight on New
    Year's Eve (see [New Year countdown](#new-year-countdown));
  - **Greeting** (~10 s): one line scrolling across all four panels in the 8 px font,
    the letters fading from one colour at the top to another at the bottom. The page
    ends when the text has scrolled through once (15 s cap).
- **Units in their own colour**: every `°` and `%` on the panels is magenta-pink
  (`wx::UNIT_COLOR` in `usermods/weather_page/weather_art.h`), whatever colour its number
  has, so the value and its unit read apart. No value uses that hue.
- **New Year**: on 31 December at 23:59:50 a 10-second countdown in big digits, then a
  minute of fireworks with the new year over them, then back to Auto: see
  [New Year countdown](#new-year-countdown).
- **Back to Auto**: when someone picks an effect or another preset in the app, the
  panels go back to the Auto cycle 10 minutes after the last change (every change
  restarts the 10 minutes). Panels switched off stay off; switching them on starts the
  10 minutes.
- **Presence**: on a board with a presence sensor (a radar or an SR602 PIR), the four
  corner LEDs light green while someone is there and 30 s after, on top of any page: see
  [Presence sensor](#presence-sensor). Without a sensor, nothing.

Time comes from NTP, time zone CET/CEST (both set by the build). Until the clock has the
correct time (just after boot, or without internet) the Date, Time and Moon pages are skipped,
and the greeting is a plain "God Jul". The Weather page is skipped while there is no
weather (no internet yet, or nothing new for 3 hours), and the Indoor page while the
sensor doesn't answer (not found, or no good reading for 3 minutes).

### On the OLED

The `oled_status` usermod shows three pages, 5 s each:

- **Clock**: the date, a big HH:MM and the seconds; "WiFi…" or "Syncing NTP…" until the
  clock has the correct time.
- **Indoor**: the AHT10's temperature (one decimal) and humidity; a blinking `N/A` while no
  sensor answers.
- **WiFi**: the network name and the board's IP address. While WLED's setup access point
  is up it shows **Setup AP / WLED-AP / 4.3.2.1** instead.

**Screen time.** The OLED goes dark 5 minutes after it was last woken. This is mostly to
keep a clock shown all day from burning into the OLED; the current it saves is only ~1 % of
the board's. It wakes for another 5 minutes:
- at every start;
- on a **BOOT** press. While the screen is dark, that press only wakes it: it doesn't also
  switch the panels off, even when held. While the screen is lit, presses work as always
  (see `PINS_AND_BUTTONS.md`) and restart the 5 minutes;
- by itself while there's no WiFi or the setup AP is up. It stays lit all that time and for
  5 minutes after, because that's when the network name and 4.3.2.1 are needed.

Info shows the state under **OLED**, e.g. `on, dark in 3:12` or `dark, BOOT wakes it`.
`{"OLED":{"wake":true}}` wakes it as a press would.

Config → Usermods → OLED: enabled, flip (rotate 180°), page-s (seconds per page), on-min
(minutes lit after a wake, 5; 0 = always on).

⚠️ **Change settings in the Config pages, never with a POST to `/json/cfg`.** WLED reruns its
I2C setup on every such POST. With the bus already in use the pins can't be claimed again, so
WLED sets them to −1 and saves that. The OLED and AHT10 then lose their bus, for good after
the next restart. (Found on 2026-12-26.) The Config → Usermods page is safe, because it
reruns the I2C setup only when the SDA/SCL fields change. To repair a board: download
`/cfg.json`, set `hw.if.i2c-pin` back to `[5, 6]`, and upload it from the `/edit` page (or
`curl -F "data=@cfg.json;filename=/cfg.json" http://<ip>/upload`). WLED restarts with it.

## Hardware and pins

A one-page manual of the pins and buttons is in [PINS_AND_BUTTONS.md](PINS_AND_BUTTONS.md), and a
drawing of all the wiring in [docs/WIRING.svg](docs/WIRING.svg).

| GPIO | Use |
|------|-----|
| 10 | WS2812B data in, panel 0 (left) → 1 → 2 → 3. The board's last free pin (see below). |
| 5 / 6 | I2C SDA / SCL: the OLED (0x3C, on the board) and the AHT10 (0x38). These are WLED's global I2C pins (Config → Usermods, top). |
| 9 | BOOT button = WLED button #0 (see below). An external button can go in parallel: GPIO9 → button → GND. Strapping pin: never hold it while the board powers up or resets. |
| 4 | Presence sensor OUT, if fitted: radar or SR602 PIR (3.3 V high = someone), wired directly, no divider: see [Presence sensor](#presence-sensor). |
| 3 | Loop button, if fitted: pin → button → GND, then `{"AutoReturn":{"pin":3}}` once (saved). |
| 8 | The board's own LED (active low); unused. |
| 18 / 19 | USB (serial and flashing). |

All panels: 1st LED bottom-left, vertical columns, not serpentine. X offsets 0 / 8 / 16 / 24
(on three panels 0 / 8 / 16). The `matrix_layout` usermod sets this layout on the first boot,
for four panels, so there's nothing to fill in; `{"Matrix":{"panels":3}}` makes it three
(see [Two boards, one firmware](#two-boards-one-firmware)). After that, Config → 2D
Configuration rules.

**What moved from the classic-ESP32 build, and why:**

- **The loop button moved from GPIO12 to GPIO3**, and is off until set. GPIO12–17 are the
  ESP32-C3's flash pins, so the `auto_return` usermod's button is off by default
  (`AUTO_RETURN_PIN=-1`): an input with no button on it picks up phantom presses. Back-to-Auto
  after 10 minutes works either way. On a board with the button, wire it from **GPIO3** to GND
  and send `{"AutoReturn":{"pin":3}}` once.
- **The radar moved from GPIO27 to GPIO4** (the C3 has no GPIO27). It marks presence with
  the four corner LEDs now, not the bottom row.
- **No microphone**: `audioreactive` isn't built (its I2S pins don't exist on the C3).
- **BOOT is GPIO9** on the C3, so WLED's button #0 is set to 9 (`BTNPIN=9`). WLED's default,
  GPIO0, is unconnected on this board. An input left floating picks up phantom presses, and
  each one would switch the panels on or off.

Free pins left: GPIO0, 1 (ADC1 and deep-sleep wake capable, best kept for inputs), 7, 20,
21; GPIO3 and 4 too on a board without the button or the radar, but the firmware may use
them there. GPIO2 is a strapping pin.

### Power: minimal

The panels and the sensor run off the board's 5 V pin, i.e. one PC USB port. The panels
get as little as still displays:

- **Brightness 8** (of 255) on every page, set by `tools/matrix/setup_presets.py`. This
  is the real saving: WLED's current estimate already includes the brightness.
- **Current limit 400 mA** (`ABL_MILLIAMPS_DEFAULT=400`, LED Preferences → Maximum PSU
  Current). It's a safety cap, not the brightness control. WLED reserves 120 mA for the ESP
  and counts 1 mA standby per LED (256 mA). If the limit is below that sum (376 mA; 312 mA
  with three panels), it forces brightness to minimum and the panels look dark. 400 is just
  above that, and is kept on both boards.
- **Dimmed at night**: brightness 2 from 22:00 to 7:00, on every page (`auto_return`
  usermod). Hours, brightness and on/off: Config → Usermods → AutoReturn (`dim-from`,
  `dim-to`, `night-bri`, `dim-on`). It follows the clock, so a reboot at night comes back
  dimmed once the time is known. The New Year countdown and fireworks (preset 18,
  `full-preset`) run at brightness 20, day or night. At 2 the
  LEDs have only 3 levels, so orange looks red. To try it: `{"AutoReturn":{"test-hour":23}}`, -1 for the
  real time.
- **Night mode** (brightness 2 at any hour) is still there, now only from JSON since there's no button:
  `{"AutoReturn":{"night":true}}` / `false`.
- **Standby draw.** WS2812B LEDs draw ~1 mA each even when black: ~0.25 A for the 256, at
  any brightness (~0.19 A for 192 on three panels), whenever the panels have power. Only switching the panels' 5 V off (a
  MOSFET or relay) removes that.

Don't raise the limit or the brightness much while the panels run off USB (500 mA for
USB 2.0).

## Build and flash

```bash
pio run -e esp32c3_matrix                 # build
pio run -e esp32c3_matrix -t erase        # first time only: wipe the old firmware's flash
pio run -e esp32c3_matrix -t upload       # flash (settings and presets are kept)
```

The board shows up as `/dev/ttyACM0` (native USB, no USB-serial chip).
`platformio_override.ini` gives the build a private PlatformIO core (`~/.platformio-wled`,
shared with ESP32_LED_matrix). WLED uses Tasmota's fork of the espressif32 platform, which
would otherwise take over the stock platform the other ESP32 projects use.

The build also sets the first-boot defaults: LED data on GPIO10, 256 LEDs, 400 mA, I2C on
5 / 6, button #0 on GPIO9, NTP on in CET/CEST. Together with `matrix_layout`'s 2D layout,
a freshly erased board needs only its WiFi network and its presets.

WiFi transmit power is **13 dBm**. A board that starts from an empty config gets it from the
build (`WIFI_KEEPER_TXPWR`) instead of WLED's 8.5 dBm C3 default; see WiFi below.

## First start

1. Flash as above (erase first).
2. WiFi: nothing to do when the firmware was built with `wifi_secrets.h` (see
   [WiFi networks](#wifi-networks)): the board starts with that list and joins whichever
   network is in reach. For a network not in it: `python3 tools/matrix/wifi_serial.py <SSID>`
   asks for the password at a hidden prompt. (WLED's own way, its setup access point
   **WLED-AP**, password `wled1234`, 4.3.2.1, is hard to join on this board, see WiFi.)
   A fresh board starts at 13 dBm transmit power (`WIFI_KEEPER_TXPWR`), which both
   boards need (see WiFi).
3. On the three-panel board only: `python3 tools/matrix/wled_serial.py '{"Matrix":{"panels":3}}'`
   (and `'{"AutoReturn":{"pin":3}}'` if its loop button is wired).
4. Make the presets over USB (below). The matrix then runs the Auto cycle.

## Two boards, one firmware

| | Four panels | Three panels |
|---|---|---|
| Matrix | 32×8, 256 LEDs | 24×8, 192 LEDs |
| Presence sensor on GPIO4 | none | radar or SR602: green corners while someone is there, and 30 s after |
| Loop button on GPIO3 | none | optional |
| One-time setting | none (the build's default) | `{"Matrix":{"panels":3}}` |

Both are flashed with the same `pio run -e esp32c3_matrix -t upload`. What differs is either
found by the firmware or set once and kept on the board:

- **Panels: set once.** The panel count can't be detected: WS2812B data only flows one way,
  so nothing tells the board how many LEDs are on the line. `{"Matrix":{"panels":N}}` sets
  the LED count (64 per panel) and the 2D layout in one go and saves them in cfg.json, which
  a firmware upload (USB or OTA) leaves alone. Only a flash erase brings back the build's
  four. Run `setup_presets.py` after changing it: it reads the width from the board.
- **Presence sensor: found by itself**, radar or SR602 alike. See
  [Presence sensor](#presence-sensor). A board without one shows nothing.
- **Pages adapt to the width.** On 24 columns: Date and Time use 3×7 digits instead of
  4×7, one pair per panel (see [Date and time](#date-and-time)); Indoor shows
  temperature and humidity in turn, with icons, instead of side by side; Moon narrows its
  gap (see [Moon](#moon)). The rest centre themselves.
- **Brightness 8 and the 400 mA limit on both.** The three panels ran at brightness 90
  on the classic ESP32; this firmware keeps the minimal-power setting.

## Presence sensor

The `presence_indicator` usermod reads a presence sensor's OUT on **GPIO4** and lights the
matrix's four corner LEDs green while someone is there, and for **30 s** after: two on the
leftmost panel, two on the rightmost. It is an overlay, drawn after every page, so it shows
on the clock, the effects and the greeting alike and never touches presets or brightness.

Either sensor works, with no setting:

| | Radar (Hi-Link LD2410 family) | SR602 PIR |
|---|---|---|
| Detects | anyone there, even sitting still | movement |
| OUT | 3.3 V while someone is there, ~5 s after they leave (radar default) | 3.3 V for 2.5 s after the last movement, then ignores movement for 2 s |
| Supply | 5V | 3.3–15 V (own 3.3 V regulator): 5V |

On one wire the two look the same (3.3 V high = someone, no identity sent), so the type is
not detected. The 30 s hold makes them behave alike instead: with the SR602 the corners stay
lit as long as someone moves at least once every 30 s, rather than going out 2.5 s after
they sit still; with the radar it only delays the corners going out after someone leaves.
Change it with `{"Presence":{"hold":N}}` (0–3600 s, saved; 0 = follow the sensor exactly),
or in Config → Usermods.

Wire OUT **directly** to GPIO4, with no divider: on the classic ESP32 a divider (added for a
5 V output that turned out to be 3.3 V) left the high level at 1–2.3 V, below the input
threshold, and the marker flickered. VCC goes to 5V, GND to GND.

Every 10 ms the pin is read once with the internal pull-up and once with the pull-down. A
sensor drives its output, so both reads agree; a pin with nothing on it follows the pull
and they disagree. Only a pin that has read as driven for a whole second counts as a
sensor, and only then does a high (held 100 ms) light the corners. A radar gets there
within a second of power-up, whether someone is there or not; a bare pin never does. So a
board without the radar shows nothing and needs no setting, and a spike on its bare pin
can't flash the corners. A plain pull-down wouldn't be enough: a floating input on this
board family measured one phantom press in ~85 s, and on a bare pin the pull-down read is
all that separates high from low. Info shows which it is: `detected for N s`,
`nobody for N s` (`, corners on N s more` during the hold), or `no sensor on GPIO4`.

The SR602's datasheet figures don't say whether its output drives low as well as high. If
it doesn't, its idle output looks like a bare pin and each detection comes ~1 s late: with
it fitted and nobody moving, Info should read `nobody for N s`, not `no sensor on GPIO4`.

```bash
cd tools/matrix
python3 wled_serial.py '{"Presence":{"test":true}}'   # corners on without a sensor
python3 wled_serial.py '{"Presence":{"test":false}}'  # back to the sensor
python3 wled_serial.py '{"Presence":{"hold":10}}'     # corners on 10 s after (saved)
python3 wled_serial.py '{"Presence":{"pin":4}}'       # another pin (saved)
```

## WiFi

Both boards are on **VNNO_2G**, reachable from the PC:
- **Four panels:** 192.168.1.201 (2026-12-23). It rejoins within ~8 s of a restart.
- **Three panels:** 192.168.1.195 (2026-12-26). It joined by itself from the built-in list.
  At 8.5 dBm it joined at boot (−70 dBm), lost the link after ~4 minutes, and couldn't get
  it back. At 13 dBm it rejoined at once, at −62 dBm, and has held it since.

This board's radio is poor, like the other small C3 boards: next to the laptop it hears
VNNO_2G at −79 dBm where the laptop has about −50 dBm, and VNNO_BM's 2.4 GHz radio
(−93 dBm) not usefully at all. (The C3 can't use 5 GHz.) What was found on 2026-12-23:

- **Transmit power 13 dBm.** At 8.5 and 11 dBm the board saw VNNO_2G but never joined; at
  13 it joined at once. (19.5 dBm fails on these boards: their antenna can't take it.) The
  Info page shows it as `TX 13.0 / 13.0 dBm` (actual / setting) under WiFi keeper. Change
  it over serial with `{"WiFiKeeper":{"txpwr":N}}`, N in quarter dBm (34 = 8.5, 44 = 11,
  52 = 13, 60 = 15), or in Config → WiFi Setup once the board is on the network.
- **WLED-AP is hard to join** while the board looks for a network it can't reach: the
  setup AP has to follow the radio from channel to channel (11 → 6 → 3 → 12 within 20 s),
  and phones drop it. Hence `wifi_serial.py`. Only this board broadcast a WLED-AP then;
  the classic-ESP32 matrix opens its own only when it can't reach its WiFi.
- Keep the board's antenna end clear of the panels and wiring; every dB counts here.

## WiFi networks

**Built-in networks.** `usermods/wifi_keeper/wifi_secrets.h` lists networks that are
compiled into the firmware. The file is git-ignored because it holds real passwords. Its
template, `wifi_secrets.example.h`, has the same shape as `WIFI_APS` in the other projects'
`src/secrets.h`, so that block can be pasted in as is. On 2026-12-26 it held the 7 networks
of those files (one of them open). Without the file, the firmware builds with no defaults.
- A board with no network at all (new, or fully erased) starts with the list, and joins
  whichever network is in reach with no setup.
- When a firmware brings a changed list (a new network or password), it is merged in once:
  networks the board lacks are added, and known ones get the new password. A network
  deleted in the app stays deleted until the list changes again.
- The Info page shows the count under WiFi keeper, e.g. `7 networks kept, 7 built in`.

Add more networks in Config → WiFi Setup (up to 8 here: `WLED_MAX_WIFI_COUNT` in
`platformio_override.ini`; WLED's default is 3). The board joins the strongest it can see,
preferring the earlier one unless another is 10 dB stronger. The `wifi_keeper` usermod keeps a
copy of them (names and passwords) in the ESP32's NVS flash, which a file-system wipe
doesn't touch, and puts them back at boot if WLED's list is ever empty: after a factory
reset the board rejoins WiFi by itself. Removing a network in the app removes it from the
copy too. To drop the copy itself:

```bash
python3 tools/matrix/wled_serial.py '{"WiFiKeeper":{"forget":true}}'
```

Only a full flash erase (`pio run -t erase`) clears it for good.

## MQTT reports

The `mqtt_report` usermod sends the readings to a HiveMQ Cloud broker over TLS (port 8883).

| Topic | Content (retained) |
|---|---|
| `nodes/<mac>/data` | the readings, QoS 1 |
| `nodes/<mac>/status` | `online`, or `offline`: the broker sends it by itself when the board has been silent for 1 to 1.5 minutes |

`<mac>` is the board's full MAC address, lower case without colons: `aca704b94d74` (three
panels), `447b30505258` (four). It never changes, so a node keeps its topic wherever it
goes. All nodes at once: subscribe to `nodes/+/data`.

```json
{"ts":"2026-12-29T21:44:18.385Z",
 "fs":{"temperature":20.1,"humidity":49,"human_detected":1},
 "node":{"ssid":"...","bssid":"...","ip":"192.168.1.195","rssi":-72}}
```

- `ts` is UTC. A reading without its sensor is `null`.
- `human_detected` follows the green corners: 1 until 30 s after the last detection.
- Sent every 300 s (`interval-s`), and at once when `human_detected` changes.
- **`node` is sent once**: in the first report after a start, and again when the access
  point or the IP address has changed. The next report replaces that message on the broker,
  so whoever wants to know where a node is has to store `node` when it comes.

Broker and login are compiled in from `usermods/mqtt_report/mqtt_secrets.h` (git-ignored;
template `mqtt_secrets.example.h`). They end up in the firmware file as well, so don't share
a built `.bin`. The board checks the broker's certificate against ISRG Root X1.

Settings: Config → Usermods → MqttReport (`enabled`, `interval-s`). The Info page shows the
state and the reason of the last restart. `{"MqttReport":{"send":true}}` reports at once. "TLS error 62" there means the
broker's certificate wasn't trusted, "refused by the broker" a wrong login.

Why two extra libraries (ESP_SSLClient, MQTT): WLED's own MQTT has no TLS, and the framework
this WLED builds on has TLS compiled out. TLS takes ~20 KB of heap and ~95 KB of flash (90 %
used now). After adding a dependency to a usermod's `library.json`, delete
`.pio/libdeps/esp32c3_matrix/integrity.dat` and the usermod's `.pio-link` there, or
PlatformIO won't fetch it.

## Indoor sensor (AHT10)

On the I2C bus with the OLED: SDA GPIO5, SCL GPIO6, VIN 3V3, GND. The `indoor_page` usermod
finds it at 0x38 (or 0x39) by itself and reads it every 10 s without blocking WLED's loop.
It starts a measurement and collects the result ~80 ms later. Its readings show on the
app's Info page under **Indoor**, or "no AHT10 answering on I2C" while it can't be found.
The OLED's Indoor page shows the same values.

```bash
cd tools/matrix
python3 wled_serial.py '{"ps":16}'                          # show the page by hand
python3 wled_serial.py '{"Indoor":{"temp":21.5,"hum":38}}'  # preview without a sensor
python3 wled_serial.py '{"Indoor":{"preview":false}}'       # back to the sensor
```

On 32 columns the page shows both values at once. On a 24×8 matrix it falls back to the old
layout: a house and the temperature for 3 s, then a drop and the humidity. The icons and the
percent sign are in `usermods/indoor_page/indoor_art.h` (digits are the weather page's);
`python3 usermods/indoor_page/preview_art.py` prints both layouts.

## Date and time

The `clock_page` usermod draws the Date and Time pages (presets 11 and 12, black canvases)
in the 4×7 digits of the weather and indoor pages, much larger than Scrolling Text's
3×5 font. Each pair is 9 columns, with 2 blank columns between pairs: 3 × 9 + 2 × 2 = 31 of
the 32 columns, so nothing has to scroll.

```
.AA...AA......B..BB....CC...CC..     22 40 08: green | blue | yellow
A..A.A..A....BB.B..B..C..C.C..C.
...A....A...B.B.B..B..C..C.C..C.
..A....A...B..B.B..B..C..C..CC..
.A....A....BBBB.B..B..C..C.C..C.
A....A........B.B..B..C..C.C..C.
AAAA.AAAA.....B..BB....CC...CC..
```

Every digit has its own 4-column cell, so the pairs don't shift as the seconds tick. The
seconds come from the same clock as the old Scrolling Text tokens, and follow WLED's 12/24 h
setting. While the clock has no correct time the pages are skipped in the loop. Picked
by hand, they show `-- -- --`.

On three panels (24×8) the 4×7 digits don't fit, so the usermod switches to 3×7 digits:
the same 7 rows of height, one column narrower. Each pair is 7 columns with 1 blank column
after it, so every pair sits on its own panel (3 × 7 + 2 × 1 = 23 of the 24 columns). With
only 1 column between pairs, the colours are what keep them apart:

```
AAA.AAA.B.B.BBB.CCC.CCC.     22 40 08 on 24x8: green | blue | yellow
..A...A.B.B.B.B.C.C.C.C.
..A...A.B.B.B.B.C.C.C.C.
AAA.AAA.BBB.B.B.C.C.CCC.
A...A.....B.B.B.C.C.C.C.
A...A.....B.B.B.C.C.C.C.
AAA.AAA...B.BBB.CCC.CCC.
```

Below 23 columns (two panels) the usermod draws nothing, and `setup_presets.py` saves
Scrolling Text presets in the 3×5 font instead. The app's Info page shows which digits are
in use under **ClockPage** (`4x7 digits` or `3x7 digits`). Config → Usermods → ClockPage: enabled, date-preset,
time-preset.

## Moon

The `moon_page` usermod draws preset 17: the moon as it looks tonight, with its lit part
pale yellow and its dark part a faint grey-blue (so the disk shows even at new moon), and
the lit fraction beside it:

```
.....o@@o......TT..TTTT.TT..T...     25 Dec 2026: 97 %, waning
....@@@@@@....T..T....T.TT.T....     (lit on the left, as seen
...o@@@@@@o...T..T....T....T....      from the northern hemisphere)
...@@@@@@@o....TTT...T....T.....
...@@@@@@@o......T..T....T......
...o@@@@@@o......T..T....T.TT...
....@@@@@@.....TT...T...T..TT...
.....o@@o.......................
```

The phase is computed on the board from the clock (`usermods/moon_page/moon_phase.h`,
Meeus's short formula), so it needs no internet; checked against the 2024 and 2026
eclipses to within 0.1°. Mirrored if WLED's latitude is south of the equator. It has its
own page rather than a spot on the Weather page: that page already shows a moon icon on
clear nights, and two moons side by side would read as one too many.

On three panels (24 columns) the gap beside the disk narrows from 3 columns to 1 so that
"96%" fits (8 + 1 + 15 = 24), and "100%", 4 columns wider, is shown as "100" beside the full
disk:

```
..o@@o....TT...TT..TT..T
.@@@@@@..T..T.T....TT.T.
o@@@@@@o.T..T.T.......T.
@@@@@@@o..TTT.TTT....T..
@@@@@@@o....T.T..T..T...
o@@@@@@o....T.T..T..T.TT
.@@@@@@...TT...TT..T..TT
..o@@o..................
```

```bash
cd tools/matrix
python3 wled_serial.py '{"ps":17}'                 # show the page by hand
python3 wled_serial.py '{"Moon":{"elong":90}}'     # another phase: 0 new, 90 first quarter,
python3 wled_serial.py '{"Moon":{"elong":-1}}'     #   180 full, 270 last; -1 back to tonight
```

Check the formula on the PC after changing it:

```bash
cd usermods/moon_page
g++ -std=c++17 -Wall -o /tmp/moon_test test_moon.cpp && /tmp/moon_test
```

## New Year countdown

The `new_year` usermod, on 31 December:

- **23:59:50–midnight**: 10 to 1 in big digits, gold, the last three red, each flaring up
  as its second starts and fading through it, over a bar on the bottom row that shrinks to
  nothing at midnight (preset 18, a black canvas).
- **Midnight**: a minute of fireworks, with the new year in gold digits, outlined in black,
  over them for the first 10 s. Rockets (one bright pixel with a trail) rise from the
  bottom row and burst 4–6 rows up into 14–20 sparks of one or two colours, which fly
  apart, fall and fade within about a second; a new one every 0.25–0.9 s, faster in the
  last 8 s.
- **Then** back to the boot preset, Auto.

It runs only with the correct time and the panels on; switched off, they stay off, also
when switched off during the show. The fireworks are drawn by the usermod, for 8 rows.
WLED's own PS Fireworks was tried first: on this panel its bursts came out as blobs, and
its first rockets launch ~12 s apart, which left most of the minute dark. The look is set
by the constants at the top of `usermods/new_year/new_year.cpp`.

The same fireworks, without the year, are also the **Fireworks** page (preset 19, a black
canvas) in the Auto loop all year: 10 s, between Animation and the Greeting. Each visit
starts with a clear sky and a rocket at once. `{"ps":19}` shows it by hand.

Rehearse the New Year show any day; it goes back to Auto by itself afterwards:

```bash
cd tools/matrix
python3 wled_serial.py '{"NewYear":{"test":true}}'    # the whole show, now
python3 wled_serial.py '{"NewYear":{"test":false}}'   # stop it early
```

Config → Usermods → NewYear: enabled, preset (the countdown's canvas, 18), fireworks-s
(seconds of fireworks after midnight, default 60), page-preset (the Fireworks page, 19).

## Weather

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

## The greeting calendar

First match wins (`usermods/season_greeting/greeting_calendar.h`):

| Dates | Text | Colours (top → bottom) |
|-------|------|------------------------|
| no correct time (no WiFi) | God dag! - Have a nice day! | sun yellow → sky blue |
| 26–31 Dec | Godt nyttår 2027! (the coming year) | white → gold |
| 1 Nov – 25 Dec | God jul 2026 | white → red |
| 1–6 Jan (to Epiphany) | Godt nyttår 2027! | white → gold |
| Palm Sunday – Easter Monday | God påske 2027! | yellow → orange |
| 17 May | Gratulerer med dagen 2027! | red → blue |
| 23 Jun | God sankthans 2027! | yellow → red |
| 25–31 Oct | Happy Halloween 2027! | orange → purple |
| 7 Jan – February | God vinter 2027! | white → ice blue |
| March – May | God vår 2027! | yellow → green |
| June – August | God sommer 2027! | yellow → orange-red |
| September – October | God høst 2027! | amber → red |

Every greeting ends with the year, which comes from the clock (NTP). Until the clock has
the correct time (without WiFi there's no NTP) there's no date to go by, so the page shows
"God dag! - Have a nice day!", which suits any day. From 26 December the
year is the one about to start, so "Godt nyttår 2027!" runs unchanged from 26 Dec to
6 Jan. Check the rules on the PC after changing them:

```bash
cd usermods/season_greeting
g++ -std=c++17 -Wall -o /tmp/greeting_test test_calendar.cpp && /tmp/greeting_test
```

**å, æ, ø.** WLED's built-in fonts stop at ASCII, so the greeting has its own font:
WLED's console 6x8 (the greeting's font before) plus Æ Ø Å æ ø å é, made by
`usermods/season_greeting/make_nordic_font.py` (it prints a preview; the pixel art is in
the script). The usermod writes it to the board's file system as `/nordic6x8.wbf` at boot
whenever it is missing or different, so a factory reset can't lose it, and switches on
Scrolling Text's **Custom Font**. The Info page says `font ok` (or `font written` right
after it put the file there). WLED numbers file fonts by their order on the file system,
so keep this the only `.wbf` there, or the greeting may pick another one. Any other
character outside the font shows as `?`.

Preview another date on the panels (not saved; a reboot clears it):

```bash
cd tools/matrix
python3 wled_serial.py '{"Greeting":{"date":"0517"}}'   # as on 17 May
python3 wled_serial.py '{"Greeting":{"notime":true}}'   # as without internet
python3 wled_serial.py '{"Greeting":{"date":"","notime":false}}'   # back to today
```

The scroll can't be timed to exactly 10 s. The text only moves on a frame (~23 ms), so each
pixel lasts a whole number of frames, and the usermod picks the count that comes closest.
The Info page shows the last pass, e.g. `God Jul 2026 | pass 10.7 s, page 10.7 s,
5 frames/px`.

## Recreating the presets

Presets live in the board's file system, not in this repo. After an erase, or on a new
board, run:

```bash
cd tools/matrix && python3 setup_presets.py
```

It reads the matrix size from the board, lays the pages out along its long side, and sets
brightness 8 on every page (20 for the New Year countdown, 18). On 23 or more columns Date and Time are saved as canvases for
the `clock_page` usermod, narrower as Scrolling Text.

`tools/matrix/wled_serial.py` sends any WLED JSON state command over USB serial (the first
`/dev/ttyACM*`). It holds DTR and RTS high, so opening the port doesn't reset the board.
That is handy when the PC isn't on the board's WiFi. Don't poll it more than every few
seconds while watching the panels: each status reply holds WLED's loop up and visibly slows
the effects.

The panel count is set over serial too, before running it on the three-panel board:
`python3 wled_serial.py '{"Matrix":{"panels":3}}'` (LED count + 2D layout, saved; see
[Two boards, one firmware](#two-boards-one-firmware)).
