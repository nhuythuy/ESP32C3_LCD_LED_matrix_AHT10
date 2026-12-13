// Host-side test of the greeting date rules (not part of the firmware build).
//   g++ -std=c++17 -Wall -o /tmp/greeting_test test_calendar.cpp && /tmp/greeting_test
#include <cstring>
#include <string>
#include "greeting_calendar.h"

static int failures = 0;

static void expect(bool known, int y, int m, int d, const char *want) {
  greeting::Greeting g = greeting::forDate(known, y, m, d);
  bool ok = strcmp(g.text, want) == 0;
  if (!ok) failures++;
  printf("%s %04d-%02d-%02d %-7s -> %-24s%s\n", ok ? "ok  " : "FAIL", y, m, d,
         known ? "" : "(no time)", g.text, ok ? "" : (std::string(" want: ") + want).c_str());
}

int main() {
  int m, d;
  const int easters[][3] = {{2024, 3, 31}, {2025, 4, 20}, {2026, 4, 5}, {2027, 3, 28}, {2038, 4, 25}, {2285, 3, 22}};
  for (auto &e : easters) {
    greeting::easterSunday(e[0], m, d);
    bool ok = m == e[1] && d == e[2];
    if (!ok) failures++;
    printf("%s Easter %d = %02d-%02d\n", ok ? "ok  " : "FAIL", e[0], m, d);
  }

  expect(false, 1970,  1,  1, "God Jul");
  expect(false, 2026,  7, 15, "God Jul");
  expect(true,  2026, 10, 31, "Happy Halloween!");
  expect(true,  2026, 11,  1, "God Jul 2026");
  expect(true,  2026, 12, 13, "God Jul 2026");
  expect(true,  2026, 12, 25, "God Jul 2026");
  expect(true,  2026, 12, 26, "Happy new year");
  expect(true,  2026, 12, 31, "Happy new year");
  expect(true,  2027,  1,  1, "Happy new year 2027");
  expect(true,  2027,  1, 31, "Happy new year 2027");
  expect(true,  2027,  2,  1, "God vinter 2027!");
  expect(true,  2027,  3, 20, "Happy spring 2027!");    // day before Palm Sunday (21 Mar)
  expect(true,  2027,  3, 21, "Happy Easter 2027!");
  expect(true,  2027,  3, 29, "Happy Easter 2027!");    // Easter Monday
  expect(true,  2027,  3, 30, "Happy spring 2027!");
  expect(true,  2027,  3, 19, "Happy spring 2027!");
  expect(true,  2027,  5, 16, "Happy spring 2027!");
  expect(true,  2027,  5, 17, "Gratulerer med dagen!");
  expect(true,  2027,  6,  1, "God sommer 2027!");
  expect(true,  2027,  8, 31, "God sommer 2027!");
  expect(true,  2027,  9,  1, "Happy autumn 2027!");
  expect(true,  2027, 10, 24, "Happy autumn 2027!");
  expect(true,  2027, 10, 25, "Happy Halloween!");
  expect(true,  2028,  2, 29, "God vinter 2028!");      // leap day
  expect(true,  2038,  4, 26, "Happy Easter 2038!");    // latest possible Easter Monday

  printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
