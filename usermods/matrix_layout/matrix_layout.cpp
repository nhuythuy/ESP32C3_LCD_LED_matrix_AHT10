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
// JSON state (works over USB serial, for when the PC isn't on the board's WiFi):
//   {"Matrix":{"panels":4}}   lay out this many panels side by side now; saved

#include "wled.h"

#ifndef MATRIX_PANELS
  #define MATRIX_PANELS 4
#endif
#ifndef MATRIX_FIRST_BRI
  #define MATRIX_FIRST_BRI 20
#endif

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
      if (!pending) return;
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
