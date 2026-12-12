"""Recreate the clock presets on the board over USB serial (see ../../ESP32_LED_matrix.md).

   11 Date       DD / MM / YY, amber (so it can't be mistaken for the time)
   12 Time       HH / MM / SS, green
   13 Animation  stored as a raw API call, so the random effect (one of 8 non-audio 2D
                 effects, IDs 176-183) and palette (6-59) are re-rolled every time
   10 Auto       playlist 11 -> 12 -> 13, 5 s each, forever; made the boot preset

Presets live in the board's file system, not in this repo: run this after a flash erase
or on a new board, once LED count, 2D layout and current limit are set in the app.

    python3 setup_presets.py
"""
import json
import time

from wled_serial import open_port, send, summary

GREEN, AMBER = [0, 255, 0], [255, 110, 0]
BRIGHTNESS = 90  # keeps the busiest digits (08:08:08) under the 450 mA limit


def text_seg(i, y, name, col):
    """One 8x8 panel of static Scrolling Text: two digits in font 0 are 7 px wide, so they
    fit the panel and WLED centres them instead of scrolling."""
    return {"id": i, "start": 0, "stop": 8, "startY": y, "stopY": y + 8, "grp": 1, "spc": 0, "of": 0,
            "on": True, "bri": 255, "frz": False, "fx": 122, "sx": 128, "ix": 128,
            "c1": 0, "c2": 0, "c3": 16, "o1": False, "o2": False, "o3": False, "pal": 0,
            "rev": False, "rY": False, "mi": False, "mY": False,
            "col": [col, [0, 0, 0], [0, 0, 0]], "n": name}


def text_preset(s, pid, name, tokens, col):
    send(s, {"on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [text_seg(k, 8 * k, tokens[k], col) for k in range(3)]})
    time.sleep(1.5)
    send(s, {"psave": pid, "n": name, "ib": True, "sb": True})
    time.sleep(2.5)  # state presets are saved asynchronously
    print("saved", pid, name)


def main():
    s = open_port()
    text_preset(s, 11, "Date", ["#DD0", "#MO0", "#YY"], AMBER)
    text_preset(s, 12, "Time", ["#HH0", "#MM0", "#SS0"], GREEN)

    send(s, {"psave": 13, "n": "Animation", "o": True, "on": True, "bri": BRIGHTNESS, "transition": 0,
             "seg": [{"id": 0, "start": 0, "stop": 8, "startY": 0, "stopY": 24, "grp": 1, "spc": 0, "of": 0,
                      "on": True, "bri": 255, "frz": False, "fx": "176~184r", "fxdef": True,
                      "pal": "6~60r", "rev": False, "rY": False, "mi": False, "mY": False},
                     {"id": 1, "stop": 0}, {"id": 2, "stop": 0}]})
    time.sleep(2.5)
    print("saved 13 Animation")

    send(s, {"psave": 10, "n": "Auto", "o": True, "on": True, "bootps": 10,
             "playlist": {"ps": [11, 12, 13], "dur": [50, 50, 50], "transition": [0, 0, 0],
                          "repeat": 0, "end": 0, "r": False}})
    time.sleep(2.5)
    print("saved 10 Auto (playlist), boot preset 10")

    for _ in range(8):  # watch it cycle
        reply = send(s, '{"v":true}')
        if reply:
            print(summary(reply))
        time.sleep(2.5)
    s.close()


if __name__ == "__main__":
    main()
