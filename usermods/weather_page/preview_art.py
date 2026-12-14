"""Preview the weather page's pixel art (weather_art.h) as text, the way the 24x8 matrix
will show it: icon, blank column, temperature centred in the 16 columns on the right.

    python3 preview_art.py
"""
import re
from pathlib import Path

src = Path(__file__).with_name("weather_art.h").read_text()


def block(name):
    body = re.search(r"\b%s\[[^\]]*\]\s*=\s*\{(.*?)\};" % name, src, re.S).group(1)
    return re.findall(r'"([^"]*)"', body)


digits = re.search(r"DIGITS\[11\]\[DIGIT_ROWS\]\s*=\s*\{(.*?)\n\};", src, re.S).group(1)
glyphs = [re.findall(r'"([^"]*)"', line) for line in digits.splitlines() if '"' in line]
glyph = {c: glyphs[i] for i, c in enumerate("0123456789-")}
glyph["d"] = block("DEGREE")


def temp_columns(t):
    text = str(round(t)) if round(t) != 0 else "0"
    parts = [glyph[c] for c in text] + [glyph["d"]]
    width = sum(len(p[0]) for p in parts) + len(parts) - 1
    return parts, width


def frame(icon, t):
    rows = [["." for _ in range(24)] for _ in range(8)]
    for y, line in enumerate(block(icon)):
        for x, c in enumerate(line):
            rows[y][x] = c
    parts, width = temp_columns(t)
    assert width <= 16, f"{t}: {width} px does not fit 16"
    x = 8 + (16 - width) // 2
    for p in parts:
        for y, line in enumerate(p):
            for dx, c in enumerate(line):
                if c == "#":
                    rows[y][x + dx] = "#"
        x += len(p[0]) + 1
    return ["".join(r) for r in rows], width


for icon, t in [("SUN", 23.4), ("MOON", -5), ("PARTLY_DAY", 8), ("PARTLY_NIGHT", 0.4), ("CLOUD", -12.6),
                ("FOG", 4), ("RAIN_CLOUD", 13), ("THUNDER", 19), ("CLOUD", -25), ("CLOUD", 67890)][:9]:
    rows, width = frame(icon, t)
    print(f"{icon} {t} ({width} px)")
    print("\n".join("  " + r for r in rows))
print("widest:", max(temp_columns(t)[1] for t in range(-40, 41)), "px of 16 (-40..40)")
