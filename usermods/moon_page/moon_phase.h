// Moon phase, computed on the board from the clock: no internet needed.
//
// Plain C++ (no Arduino), so test_moon.cpp can check it on the PC.
//
// The elongation (the Moon's angle from the Sun as seen from Earth: 0 new, 180 full) comes
// from Meeus, "Astronomical Algorithms", ch. 48, the low-accuracy formula: mean elongation
// plus the six largest corrections. Checked against the 2024/2026 eclipses, which happen
// exactly at new and full moon: within 0.1 degree. The lit fraction is good to ~1 %.
#pragma once
#include <math.h>
#include <stdint.h>

namespace moon {

struct Phase {
  float elong;   // degrees, 0..360: 0 new, 90 first quarter, 180 full, 270 last quarter
  float lit;     // fraction of the disk lit, 0..1
  bool  waxing;  // growing (lit on the right, seen from the northern hemisphere)
};

inline double rad(double deg) { return deg * M_PI / 180.0; }

inline Phase phaseAt(uint32_t unixUtc) {
  // Double: T * 477198 runs into six figures of degrees, too many for a float's 24 bits.
  const double T  = (unixUtc / 86400.0 + 2440587.5 - 2451545.0) / 36525.0;  // centuries from J2000
  const double D  = fmod(297.8501921 + 445267.1114034 * T, 360.0);  // mean elongation
  const double M  = fmod(357.5291092 +  35999.0502909 * T, 360.0);  // Sun's mean anomaly
  const double Mp = fmod(134.9633964 + 477198.8675055 * T, 360.0);  // Moon's mean anomaly
  double e = D + 6.289 * sin(rad(Mp)) - 2.100 * sin(rad(M)) + 1.274 * sin(rad(2 * D - Mp))
               + 0.658 * sin(rad(2 * D)) + 0.214 * sin(rad(2 * Mp)) + 0.110 * sin(rad(D));
  e = fmod(e, 360.0);
  if (e < 0) e += 360.0;
  Phase p;
  p.elong  = float(e);
  p.lit    = float((1.0 - cos(rad(e))) / 2.0);
  p.waxing = e < 180.0;
  return p;
}

// How much of pixel (px, py) of an n x n moon is lit, and how much of it lies on the disk at
// all, each 0..16 (a 4x4 grid of samples per pixel, for smooth edges). `mirror` flips it for
// the southern hemisphere, where a waxing moon is lit on the left.
//
// The terminator is half an ellipse: on each row of the disk, half-width w, the lit part
// begins at x = w * cos(elong) from the centre, on the right while waxing and mirrored on
// the left while waning.
inline void pixelCoverage(float elong, bool mirror, int px, int py, int n,
                          uint8_t &lit, uint8_t &disk) {
  const float c = n / 2.0f;
  const float R = c - 0.1f;  // a hair inside the square: rounder corners
  const float k = cosf(float(rad(elong)));
  const bool waxing = elong < 180.0f;
  lit = disk = 0;
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) {
      float dx = px + (i + 0.5f) / 4 - c;
      const float dy = py + (j + 0.5f) / 4 - c;
      if (dx * dx + dy * dy > R * R) continue;
      disk++;
      if (mirror) dx = -dx;
      const float w = sqrtf(R * R - dy * dy);
      if (waxing ? dx > k * w : dx < -k * w) lit++;
    }
}

}  // namespace moon
