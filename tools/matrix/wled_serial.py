"""Talk to WLED's JSON state API over USB serial.

WLED reads a line starting with '{' on its serial port as a JSON state command, the same
as POST /json/state, and answers with {"state":..., "info":...} when the command contains
"v": true. Useful when the PC cannot reach the board over WiFi.

The port must be opened with DTR and RTS both asserted *before* open(): with them low,
pyserial drops DTR while RTS is still high, the board's auto-reset circuit pulses EN and
WLED reboots.

Serial reaches *state* only (segments, presets, brightness, ...). Config -- LED count,
current limit, 2D layout, time zone, buttons -- is set from the web UI / app.

A "v": true reply is ~2 KB, which takes ~170 ms at 115200 baud, and WLED's loop waits for
it. Poll every few seconds at most while timing anything on the panels: polling several
times a second visibly slows the effects (a 10.8 s greeting scroll took 14.6 s).

    python3 wled_serial.py '{"v":true}'           # print a status summary
    python3 wled_serial.py '{"bri":90}'           # send any state command
"""
import glob
import json
import sys
import time

import serial  # pyserial


def open_port(port=None):
    s = serial.Serial()
    s.port = port or sorted(glob.glob("/dev/ttyUSB*"))[0]
    s.baudrate, s.timeout = 115200, 0.2
    s.dtr = True  # both high before open(), or the board resets
    s.rts = True
    s.open()
    return s


def send(s, cmd, wait=3.0):
    """Send one JSON command; return the first JSON reply line (dict) or None."""
    if not isinstance(cmd, str):
        cmd = json.dumps(cmd)
    s.reset_input_buffer()
    s.write(cmd.encode() + b"\n")
    buf, end = b"", time.time() + wait
    while time.time() < end:
        buf += s.read(4096)
        for line in buf.decode(errors="replace").splitlines():
            line = line.strip()
            if line.startswith("{") and line.endswith("}"):
                try:
                    return json.loads(line)
                except json.JSONDecodeError:  # a garbled line: keep reading
                    pass
    return None


def summary(reply):
    info, state = reply["info"], reply["state"]
    leds = info["leds"]
    segs = [s.get("n") if s["fx"] == 122 else f"fx{s['fx']}" for s in state["seg"]]
    return (f"{info['time']} | up {info['uptime']} s | bri {state['bri']} | "
            f"{leds['pwr']}/{leds['maxpwr']} mA | boot preset {leds.get('bootps')} | "
            f"playlist {state.get('pl')} | {info.get('u', {}).get('Presence')} | {segs}")


if __name__ == "__main__":
    cmd = json.loads(sys.argv[1]) if len(sys.argv) > 1 else {}
    cmd["v"] = True  # ask for state + info back
    port = open_port()
    reply = send(port, cmd)
    port.close()
    print(summary(reply) if reply else "no reply")
