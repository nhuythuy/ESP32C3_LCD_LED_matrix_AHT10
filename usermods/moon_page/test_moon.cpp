// Host-side test of moon_phase.h (not part of the firmware build).
//   g++ -std=c++17 -Wall -o /tmp/moon_test test_moon.cpp && /tmp/moon_test
//
// New and full moon times from eclipses (an eclipse happens exactly at new or full moon),
// rounded to the minute; then the 8x8 disk drawn as text for a few phases.
#include <stdio.h>
#include <time.h>
#include "moon_phase.h"

static uint32_t utc(int y, int mo, int d, int h, int mi) {
  struct tm t = {};
  t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi;
  return uint32_t(timegm(&t));
}

static int failures = 0;

static void expect(const char *what, uint32_t when, float elong) {
  const moon::Phase p = moon::phaseAt(when);
  float diff = p.elong - elong;
  if (diff > 180) diff -= 360;
  if (diff < -180) diff += 360;
  const bool ok = diff > -1.5f && diff < 1.5f;  // the Moon moves ~0.5 degree an hour
  if (!ok) failures++;
  printf("%-4s %-34s elong %6.1f (want %5.1f), lit %5.1f %%\n", ok ? "ok" : "FAIL", what,
         p.elong, elong, p.lit * 100);
}

static void draw(float elong) {
  static const char shade[] = " .:-=+*#%@";
  printf("elong %5.1f:\n", elong);
  for (int y = 0; y < 8; y++) {
    printf("  ");
    for (int x = 0; x < 8; x++) {
      uint8_t lit, disk;
      moon::pixelCoverage(elong, false, x, y, 8, lit, disk);
      putchar(lit ? shade[(lit * 9 + 8) / 16] : disk >= 6 ? ',' : ' ');
    }
    putchar('\n');
  }
}

int main() {
  expect("2024-04-08 total solar eclipse", utc(2024, 4, 8, 18, 17), 0);
  expect("2026-02-17 annular solar eclipse", utc(2026, 2, 17, 12, 12), 0);
  expect("2026-03-03 total lunar eclipse", utc(2026, 3, 3, 11, 33), 180);
  expect("2026-08-12 total solar eclipse", utc(2026, 8, 12, 17, 46), 0);
  expect("2026-08-28 partial lunar eclipse", utc(2026, 8, 28, 4, 12), 180);
  // waxing / waning around a full moon
  const bool before = moon::phaseAt(utc(2026, 3, 2, 12, 0)).waxing;
  const bool after  = moon::phaseAt(utc(2026, 3, 4, 12, 0)).waxing;
  if (!before || after) failures++;
  printf("%-4s waxing the day before full, waning the day after\n", before && !after ? "ok" : "FAIL");
  const float phases[] = {35, 90, 180, 270};
  for (float e : phases) draw(e);
  printf(failures ? "\n%d FAILED\n" : "\nALL PASSED (%d failures)\n", failures);
  return failures != 0;
}
