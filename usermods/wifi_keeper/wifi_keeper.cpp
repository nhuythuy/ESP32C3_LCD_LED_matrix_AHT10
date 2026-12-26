// WiFi keeper
//
// Keeps the WiFi networks entered in WLED (Config -> WiFi Setup) safe from anything that
// wipes WLED's file system -- a factory reset, a damaged file system -- where WLED keeps
// them (cfg.json + wsec.json).
//
//   - Copy: every 10 s the networks WLED has are compared with a copy in NVS, the ESP32's
//     separate key-value flash area that a file-system wipe doesn't touch, and the copy is
//     rewritten when they differ (a network added, a password changed, one removed in the
//     app -- removing one there counts as asking for it to go). Writes happen only on a
//     change, so the flash isn't worn.
//   - Restore: at boot, if WLED has no network at all (just wiped), the copy is put back
//     and saved to WLED's own files, so the board rejoins WiFi by itself.
//   - An empty list is never copied: a wipe can't erase the copy.
//
// Built-in networks: wifi_secrets.h in this folder (git-ignored; template
// wifi_secrets.example.h) compiles a list of networks into the firmware as defaults.
//   - A board with no network at all and no copy to restore (new, or fully erased) starts
//     with that list, so it joins whichever of them is in reach without any setup.
//   - When the list compiled in changes (a firmware with a new network or password), it is
//     merged into WLED's list once: networks WLED lacks are added, a known one gets the
//     built-in password. A network deleted in the app stays deleted until the built-in
//     list changes again (NVS remembers a hash of the list last merged).
//   - Put the usual network first. WLED keeps to an earlier entry unless a later one is
//     clearly stronger, and in testing a fresh board joined VNNO_BM at -78 dBm, listed
//     before VNNO_2G, which it heard at -63.
// Without wifi_secrets.h the firmware builds with no defaults and behaves as before.
//
// Transmit power: -D WIFI_KEEPER_TXPWR=N (quarter dBm) is the power a board gets whenever
// it starts from an empty WLED config -- new, erased, or wiped and restored from the copy --
// instead of WLED's own default (8.5 dBm on the C3 with LOLIN_WIFI_FIX). A power saved
// later, in the app or with "txpwr" below, is left alone. 0 or unset: WLED's default.
//
// Only names and passwords are kept (not fixed IP settings), up to WLED_MAX_WIFI_COUNT.
// The copy is as private as WLED's own wsec.json: plain text in this board's flash. A full
// flash erase (esptool erase_flash) clears NVS too; then only the built-in list is left.
//
// Info page: how many networks the copy holds and how many are built in (never their names
// or passwords), whether it restored or merged them at this boot, and the WiFi transmit
// power (the radio's actual / WLED's setting, in dBm). JSON state:
//   {"WiFiKeeper":{"forget":true}}   delete the copy (WLED's own list is left alone; the
//                                    copy is made again from it within 10 s)
//   {"WiFiKeeper":{"txpwr":44}}      set WLED's transmit power, in quarter dBm (8 = 2 dBm ..
//                                    78 = 19.5 dBm; 34 = 8.5, 44 = 11, 52 = 13), saved, and
//                                    reconnect. WLED offers it only in its web settings,
//                                    which a board that can't join WiFi never reaches.

#include "wled.h"
#include <Preferences.h>

#ifndef WIFI_KEEPER_TXPWR
  #define WIFI_KEEPER_TXPWR 0
#endif
static_assert(WIFI_KEEPER_TXPWR == 0 || (WIFI_KEEPER_TXPWR >= WIFI_POWER_2dBm && WIFI_KEEPER_TXPWR <= WIFI_POWER_19_5dBm),
              "WIFI_KEEPER_TXPWR: quarter dBm, 8..78");

#if __has_include("wifi_secrets.h")
  #include "wifi_secrets.h"
  #define WIFI_KEEPER_DEFAULTS 1
#else
  #define WIFI_KEEPER_DEFAULTS 0
#endif

class WiFiKeeper : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static constexpr const char *NVS_NAMESPACE = "wifikeep";
    static constexpr const char *NVS_DEFAULTS  = "wifidefs";  // own namespace: "forget" keeps it
    static constexpr uint32_t CHECK_MS = 10000;

    struct Net {
      char ssid[33];
      char pass[65];
    };

    bool     enabled   = true;
    Net      kept[WLED_MAX_WIFI_COUNT];
    uint8_t  nKept     = 0;
    bool     restored  = false;  // put the copy back at this boot
    uint8_t  nDefaults = 0;      // built-in networks (wifi_secrets.h), blanks not counted
    bool     defsLoaded = false; // started from the built-in list at this boot
    uint8_t  defsMerged = 0;     // networks the built-in list added or updated at this boot
    uint32_t lastCheck = 0;
    uint16_t saves     = 0;      // copies written since boot

#if WIFI_KEEPER_DEFAULTS
    static uint8_t countDefaults() {
      uint8_t n = 0;
      for (const auto &d : WIFI_APS) if (d.ssid[0]) n++;
      return n;
    }

    // FNV-1a over every name and password, so any change to the list changes the hash.
    static uint32_t defaultsHash() {
      uint32_t h = 2166136261u;
      auto add = [&h](const char *s) {
        for (; *s; s++) h = (h ^ uint8_t(*s)) * 16777619u;
        h = (h ^ 0xFFu) * 16777619u;  // separator: "ab","c" differs from "a","bc"
      };
      for (const auto &d : WIFI_APS) { add(d.ssid); add(d.pass); }
      return h;
    }

    // The built-in networks into WLED's list: one it lacks is added (while there's room),
    // a known one gets the built-in password. Returns how many changed.
    static uint8_t mergeDefaults() {
      uint8_t changed = 0;
      for (const auto &d : WIFI_APS) {
        if (!d.ssid[0]) continue;
        WiFiConfig *known = nullptr;
        for (auto &w : multiWiFi)
          if (!strncmp(w.clientSSID, d.ssid, sizeof(w.clientSSID) - 1)) { known = &w; break; }
        if (known) {
          if (strncmp(known->clientPass, d.pass, sizeof(known->clientPass) - 1)) {
            strlcpy(known->clientPass, d.pass, sizeof(known->clientPass));
            changed++;
          }
        } else if (multiWiFi.size() < WLED_MAX_WIFI_COUNT) {
          multiWiFi.emplace_back(d.ssid, d.pass);
          changed++;
        }
      }
      return changed;
    }

    void applyDefaults() {
      nDefaults = countDefaults();
      if (!nDefaults) return;
      // Nothing configured and nothing restored: start from the built-in list. (WLED's
      // list is never left empty: everything reads multiWiFi[0].)
      if (!isWiFiConfigured()) {
        multiWiFi.clear();
        mergeDefaults();
        defsLoaded       = true;
        configNeedsWrite = true;
      }
      // A built-in list not merged before: merge it once.
      Preferences p;
      if (!p.begin(NVS_DEFAULTS, false)) return;
      const uint32_t h = defaultsHash();
      if (p.getUInt("hash", 0) != h) {
        if (!defsLoaded) defsMerged = mergeDefaults();
        if (defsMerged) configNeedsWrite = true;
        p.putUInt("hash", h);
      }
      p.end();
    }
#endif

    void load() {
      Preferences p;
      nKept = 0;
      if (!p.begin(NVS_NAMESPACE, true)) return;  // read-only; fails if never written
      const uint8_t n = min<uint8_t>(p.getUChar("n", 0), WLED_MAX_WIFI_COUNT);
      for (uint8_t i = 0; i < n; i++) {
        char key[6];
        snprintf(key, sizeof(key), "net%u", i);
        if (p.getBytes(key, &kept[nKept], sizeof(Net)) == sizeof(Net)) {
          kept[nKept].ssid[32] = kept[nKept].pass[64] = 0;
          if (kept[nKept].ssid[0]) nKept++;
        }
      }
      p.end();
    }

    void save(const Net *nets, uint8_t n) {
      Preferences p;
      if (!p.begin(NVS_NAMESPACE, false)) return;
      p.clear();
      for (uint8_t i = 0; i < n; i++) {
        char key[6];
        snprintf(key, sizeof(key), "net%u", i);
        p.putBytes(key, &nets[i], sizeof(Net));
      }
      p.putUChar("n", n);
      p.end();
      memcpy(kept, nets, n * sizeof(Net));
      nKept = n;
      saves++;
    }

    // The real networks WLED has now (skipping empty and placeholder entries).
    static uint8_t current(Net *out) {
      uint8_t n = 0;
      for (const auto &w : multiWiFi) {
        if (n >= WLED_MAX_WIFI_COUNT) break;
        if (!w.clientSSID[0] || !strcmp_P(w.clientSSID, PSTR(DEFAULT_CLIENT_SSID))) continue;
        memset(&out[n], 0, sizeof(Net));
        strlcpy(out[n].ssid, w.clientSSID, sizeof(out[n].ssid));
        strlcpy(out[n].pass, w.clientPass, sizeof(out[n].pass));
        n++;
      }
      return n;
    }

    bool differs(const Net *nets, uint8_t n) const {
      if (n != nKept) return true;
      for (uint8_t i = 0; i < n; i++)
        if (strcmp(nets[i].ssid, kept[i].ssid) || strcmp(nets[i].pass, kept[i].pass)) return true;
      return false;
    }

  public:
    void setup() override {
      if (!enabled) return;
      load();
      // WLED read its config before usermods start, and connects only from its loop: a
      // list put back here is the one it first tries.
      if (!isWiFiConfigured() && nKept) {
        multiWiFi.clear();
        for (uint8_t i = 0; i < nKept; i++) multiWiFi.emplace_back(kept[i].ssid, kept[i].pass);
        restored         = true;
        configNeedsWrite = true;  // back into cfg.json + wsec.json
      }
#if WIFI_KEEPER_DEFAULTS
      applyDefaults();  // after the restore: a restored list is configured, not replaced
#endif
      // An empty config had no saved power either: the build's, from the first connect on
      // (WLED applies txPower on every WiFi.begin, from its loop).
      if (WIFI_KEEPER_TXPWR && (restored || defsLoaded)) {
        txPower          = WIFI_KEEPER_TXPWR;
        configNeedsWrite = true;
      }
    }

    void loop() override {
      if (!enabled || millis() - lastCheck < CHECK_MS) return;
      lastCheck = millis();
      static Net now[WLED_MAX_WIFI_COUNT];  // static: ~0.8 KB with 8 networks, off the stack
      const uint8_t n = current(now);
      if (n && differs(now, n)) save(now, n);  // never copy an empty list
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(F("WiFi keeper"));
      if (!enabled) { info.add(F("disabled")); return; }
      String s = String(nKept) + (nKept == 1 ? F(" network kept") : F(" networks kept"));
      if (restored) s += F(", restored them at this boot");
      s += F(", "); s += nDefaults; s += F(" built in");
      if (defsLoaded) s += F(", started from them");
      else if (defsMerged) { s += F(", "); s += defsMerged; s += F(" merged at this boot"); }
      s += F(" | TX "); s += String(WiFi.getTxPower() / 4.0f, 1);
      s += F(" / "); s += String(txPower / 4.0f, 1); s += F(" dBm");
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      const int tx = cmd["txpwr"] | 0;
      if (tx) {
        txPower = constrain(tx, int(WIFI_POWER_2dBm), int(WIFI_POWER_19_5dBm));
        configNeedsWrite = true;
        forceReconnect   = true;  // WLED's reconnect applies txPower
      }
      if (!(cmd["forget"] | false)) return;
      Preferences p;
      if (p.begin(NVS_NAMESPACE, false)) { p.clear(); p.end(); }
      nKept     = 0;
      lastCheck = millis();
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      return getJsonValue(top[FPSTR(_enabled)], enabled);
    }
};

const char WiFiKeeper::_name[]    PROGMEM = "WiFiKeeper";
const char WiFiKeeper::_enabled[] PROGMEM = "enabled";

static WiFiKeeper wifi_keeper;
REGISTER_USERMOD(wifi_keeper);
