// Season greeting
//
// Drives the "Greeting" page of the clock's playlist (date -> time -> animation -> greeting):
//   - picks the text and colours for today from greeting_calendar.h ("God Jul 2026",
//     "Happy new year", ...), or plain "God Jul" while the clock has no correct time;
//   - writes them into the page's Scrolling Text segment (one line across all three
//     panels), with the letters fading from the theme's top colour to its bottom colour;
//   - sets the scroll speed from the text's width so one full pass takes as close to
//     10 s as whole frames allow, and moves the playlist on as soon as that pass is
//     complete;
//   - while the clock has no correct time, skips the date and time pages, which would
//     show 1970.
//
// "Correct time" means set from NTP or from the phone app (WLED's time source is better
// than TOKI_TS_BAD); right after boot, or without internet, it isn't.
//
// The segment fields are written directly rather than through the setters that flag a
// state change: a flagged change makes WLED forget which preset is active, and this mod
// follows the playlist by watching that.
//
// JSON state, for previewing (not saved, cleared on reboot):
//   {"Greeting":{"date":"0517"}}    show the greeting for 17 May (year from the clock)
//   {"Greeting":{"date":""}}        back to today
//   {"Greeting":{"notime":true}}    behave as if the clock had no correct time
// The current greeting shows on the Info page and in /json/info under "u".

#include "wled.h"
#include "greeting_calendar.h"

// Glyph widths (ASCII 32..126) of the two variable-width built-in fonts, both with 1 px
// spacing, taken from wled00/src/font/*.wbf; used to work out how far the text scrolls.
// Font 1: TinyUnicode 8 px (5 px tall letters).
static const uint8_t FONT1_WIDTH[95] PROGMEM = {
  7, 1, 3, 5, 4, 3, 5, 1, 2, 2, 3, 3, 2, 3, 1, 3, 4, 2, 4, 4, 4, 4, 4, 4, 4, 4, 1, 2, 2, 4, 2, 4,
  7, 4, 4, 3, 4, 3, 3, 4, 4, 3, 4, 4, 3, 5, 4, 4, 4, 4, 4, 4, 3, 4, 4, 5, 4, 4, 3, 2, 3, 2, 3, 5,
  2, 4, 4, 3, 4, 4, 3, 4, 4, 1, 2, 4, 1, 5, 4, 4, 4, 4, 3, 4, 3, 4, 4, 5, 3, 4, 4, 3, 1, 3, 5};
// Font 2: console 6x8 (the full 8 rows: the greeting's font).
static const uint8_t FONT2_WIDTH[95] PROGMEM = {
  6, 3, 5, 5, 4, 5, 5, 2, 2, 2, 5, 5, 2, 5, 2, 5, 5, 3, 5, 5, 5, 5, 5, 5, 5, 5, 2, 2, 4, 5, 4, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 3, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4, 3, 5, 3, 5, 6,
  2, 5, 5, 5, 5, 5, 4, 5, 4, 2, 4, 4, 2, 5, 4, 5, 5, 5, 5, 5, 4, 4, 5, 5, 4, 4, 4, 4, 1, 4, 4};

class SeasonGreeting : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _greetPreset[];
    static const char _datePreset[];
    static const char _timePreset[];

    static constexpr uint32_t PASS_MS      = 10000;  // one full scroll of the greeting
    static constexpr uint8_t  FONT_SPACING = 1;

    bool    enabled     = true;
    uint8_t greetPreset = 14;  // the greeting page
    uint8_t datePreset  = 11;  // pages that show the clock: skipped without correct time
    uint8_t timePreset  = 12;

    uint8_t  lastPreset = 0;
    bool     entered    = false;  // greeting page set up since it became active
    bool     advanced   = false;  // already asked the playlist to move on from this page
    uint16_t lastScroll = 0;

    uint32_t pageStart     = 0;  // millis() when the greeting page became active
    uint32_t lastPassMs    = 0;  // page start -> text fully scrolled out  } shown on the
    uint32_t lastPageMs    = 0;  // page start -> next page active         } Info page
    uint8_t  framesPerStep = 0;  // frames the text rests on each pixel   }

    uint8_t testMonth  = 0;  // preview another date (0 = today)
    uint8_t testDay    = 0;
    bool    testNoTime = false;

    bool timeKnown() const   { return !testNoTime && toki.getTimeSource() > TOKI_TS_BAD; }
    bool inPlaylist() const  { return currentPlaylist >= 0; }
    bool onClockPage() const { return currentPreset && (currentPreset == datePreset || currentPreset == timePreset); }

    greeting::Greeting current() const {
      const int m = testMonth ? testMonth : month(localTime);
      const int d = testMonth ? testDay   : day(localTime);
      return greeting::forDate(timeKnown(), year(localTime), m, d);
    }

    // Width in pixels of `s` in the segment's font, the same sum Scrolling Text makes. Other
    // fonts (and custom ones) get an estimate of 5 px a letter.
    static unsigned textWidth(const Segment &seg, const char *s) {
      const uint8_t font = map(seg.custom2, 0, 255, 0, 4);  // as the effect picks it
      const uint8_t *table = seg.check2 ? nullptr : font == 1 ? FONT1_WIDTH : font == 2 ? FONT2_WIDTH : nullptr;
      unsigned w = 0, n = 0;
      for (; *s; s++, n++) {
        const uint8_t c = *s;
        w += (table && c >= 32 && c <= 126) ? pgm_read_byte(&table[c - 32]) : 5;
      }
      return n ? w + FONT_SPACING * (n - 1) : 0;
    }

    // The page's text segment: the first one running Scrolling Text (-1: not this page's
    // layout, leave it alone).
    static int textSegment() {
      for (unsigned i = 0; i < strip.getSegmentsNum(); i++) {
        const Segment &s = strip.getSegment(i);
        if (s.isActive() && s.mode == FX_MODE_2DSCROLLTEXT) return i;
      }
      return -1;
    }

    void applyGreeting(Segment &seg) {
      const greeting::Greeting g = current();

      if (!seg.name || strcmp(seg.name, g.text) != 0) seg.setName(g.text);
      seg.colors[0] = g.top;     // with the default palette, Gradient fades each letter
      seg.colors[2] = g.bottom;  // from colour 1 (top row) to colour 3 (bottom row)
      seg.palette   = 0;
      seg.check1    = true;      // "Gradient"
      // Scrolling Text moves the text one pixel when a step is due, 250..50 ms after the
      // last one (speed 0..255), but only on a frame: a step really lasts a whole number of
      // frames (~23 ms each), so a pass can only take certain lengths. Measured on
      // "God Jul 2026": 4 frames a step = 8.5 s, 5 frames = 10.7 s, nothing in between.
      // Pick the frame count that brings one pass (text width + segment width) closest to
      // PASS_MS, and ask for a delay half a frame short of it, so jitter can't tip it.
      const unsigned px      = textWidth(seg, g.text) + seg.virtualWidth();
      const unsigned fps     = strip.getFps();  // measured, 0 before the first frames
      const float    frameMs = 1000.0f / (fps ? fps : strip.getTargetFps());
      framesPerStep = max(1U, unsigned(PASS_MS / (px * frameMs) + 0.5f));
      const unsigned delayMs = constrain(unsigned((framesPerStep - 0.5f) * frameMs), 50U, 250U);
      seg.speed = (250 - delayMs) * 255 / 200;
    }

  public:
    void setup() override {}

    void loop() override {
      if (!enabled) return;

      if (currentPreset != lastPreset) {  // the playlist (or someone) changed the page
        if (lastPreset == greetPreset && pageStart) lastPageMs = millis() - pageStart;
        pageStart  = (currentPreset == greetPreset) ? millis() : 0;
        lastPreset = currentPreset;
        entered    = false;
        advanced   = false;
        lastScroll = 0;
      }

      const int textSeg = (greetPreset && currentPreset == greetPreset) ? textSegment() : -1;
      if (textSeg >= 0) {
        Segment &seg = strip.getSegment(textSeg);
        if (!entered) {
          seg.markForReset();  // start the text from the right edge
          entered = true;
        }
        applyGreeting(seg);    // cheap when nothing changed; also picks up NTP arriving

        // aux0 is the effect's scroll position: it drops back to 0 once the text has
        // scrolled out. Ignore the drop caused by the reset above (a real pass takes
        // seconds even at full speed).
        const uint16_t pos = seg.aux0;
        if (pos < lastScroll && lastScroll > seg.virtualWidth() && millis() - pageStart > 1000 && !advanced) {
          lastPassMs = millis() - pageStart;  // one full pass: move on
          if (inPlaylist()) doAdvancePlaylist = true;
          advanced = true;
        }
        lastScroll = pos;
      } else if (onClockPage() && inPlaylist() && !timeKnown() && !advanced) {
        doAdvancePlaylist = true;  // the date / time would be wrong: next page
        advanced = true;
      }
    }

    // A skipped date/time page can still get a frame rendered before the playlist moves on;
    // keep that frame dark instead of flashing 1970.
    void handleOverlayDraw() override {
      if (enabled && onClockPage() && inPlaylist() && !timeKnown()) strip.fill(BLACK);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      if (cmd["date"].is<const char*>()) {
        const char *s = cmd["date"];
        testMonth = testDay = 0;
        if (strlen(s) == 4 && isdigit(s[0]) && isdigit(s[1]) && isdigit(s[2]) && isdigit(s[3])) {
          const uint8_t m = (s[0] - '0') * 10 + (s[1] - '0'), d = (s[2] - '0') * 10 + (s[3] - '0');
          if (m >= 1 && m <= 12 && d >= 1 && d <= 31) { testMonth = m; testDay = d; }
        }
      }
      if (!cmd["notime"].isNull()) testNoTime = cmd["notime"];
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s = current().text;
      if (testMonth || testNoTime) s += F(" (preview)");
      if (lastPassMs) {
        s += F(" | pass ");  s += lastPassMs / 100 / 10.0f;
        s += F(" s, page "); s += lastPageMs / 100 / 10.0f;
        s += F(" s, "); s += framesPerStep; s += F(" frames/px");
      }
      info.add(s);
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)]     = enabled;
      top[FPSTR(_greetPreset)] = greetPreset;
      top[FPSTR(_datePreset)]  = datePreset;
      top[FPSTR(_timePreset)]  = timePreset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_greetPreset)], greetPreset);
      complete &= getJsonValue(top[FPSTR(_datePreset)], datePreset);
      complete &= getJsonValue(top[FPSTR(_timePreset)], timePreset);
      return complete;
    }
};

const char SeasonGreeting::_name[]        PROGMEM = "Greeting";
const char SeasonGreeting::_enabled[]     PROGMEM = "enabled";
const char SeasonGreeting::_greetPreset[] PROGMEM = "greeting-preset";
const char SeasonGreeting::_datePreset[]  PROGMEM = "date-preset";
const char SeasonGreeting::_timePreset[]  PROGMEM = "time-preset";

static SeasonGreeting season_greeting;
REGISTER_USERMOD(season_greeting);
