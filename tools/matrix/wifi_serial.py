"""Give the board a WiFi network over USB serial, for when its setup access point (WLED-AP)
can't be reached. Uses Improv, the serial provisioning protocol WLED speaks: the network
goes into WiFi slot 1 (replacing what is there), WLED saves it and reconnects, then
answers with its address.

    python3 wifi_serial.py VNNO_2G        # asks for the password, not echoed

The password is read at a hidden prompt, never from the command line, and goes only to the
board (where the wifi_keeper usermod also copies it into NVS).

If the board sees the network but doesn't join, try another transmit power (see
ESP32C3_LCD_LED_matrix_AHT10.md, "WiFi"):

    python3 wled_serial.py '{"WiFiKeeper":{"txpwr":52}}'   # 13 dBm
"""
import getpass
import re
import sys
import time

from wled_serial import open_port, send


def improv_wifi_packet(ssid: bytes, password: bytes) -> bytes:
    data = bytes([len(ssid)]) + ssid + bytes([len(password)]) + password
    # "IMPROV", version 1, type 3 (RPC command), length, command 1 (send WiFi), data length
    pkt = b"IMPROV" + bytes([1, 3, 2 + len(data), 1, len(data)]) + data
    return pkt + bytes([sum(pkt) & 0xFF])


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    ssid = sys.argv[1].encode()
    password = getpass.getpass(f"Password for {sys.argv[1]}: ").encode()
    if len(ssid) > 32 or len(password) > 64:
        sys.exit("SSID is at most 32 bytes, the password at most 64")
    s = open_port()
    s.reset_input_buffer()
    s.write(improv_wifi_packet(ssid, password))  # ~40-100 bytes: fits the C3's 256-byte buffer
    s.flush()
    del password
    print("sent; waiting up to 60 s for the board to join ...")
    buf, end = b"", time.time() + 60
    while time.time() < end:
        buf += s.read(1024)
        m = re.search(rb"http://(\d+\.\d+\.\d+\.\d+)", buf)
        if m:
            print("joined:", m.group(1).decode())
            break
    else:
        reply = send(s, {"v": True})
        wifi = reply["info"].get("wifi", {}) if reply else {}
        print("not joined yet. Signal seen:", wifi.get("rssi"), "dBm at", wifi.get("bssid") or "-",
              "| WLED keeps trying; see the WiFi notes if it never does")
    s.close()


if __name__ == "__main__":
    main()
