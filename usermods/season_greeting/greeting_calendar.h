#pragma once
// Which greeting the clock shows on a given date.
//
// Pure C++ with no WLED dependencies, so the date rules can be unit-tested on the PC:
//   g++ -std=c++17 -o /tmp/gt test_calendar.cpp && /tmp/gt
//
// Rules, first match wins:
//   no correct time yet        God Jul
//   26-31 Dec                  Happy new year
//   1 Nov - 25 Dec             God Jul <year>
//   January                    Happy new year <year>
//   Palm Sunday - Easter Mon.  Happy Easter <year>!
//   17 May                     Gratulerer med dagen!      (Norway's Constitution Day)
//   25-31 Oct                  Happy Halloween!
//   February                   God vinter <year>!
//   March - May                Happy spring <year>!
//   June - August              God sommer <year>!
//   September - October        Happy autumn <year>!
//
// The built-in fonts are ASCII only (no a-ring / o-slash), hence English where the
// Norwegian word needs them ("God vaar", "God hoest", "God paaske").

#include <stdint.h>
#include <stdio.h>

namespace greeting {

// The letters fade from `top` (their top row) to `bottom` (their bottom row): Scrolling
// Text's "Gradient" option, with the segment's colours 1 and 3.
struct Theme { uint32_t top, bottom; };  // 0xRRGGBB

struct Greeting {
  char     text[32];  // scrolling text (WLED segment names hold up to 64 on ESP32)
  uint32_t top, bottom;
};

constexpr Theme CHRISTMAS = {0xFFFFFF, 0xFF0000};  // snow on red
constexpr Theme NEW_YEAR  = {0xFFFFFF, 0xFFA000};  // white to gold
constexpr Theme WINTER    = {0xFFFFFF, 0x2080FF};  // white to ice blue
constexpr Theme SPRING    = {0xFFFF00, 0x00FF00};  // yellow to green
constexpr Theme EASTER    = {0xFFFF00, 0xFF8000};  // yellow to orange
constexpr Theme MAY_17    = {0xFF0000, 0x0030FF};  // red to blue
constexpr Theme SUMMER    = {0xFFFF00, 0xFF4000};  // sun yellow to orange
constexpr Theme AUTUMN    = {0xFFA000, 0xFF2000};  // amber to red
constexpr Theme HALLOWEEN = {0xFF6000, 0x8000FF};  // pumpkin to purple

inline bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

inline int dayOfYear(int y, int m, int d) {
  static const int before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  return before[m - 1] + d + (m > 2 && isLeap(y) ? 1 : 0);
}

// Easter Sunday, Gregorian calendar (anonymous / Meeus-Jones-Butcher algorithm)
inline void easterSunday(int y, int &month, int &day) {
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4;
  int f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30;
  int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;
  month = (h + l - 7 * m + 114) / 31;
  day   = (h + l - 7 * m + 114) % 31 + 1;
}

inline Greeting make(const Theme &t, const char *fmt, int year) {
  Greeting g{};
  snprintf(g.text, sizeof(g.text), fmt, year);
  g.top    = t.top;
  g.bottom = t.bottom;
  return g;
}

// timeKnown: the clock was set from NTP (or the phone app); otherwise y/m/d are meaningless.
inline Greeting forDate(bool timeKnown, int y, int m, int d) {
  if (!timeKnown)              return make(CHRISTMAS, "God Jul", 0);
  if (m == 12 && d >= 26)      return make(NEW_YEAR,  "Happy new year", 0);
  if (m == 11 || m == 12)      return make(CHRISTMAS, "God Jul %d", y);
  if (m == 1)                  return make(NEW_YEAR,  "Happy new year %d", y);

  int em, ed;
  easterSunday(y, em, ed);
  const int easter = dayOfYear(y, em, ed), today = dayOfYear(y, m, d);
  if (today >= easter - 7 && today <= easter + 1) return make(EASTER, "Happy Easter %d!", y);

  if (m == 5 && d == 17)       return make(MAY_17,    "Gratulerer med dagen!", 0);
  if (m == 10 && d >= 25)      return make(HALLOWEEN, "Happy Halloween!", 0);
  if (m == 2)                  return make(WINTER,    "God vinter %d!", y);
  if (m >= 3 && m <= 5)        return make(SPRING,    "Happy spring %d!", y);
  if (m >= 6 && m <= 8)        return make(SUMMER,    "God sommer %d!", y);
  return                              make(AUTUMN,    "Happy autumn %d!", y);  // Sep, Oct
}

}  // namespace greeting
