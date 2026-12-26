#pragma once
// Pixel art for the weather page: 7x7 icons and 7-row digits, as text so they read as
// pictures. Pure data, previewed on the PC with
//   python3 preview_art.py
// Rows run top to bottom. Icon letters are colours (see weather_page.cpp), '.' is off;
// in the digits '#' is on.
//
// The page is 8 rows: icon in x 0..6, a blank column, the temperature centred in the
// columns from x 8 to the right edge (x 8..31 on 32x8, x 8..23 on 24x8).
// Everything stays in rows 0..6: row 7 belongs to the presence marker.

#include <stdint.h>

namespace wx {

constexpr int ICON = 7;

// Colour letters: Y sun, O sun rays, M moon, W cloud, G rain cloud, F fog,
// B rain, S snow, L lightning.
static const char *const SUN[ICON] = {
  "...O...",
  ".O...O.",
  "..YYY..",
  "O.YYY.O",
  "..YYY..",
  ".O...O.",
  "...O...",
};
static const char *const MOON[ICON] = {
  "..MMM..",
  ".MMM...",
  "MMM....",
  "MMM....",
  "MMM....",
  ".MMM...",
  "..MMM..",
};
static const char *const PARTLY_DAY[ICON] = {
  "...O.O.",
  "....YY.",
  "..WWYYO",
  ".WWWWW.",
  "WWWWWWW",
  "WWWWWWW",
  ".......",
};
static const char *const PARTLY_NIGHT[ICON] = {
  "....MM.",
  "...MM..",
  "..WWM..",
  ".WWWWW.",
  "WWWWWWW",
  "WWWWWWW",
  ".......",
};
static const char *const CLOUD[ICON] = {
  ".......",
  "..WW...",
  ".WWWWW.",
  "WWWWWWW",
  "WWWWWWW",
  ".......",
  ".......",
};
static const char *const FOG[ICON] = {
  ".......",
  "FFFFFF.",
  ".......",
  ".FFFFFF",
  ".......",
  "FFFFFF.",
  ".......",
};
// Cloud for rain / snow / thunder: rows 0..3, with falling drops or flakes drawn into
// rows 4..6 by the code.
static const char *const RAIN_CLOUD[ICON] = {
  "..GG...",
  ".GGGGG.",
  "GGGGGGG",
  "GGGGGGG",
  ".......",
  ".......",
  ".......",
};
static const char *const THUNDER[ICON] = {
  "..GG...",
  ".GGGGG.",
  "GGGGGGG",
  "GGGGGGG",
  "...L...",
  "..LL...",
  "..L....",
};

// Digits 0-9, then '-'. Widths vary ('1' and '-' are 3 wide) so "-25" plus the degree
// mark still fits the 16 columns.
constexpr int DIGIT_ROWS = 7;
static const char *const DIGITS[11][DIGIT_ROWS] = {
  {".##.", "#..#", "#..#", "#..#", "#..#", "#..#", ".##."},  // 0
  {".#.",  "##.",  ".#.",  ".#.",  ".#.",  ".#.",  "###" },  // 1
  {".##.", "#..#", "...#", "..#.", ".#..", "#...", "####"},  // 2
  {"###.", "...#", "...#", ".##.", "...#", "...#", "###."},  // 3
  {"...#", "..##", ".#.#", "#..#", "####", "...#", "...#"},  // 4
  {"####", "#...", "###.", "...#", "...#", "#..#", ".##."},  // 5
  {".##.", "#...", "#...", "###.", "#..#", "#..#", ".##."},  // 6
  {"####", "...#", "...#", "..#.", ".#..", ".#..", ".#.."},  // 7
  {".##.", "#..#", "#..#", ".##.", "#..#", "#..#", ".##."},  // 8
  {".##.", "#..#", "#..#", ".###", "...#", "...#", ".##."},  // 9
  {"...",  "...",  "...",  "###",  "...",  "...",  "..." },  // -
};
static const char *const DEGREE[DIGIT_ROWS] = {"##", "##", "..", "..", "..", "..", ".."};

// Every unit on the panels -- the degree mark here, the percent sign of the indoor and moon
// pages -- is drawn in this one colour, whatever colour its value has, so the number and
// its unit read apart at a glance. Magenta-pink: no value is drawn in that hue (values are
// ice blue, white, yellow, orange, pale yellow and blue), and it is neither red (too close
// to orange) nor green (the presence corners). 0xRRGGBB, as WLED's RGBW32(r, g, b, 0).
constexpr uint32_t UNIT_COLOR = 0xFF00A0;

}  // namespace wx
