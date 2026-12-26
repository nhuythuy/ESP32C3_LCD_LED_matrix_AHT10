// Moon page
//
// Draws the "Moon" page (preset 17): the Moon as it looks tonight, 8x8 pixels, and how much
// of it is lit, e.g. "(disk) 97%". It follows the weather page in the loop.
//
// It fits 32 or 24 columns: the gap beside the disk is 3 columns where there is room and
// narrows to 1 on 24, where "97%" needs 8 + 1 + 15 = 24 columns; "100%", 4 columns wider
// still, is shown there as "100". With the panels stacked 8 wide, the disk alone.
//
// The phase is computed from the clock (moon_phase.h), so it needs no internet, only the
// correct time: until the clock has it, the page is skipped in the loop, like the date and
// time pages.
//
// The disk: the lit part pale yellow, the dark part a faint grey-blue, so the whole disk
// shows even at new moon. Edge pixels are blended from 16 samples each. Drawn as seen from
// the northern hemisphere (a waxing moon is lit on the right), and mirrored when WLED's
// latitude (Config -> Time & Macros) is south of the equator.
//
// Settings -> Usermods -> Moon: enabled, preset (17).
// JSON state (not saved), to see other phases:
//   {"Moon":{"elong":90}}   0 new, 90 first quarter, 180 full, 270 last quarter
//   {"Moon":{"elong":-1}}   back to the real moon

#include "wled.h"
#include "../weather_page/weather_art.h"  // digits, shared with the weather page
#include "../indoor_page/indoor_art.h"    // percent sign, shared with the indoor page
#include "moon_phase.h"

namespace {

constexpr int DISK    = 8;  // the disk's size in pixels: the matrix's height
constexpr int GAP_MAX = 3;  // blank columns between the disk and the number, given the room
constexpr int GAP_MIN = 1;  // ... and as few as this when there is not (24 columns)

// The layouts to try, widest first; the first that fits is drawn, and if none does, the
// disk alone.
struct Layout { int gap; bool percent; };
constexpr Layout LAYOUTS[] = {{GAP_MAX, true}, {GAP_MIN, true}, {GAP_MAX, false}, {GAP_MIN, false}};

constexpr uint8_t LIT[3]    = {255, 220, 140};  // sunlit: pale yellow
constexpr uint8_t SHADOW[3] = { 40,  40,  60};  // unlit: faint grey-blue (still level 1 at bri 20)
constexpr uint32_t COL_TEXT = RGBW32(255, 220, 140, 0);

constexpr uint32_t PHASE_EVERY_S = 60;  // the lit fraction changes ~0.2 % a minute at most

}  // namespace

class MoonPage : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];

    bool    enabled = true;
    uint8_t preset  = 17;

    moon::Phase phase = {0, 0, true};
    uint32_t phaseFor  = 0;     // toki second the phase was computed at; 0 = not yet
    float    testElong = -1;    // 0..360: show this phase instead of the real one

    // The disk's 64 colours, worked out once per phase rather than every frame (16 samples
    // and a square root per pixel cost real time without an FPU).
    uint32_t diskCol[DISK * DISK];
    float    diskElong  = -1;
    bool     diskMirror = false;

    uint8_t  lastPreset  = 0;
    bool     advanced    = false;
    uint32_t lastTrigger = 0;

    static bool timeKnown() { return toki.getTimeSource() > TOKI_TS_BAD; }
    bool onPage() const     { return preset && currentPreset == preset; }
    bool inPlaylist() const { return currentPlaylist >= 0; }
    bool testing() const    { return testElong >= 0; }

    // The phase to show, computed afresh (the Info page, which runs in the web server's task).
    moon::Phase current() const {
      if (!testing()) return moon::phaseAt(toki.second());
      moon::Phase p;
      p.elong  = testElong;
      p.lit    = (1.0f - cosf(float(moon::rad(testElong)))) / 2.0f;
      p.waxing = testElong < 180.0f;
      return p;
    }

    // The same, cached for a minute (drawing, every frame).
    moon::Phase shown() {
      if (testing()) return current();
      const uint32_t now = toki.second();
      if (!phaseFor || now - phaseFor >= PHASE_EVERY_S) {
        phase    = moon::phaseAt(now);
        phaseFor = now;
      }
      return phase;
    }

    void prepareDisk(float elong, bool mirror) {
      if (elong == diskElong && mirror == diskMirror) return;
      diskElong  = elong;
      diskMirror = mirror;
      for (int y = 0; y < DISK; y++)
        for (int x = 0; x < DISK; x++) {
          uint8_t lit, disk;
          moon::pixelCoverage(elong, mirror, x, y, DISK, lit, disk);
          const uint8_t dark = disk - lit;
          uint8_t c[3];
          for (int i = 0; i < 3; i++) c[i] = (LIT[i] * lit + SHADOW[i] * dark) / 16;
          diskCol[y * DISK + x] = RGBW32(c[0], c[1], c[2], 0);
        }
    }

    static void drawRows(const char *const *rows, int x0, int nRows, uint32_t col) {
      for (int y = 0; y < nRows; y++)
        for (int x = 0; rows[y][x]; x++)
          if (rows[y][x] != '.') strip.setPixelColorXY(x0 + x, y, col);
    }

  public:
    void setup() override {}

    void loop() override {
      if (!enabled) return;
      if (currentPreset != lastPreset) {
        lastPreset  = currentPreset;
        advanced    = false;
        lastTrigger = 0;
      }
      if (!onPage()) return;
      if (!timeKnown() && !testing()) {
        if (inPlaylist() && !advanced) {
          doAdvancePlaylist = true;  // the phase would be a guess: next page
          advanced = true;
        }
        return;
      }
      if (!lastTrigger || millis() - lastTrigger >= 1000) {  // draw at once, then each second
        lastTrigger = millis() | 1;
        strip.trigger();
      }
    }

    void handleOverlayDraw() override {
      if (!enabled || !onPage() || currentPreset != lastPreset || !strip.isMatrix) return;
      if (!timeKnown() && !testing()) return;
      const moon::Phase p = shown();
      prepareDisk(p.elong, latitude < 0);

      // "97%": the weather page's digits and the indoor page's percent sign.
      const int pct = constrain(int(lroundf(p.lit * 100)), 0, 100);
      char text[4];
      snprintf(text, sizeof(text), "%d", pct);
      int digitsW = 0;  // the digits with a blank column after each
      for (const char *c = text; *c; c++) digitsW += strlen(wx::DIGITS[*c - '0'][0]) + 1;

      const int w = Segment::maxWidth, h = Segment::maxHeight;
      const Layout *fit = nullptr;
      int textW = 0;
      for (const Layout &l : LAYOUTS) {
        textW = l.percent ? digitsW + int(strlen(indoor::PERCENT[0])) : digitsW - 1;
        if (DISK + l.gap + textW <= w) { fit = &l; break; }
      }
      int x = (w - (fit ? DISK + fit->gap + textW : DISK)) / 2;
      const int y0 = max(0, (h - DISK) / 2);
      for (int y = 0; y < DISK; y++)
        for (int dx = 0; dx < DISK; dx++)
          if (diskCol[y * DISK + dx]) strip.setPixelColorXY(x + dx, y0 + y, diskCol[y * DISK + dx]);
      if (!fit) return;
      x += DISK + fit->gap;
      for (const char *c = text; *c; c++) {
        const char *const *g = wx::DIGITS[*c - '0'];
        drawRows(g, x, wx::DIGIT_ROWS, COL_TEXT);
        x += strlen(g[0]) + 1;
      }
      if (fit->percent) drawRows(indoor::PERCENT, x, indoor::PERCENT_ROWS, wx::UNIT_COLOR);
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      if (timeKnown() || testing()) {
        const moon::Phase p = current();
        s += String(p.lit * 100, 0); s += F(" % lit, ");
        s += p.waxing ? F("waxing") : F("waning");
        s += F(" (elongation "); s += String(p.elong, 0); s += ')';
        if (testing()) s += F(" | test phase");
      } else {
        s += F("no correct time yet: page skipped");
      }
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull() || cmd["elong"].isNull()) return;
      const float e = cmd["elong"];
      testElong = (e >= 0 && e <= 360) ? fmodf(e, 360.0f) : -1;
      strip.trigger();
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_preset)]  = preset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      return complete;
    }
};

const char MoonPage::_name[]    PROGMEM = "Moon";
const char MoonPage::_enabled[] PROGMEM = "enabled";
const char MoonPage::_preset[]  PROGMEM = "preset";

static MoonPage moon_page;
REGISTER_USERMOD(moon_page);
