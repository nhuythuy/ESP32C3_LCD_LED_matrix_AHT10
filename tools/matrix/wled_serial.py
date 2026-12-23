"""Talk to WLED's JSON state API over USB serial.

WLED reads a line starting with '{' on its serial port as a JSON state command, the same
as POST /json/state, and answers with {"state":..., "info":...} when the command contains
"v": true. Useful when the PC cannot reach the board over WiFi.

The port must be opened with DTR and RTS both asserted *before* open(): with them low,
pyserial drops DTR while RTS is still high, the board's auto-reset circuit pulses EN and
WLED reboots. (The ESP32-C3's native USB has no such circuit, but its USB-serial block
copies it: RTS without DTR resets the chip just the same.)

The port is the first /dev/ttyACM* (ESP32-C3, native USB), else the first /dev/ttyUSB*
(classic ESP32 with a USB-serial chip).

Serial reaches *state* only (segments, presets, brightness, ...). Config -- LED count,
current limit, 2D layout, time zone, buttons -- is set from the web UI / app.

Commands go out in 64-byte pieces, 25 ms apart. The ESP32-C3's native USB serial keeps only
256 received bytes and drops whatever arrives while they wait to be read: sent at USB speed,
a 1.5 KB preset command lost its middle, WLED couldn't parse it, and the preset was saved
from whatever the panels showed instead. (The classic ESP32's USB-serial chip at 115200
baud fed the bytes slowly enough on its own.) WLED starts reading at its next loop and then
waits up to 100 ms for each further byte, so 25 ms gaps are safe.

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

CHUNK = 64          # bytes per piece: one USB packet
CHUNK_GAP_S = 0.025


def open_port(port=None):
    s = serial.Serial()
    s.port = port or (sorted(glob.glob("/dev/ttyACM*")) + sorted(glob.glob("/dev/ttyUSB*")))[0]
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
    data = cmd.encode() + b"\n"
    for i in range(0, len(data), CHUNK):
        s.write(data[i:i + CHUNK])
        s.flush()
        if i + CHUNK < len(data):
            time.sleep(CHUNK_GAP_S)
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
            f"playlist {state.get('pl')} | {info.get('u', {}).get('Indoor')} | {segs}")


if __name__ == "__main__":
    cmd = json.loads(sys.argv[1]) if len(sys.argv) > 1 else {}
    cmd["v"] = True  # ask for state + info back
    port = open_port()
    reply = send(port, cmd)
    port.close()
    print(summary(reply) if reply else "no reply")
