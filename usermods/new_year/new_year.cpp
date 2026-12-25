// New Year countdown and fireworks
//
// 31 December, 23:59:50: the panels count down the last ten seconds, 10 to 1, in the weather
// page's big digits -- gold, the last three red, each flaring up as its second starts and
// fading through it -- over a bar on the bottom row that shrinks to nothing at midnight.
// At midnight: fireworks (preset 19, WLED's "PS Fireworks") for a minute (fireworks-s),
// with the new year in big digits over them for the first 10 s; then back to the boot
// preset (Auto).
//
// It runs only while the clock has the correct time and the panels are on: switched off,
// they stay off. It interrupts whatever is showing; a page picked in the app during that
// minute gives way to Auto at the end, as auto_return would do 10 minutes later anyway.
//
// The countdown page is a black canvas (preset 18). The mod clears the frame before drawing,
// so the countdown shows even if that preset is missing. PS Fireworks sizes its rockets for
// tall matrices; preset 19's short fuse (custom1 18) makes them burst 2-6 rows up, inside
// the 8 rows (see tools/matrix/setup_presets.py).
//
// Settings -> Usermods -> NewYear: enabled, countdown-preset (18), fireworks-preset (19),
// fireworks-s (60).
// JSON state, to rehearse any day:
//   {"NewYear":{"test":true}}    the whole show now: 10 s countdown, fireworks, back to Auto
//   {"NewYear":{"test":false}}   stop it (back to Auto)

#include "wled.h"
#include "../weather_page/weather_art.h"  // the digits, shared with the weather page

namespace {

constexpr int32_t  COUNT_MS = 10000;  // the countdown: the last 10 s of the year
constexpr uint32_t YEAR_MS  = 10000;  // the new year's digits over the fireworks

constexpr uint32_t COL_COUNT = RGBW32(255, 170,   0, 0);  // gold
constexpr uint32_t COL_LAST  = RGBW32(255,  30,   0, 0);  // red: 3, 2, 1
constexpr uint32_t COL_BAR   = RGBW32(120,  60,   0, 0);  // dim amber
constexpr uint32_t COL_YEAR  = RGBW32(255, 190,  40, 0);  // gold

constexpr int MAX_W = 64;  // widest matrix the year's outline mask covers

}  // namespace

class NewYear : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _countdownPreset[];
    static const char _fireworksPreset[];
    static const char _fireworksS[];

    enum class Stage : uint8_t { Idle, Countdown, Fireworks };

    bool     enabled         = true;
    uint8_t  countdownPreset = 18;
    uint8_t  fireworksPreset = 19;
    uint16_t fireworksS      = 60;

    Stage    stage     = Stage::Idle;
    bool     test      = false;  // a rehearsal, timed by millis() instead of the clock
    uint32_t testStart = 0;      // millis() its countdown began
    uint32_t fwStart   = 0;      // millis() the fireworks began
    uint16_t newYear   = 0;      // the year being counted in
    uint16_t doneYear  = 0;      // the year whose real countdown has run

    static bool timeKnown() { return toki.getTimeSource() > TOKI_TS_BAD; }

    // Local time to the millisecond. WLED moves localTime only once a second, so take the
    // UTC second and millisecond together from toki and add the offset. The offset is a whole
    // number of quarter hours in every time zone, so rounding it to one absorbs a second that
    // ticks over between the two reads.
    static void localNow(uint32_t &sec, uint16_t &ms) {
      const Toki::Time t = toki.getTime();
      int32_t off = int32_t(localTime - time_t(t.sec));
      off = (off >= 0 ? off + 450 : off - 450) / 900 * 900;
      sec = t.sec + off;
      ms  = t.ms;
    }

    // Milliseconds to midnight: positive in the last minute of 31 December, zero or negative
    // in the first minute of 1 January, INT32_MAX at any other time. A rehearsal counts from
    // its own start instead.
    int32_t msToMidnight() const {
      if (test) return COUNT_MS - int32_t(millis() - testStart);
      uint32_t sec;
      uint16_t ms;
      localNow(sec, ms);
      const time_t   t   = time_t(sec);
      const uint32_t sod = sec % 86400;  // second of the (local) day
      if (month(t) == 12 && day(t) == 31 && sod >= 86400 - 60) return int32_t((86400 - sod) * 1000) - ms;
      if (month(t) == 1 && day(t) == 1 && sod < 60) return -int32_t(sod * 1000 + ms);
      return INT32_MAX;
    }

    void startCountdown() {
      uint32_t sec;
      uint16_t ms;
      localNow(sec, ms);
      newYear = year(time_t(sec)) + 1;
      if (!test) doneYear = newYear;
      stage = Stage::Countdown;
      if (countdownPreset) applyPreset(countdownPreset);  // applied from WLED's loop, shortly
      strip.trigger();
    }

    void startFireworks() {
      stage   = Stage::Fireworks;
      fwStart = millis();
      if (fireworksPreset) applyPreset(fireworksPreset);
    }

    // Back to the boot preset (Auto) -- unless the panels were switched off meanwhile: that
    // preset switches them on, and off should stay off.
    void finish() {
      stage = Stage::Idle;
      test  = false;
      if (bootPreset && bri) applyPreset(bootPreset);
    }

    // Width of `text` (digits only) in the weather page's digits, and drawing it from x in
    // rows 0..6.
    static int textWidth(const char *text) {
      int w = 0;
      for (const char *c = text; *c; c++) w += strlen(wx::DIGITS[*c - '0'][0]) + 1;
      return w ? w - 1 : 0;
    }
    static void drawText(const char *text, int x, uint32_t col) {
      for (const char *c = text; *c; c++) {
        const char *const *g = wx::DIGITS[*c - '0'];
        for (int y = 0; y < wx::DIGIT_ROWS; y++)
          for (int i = 0; g[y][i]; i++)
            if (g[y][i] != '.') strip.setPixelColorXY(x + i, y, col);
        x += strlen(g[0]) + 1;
      }
    }

    void drawCountdown() const {
      const int     w  = Segment::maxWidth, h = Segment::maxHeight;
      const int32_t ms = constrain(msToMidnight(), int32_t(1), COUNT_MS);
      const int     n  = (ms + 999) / 1000;            // 10 .. 1
      const int32_t in = ms - (n - 1) * 1000;          // 1000 .. 1 through the second
      const uint8_t level = 90 + 165 * in / 1000;      // flare up, then fade
      char text[3];
      snprintf(text, sizeof(text), "%d", n);
      strip.fill(BLACK);
      drawText(text, (w - textWidth(text)) / 2, color_fade(n <= 3 ? COL_LAST : COL_COUNT, level, true));
      if (h > wx::DIGIT_ROWS) {  // the bar, shrinking from both ends to the middle
        const int bar = (w * ms + COUNT_MS - 1) / COUNT_MS;
        for (int i = 0; i < bar; i++) strip.setPixelColorXY((w - bar) / 2 + i, h - 1, COL_BAR);
      }
    }

    // The new year over the fireworks, outlined in black so sparks can't blur the digits.
    void drawYear() const {
      const int w = Segment::maxWidth;
      char text[6];
      snprintf(text, sizeof(text), "%d", int(newYear));
      const int x0 = (w - textWidth(text)) / 2;
      if (w <= MAX_W) {
        uint64_t mask[wx::DIGIT_ROWS] = {};
        int x = x0;
        for (const char *c = text; *c; c++) {
          const char *const *g = wx::DIGITS[*c - '0'];
          for (int y = 0; y < wx::DIGIT_ROWS; y++)
            for (int i = 0; g[y][i]; i++)
              if (g[y][i] != '.' && x + i >= 0 && x + i < w) mask[y] |= uint64_t(1) << (x + i);
          x += strlen(g[0]) + 1;
        }
        const int h = min(int(Segment::maxHeight), wx::DIGIT_ROWS + 1);
        for (int y = 0; y < h; y++)
          for (int xx = 0; xx < w; xx++) {
            if (y < wx::DIGIT_ROWS && (mask[y] >> xx & 1)) continue;
            bool near = false;
            for (int dy = -1; dy <= 1 && !near; dy++)
              for (int dx = -1; dx <= 1 && !near; dx++) {
                const int yy = y + dy, xn = xx + dx;
                near = yy >= 0 && yy < wx::DIGIT_ROWS && xn >= 0 && xn < w && (mask[yy] >> xn & 1);
              }
            if (near) strip.setPixelColorXY(xx, y, BLACK);
          }
      }
      drawText(text, x0, COL_YEAR);
    }

  public:
    void setup() override {}

    void loop() override {
      if (!enabled) return;
      switch (stage) {
        case Stage::Idle: {
          if (!timeKnown() || bri == 0) return;
          const int32_t ms = msToMidnight();
          if (ms > 0 && ms <= COUNT_MS) {
            uint32_t sec;
            uint16_t msx;
            localNow(sec, msx);
            if (doneYear != year(time_t(sec)) + 1) startCountdown();
          }
          return;
        }
        case Stage::Countdown: {
          const int32_t ms = msToMidnight();
          if (ms <= 0) startFireworks();
          else if (ms > COUNT_MS + 2000) finish();             // the clock jumped: call it off
          else strip.trigger();                                // frames for the fade and the bar
          return;
        }
        case Stage::Fireworks:
          if (millis() - fwStart >= uint32_t(fireworksS) * 1000) finish();
          return;
      }
    }

    void handleOverlayDraw() override {
      if (!enabled || stage == Stage::Idle || !strip.isMatrix) return;
      if (stage == Stage::Countdown) drawCountdown();
      else if (millis() - fwStart < YEAR_MS) drawYear();
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      switch (stage) {
        case Stage::Idle:
          s += F("waiting for 31 Dec 23:59:50");
          if (!timeKnown()) s += F(" | no correct time yet");
          else if (bri == 0) s += F(" | panels off: would skip");
          break;
        case Stage::Countdown:
          s += F("counting down to "); s += newYear; s += F(": ");
          s += (constrain(msToMidnight(), int32_t(1), COUNT_MS) + 999) / 1000; s += F(" s");
          break;
        case Stage::Fireworks:
          {  // the web server's task: the loop may not have ended the fireworks yet
            const uint32_t gone = (millis() - fwStart) / 1000;
            s += F("fireworks, "); s += gone < fireworksS ? fireworksS - gone : 0; s += F(" s left");
          }
          break;
      }
      if (test) s += F(" (rehearsal)");
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull() || cmd["test"].isNull()) return;
      if (cmd["test"].as<bool>()) {
        test      = true;
        testStart = millis();
        startCountdown();
      } else if (test && stage != Stage::Idle) {
        finish();
      }
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)]         = enabled;
      top[FPSTR(_countdownPreset)] = countdownPreset;
      top[FPSTR(_fireworksPreset)] = fireworksPreset;
      top[FPSTR(_fireworksS)]      = fireworksS;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_countdownPreset)], countdownPreset);
      complete &= getJsonValue(top[FPSTR(_fireworksPreset)], fireworksPreset);
      complete &= getJsonValue(top[FPSTR(_fireworksS)], fireworksS);
      fireworksS = constrain(fireworksS, 5, 3600);
      return complete;
    }
};

const char NewYear::_name[]            PROGMEM = "NewYear";
const char NewYear::_enabled[]         PROGMEM = "enabled";
const char NewYear::_countdownPreset[] PROGMEM = "countdown-preset";
const char NewYear::_fireworksPreset[] PROGMEM = "fireworks-preset";
const char NewYear::_fireworksS[]      PROGMEM = "fireworks-s";

static NewYear new_year;
REGISTER_USERMOD(new_year);
