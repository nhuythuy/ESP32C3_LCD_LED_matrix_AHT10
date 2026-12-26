// Clock page
//
// Draws the Date (preset 11) and Time (preset 12) pages in big 7-row digits instead of
// Scrolling Text's 3x5 font:
//
//   DD MM YY   amber | magenta | cyan
//   HH MM SS   green | blue    | yellow
//
// each pair its own colour, and each page leading with its own (amber vs green), so the
// date can't be mistaken for the time. Nothing scrolls. Two sizes, the wider that fits:
//
//   31+ columns (32x8, 4 panels): the weather page's 4x7 digits. A pair is 9 columns (two
//       4-column cells, 1 between), 2 blank columns between pairs: 3 x 9 + 2 x 2 = 31.
//   23+ columns (24x8, 3 panels): the same height in 3x7 digits. A pair is 7 columns with
//       1 blank between pairs: 3 x 7 + 2 x 1 = 23, so each pair sits on its own panel and
//       the colours keep the pairs apart.
//
// Narrower still (two panels), the mod draws nothing and the presets keep their own
// Scrolling Text segments in the small font: tools/matrix/setup_presets.py saves whichever
// the matrix takes.
//
// Every digit gets a fixed cell, so the pairs don't shift as the digits change; a glyph
// narrower than its cell (the 4x7 '1') is pushed against its partner digit.
//
// The page is a black canvas drawn over: the mod clears the frame first, so whatever
// the preset holds underneath can't show through.
//
// While the clock has no correct time, the season_greeting mod skips these pages in the
// playlist (and keeps that frame dark); picked by hand, they show "-- -- --".
//
// Settings -> Usermods -> ClockPage: enabled, date-preset (11), time-preset (12).

#include "wled.h"
#include "../weather_page/weather_art.h"  // the digits, shared with the weather and indoor pages

namespace {

constexpr int DASH = 10;  // '-', the last glyph of each digit set

// 3x7 digits for 24 columns: the 4x7 set's height in one column less, its shapes squared
// off where 3 columns leave no room for a curve.
static const char *const NARROW_DIGITS[11][wx::DIGIT_ROWS] = {
  {"###", "#.#", "#.#", "#.#", "#.#", "#.#", "###"},  // 0
  {".#.", "##.", ".#.", ".#.", ".#.", ".#.", "###"},  // 1
  {"###", "..#", "..#", "###", "#..", "#..", "###"},  // 2
  {"###", "..#", "..#", ".##", "..#", "..#", "###"},  // 3
  {"#.#", "#.#", "#.#", "###", "..#", "..#", "..#"},  // 4
  {"###", "#..", "#..", "###", "..#", "..#", "###"},  // 5
  {"###", "#..", "#..", "###", "#.#", "#.#", "###"},  // 6
  {"###", "..#", "..#", ".#.", ".#.", ".#.", ".#."},  // 7
  {"###", "#.#", "#.#", "###", "#.#", "#.#", "###"},  // 8
  {"###", "#.#", "#.#", "###", "..#", "..#", "###"},  // 9
  {"...", "...", "...", "###", "...", "...", "..."},  // -
};

struct Layout {
  const char *const (*digits)[wx::DIGIT_ROWS];
  int         cell;  // columns per digit
  int         gap;   // blank columns between pairs
  const char *name;  // for the Info page
  int pair()  const { return 2 * cell + 1; }        // two digits, 1 column apart
  int width() const { return 3 * pair() + 2 * gap; }
};
const Layout WIDE   = {wx::DIGITS,    4, 2, "4x7"};  // 31 columns
const Layout NARROW = {NARROW_DIGITS, 3, 1, "3x7"};  // 23 columns

constexpr uint32_t DATE_COL[3] = {RGBW32(255, 110,   0, 0),   // day: amber
                                  RGBW32(255,   0, 180, 0),   // month: magenta
                                  RGBW32(  0, 180, 255, 0)};  // year: cyan
constexpr uint32_t TIME_COL[3] = {RGBW32(  0, 255,   0, 0),   // hour: green
                                  RGBW32(  0,  90, 255, 0),   // minute: blue
                                  RGBW32(255, 200,   0, 0)};  // second: yellow

}  // namespace

class ClockPage : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _datePreset[];
    static const char _timePreset[];

    bool    enabled    = true;
    uint8_t datePreset = 11;
    uint8_t timePreset = 12;
    int     lastSecond = -1;

    static bool timeKnown() { return toki.getTimeSource() > TOKI_TS_BAD; }
    // The widest digits that fit the matrix, or nullptr: leave the page to the preset.
    static const Layout *layout() {
      if (!strip.isMatrix || Segment::maxHeight < wx::DIGIT_ROWS) return nullptr;
      if (Segment::maxWidth >= WIDE.width())   return &WIDE;
      if (Segment::maxWidth >= NARROW.width()) return &NARROW;
      return nullptr;
    }
    bool onDate() const { return datePreset && currentPreset == datePreset; }
    bool onTime() const { return timePreset && currentPreset == timePreset; }

    // `right`: a narrow glyph sits at the right of its cell (first digit of a pair),
    // otherwise at the left, so it always stays 1 column from its partner.
    static void drawDigit(const Layout &L, int x, int digit, bool right, uint32_t col) {
      const char *const *g = L.digits[digit];
      const int w = strlen(g[0]);
      if (right) x += L.cell - w;
      for (int y = 0; y < wx::DIGIT_ROWS; y++)
        for (int c = 0; c < w; c++)
          if (g[y][c] != '.') strip.setPixelColorXY(x + c, y, col);
    }

    // Two digits of v (0..99), or two dashes when v < 0.
    static void drawPair(const Layout &L, int x, int v, uint32_t col) {
      drawDigit(L, x,              v < 0 ? DASH : v / 10, true,  col);
      drawDigit(L, x + L.cell + 1, v < 0 ? DASH : v % 10, false, col);
    }

  public:
    void setup() override {}

    void loop() override {
      if (!enabled || !(onDate() || onTime())) { lastSecond = -1; return; }
      const int s = second(localTime);
      if (s != lastSecond) {  // the canvas is a static Solid: redraw on every new second
        lastSecond = s;
        strip.trigger();
      }
    }

    void handleOverlayDraw() override {
      const Layout *L = enabled ? layout() : nullptr;
      if (!L) return;
      const bool date = onDate();
      if (!date && !onTime()) return;
      const bool known = timeKnown();
      if (!known && currentPlaylist >= 0) return;  // being skipped; season_greeting blanks it
      int v[3] = {-1, -1, -1};
      if (known && date) {
        v[0] = day(localTime);
        v[1] = month(localTime);
        v[2] = year(localTime) % 100;
      } else if (known) {
        v[0] = useAMPM ? hourFormat12(localTime) : hour(localTime);
        v[1] = minute(localTime);
        v[2] = second(localTime);
      }
      const uint32_t *col = date ? DATE_COL : TIME_COL;
      const int x0 = (Segment::maxWidth - L->width()) / 2;
      strip.fill(BLACK);
      for (int k = 0; k < 3; k++) drawPair(*L, x0 + k * (L->pair() + L->gap), v[k], col[k]);
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      if (const Layout *L = layout()) {
        s += L->name; s += F(" digits on presets "); s += datePreset; s += F(" / "); s += timePreset;
      } else {
        s += F("matrix narrower than "); s += NARROW.width(); s += F(" columns: the presets' own text shows");
      }
      if (!timeKnown()) s += F(" | no correct time yet");
      info.add(s);
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)]    = enabled;
      top[FPSTR(_datePreset)] = datePreset;
      top[FPSTR(_timePreset)] = timePreset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_datePreset)], datePreset);
      complete &= getJsonValue(top[FPSTR(_timePreset)], timePreset);
      return complete;
    }
};

const char ClockPage::_name[]       PROGMEM = "ClockPage";
const char ClockPage::_enabled[]    PROGMEM = "enabled";
const char ClockPage::_datePreset[] PROGMEM = "date-preset";
const char ClockPage::_timePreset[] PROGMEM = "time-preset";

static ClockPage clock_page;
REGISTER_USERMOD(clock_page);
