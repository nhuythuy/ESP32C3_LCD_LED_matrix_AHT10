// Matrix layout
//
// WLED has no build-time default for its 2D layout, so a freshly flashed board treats the
// panels as one 256-LED strip until someone fills in Config -> 2D Configuration. On the
// first boot this mod fills it in instead: MATRIX_PANELS (build flag, 4) 8x8 panels side by
// side, panel 0 on the left, each wired as these panels are -- first LED bottom-left,
// vertical columns, not serpentine (found with a corner-pixel test on the classic-ESP32
// build). It runs once: after that the 2D Configuration page rules, and a layout changed
// or switched off there stays as it is.
//
// The same first boot also sets WLED's startup brightness to MATRIX_FIRST_BRI (20) in place
// of WLED's 128: the panels run off USB, and until the presets exist WLED lights all of
// them in its warm orange.
//
// One firmware drives both matrices -- 4 panels (32x8) and 3 panels (24x8). The panel count
// can't be detected: WS2812B data only flows one way, so nothing tells the board how many
// LEDs hang on the line. It is set once per board instead, and it lives in cfg.json, which a
// firmware upload (USB or OTA) leaves alone; only a flash erase brings back MATRIX_PANELS.
//
// JSON state (works over USB serial, for when the PC isn't on the board's WiFi):
//   {"Matrix":{"panels":3}}   this many panels side by side: sets the LED count (64 a panel)
//                             and the 2D layout, now; saved. Then run setup_presets.py, which
//                             lays the pages out for the new width.

#include "wled.h"

#ifndef MATRIX_PANELS
  #define MATRIX_PANELS 4
#endif
#ifndef MATRIX_FIRST_BRI
  #define MATRIX_FIRST_BRI 20
#endif

constexpr uint16_t PANEL_LEDS = 64;  // 8x8

class MatrixLayout : public Usermod {
  private:
    static const char _name[];
    static const char _applied[];

    bool    applied = false;  // saved: the first-boot layout has been set (or wasn't needed)
    uint8_t pending = 0;      // panels to lay out on the next loop()

    void layOut(uint8_t n) {
      n = constrain(n, 1, WLED_MAX_PANELS);
      strip.isMatrix = true;
      strip.panel.clear();
      strip.panel.reserve(n);
      for (uint8_t k = 0; k < n; k++) {
        WS2812FX::Panel p;  // 8x8
        p.xOffset     = 8 * k;
        p.yOffset     = 0;
        p.bottomStart = true;
        p.rightStart  = false;
        p.vertical    = true;
        p.serpentine  = false;
        strip.panel.push_back(p);
      }
      // As the 2D settings page does it (set.cpp).
      strip.suspend();
      strip.waitForIt();
      strip.deserializeMap();        // also runs setUpMatrix()
      strip.makeAutoSegments(true);  // segments for the new geometry
      strip.resume();
      applied = true;
      configNeedsWrite = true;
    }

    // Sets the strip's LED count when it is the board's one digital output, as saving the LED
    // settings page does: the strip is rebuilt at the end of this loop pass (wled.cpp).
    // Returns true if a rebuild was queued.
    static bool resizeStrip(uint16_t len) {
      if (BusManager::getNumBusses() != 1) return false;  // several outputs: the settings page's job
      const Bus *b = BusManager::getBus(0);
      if (!b || !b->isDigital() || b->getLength() == len) return false;
      uint8_t pins[OUTPUT_MAX_PINS] = {255, 255, 255, 255, 255};
      b->getPins(pins);
      busConfigs.clear();
      busConfigs.emplace_back(b->getType(), pins, b->getStart(), len, b->getColorOrder(), b->isReversed(),
                              b->skippedLeds(), b->getAutoWhiteMode(), b->getFrequency(),
                              b->getLEDCurrent(), b->getMaxCurrent(), b->getDriverType(), b->getCustomText());
      doInitBusses = true;
      return true;
    }

  public:
    void setup() override {
      if (applied) return;
      if (strip.isMatrix) {  // someone set a layout before this mod ran: keep it
        applied = true;
        configNeedsWrite = true;
        return;
      }
      pending = MATRIX_PANELS;
      briS = MATRIX_FIRST_BRI;  // saved with the layout
      if (bri) {
        bri = briS;
        stateUpdated(CALL_MODE_INIT);
      }
    }

    void loop() override {
      if (!pending || doInitBusses) return;  // a strip rebuild is due: wait for it
      // LED count first; the layout on a later pass, once the strip has been rebuilt with it.
      if (resizeStrip(constrain(pending, 1, WLED_MAX_PANELS) * PANEL_LEDS)) return;
      layOut(pending);
      pending = 0;
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!strip.isMatrix) { info.add(F("not a matrix (2D off)")); return; }
      String s;
      s += strip.panel.size(); s += F(" panels, ");
      s += Segment::maxWidth; s += 'x'; s += Segment::maxHeight;
      s += F(", "); s += strip.getLength(); s += F(" LEDs");
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      const int n = cmd["panels"] | 0;
      if (n > 0) pending = n;  // applied from loop(), not in the middle of a JSON request
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_applied)] = applied;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // first boot: WLED saves the defaults
      return getJsonValue(top[FPSTR(_applied)], applied);
    }
};

const char MatrixLayout::_name[]    PROGMEM = "Matrix";
const char MatrixLayout::_applied[] PROGMEM = "applied";

static MatrixLayout matrix_layout;
REGISTER_USERMOD(matrix_layout);
