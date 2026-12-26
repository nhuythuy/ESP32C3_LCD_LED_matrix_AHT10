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
  printf("%s %04d-%02d-%02d %-9s -> %-28s%s\n", ok ? "ok  " : "FAIL", y, m, d,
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

  expect(false, 1970,  1,  1, "God dag! - Have a nice day!");
  expect(false, 2026,  7, 15, "God dag! - Have a nice day!");
  expect(false, 2026, 12, 24, "God dag! - Have a nice day!");  // no clock: no Christmas
  expect(true,  2026, 10, 31, "Happy Halloween 2026!");
  expect(true,  2026, 11,  1, "God jul 2026");
  expect(true,  2026, 12, 13, "God jul 2026");
  expect(true,  2026, 12, 25, "God jul 2026");
  expect(true,  2026, 12, 26, "Godt nyttår 2027!");   // the coming year
  expect(true,  2026, 12, 31, "Godt nyttår 2027!");
  expect(true,  2027,  1,  1, "Godt nyttår 2027!");
  expect(true,  2027,  1,  6, "Godt nyttår 2027!");
  expect(true,  2027,  1,  7, "God vinter 2027!");
  expect(true,  2027,  1, 31, "God vinter 2027!");
  expect(true,  2027,  2,  1, "God vinter 2027!");
  expect(true,  2027,  3, 20, "God vår 2027!");          // day before Palm Sunday (21 Mar)
  expect(true,  2027,  3, 21, "God påske 2027!");
  expect(true,  2027,  3, 29, "God påske 2027!");        // Easter Monday
  expect(true,  2027,  3, 30, "God vår 2027!");
  expect(true,  2027,  3, 19, "God vår 2027!");
  expect(true,  2027,  5, 16, "God vår 2027!");
  expect(true,  2027,  5, 17, "Gratulerer med dagen 2027!");
  expect(true,  2027,  6,  1, "God sommer 2027!");
  expect(true,  2027,  6, 22, "God sommer 2027!");
  expect(true,  2027,  6, 23, "God sankthans 2027!");
  expect(true,  2027,  6, 24, "God sommer 2027!");
  expect(true,  2027,  8, 31, "God sommer 2027!");
  expect(true,  2027,  9,  1, "God høst 2027!");
  expect(true,  2027, 10, 24, "God høst 2027!");
  expect(true,  2027, 10, 25, "Happy Halloween 2027!");
  expect(true,  2027, 12, 31, "Godt nyttår 2028!");
  expect(true,  2028,  2, 29, "God vinter 2028!");       // leap day
  expect(true,  2038,  4, 26, "God påske 2038!");        // latest possible Easter Monday
  expect(true,  2285,  3, 22, "God påske 2285!");        // earliest possible Easter Sunday

  printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
