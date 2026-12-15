"""Recreate the clock presets on the board over USB serial (see ../../ESP32_LED_matrix.md).

   11 Date       DD | MM | YY, two digits per panel: amber | magenta | cyan
   12 Time       HH | MM | SS: green | blue | yellow
                 Each field its own colour, so they read apart; each page leads with its own
                 (amber vs green), so the date can't be mistaken for the time.
   13 Animation  stored as a raw API call, so the random effect (one of 8 non-audio 2D
                 effects, IDs 176-183) and palette (6-59) are re-rolled every time
   14 Greeting   one line of scrolling text across all three panels, 8 px font; text,
                 colours and scroll speed are set live by the season_greeting usermod
   15 Weather    a black canvas: the weather_page usermod draws the next hour's icon and
                 the temperature now on top of it
   16 Indoor     a black canvas for the indoor_page usermod: room temperature, then humidity,
                 from the DHT22 on GPIO26
   10 Auto       playlist 11 -> 12 -> 15 -> 13 (5 s each) -> 14 (one full scroll, ~10 s;
                 15 s cap), forever; made the boot preset. With INDOOR_IN_LOOP, 16 (6 s)
                 follows 15: indoors right after outdoors.

The panels are 8x8 and laid out along the matrix's long side, read from the board: side
by side (24x8, the current build) or stacked (8x24, the first build).

Presets live in the board's file system, not in this repo: run this after a flash erase
or on a new board, once LED count, 2D layout and current limit are set in the app.

    python3 setup_presets.py
"""
import json
import time

from wled_serial import open_port, send, summary

DATE_COLORS = [[255, 110, 0], [255, 0, 180], [0, 180, 255]]   # day, month, year
TIME_COLORS = [[0, 255, 0], [0, 90, 255], [255, 200, 0]]     # hour, minute, second
BRIGHTNESS = 90  # keeps the busiest digits (08:08:08) under the 450 mA limit
# Put the Indoor page in the loop. Off until the DHT22 is wired: preset 16 is still saved,
# so it can be tried by hand ({"ps":16}). The page also skips itself while no sensor answers.
INDOOR_IN_LOOP = False


def area(x, y, w, h):
    return {"start": x, "stop": x + w, "startY": y, "stopY": y + h}


def text_seg(i, box, name, col, font_c2=0):
    """Scrolling Text in `box`. On one 8x8 panel two digits in font 0 are 7 px wide, so they
    fit and WLED centres them instead of scrolling."""
    return dict(box, id=i, grp=1, spc=0, of=0, on=True, bri=255, frz=False, fx=122, sx=128, ix=128,
                c1=0, c2=font_c2, c3=16, o1=False, o2=False, o3=False, pal=0,
                rev=False, rY=False, mi=False, mY=False, col=[col, [0, 0, 0], [0, 0, 0]], n=name)


def panels(w, h):
    """The three 8x8 panels in reading order, along the long side."""
    return [area(8 * k, 0, 8, 8) if w > h else area(0, 8 * k, 8, 8) for k in range(3)]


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
    text = text_seg(0, whole, "God Jul", [255, 255, 255], font_c2=150)  # font 2: console 6x8
    text["o1"] = True                    # Gradient: colour 1 (top row) -> colour 3 (bottom row)
    text["col"][2] = [255, 0, 0]
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [text, {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(1.5)
    send(s, {"psave": 14, "n": "Greeting", "ib": True, "sb": True})
    time.sleep(2.5)
    print("saved 14 Greeting")

    # Weather and Indoor pages: one black Solid segment over the whole matrix, for the
    # usermod to draw on.
    for pid, name in ((15, "Weather"), (16, "Indoor")):
        send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
                 "seg": [dict(whole, id=0, grp=1, spc=0, of=0, on=True, bri=255, frz=False, fx=0, pal=0,
                              col=[[0, 0, 0], [0, 0, 0], [0, 0, 0]], n=name),
                         {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
        time.sleep(1.5)
        send(s, {"psave": pid, "n": name, "ib": True, "sb": True})
        time.sleep(2.5)
        print("saved", pid, name)

    # 14's duration is only a cap: the usermod moves on once the text has scrolled through.
    # 16 gets 6 s: 3 s of temperature, then 3 s of humidity.
    pages, durs = [11, 12, 15, 13, 14], [50, 50, 50, 50, 150]
    if INDOOR_IN_LOOP:
        pages.insert(3, 16)
        durs.insert(3, 60)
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
