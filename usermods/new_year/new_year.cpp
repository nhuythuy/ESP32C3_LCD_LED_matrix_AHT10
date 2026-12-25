// New Year countdown and fireworks, and the Fireworks page
//
// 31 December, 23:59:50: the panels count down the last ten seconds, 10 to 1, in the weather
// page's big digits -- gold, the last three red, each flaring up as its second starts and
// fading through it -- over a bar on the bottom row that shrinks to nothing at midnight.
// At midnight: a minute of fireworks (fireworks-s), with the new year in big digits over
// them for the first 10 s; then back to the boot preset (Auto).
//
// The fireworks are drawn here, for a panel only 8 rows tall: a rocket is one bright pixel
// with a short trail, rising from the bottom row, that bursts 4-6 rows up into 14-20 sparks
// of one or two colours; they fly apart, fall and fade within about a second. A new rocket
// every 0.25-0.9 s from the first second, faster in the last 8 s. (WLED's PS Fireworks was
// tried first: on 8 rows its bursts are blobs, and it launches its first rockets ~12 s
// apart, which left most of the minute dark.)
//
// It runs only while the clock has the correct time and the panels are on: switched off,
// they stay off, and switching them off during the show also keeps them off afterwards. It
// interrupts whatever is showing; a page picked in the app during that minute gives way to
// Auto at the end, as auto_return would do 10 minutes later anyway.
//
// Both parts are drawn on a black canvas (preset 18, "Countdown"). The mod clears the frame
// before drawing, so it also works if that preset is missing.
//
// The same fireworks, without the year or the finale, are also a page of their own: the
// "Fireworks" page (preset 19, a black canvas too), in the Auto loop all year. Each visit
// starts with a clear sky and a rocket at once.
//
// Settings -> Usermods -> NewYear: enabled, preset (18), fireworks-s (60), page-preset (19).
// JSON state, to rehearse any day:
//   {"NewYear":{"test":true}}    the whole show now: 10 s countdown, fireworks, back to Auto
//   {"NewYear":{"test":false}}   stop it (back to Auto)

#include "wled.h"
#include "../weather_page/weather_art.h"  // the digits, shared with the weather page

namespace {

constexpr int32_t  COUNT_MS  = 10000;  // the countdown: the last 10 s of the year
constexpr uint32_t YEAR_MS   = 10000;  // the new year's digits over the fireworks
constexpr uint32_t FINALE_MS = 8000;   // the last part of the fireworks, launched faster

constexpr uint32_t COL_COUNT  = RGBW32(255, 170,   0, 0);  // gold
constexpr uint32_t COL_LAST   = RGBW32(255,  30,   0, 0);  // red: 3, 2, 1
constexpr uint32_t COL_BAR    = RGBW32(120,  60,   0, 0);  // dim amber
constexpr uint32_t COL_YEAR   = RGBW32(255, 190,  40, 0);  // gold
constexpr uint32_t COL_ROCKET = RGBW32(255, 200, 120, 0);  // warm white

constexpr uint32_t BURST_COLS[] = {
  RGBW32(255,  40,   0, 0),  // red
  RGBW32(255, 170,   0, 0),  // gold
  RGBW32(  0, 255,  40, 0),  // green
  RGBW32(  0, 110, 255, 0),  // blue
  RGBW32(255,   0, 200, 0),  // magenta
  RGBW32(  0, 230, 230, 0),  // cyan
  RGBW32(255, 255, 255, 0),  // white
  RGBW32(255,  90,   0, 0),  // orange
};
constexpr int N_COLS = sizeof(BURST_COLS) / sizeof(BURST_COLS[0]);

// Spark physics, in pixels and seconds; y grows downwards (row 0 is the top).
constexpr float ROCKET_SPEED = 10.0f;  // rows a second, rising
constexpr float GRAVITY      = 7.0f;   // pull on the sparks, px/s^2
constexpr float DRAG         = 1.6f;   // share of a spark's speed lost per second
constexpr int   MAX_SPARKS   = 120;
constexpr int   FB_MAX       = 64 * 16;  // frame buffer for adding sparks together
constexpr int   MAX_W        = 64;       // widest matrix the year's outline mask covers

inline float rnd01() { return hw_random16() / 65536.0f; }

}  // namespace

class NewYear : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];
    static const char _fireworksS[];
    static const char _pagePreset[];

    enum class Stage : uint8_t { Idle, Countdown, Fireworks };

    struct Spark {
      float    x, y, vx, vy;
      float    burstY;     // a rocket bursts on reaching this row
      uint16_t age, life;  // ms; life 0 = free slot
      uint32_t col;
      bool     rocket;
    };

    bool     enabled    = true;
    uint8_t  preset     = 18;
    uint16_t fireworksS = 60;
    uint8_t  pagePreset = 19;

    Stage    stage     = Stage::Idle;
    bool     test      = false;  // a rehearsal, timed by millis() instead of the clock
    uint32_t testStart = 0;      // millis() its countdown began
    uint32_t fwStart   = 0;      // millis() the fireworks began
    uint16_t newYear   = 0;      // the year being counted in; 0 = unknown (a rehearsal without the time)
    uint16_t doneYear  = 0;      // the year whose real countdown has run
    uint8_t  lastPreset = 0;     // to see the Fireworks page come up

    Spark    sparks[MAX_SPARKS];
    uint32_t lastStep   = 0;     // millis() of the last physics step
    uint32_t nextLaunch = 0;     // millis() of the next rocket
    uint32_t fb[FB_MAX];

    static bool timeKnown() { return toki.getTimeSource() > TOKI_TS_BAD; }

    // No strip.trigger() for the animation: WLED re-runs every active segment each frame
    // (42 fps), the black canvas too, and draws this overlay after it. Triggering on every
    // pass of the loop as well rendered ~126 frames a second, which on the single-core C3
    // starved the WiFi stack: the board stopped answering over the network.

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
      newYear = timeKnown() ? year(time_t(sec)) + 1 : 0;
      if (!test) doneYear = newYear;
      stage = Stage::Countdown;
      if (preset) applyPreset(preset);  // applied from WLED's loop, shortly
      strip.trigger();
    }

    void clearSky() {
      lastStep = nextLaunch = millis();
      for (Spark &s : sparks) s.life = 0;
    }

    void startFireworks() {
      stage   = Stage::Fireworks;
      fwStart = millis();
      clearSky();
    }

    bool onPage() const { return stage == Stage::Idle && pagePreset && currentPreset == pagePreset; }

    // Back to the boot preset (Auto) -- unless the panels were switched off meanwhile: that
    // preset switches them on, and off should stay off.
    void finish() {
      stage = Stage::Idle;
      test  = false;
      if (bootPreset && bri) applyPreset(bootPreset);
    }

    // ---- fireworks ----

    Spark *freeSpark() {
      for (Spark &s : sparks)
        if (!s.life) return &s;
      return nullptr;
    }

    void launch(int w, int h) {
      Spark *r = freeSpark();
      if (!r) return;
      r->rocket = true;
      r->x      = 3 + hw_random16(max(1, w - 6)) + 0.5f;
      r->y      = h - 0.5f;
      r->vx     = (rnd01() - 0.5f) * 1.6f;               // not quite straight up
      r->vy     = -ROCKET_SPEED * (0.85f + 0.3f * rnd01());
      r->burstY = 1.0f + hw_random16(3) + rnd01();       // burst in rows 1..3 (4-6 rows up)
      r->age    = 0;
      r->life   = 3000;                                  // safety: it bursts long before
      r->col    = COL_ROCKET;
    }

    void burst(float x, float y) {
      const uint32_t c1 = BURST_COLS[hw_random16(N_COLS)];
      const uint32_t c2 = hw_random8() < 100 ? BURST_COLS[hw_random16(N_COLS)] : c1;
      const int   n     = 14 + hw_random16(7);
      const float speed = 5.0f + 3.0f * rnd01();  // px/s: drag stops sparks ~2-5 px out
      const float turn  = rnd01() * 6.2832f;
      for (int i = 0; i < n; i++) {
        Spark *s = freeSpark();
        if (!s) return;
        const float a = turn + 6.2832f * i / n + (rnd01() - 0.5f) * 0.3f;
        const float v = speed * (0.55f + 0.45f * rnd01());
        s->rocket = false;
        s->x = x;  s->y = y;
        s->vx = cosf(a) * v;
        s->vy = sinf(a) * v;
        s->age  = 0;
        s->life = 650 + hw_random16(600);
        s->col  = (i & 1) ? c2 : c1;
      }
      Spark *f = freeSpark();  // a white flash where it burst
      if (f) {
        f->rocket = false;
        f->x = x;  f->y = y;  f->vx = f->vy = 0;
        f->age = 0;  f->life = 90;
        f->col = RGBW32(255, 255, 255, 0);
      }
    }

    void step(uint32_t now, int w, int h, bool finale) {
      const uint32_t dms = min(now - lastStep, uint32_t(60));  // a stalled frame: don't jump
      lastStep = now;
      const float dt = dms / 1000.0f;
      if (int32_t(now - nextLaunch) >= 0) {
        launch(w, h);
        nextLaunch = now + (finale ? 120 + hw_random16(230) : 250 + hw_random16(650));
      }
      for (Spark &s : sparks) {
        if (!s.life) continue;
        s.age += dms;
        if (s.age >= s.life) { s.life = 0; continue; }
        if (s.rocket) {
          s.x += s.vx * dt;
          s.y += s.vy * dt;
          if (s.y <= s.burstY) { s.life = 0; burst(s.x, s.y); }
          continue;
        }
        s.vy += GRAVITY * dt;
        const float keep = 1.0f - DRAG * dt;
        s.vx *= keep;  s.vy *= keep;
        s.x  += s.vx * dt;
        s.y  += s.vy * dt;
        if (s.x < -1 || s.x > w + 1 || s.y > h + 1) s.life = 0;  // off the panels
      }
    }

    void add(int w, int h, float x, float y, uint32_t col) {
      const int px = int(floorf(x)), py = int(floorf(y));
      if (px < 0 || px >= w || py < 0 || py >= h) return;
      fb[py * w + px] = color_add(fb[py * w + px], col);
    }

    void drawFireworks(uint32_t now, bool finale) {
      const int w = Segment::maxWidth, h = Segment::maxHeight;
      if (w * h > FB_MAX) return;  // made for small panels
      step(now, w, h, finale);
      for (int i = 0; i < w * h; i++) fb[i] = 0;
      for (const Spark &s : sparks) {
        if (!s.life) continue;
        if (s.rocket) {
          add(w, h, s.x, s.y, s.col);
          add(w, h, s.x - s.vx * 0.06f, s.y + 1, color_fade(s.col, 70, true));  // trail
          continue;
        }
        const float   f     = 1.0f - float(s.age) / s.life;
        const uint8_t level = uint8_t(255 * f * f);  // fade out, quickly at the end
        add(w, h, s.x, s.y, color_fade(s.col, level, true));
        add(w, h, s.x - s.vx * 0.07f, s.y - s.vy * 0.07f, color_fade(s.col, level / 3, true));  // tail
      }
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) strip.setPixelColorXY(x, y, fb[y * w + x]);
    }

    // ---- digits ----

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
    void setup() override {
      for (Spark &s : sparks) s.life = 0;
    }

    void loop() override {
      if (!enabled) return;
      if (currentPreset != lastPreset) {
        lastPreset = currentPreset;
        if (onPage()) clearSky();  // the Fireworks page came up
      }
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
          else if (ms > COUNT_MS + 2000) finish();  // the clock jumped: call it off
          return;
        }
        case Stage::Fireworks:
          if (millis() - fwStart >= uint32_t(fireworksS) * 1000) finish();
          return;
      }
    }

    void handleOverlayDraw() override {
      if (!enabled || !strip.isMatrix) return;
      const uint32_t now = millis();
      switch (stage) {
        case Stage::Idle:
          if (onPage() && currentPreset == lastPreset) drawFireworks(now, false);
          return;
        case Stage::Countdown:
          drawCountdown();
          return;
        case Stage::Fireworks:
          drawFireworks(now, now - fwStart + FINALE_MS >= uint32_t(fireworksS) * 1000);
          if (newYear && now - fwStart < YEAR_MS) drawYear();
          return;
      }
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      switch (stage) {
        case Stage::Idle:
          if (onPage()) s += F("Fireworks page | ");
          s += F("waiting for 31 Dec 23:59:50");
          if (!timeKnown()) s += F(" | no correct time yet");
          else if (bri == 0) s += F(" | panels off: would skip");
          break;
        case Stage::Countdown:
          s += F("counting down");
          if (newYear) { s += F(" to "); s += newYear; }
          s += F(": ");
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
      top[FPSTR(_enabled)]    = enabled;
      top[FPSTR(_preset)]     = preset;
      top[FPSTR(_fireworksS)] = fireworksS;
      top[FPSTR(_pagePreset)] = pagePreset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      complete &= getJsonValue(top[FPSTR(_fireworksS)], fireworksS);
      complete &= getJsonValue(top[FPSTR(_pagePreset)], pagePreset);
      fireworksS = constrain(fireworksS, 10, 3600);
      return complete;
    }
};

const char NewYear::_name[]       PROGMEM = "NewYear";
const char NewYear::_enabled[]    PROGMEM = "enabled";
const char NewYear::_preset[]     PROGMEM = "preset";
const char NewYear::_fireworksS[] PROGMEM = "fireworks-s";
const char NewYear::_pagePreset[] PROGMEM = "page-preset";

static NewYear new_year;
REGISTER_USERMOD(new_year);
