"""Recreate the clock presets on the board over USB serial (see ../../ESP32C3_LCD_LED_matrix_AHT10.md).

   11 Date       DD | MM | YY: amber | magenta | cyan
   12 Time       HH | MM | SS: green | blue | yellow
                 Each field its own colour, so they read apart; each page leads with its own
                 (amber vs green), so the date can't be mistaken for the time.
                 31 or more columns (32x8): a black canvas, and the clock_page usermod draws
                 the pairs in the weather page's 4x7 digits, standing still. Narrower (24x8):
                 three Scrolling Text segments in the 3x5 font, one pair per panel.
   13 Animation  stored as a raw API call, so the random effect (one of 8 non-audio 2D
                 effects, IDs 176-183) and palette (6-59) are re-rolled every time
   14 Greeting   one line of scrolling text across all the panels, 8 px font; text,
                 colours and scroll speed are set live by the season_greeting usermod
   15 Weather    a black canvas: the weather_page usermod draws the next hour's icon and
                 the temperature now on top of it
   16 Indoor     a black canvas for the indoor_page usermod: temperature and humidity from
                 the AHT10, side by side on 32x8 (in turn, 3 s each, on 24x8)
   17 Moon       a black canvas for the moon_page usermod: tonight's moon and how much of
                 it is lit, e.g. 97%
   18 Countdown  a black canvas for the new_year usermod's 10 s countdown to midnight on
                 31 December (not in the loop: the usermod applies it)
   19 Fireworks  WLED's PS Fireworks, rockets bursting inside the 8 rows; the new_year
                 usermod shows it for a minute after midnight (not in the loop)
   10 Auto       playlist 11 -> 12 -> 15 -> 17 -> 16 -> 13 (5 s each) -> 14 (one full
                 scroll, ~10 s; 15 s cap), forever; made the boot preset. The sky outside
                 (weather, then moon) and then indoors (6 s on 24x8, to show both values).

The panels are 8x8 and laid out along the matrix's long side, read from the board: side
by side (32x8 on this ESP32-C3 build, 24x8 on the classic-ESP32 one) or stacked.

Presets live in the board's file system, not in this repo: run this after a flash erase
or on a new board, once LED count, 2D layout and current limit are set in the app.

    python3 setup_presets.py
"""
import json
import time

from wled_serial import open_port, send, summary

DATE_COLORS = [[255, 110, 0], [255, 0, 180], [0, 180, 255]]   # day, month, year
TIME_COLORS = [[0, 255, 0], [0, 90, 255], [255, 200, 0]]     # hour, minute, second
# Minimal power: the panels run off the board's USB 5 V. 20 of 255 is low, yet leaves the
# dimmer channels of the page colours (the blue minutes, the weather's ice blue) above
# zero. Lower it if the panels still look brighter than needed; WLED's own estimate of the
# current shows as "pwr" in the summary line and on the app's Info page. Brightness can't
# cut the panels' standby draw (~1 mA per LED even when black).
BRIGHTNESS = 20
# Put the Indoor page in the loop (preset 16 is saved either way, to try by hand with
# {"ps":16}). The page also skips itself while no sensor answers.
INDOOR_IN_LOOP = True
# Columns the clock_page usermod needs for DD MM YY / HH MM SS in its 4x7 digits without
# scrolling (keep in step with WIDTH in usermods/clock_page/clock_page.cpp).
BIG_CLOCK_COLS = 31


def area(x, y, w, h):
    return {"start": x, "stop": x + w, "startY": y, "stopY": y + h}


def text_seg(i, box, name, col, font_c2=0):
    """Scrolling Text in `box`. Two digits in font 0 are 7 px wide, so in a box 8 or more
    wide they fit and WLED centres them instead of scrolling."""
    return dict(box, id=i, grp=1, spc=0, of=0, on=True, bri=255, frz=False, fx=122, sx=128, ix=128,
                c1=0, c2=font_c2, c3=16, o1=False, o2=False, o3=False, pal=0,
                rev=False, rY=False, mi=False, mY=False, col=[col, [0, 0, 0], [0, 0, 0]], n=name)


def panels(w, h):
    """Three equal boxes for DD | MM | YY or HH | MM | SS, spread along the long side: one 8x8
    panel each on 24x8, 10 columns each on 32x8 (1 spare column at each end), so the pairs
    stand 3 columns apart instead of 1."""
    long_side = max(w, h)
    box = long_side // 3
    first = (long_side - 3 * box) // 2
    return [area(first + box * k, 0, box, 8) if w > h else area(0, first + box * k, 8, box)
            for k in range(3)]


def canvas_preset(s, pid, name, whole):
    """One black Solid segment over the whole matrix, for a usermod to draw on."""
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [dict(whole, id=0, grp=1, spc=0, of=0, on=True, bri=255, frz=False, fx=0, pal=0,
                          col=[[0, 0, 0], [0, 0, 0], [0, 0, 0]], n=name),
                     {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(1.5)
    send(s, {"psave": pid, "n": name, "ib": True, "sb": True})
    time.sleep(2.5)  # state presets are saved asynchronously
    print("saved", pid, name)


def text_preset(s, pid, name, tokens, cols, boxes):
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [text_seg(k, boxes[k], tokens[k], cols[k]) for k in range(3)]})
    time.sleep(1.5)
    send(s, {"psave": pid, "n": name, "ib": True, "sb": True})
    time.sleep(2.5)  # state presets are saved asynchronously
    print("saved", pid, name)


def main():
    s = open_port()
    matrix = send(s, {"v": True})["info"]["leds"]["matrix"]
    w, h = matrix["w"], matrix["h"]
    print(f"matrix {w}x{h}:", "panels side by side" if w > h else "panels stacked")
    boxes, whole = panels(w, h), area(0, 0, w, h)

    if w > h and w >= BIG_CLOCK_COLS:
        canvas_preset(s, 11, "Date", whole)   # the clock_page usermod draws on these
        canvas_preset(s, 12, "Time", whole)
    else:
        text_preset(s, 11, "Date", ["#DD0", "#MO0", "#YY"], DATE_COLORS, boxes)
        text_preset(s, 12, "Time", ["#HH0", "#MM0", "#SS0"], TIME_COLORS, boxes)

    send(s, {"psave": 13, "n": "Animation", "o": True, "on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [dict(whole, id=0, grp=1, spc=0, of=0, on=True, bri=255, frz=False,
                          fx="176~184r", fxdef=True, pal="6~60r", rev=False, rY=False, mi=False, mY=False),
                     {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(2.5)
    print("saved 13 Animation")

    # Greeting page: one segment over the whole matrix. The usermod rewrites text, colours
    # and speed; the values here are the layout, the font and a Christmas look to start from.
    text = text_seg(0, whole, "God jul", [255, 255, 255], font_c2=150)  # font 2: console 6x8
    text["o1"] = True                    # Gradient: colour 1 (top row) -> colour 3 (bottom row)
    text["o2"] = True                    # Custom Font: the usermod's /nordic6x8.wbf (å, æ, ø)
    text["col"][2] = [255, 0, 0]
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [text, {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(1.5)
    send(s, {"psave": 14, "n": "Greeting", "ib": True, "sb": True})
    time.sleep(2.5)
    print("saved 14 Greeting")

    # Weather, Indoor, Moon and Countdown pages: canvases for their usermods.
    canvas_preset(s, 15, "Weather", whole)
    canvas_preset(s, 16, "Indoor", whole)
    canvas_preset(s, 17, "Moon", whole)
    canvas_preset(s, 18, "Countdown", whole)

    # Fireworks after midnight on New Year's Eve. PS Fireworks is made for tall matrices:
    # with its default fuse (custom1 40) the rockets climb 5-11 rows before they burst, most
    # of them above the top of 8 rows. Fuse 18 bursts them 2-6 rows up. Speed 255: as many
    # rockets as it has (8), launched most often; intensity 30: bursts small enough to stay
    # mostly on the panels; custom2 100: a little motion blur for trails.
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [dict(whole, id=0, grp=1, spc=0, of=0, on=True, bri=255, frz=False, fx=189,
                          sx=255, ix=30, c1=18, c2=100, c3=12, o1=False, o2=False, o3=False, pal=11,
                          rev=False, rY=False, mi=False, mY=False, n="Fireworks"),
                     {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(1.5)
    send(s, {"psave": 19, "n": "Fireworks", "ib": True, "sb": True})
    time.sleep(2.5)
    print("saved 19 Fireworks")

    # 14's duration is only a cap: the usermod moves on once the text has scrolled through.
    # 16 shows both values at once from 32 columns; narrower, it needs 6 s: 3 s of
    # temperature, then 3 s of humidity.
    pages, durs = [11, 12, 15, 17, 13, 14], [50, 50, 50, 50, 50, 150]
    if INDOOR_IN_LOOP:
        pages.insert(4, 16)  # after the moon
        durs.insert(4, 50 if max(w, h) >= 32 else 60)
    send(s, {"psave": 10, "n": "Auto", "o": True, "on": True, "bootps": 10,
             "playlist": {"ps": pages, "dur": durs,
                          "transition": [0] * len(pages), "repeat": 0, "end": 0, "r": False}})
    time.sleep(2.5)
    print("saved 10 Auto (playlist", " -> ".join(map(str, pages)) + "), boot preset 10")
    # Start it as preset 10: saving runs the playlist too, but as an unnamed one (id 0), which
    # the auto_return usermod would count as having left the loop.
    send(s, {"ps": 10})
    time.sleep(1)

    for _ in range(8):  # watch it cycle
        reply = send(s, '{"v":true}')
        if reply:
            print(summary(reply))
        time.sleep(2.5)
    s.close()


if __name__ == "__main__":
    main()
