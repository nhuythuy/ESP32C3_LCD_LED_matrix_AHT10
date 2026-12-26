// Season greeting
//
// Drives the "Greeting" page of the clock's playlist (date -> time -> animation -> greeting):
//   - picks the text and colours for today from greeting_calendar.h ("God jul 2026",
//     "Godt nyttår 2027!", "God påske 2027!", ... -- each ending with the year), or
//     "God dag! - Have a nice day!" while the clock has no correct time (no WiFi, so no
//     date to go by);
//   - writes them into the page's Scrolling Text segment (one line across all the
//     panels), with the letters fading from the theme's top colour to its bottom colour,
//     in the greeting's own font: WLED's built-in fonts are ASCII only, so the mod keeps
//     /nordic6x8.wbf (console 6x8 + Æ Ø Å æ ø å é, nordic_font.h) in the file system,
//     writing it at boot whenever it's missing or different, and turns on Scrolling
//     Text's "Custom Font". It is the only .wbf there, so every font number finds it;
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
#include "nordic_font.h"

static const char FONT_FILE[] PROGMEM = "/nordic6x8.wbf";

class SeasonGreeting : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _greetPreset[];
    static const char _datePreset[];
    static const char _timePreset[];

    static constexpr uint32_t PASS_MS = 10000;  // one full scroll of the greeting

    enum FontState : uint8_t { FONT_UNKNOWN, FONT_OK, FONT_WRITTEN, FONT_FAILED };
    FontState fontState = FONT_UNKNOWN;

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

    // Width of one character in the greeting's font, found as WLED's FontManager finds it
    // (getGlyphIndex): ASCII directly, higher code points through the header's Unicode
    // offset, and '?' for anything the font doesn't have.
    static unsigned glyphWidth(uint32_t u) {
      const uint8_t  first  = pgm_read_byte(&NORDIC_FONT[5]);
      const uint8_t  last   = pgm_read_byte(&NORDIC_FONT[6]);
      uint32_t uniOff = 0;  // little-endian at bytes 8..11, read bytewise (unaligned)
      for (int k = 3; k >= 0; k--) uniOff = (uniOff << 8) | pgm_read_byte(&NORDIC_FONT[8 + k]);
      int idx = -1;
      if (u <= 127) {
        if (u >= first && u <= last) idx = u - first;
      } else if (uniOff && u >= uniOff) {
        const uint32_t a = u - uniOff + 128;
        if (a >= first && a <= last) idx = a - first;
      }
      if (idx < 0) idx = '?' - first;
      return pgm_read_byte(&NORDIC_FONT[12 + idx]);  // the width table follows the header
    }

    // Width in pixels of the UTF-8 text `s`, the same sum Scrolling Text makes: each glyph
    // plus the font's spacing, less the spacing after the last one.
    static unsigned textWidth(const char *s) {
      const unsigned spacing = pgm_read_byte(&NORDIC_FONT[3]);
      unsigned w = 0, n = 0;
      for (size_t i = 0, len = strlen(s); i < len; n++) {
        uint8_t charLen;
        const uint32_t u = utf8_decode(&s[i], &charLen);
        if (!charLen) break;
        i += charLen;
        w += glyphWidth(u) + spacing;
      }
      return n ? w - spacing : 0;
    }

    // Puts the font file in place unless an identical one is already there.
    void ensureFontFile() {
      char path[sizeof(FONT_FILE)];
      strcpy_P(path, FONT_FILE);
      File f = WLED_FS.open(path, "r");
      bool same = f && f.size() == sizeof(NORDIC_FONT);
      for (size_t i = 0; same && i < sizeof(NORDIC_FONT); i += 64) {
        uint8_t buf[64];
        const size_t n = min(sizeof(buf), sizeof(NORDIC_FONT) - i);
        same = f.read(buf, n) == n && memcmp_P(buf, NORDIC_FONT + i, n) == 0;
      }
      if (f) f.close();
      if (same) { fontState = FONT_OK; return; }
      f = WLED_FS.open(path, "w");
      const bool ok = f && f.write(NORDIC_FONT, sizeof(NORDIC_FONT)) == sizeof(NORDIC_FONT);
      if (f) f.close();
      fontState = ok ? FONT_WRITTEN : FONT_FAILED;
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
      seg.check2    = true;      // "Custom Font": /nordic6x8.wbf, for å, æ, ø
      // Scrolling Text moves the text one pixel when a step is due, 250..50 ms after the
      // last one (speed 0..255), but only on a frame: a step really lasts a whole number of
      // frames (~23 ms each), so a pass can only take certain lengths. Measured on
      // "God Jul 2026": 4 frames a step = 8.5 s, 5 frames = 10.7 s, nothing in between.
      // Pick the frame count that brings one pass (text width + segment width) closest to
      // PASS_MS, and ask for a delay half a frame short of it, so jitter can't tip it.
      const unsigned px      = textWidth(g.text) + seg.virtualWidth();
      const unsigned fps     = strip.getFps();  // measured, 0 before the first frames
      const float    frameMs = 1000.0f / (fps ? fps : strip.getTargetFps());
      framesPerStep = max(1U, unsigned(PASS_MS / (px * frameMs) + 0.5f));
      const unsigned delayMs = constrain(unsigned((framesPerStep - 0.5f) * frameMs), 50U, 250U);
      seg.speed = (250 - delayMs) * 255 / 200;
    }

  public:
    void setup() override {
      if (enabled) ensureFontFile();  // before the first frame: the effect reads it then
    }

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
      s += fontState == FONT_OK ? F(" | font ok") : fontState == FONT_WRITTEN ? F(" | font written")
         : fontState == FONT_FAILED ? F(" | font NOT written") : F("");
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
