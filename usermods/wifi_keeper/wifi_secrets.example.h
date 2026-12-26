// TEMPLATE for wifi_secrets.h (same folder, git-ignored): the WiFi networks compiled into
// the firmware as defaults. Copy this file and fill in real networks:
//   cp wifi_secrets.example.h wifi_secrets.h
// The list has the same shape as WIFI_APS in the other projects' src/secrets.h, so that
// block can be pasted here as is. A blank ssid "" is skipped; "" as the password is an
// open network. At most WLED_MAX_WIFI_COUNT (8 here, set in platformio_override.ini) are
// used. Without this file the firmware builds with no defaults.
#pragma once

struct WifiCred {
  const char *ssid;
  const char *pass;
};
static const WifiCred WIFI_APS[] = {
  {"Home_2G", "home-password"},
  {"Phone_hotspot", "hotspot-password"},
  {"", ""},
};
