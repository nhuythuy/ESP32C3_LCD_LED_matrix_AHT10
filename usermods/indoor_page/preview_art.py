"""Preview the indoor page (indoor_art.h, with the weather page's digits) as text, the way
the 24x8 matrix will show it: icon, blank column, value centred in the 16 columns on the
right, rows 0..6 (row 7 is the presence marker's).

    python3 preview_art.py
"""
import re
from pathlib import Path

here = Path(__file__).parent
art = (here / "indoor_art.h").read_text()
wx = (here.parent / "weather_page" / "weather_art.h").read_text()


def block(src, name):
    body = re.search(r"\b%s\[[^\]]*\]\s*=\s*\{(.*?)\};" % name, src, re.S).group(1)
    return re.findall(r'"([^"]*)"', body)


digits = re.search(r"DIGITS\[11\]\[DIGIT_ROWS\]\s*=\s*\{(.*?)\n\};", wx, re.S).group(1)
glyphs = [re.findall(r'"([^"]*)"', line) for line in digits.splitlines() if '"' in line]
glyph = {c: glyphs[i] for i, c in enumerate("0123456789-")}
UNIT = {"deg": block(wx, "DEGREE"), "pct": block(art, "PERCENT")}


def frame(icon, value, unit):
    """Same arithmetic as drawValue() in indoor_page.cpp."""
    rows = [["." for _ in range(24)] for _ in range(8)]
    for y, line in enumerate(block(art, icon)):
        for x, c in enumerate(line):
            rows[y][x] = c
    parts = [glyph[c] for c in str(value)]
    width = sum(len(p[0]) + 1 for p in parts) + len(UNIT[unit][0])
    assert width <= 16, f"{value}{unit}: {width} px does not fit 16"
    x = 8 + max(0, (16 - width) // 2)
    for p in parts + [UNIT[unit]]:
        for y, line in enumerate(p):
            for dx, c in enumerate(line):
                if c == "#":
                    rows[y][x + dx] = "#"
        x += len(p[0]) + 1
    return ["".join(r) for r in rows], width


for icon, value, unit in [("HOUSE", 21, "deg"), ("DROP", 38, "pct"),
                          ("HOUSE", 17, "deg"), ("DROP", 99, "pct"), ("DROP", 8, "pct")]:
    rows, width = frame(icon, value, unit)
    print(f"{icon} {value}{'°' if unit == 'deg' else '%'} ({width} px)")
    print("\n".join("  " + r for r in rows))
print("widest temperature:", max(frame("HOUSE", t, "deg")[1] for t in range(-40, 81)), "px of 16 (-40..80)")
print("widest humidity:   ", max(frame("DROP", h, "pct")[1] for h in range(0, 100)), "px of 16 (0..99)")
