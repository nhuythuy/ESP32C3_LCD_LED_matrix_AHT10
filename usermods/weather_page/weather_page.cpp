// Weather page
//
// Draws the "Weather" page of the clock loop (preset 15) on the 8-row matrix (32x8 here,
// 24x8 on the classic-ESP32 build):
//   - left panel: an icon for the *next hour's* forecast -- sun / moon, partly cloudy,
//     cloud, fog, rain or drizzle (falling drops), snow (falling flakes), thunder;
//   - the panels on the right: the temperature *now*, rounded, e.g. "-5" with a
//     degree mark, coloured by the temperature (ice blue below 0, white, yellow from
//     10, orange from 20), centred in the columns right of the icon.
// Weather from Open-Meteo (free, no key), every 15 minutes, over plain HTTP: it's public
// data, and it spares the ~40 KB of heap a TLS connection would take next to WLED.
// The download runs in its own FreeRTOS task, never in WLED's loop, so the clock and the
// effects don't stall while it waits on the network.
//
// Location: this mod's own lat/lon if set, else WLED's (Config -> Time & Macros, the one
// used for sunrise/sunset), else Trondheim.
//
// The page is skipped while there is no weather (no internet yet, or nothing new for
// 3 hours), like the date and time pages without the correct time.
//
// The drawing is an overlay on the preset's black Solid segment, in rows 0..6; row 7 is
// left to the presence marker.
//
// JSON state:
//   {"Weather":{"lat":63.43,"lon":10.40}}   set the location (saved); 0,0 = default
//   {"Weather":{"refresh":true}}            fetch now
//   {"Weather":{"code":71,"temp":-12}}      preview a WMO code / temperature (not saved;
//   {"Weather":{"code":-1}}                 -1 ends the preview; "day":0 previews night)

#include "wled.h"
#include <HTTPClient.h>
#include "weather_art.h"

namespace {

constexpr float TRONDHEIM_LAT = 63.4305f;
constexpr float TRONDHEIM_LON = 10.3951f;

constexpr uint32_t FETCH_MS = 15UL * 60 * 1000;      // Open-Meteo updates every 15 min
constexpr uint32_t RETRY_MS = 60UL * 1000;           // after a failed fetch
constexpr uint32_t STALE_MS = 3UL * 60 * 60 * 1000;  // older than this: don't show it

// Written by the fetch task, read by WLED's loop. 32-bit scalars, so each read is whole;
// `fetchedAt` is written last and marks a complete set.
struct Weather {
  volatile float    tempC     = 0;
  volatile int16_t  codeNow   = -1;  // WMO weather code, now
  volatile int16_t  codeNext  = -1;  // ... and for the next hour
  volatile bool     isDay     = true;
  volatile uint32_t fetchedAt = 0;   // millis(); 0 = never
  volatile int16_t  lastHttp  = 0;   // last HTTP status (or HTTPClient error, < 0)
  volatile bool     refresh   = false;
  volatile float    lat = 0, lon = 0;  // the location to fetch, set by the mod
};
Weather wxData;

bool fetchOnce() {
  char url[220];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day&hourly=weather_code"
           "&forecast_hours=2&timezone=auto",
           (double)wxData.lat, (double)wxData.lon);

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  if (!http.begin(client, url)) return false;
  const int code = http.GET();
  wxData.lastHttp = code;
  bool ok = false;
  if (code == HTTP_CODE_OK) {
    const String body = http.getString();
    StaticJsonDocument<192> filter;
    filter["current"]["temperature_2m"] = true;
    filter["current"]["weather_code"]   = true;
    filter["current"]["is_day"]         = true;
    filter["hourly"]["weather_code"]    = true;
    DynamicJsonDocument doc(768);
    if (!deserializeJson(doc, body, DeserializationOption::Filter(filter))) {
      JsonObject cur = doc["current"];
      JsonArray  hourly = doc["hourly"]["weather_code"];  // [this hour, next hour]
      if (!cur["temperature_2m"].isNull() && !cur["weather_code"].isNull()) {
        wxData.tempC    = cur["temperature_2m"].as<float>();
        wxData.codeNow  = cur["weather_code"].as<int>();
        wxData.codeNext = hourly.size() > 1 ? hourly[1].as<int>() : cur["weather_code"].as<int>();
        wxData.isDay    = (cur["is_day"] | 1) != 0;
        wxData.fetchedAt = millis() | 1;  // last: the set is complete
        ok = true;
      }
    }
  }
  http.end();
  return ok;
}

void fetchTask(void *) {
  uint32_t nextAt = 0;
  for (;;) {
    const uint32_t now = millis();
    if (wxData.refresh || int32_t(now - nextAt) >= 0) {
      if (WLED_CONNECTED && (wxData.lat != 0 || wxData.lon != 0)) {
        wxData.refresh = false;
        nextAt = millis() + (fetchOnce() ? FETCH_MS : RETRY_MS);
      } else {
        nextAt = now + 2000;  // not online yet
      }
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

}  // namespace

class WeatherPage : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];
    static const char _lat[];
    static const char _lon[];

    bool    enabled = true;
    uint8_t preset  = 15;
    float   lat = 0, lon = 0;  // 0,0: WLED's location, else Trondheim
    bool    taskStarted = false;

    uint8_t  lastPreset = 0;
    bool     advanced   = false;
    uint32_t lastTrigger = 0;
    uint32_t lastLocationCheck = 0;

    int16_t  testCode = -1;  // preview
    float    testTemp = 0;
    bool     testDay  = true;

    const char *locationSource() const {
      if (lat != 0 || lon != 0) return "set here";
      if (latitude != 0 || longitude != 0) return "WLED";
      return "Trondheim";
    }

    void updateLocation() {
      if (lat != 0 || lon != 0)                 { wxData.lat = lat;           wxData.lon = lon; }
      else if (latitude != 0 || longitude != 0) { wxData.lat = latitude;      wxData.lon = longitude; }
      else                                      { wxData.lat = TRONDHEIM_LAT; wxData.lon = TRONDHEIM_LON; }
    }

    bool haveWeather() const {
      if (testCode >= 0) return true;
      const uint32_t at = wxData.fetchedAt;
      return at && millis() - at < STALE_MS;
    }
    bool onPage() const     { return preset && currentPreset == preset; }
    bool inPlaylist() const { return currentPlaylist >= 0; }

    static uint32_t colorOf(char c) {
      switch (c) {
        case 'Y': return RGBW32(255, 190,   0, 0);  // sun
        case 'O': return RGBW32(255, 110,   0, 0);  // sun rays
        case 'M': return RGBW32(255, 220, 120, 0);  // moon
        case 'W': return RGBW32(190, 190, 200, 0);  // cloud
        case 'G': return RGBW32(110, 110, 130, 0);  // rain cloud
        case 'F': return RGBW32(140, 140, 140, 0);  // fog
        case 'B': return RGBW32(  0,  90, 255, 0);  // rain
        case 'S': return RGBW32(255, 255, 255, 0);  // snow
        case 'L': return RGBW32(255, 230,   0, 0);  // lightning
        default:  return 0;
      }
    }

    static uint32_t tempColor(int t) {
      if (t < 0)  return RGBW32( 90, 170, 255, 0);  // ice blue
      if (t < 10) return RGBW32(220, 220, 220, 0);
      if (t < 20) return RGBW32(255, 200,   0, 0);
      return             RGBW32(255, 110,   0, 0);
    }

    // WMO weather code -> icon (null: rain / snow, drawn as cloud + particles)
    static const char *const *iconFor(int code, bool day) {
      if (code <= 1)                return day ? wx::SUN : wx::MOON;
      if (code == 2)                return day ? wx::PARTLY_DAY : wx::PARTLY_NIGHT;
      if (code == 45 || code == 48) return wx::FOG;
      if (code >= 95)               return wx::THUNDER;
      if (code == 3)                return wx::CLOUD;
      return wx::RAIN_CLOUD;
    }
    static bool isSnow(int code)    { return (code >= 71 && code <= 77) || code == 85 || code == 86; }
    static bool isDrizzle(int code) { return code >= 51 && code <= 57; }
    static bool isRain(int code)    { return (code >= 61 && code <= 67) || (code >= 80 && code <= 82) || code >= 95; }

    static void drawRows(const char *const *rows, int x0, int nRows, uint32_t fixedColor = 0) {
      for (int y = 0; y < nRows; y++)
        for (int x = 0; rows[y][x]; x++) {
          const char c = rows[y][x];
          if (c == '.') continue;
          strip.setPixelColorXY(x0 + x, y, fixedColor ? fixedColor : colorOf(c));
        }
    }

    void drawIcon(int code, bool day) {
      drawRows(iconFor(code, day), 0, wx::ICON);
      // Precipitation falls through rows 4..6, each column a step out of phase.
      const bool snow = isSnow(code);
      if (!snow && !isDrizzle(code) && !isRain(code)) return;
      static const uint8_t RAIN_COLS[]    = {0, 2, 4, 6};
      static const uint8_t DRIZZLE_COLS[] = {1, 5};
      static const uint8_t SNOW_COLS[]    = {1, 3, 5};
      static const uint8_t THUNDER_COLS[] = {0, 5};
      const uint8_t *cols; size_t n;
      if (code >= 95)          { cols = THUNDER_COLS; n = sizeof(THUNDER_COLS); }
      else if (snow)           { cols = SNOW_COLS;    n = sizeof(SNOW_COLS); }
      else if (isDrizzle(code)){ cols = DRIZZLE_COLS; n = sizeof(DRIZZLE_COLS); }
      else                     { cols = RAIN_COLS;    n = sizeof(RAIN_COLS); }
      const uint32_t step = millis() / (snow ? 450 : 200);  // flakes drift down slower
      for (size_t i = 0; i < n; i++)
        strip.setPixelColorXY(cols[i], 4 + (step + i * 2) % 3, colorOf(snow ? 'S' : 'B'));
    }

    void drawTemperature(float tempC) {
      int t = int(lroundf(tempC));
      t = constrain(t, -99, 99);
      char text[5];
      snprintf(text, sizeof(text), "%d", t);
      const char *const *glyphs[4];
      int n = 0, width = 0;
      for (const char *p = text; *p; p++) {
        glyphs[n] = wx::DIGITS[*p == '-' ? 10 : *p - '0'];
        width += strlen(glyphs[n][0]) + 1;
        n++;
      }
      width += strlen(wx::DEGREE[0]);
      const int room = max(16, int(Segment::maxWidth) - 8);  // the columns right of the icon
      int x = 8 + max(0, (room - width) / 2);
      const uint32_t col = tempColor(t);
      for (int i = 0; i < n; i++) {
        drawRows(glyphs[i], x, wx::DIGIT_ROWS, col);
        x += strlen(glyphs[i][0]) + 1;
      }
      drawRows(wx::DEGREE, x, wx::DIGIT_ROWS, wx::UNIT_COLOR);
    }

  public:
    void setup() override {
      updateLocation();
      if (enabled && !taskStarted) {
        // core 0, beside the WiFi stack; WLED's loop runs on core 1
        taskStarted = xTaskCreatePinnedToCore(fetchTask, "weather", 8192, nullptr, 1, nullptr, 0) == pdPASS;
      }
    }

    void loop() override {
      if (!enabled) return;
      if (millis() - lastLocationCheck >= 5000) {  // WLED's location may change in settings
        lastLocationCheck = millis();
        const float oldLat = wxData.lat, oldLon = wxData.lon;
        updateLocation();
        if (wxData.lat != oldLat || wxData.lon != oldLon) wxData.refresh = true;
      }
      if (currentPreset != lastPreset) {
        lastPreset = currentPreset;
        advanced   = false;
      }
      if (!onPage()) return;
      if (!haveWeather()) {
        if (inPlaylist() && !advanced) {
          doAdvancePlaylist = true;  // nothing to show: next page
          advanced = true;
        }
        return;
      }
      if (millis() - lastTrigger >= 100) {  // redraw: the preset's Solid effect is static
        lastTrigger = millis();
        strip.trigger();
      }
    }

    void handleOverlayDraw() override {
      if (!enabled || !onPage() || !haveWeather() || !strip.isMatrix) return;
      const bool preview = testCode >= 0;
      drawIcon(preview ? testCode : wxData.codeNext, preview ? testDay : wxData.isDay);
      drawTemperature(preview ? testTemp : wxData.tempC);
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      const uint32_t at = wxData.fetchedAt;
      if (at) {
        s += String(wxData.tempC, 1); s += F(" C, code "); s += wxData.codeNow;
        s += F(", next hour "); s += wxData.codeNext;
        s += wxData.isDay ? F(", day, ") : F(", night, ");
        s += (millis() - at) / 60000; s += F(" min ago");
      } else {
        s += F("no data yet");
        if (wxData.lastHttp) { s += F(" (HTTP "); s += wxData.lastHttp; s += ')'; }
      }
      s += F(" | "); s += locationSource(); s += ' ';
      s += String((float)wxData.lat, 2); s += ','; s += String((float)wxData.lon, 2);
      if (testCode >= 0) { s += F(" | preview code "); s += testCode; }
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      if (!cmd[FPSTR(_lat)].isNull() || !cmd[FPSTR(_lon)].isNull()) {
        lat = cmd[FPSTR(_lat)] | lat;
        lon = cmd[FPSTR(_lon)] | lon;
        updateLocation();
        wxData.refresh   = true;
        configNeedsWrite = true;  // persist to cfg.json
      }
      if (cmd["refresh"] | false) wxData.refresh = true;
      if (!cmd["code"].isNull()) testCode = cmd["code"];
      if (!cmd["temp"].isNull()) testTemp = cmd["temp"];
      if (!cmd["day"].isNull())  testDay  = cmd["day"];
      strip.trigger();
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_preset)]  = preset;
      top[FPSTR(_lat)]     = lat;
      top[FPSTR(_lon)]     = lon;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      complete &= getJsonValue(top[FPSTR(_lat)], lat);
      complete &= getJsonValue(top[FPSTR(_lon)], lon);
      updateLocation();  // also picks up WLED's own location, read from the same cfg.json
      wxData.refresh = true;
      return complete;
    }
};

const char WeatherPage::_name[]    PROGMEM = "Weather";
const char WeatherPage::_enabled[] PROGMEM = "enabled";
const char WeatherPage::_preset[]  PROGMEM = "preset";
const char WeatherPage::_lat[]     PROGMEM = "lat";
const char WeatherPage::_lon[]     PROGMEM = "lon";

static WeatherPage weather_page;
REGISTER_USERMOD(weather_page);
