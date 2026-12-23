"""Preview the indoor page (indoor_art.h, with the weather page's digits) as text, the way
the matrix will show it, rows 0..6:
  - 32x8: temperature and humidity side by side, centred together;
  - 24x8: icon, blank column, the value centred in the 16 columns on the right, in turn.

    python3 preview_art.py
"""
import re
from pathlib import Path

here = Path(__file__).parent
art = (here / "indoor_art.h").read_text()
wx = (here.parent / "weather_page" / "weather_art.h").read_text()
SIDE_GAP = 3  # as in indoor_page.cpp


def block(src, name):
    body = re.search(r"\b%s\[[^\]]*\]\s*=\s*\{(.*?)\};" % name, src, re.S).group(1)
    return re.findall(r'"([^"]*)"', body)


digits = re.search(r"DIGITS\[11\]\[DIGIT_ROWS\]\s*=\s*\{(.*?)\n\};", wx, re.S).group(1)
glyphs = [re.findall(r'"([^"]*)"', line) for line in digits.splitlines() if '"' in line]
glyph = {c: glyphs[i] for i, c in enumerate("0123456789-")}
UNIT = {"deg": block(wx, "DEGREE"), "pct": block(art, "PERCENT")}


def value_parts(value, unit):
    parts = [glyph[c] for c in str(value)] + [UNIT[unit]]
    width = sum(len(p[0]) + 1 for p in parts[:-1]) + len(parts[-1][0])
    return parts, width


def draw(rows, x, parts, mark):
    for p in parts:
        for y, line in enumerate(p):
            for dx, c in enumerate(line):
                if c == "#" and 0 <= x + dx < len(rows[0]):
                    rows[y][x + dx] = mark
        x += len(p[0]) + 1


def frame(w, temp, hum, show_temp=True):
    """Same arithmetic as handleOverlayDraw() in indoor_page.cpp. 'T' marks temperature
    pixels and 'H' humidity, so the two colours can be told apart."""
    rows = [["." for _ in range(w)] for _ in range(8)]
    tp, tw = value_parts(temp, "deg")
    hp, hw = value_parts(hum, "pct")
    if tw + 1 + hw <= w:
        gap = min(SIDE_GAP, w - tw - hw)
        x = (w - tw - gap - hw) // 2
        draw(rows, x, tp, "T")
        draw(rows, x + tw + gap, hp, "H")
        return ["".join(r) for r in rows], tw + gap + hw
    icon = block(art, "HOUSE" if show_temp else "DROP")
    for y, line in enumerate(icon):
        for x, c in enumerate(line):
            rows[y][x] = c
    parts, width = (tp, tw) if show_temp else (hp, hw)
    room = max(16, w - 8)
    draw(rows, 8 + max(0, (room - width) // 2), parts, "T" if show_temp else "H")
    return ["".join(r) for r in rows], width


for temp, hum in [(22, 45), (17, 99), (-5, 8)]:
    rows, width = frame(32, temp, hum)
    print(f"32x8: {temp}° {hum}% ({width} px)")
    print("\n".join("  " + r for r in rows))
for show_temp in (True, False):
    rows, width = frame(24, 21, 38, show_temp)
    print(f"24x8: {'21°' if show_temp else '38%'} ({width} px)")
    print("\n".join("  " + r for r in rows))
widest = max(frame(32, t, h)[1] for t in range(-9, 100) for h in range(0, 100))
print("widest pair on 32x8:", widest, "px of 32 (-9..99 deg, 0..99 %)")
