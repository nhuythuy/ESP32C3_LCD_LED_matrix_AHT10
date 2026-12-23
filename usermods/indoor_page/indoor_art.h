#pragma once
// Pixel art for the indoor page: two 7x7 icons and a percent sign. The digits and the
// degree mark are the weather page's (../weather_page/weather_art.h), so indoors and
// outdoors read alike. Previewed on the PC with
//   python3 preview_art.py
// Rows run top to bottom. Icon letters are colours (see indoor_page.cpp), '.' is off;
// in the percent sign '#' is on.
//
// On 32x8 the page shows the temperature and humidity side by side, without icons. On a
// 24x8 matrix it uses the weather page's layout -- icon in x 0..6, a blank column, the
// value centred in x 8..23 -- and the icons below. All in rows 0..6.

namespace indoor {

constexpr int ICON = 7;

// R roof, W walls; the door is left dark. Shown with the temperature: the house says
// "inside", which tells this page apart from the weather page's temperature outside.
static const char *const HOUSE[ICON] = {
  "...R...",
  "..RRR..",
  ".RRRRR.",
  "RRRRRRR",
  ".WWWWW.",
  ".WW.WW.",
  ".WW.WW.",
};

// B water, L highlight. Shown with the humidity.
static const char *const DROP[ICON] = {
  "...B...",
  "...B...",
  "..BBB..",
  ".BBBBB.",
  ".LBBBB.",
  ".LBBBB.",
  "..BBB..",
};

// 5 wide: "45%" is 4 + 1 + 4 + 1 + 5 = 15 columns, inside the 16 for the value on 24x8;
// on 32x8, "22°" (12) + 3 blank + "45%" (15) = 30 of the 32 columns.
constexpr int PERCENT_ROWS = 7;
static const char *const PERCENT[PERCENT_ROWS] = {
  "##..#",
  "##.#.",
  "...#.",
  "..#..",
  ".#...",
  ".#.##",
  "#..##",
};

}  // namespace indoor
