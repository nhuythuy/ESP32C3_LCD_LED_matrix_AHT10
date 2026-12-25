# ESP32C3_LCD_LED_matrix_AHT10

WLED v16.0.1 on an ESP32-C3 board with a 0.42" 72×40 OLED, driving four 8×8 WS2812B panels
side by side (32 wide × 8 tall), with an AHT10 temperature/humidity sensor. Controlled from
the WLED app on a phone, or over USB serial.

It is a copy of [ESP32_LED_matrix](../ESP32_LED_matrix) (classic ESP32, three panels, made
2026-12-23 from its `indoor-page` branch), adapted to this board. The rest of this
repository is upstream WLED (`upstream` = github.com/wled/WLED). Local changes are this
file, `PINS_AND_BUTTONS.md`, `platformio_override.ini`, the usermods `season_greeting`,
`weather_page`, `indoor_page`, `clock_page`, `moon_page`, `new_year`, `auto_return`,
`wifi_keeper`, `oled_status`, `matrix_layout` (and `presence_indicator`, not built here) in `usermods/`, `tools/matrix/`, and one patch to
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
    temperature now, e.g. `-5°`, ice blue below 0, white, yellow from 10, orange from 20;
  - **Moon** (5 s): tonight's moon, 8×8, and how much of it is lit, e.g. `97%`: see
    [Moon](#moon);
  - **Indoor** (5 s): the AHT10's temperature and humidity side by side, e.g. `22°  45%`,
    each field its own colour: temperature orange, humidity blue;
  - **Animation** (5 s): one of 8 non-audio 2D effects (IDs 176–183) with a random
    palette, re-rolled each round;
  - **Fireworks** (10 s): rockets bursting into sparks, the same as after midnight on New
    Year's Eve (see [New Year countdown](#new-year-countdown));
  - **Greeting** (~10 s): one line scrolling across all four panels in the 8 px font,
    the letters fading from one colour at the top to another at the bottom. The page
    ends when the text has scrolled through once (15 s cap).
- **New Year**: on 31 December at 23:59:50 a 10-second countdown in big digits, then a
  minute of fireworks with the new year over them, then back to Auto: see
  [New Year countdown](#new-year-countdown).
- **Back to Auto**: when someone picks an effect or another preset in the app, the
  panels go back to the Auto cycle 10 minutes after the last change (every change
  restarts the 10 minutes). Panels switched off stay off; switching them on starts the
  10 minutes.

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

Config → Usermods → OLED: enabled, flip (rotate 180°), page-s (seconds per page).

## Hardware and pins

A one-page manual of the pins and buttons is in [PINS_AND_BUTTONS.md](PINS_AND_BUTTONS.md).

| GPIO | Use |
|------|-----|
| 10 | WS2812B data in, panel 0 (left) → 1 → 2 → 3. The board's last free pin (see below). |
| 5 / 6 | I2C SDA / SCL: the OLED (0x3C, on the board) and the AHT10 (0x38). These are WLED's global I2C pins (Config → Usermods, top). |
| 9 | BOOT button = WLED button #0 (see below). |
| 8 | The board's own LED (active low); unused. |
| 18 / 19 | USB (serial and flashing). |

All panels: 1st LED bottom-left, vertical columns, not serpentine. X offsets 0 / 8 / 16 / 24.
The `matrix_layout` usermod sets this layout on the first boot, so there's nothing to fill
in. After that, Config → 2D Configuration rules.

**What moved from the classic-ESP32 build, and why:**

- **The loop button (GPIO12) is gone.** GPIO12–17 are the ESP32-C3's flash pins, so the
  `auto_return` usermod's button is off (`AUTO_RETURN_PIN=-1`). Back-to-Auto after
  10 minutes still works. To have the button again, wire one from **GPIO3** to GND and set
  `{"AutoReturn":{"pin":3}}`. GPIO3 is one of the C3's deep-sleep wake pins, and the other C3
  projects keep it for a button.
- **The radar (GPIO27) is gone**: the C3 has no GPIO27. `presence_indicator` isn't built.
- **No microphone**: `audioreactive` isn't built (its I2S pins don't exist on the C3).
- **BOOT is GPIO9** on the C3, so WLED's button #0 is set to 9 (`BTNPIN=9`). WLED's default,
  GPIO0, is unconnected on this board. An input left floating picks up phantom presses, and
  each one would switch the panels on or off.

Free pins left: GPIO0, 1, 3, 4 (ADC1 and deep-sleep wake capable, best kept for inputs), 7,
20, 21. GPIO2 is a strapping pin.

### Power: minimal

The panels and the sensor run off the board's 5 V pin, i.e. one PC USB port. The panels
get as little as still displays:

- **Brightness 20** (of 255) on every page, set by `tools/matrix/setup_presets.py`. This
  is the real saving: WLED's current estimate already includes the brightness.
- **Current limit 400 mA** (`ABL_MILLIAMPS_DEFAULT=400`, LED Preferences → Maximum PSU
  Current). It's a safety cap, not the brightness control. WLED reserves 120 mA for the ESP
  and counts 1 mA standby per LED (256 mA). If the limit is below that sum (376 mA), it
  forces brightness to minimum and the panels look dark. 400 is just above that.
- **Night mode** (brightness 8) is still there, now only from JSON since there's no button:
  `{"AutoReturn":{"night":true}}` / `false`.
- **Standby draw.** WS2812B LEDs draw ~1 mA each even when black: ~0.25 A for the 256, at
  any brightness, whenever the panels have power. Only switching the panels' 5 V off (a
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

WiFi transmit power starts at 8.5 dBm (WLED's C3 default with `LOLIN_WIFI_FIX`) and is
**13 dBm** on this board now; see WiFi below.

## First start

1. Flash as above (erase first).
2. Give it a WiFi network over USB: `python3 tools/matrix/wifi_serial.py <SSID>` asks for
   the password at a hidden prompt. (WLED's own way, its setup access point **WLED-AP**,
   password `wled1234`, 4.3.2.1, is hard to join on this board, see WiFi.)
3. Make the presets over USB (below). The matrix then runs the Auto cycle.

## WiFi

The board is on **VNNO_2G** at **192.168.1.201** (2026-12-23), reachable from the PC:
http://192.168.1.201. It rejoins within ~8 s of a restart.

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

Add networks in Config → WiFi Setup (up to 3; the board joins the strongest it can see,
preferring the first unless another is 10 dB stronger). The `wifi_keeper` usermod keeps a
copy of them (names and passwords) in the ESP32's NVS flash, which a file-system wipe
doesn't touch, and puts them back at boot if WLED's list is ever empty: after a factory
reset the board rejoins WiFi by itself. Removing a network in the app removes it from the
copy too. To drop the copy itself:

```bash
python3 tools/matrix/wled_serial.py '{"WiFiKeeper":{"forget":true}}'
```

Only a full flash erase (`pio run -t erase`) clears it for good.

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

On a matrix narrower than 31 columns (three panels: 24×8) the six digits would not fit
without scrolling. There the usermod draws nothing, and `setup_presets.py` saves the old
Scrolling Text presets: one pair per panel in the 3×5 font. The app's Info page shows which
is in use under **ClockPage**. Config → Usermods → ClockPage: enabled, date-preset,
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
| no correct time | God jul | white → red |
| 26–31 Dec | Godt nyttår! | white → gold |
| 1 Nov – 25 Dec | God jul 2026 | white → red |
| 1–6 Jan (to Epiphany) | Godt nyttår 2027! | white → gold |
| Palm Sunday – Easter Monday | God påske 2027! | yellow → orange |
| 17 May | Gratulerer med dagen! | red → blue |
| 23 Jun | God sankthans! | yellow → red |
| 25–31 Oct | Happy Halloween! | orange → purple |
| 7 Jan – February | God vinter 2027! | white → ice blue |
| March – May | God vår 2027! | yellow → green |
| June – August | God sommer 2027! | yellow → orange-red |
| September – October | God høst 2027! | amber → red |

The year comes from the clock. Check the rules on the PC after changing them:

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
brightness 20 on every page. On 31 or more columns Date and Time are saved as canvases for
the `clock_page` usermod, narrower as Scrolling Text.

`tools/matrix/wled_serial.py` sends any WLED JSON state command over USB serial (the first
`/dev/ttyACM*`). It holds DTR and RTS high, so opening the port doesn't reset the board.
That is handy when the PC isn't on the board's WiFi. Don't poll it more than every few
seconds while watching the panels: each status reply holds WLED's loop up and visibly slows
the effects.

The 2D layout can also be set over serial, e.g. after changing the number of panels:
`python3 wled_serial.py '{"Matrix":{"panels":4}}'` (saved).
