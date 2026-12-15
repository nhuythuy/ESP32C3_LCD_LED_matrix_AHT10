// Indoor page
//
// Reads a DHT22 / AM2302 temperature + humidity sensor and draws the "Indoor" page
// (preset 16) on the 24x8 matrix, in the weather page's layout and digits:
//   - first 3 s: a house and the room temperature, e.g. "21" with a degree mark;
//   - next 3 s:  a drop and the relative humidity, e.g. "38%".
// Colours: green is comfortable (19-23 C, 30-60 %); blue is cold or damp; orange is warm
// or dry.
//
// The page shows only while the sensor answers. With no sensor fitted, or no good reading
// for 3 minutes, it is skipped, like the weather page without weather, so the loop looks
// exactly as it did before the sensor was added.
//
// Wiring: sensor + to 3V3 (not 5 V: the module's pull-up would put 5 V on the pin),
// OUT to GPIO26, - to GND. A bare 4-leg DHT22 also needs 10k between data and VCC.
//
// Reading: Adafruit's DHT library, every 30 s (10 s after a failed read). Each read keeps
// interrupts off for ~5 ms, so it waits until no LED frame is being sent: a frame cut off
// halfway would flash garbage on the panels. The pin is reserved with WLED's pin manager,
// so WLED won't hand it to anything else.
//
// Settings -> Usermods -> Indoor: enabled, pin (26), preset (16).
// JSON state (not saved), to see the page without a sensor:
//   {"Indoor":{"temp":21.5,"hum":38}}   show these values instead of the sensor's
//   {"Indoor":{"preview":false}}        back to the sensor

#include "wled.h"
// DHT.h brings its own DEBUG_PRINT / DEBUG_PRINTLN; this file uses neither, so drop
// WLED's first rather than have the compiler warn about the redefinition.
#undef DEBUG_PRINT
#undef DEBUG_PRINTLN
#include <DHT.h>
#include "../weather_page/weather_art.h"  // digits and degree mark, shared with the weather page
#include "indoor_art.h"

namespace {

constexpr uint32_t FIRST_READ_MS = 3000;              // the DHT22 needs ~2 s after power-up
constexpr uint32_t READ_MS       = 30UL * 1000;
constexpr uint32_t RETRY_MS      = 10UL * 1000;       // after a failed read
constexpr uint32_t STALE_MS      = 3UL * 60 * 1000;   // no good reading for this long: hide
constexpr uint32_t PHASE_MS      = 3000;              // temperature, then humidity

// Value colours: green comfortable, blue cold / damp, orange warm / dry.
constexpr uint32_t COL_COLD = RGBW32( 90, 170, 255, 0);
constexpr uint32_t COL_OK   = RGBW32(  0, 220,  60, 0);
constexpr uint32_t COL_WARM = RGBW32(255, 110,   0, 0);

}  // namespace

class IndoorPage : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _pin[];
    static const char _preset[];

    bool    enabled = true;
    int8_t  pin     = 26;
    uint8_t preset  = 16;

    DHT     *dht      = nullptr;
    bool     pinOk    = false;
    bool     initDone = false;

    float    tempC = 0, humidity = 0;
    uint32_t readAt     = 0;  // millis() of the last good reading; 0 = none yet
    uint32_t nextReadAt = 0;
    uint32_t reads = 0, fails = 0;

    uint8_t  lastPreset  = 0;
    bool     advanced    = false;
    uint32_t pageSince   = 0;
    uint32_t lastTrigger = 0;

    bool     preview  = false;
    float    testTemp = 21, testHum = 40;

    void attachSensor() {
      pinOk = false;
      if (!enabled || pin < 0) return;
      if (!PinManager::allocatePin(pin, false, PinOwner::UM_Unspecified)) return;
      pinOk = true;
      dht = new DHT(pin, DHT22);
      dht->begin();  // input with pull-up: no sensor reads as a timeout, never as zeros
      readAt = 0;
      nextReadAt = millis() + FIRST_READ_MS;
    }

    void detachSensor() {
      delete dht;
      dht = nullptr;
      if (pinOk) PinManager::deallocatePin(pin, PinOwner::UM_Unspecified);
      pinOk  = false;
      readAt = 0;
    }

    void readSensor() {
      if (!dht || int32_t(millis() - nextReadAt) < 0) return;
      if (strip.isUpdating()) return;  // not while a frame is going out to the LEDs
      const bool  ok = dht->read(true);
      const float h  = ok ? dht->readHumidity()    : NAN;  // both from the read above
      const float t  = ok ? dht->readTemperature() : NAN;
      if (ok && !isnan(t) && !isnan(h) && t > -40 && t < 80 && h >= 0 && h <= 100) {
        tempC      = t;
        humidity   = h;
        readAt     = millis() | 1;
        nextReadAt = millis() + READ_MS;
        reads++;
      } else {
        nextReadAt = millis() + RETRY_MS;
        fails++;
      }
    }

    bool haveReading() const {
      return preview || (readAt && millis() - readAt < STALE_MS);
    }
    bool onPage() const     { return preset && currentPreset == preset; }
    bool inPlaylist() const { return currentPlaylist >= 0; }

    static uint32_t colorOf(char c) {
      switch (c) {
        case 'R': return RGBW32(220,  40,   0, 0);  // roof
        case 'W': return RGBW32(255, 190, 120, 0);  // walls
        case 'B': return RGBW32(  0,  90, 255, 0);  // water
        case 'L': return RGBW32(150, 210, 255, 0);  // highlight on the drop
        default:  return 0;
      }
    }

    static uint32_t tempColor(int t) { return t < 19 ? COL_COLD : t <= 23 ? COL_OK : COL_WARM; }
    static uint32_t humColor(int h)  { return h < 30 ? COL_WARM : h <= 60 ? COL_OK : COL_COLD; }

    static void drawRows(const char *const *rows, int x0, int nRows, uint32_t fixedColor = 0) {
      for (int y = 0; y < nRows; y++)
        for (int x = 0; rows[y][x]; x++) {
          const char c = rows[y][x];
          if (c == '.') continue;
          strip.setPixelColorXY(x0 + x, y, fixedColor ? fixedColor : colorOf(c));
        }
    }

    // `value` and then `unit` (degree mark or percent sign), centred in x 8..23.
    static void drawValue(int value, const char *const *unit, uint32_t col) {
      char text[5];
      snprintf(text, sizeof(text), "%d", value);
      const char *const *glyphs[4];
      int n = 0, width = 0;
      for (const char *p = text; *p && n < 4; p++) {
        glyphs[n] = wx::DIGITS[*p == '-' ? 10 : *p - '0'];
        width += strlen(glyphs[n][0]) + 1;
        n++;
      }
      width += strlen(unit[0]);
      int x = 8 + max(0, (16 - width) / 2);
      for (int i = 0; i < n; i++) {
        drawRows(glyphs[i], x, wx::DIGIT_ROWS, col);
        x += strlen(glyphs[i][0]) + 1;
      }
      drawRows(unit, x, wx::DIGIT_ROWS, col);
    }

  public:
    void setup() override {
      attachSensor();
      initDone = true;
    }

    void loop() override {
      if (!enabled) return;
      readSensor();
      if (currentPreset != lastPreset) {
        lastPreset = currentPreset;
        advanced   = false;
        pageSince  = millis();
      }
      if (!onPage()) return;
      if (!haveReading()) {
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
      if (!enabled || !onPage() || currentPreset != lastPreset || !haveReading() || !strip.isMatrix) return;
      const float t = preview ? testTemp : tempC;
      const float h = preview ? testHum  : humidity;
      if ((millis() - pageSince) / PHASE_MS % 2 == 0) {
        const int ti = constrain(int(lroundf(t)), -99, 99);
        drawRows(indoor::HOUSE, 0, indoor::ICON);
        drawValue(ti, wx::DEGREE, tempColor(ti));
      } else {
        const int hi = constrain(int(lroundf(h)), 0, 99);  // "100%" would not fit
        drawRows(indoor::DROP, 0, indoor::ICON);
        drawValue(hi, indoor::PERCENT, humColor(hi));
      }
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      if (!pinOk) {
        s += F("GPIO"); s += pin;
        if (pin >= 0) { s += F(" taken by: "); s += PinManager::getPinOwnerName(pin); }
      } else if (readAt) {
        s += String(tempC, 1); s += F(" C, "); s += String(humidity, 0); s += F(" %, ");
        s += (millis() - readAt) / 1000; s += F(" s ago | GPIO"); s += pin;
        s += F(" | "); s += reads; s += F(" reads, "); s += fails; s += F(" failed");
      } else {
        s += F("no sensor answering on GPIO"); s += pin;
        s += F(" ("); s += fails; s += F(" tries)");
      }
      if (preview) {
        s += F(" | preview "); s += String(testTemp, 1); s += F(" C, "); s += String(testHum, 0); s += '%';
      }
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      if (!cmd["temp"].isNull())    { testTemp = cmd["temp"]; preview = true; }
      if (!cmd["hum"].isNull())     { testHum  = cmd["hum"];  preview = true; }
      if (!cmd["preview"].isNull()) preview = cmd["preview"];
      strip.trigger();
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_pin)]     = pin;
      top[FPSTR(_preset)]  = preset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool   newEnabled = enabled;
      int8_t newPin     = pin;
      bool complete = getJsonValue(top[FPSTR(_enabled)], newEnabled);
      complete &= getJsonValue(top[FPSTR(_pin)], newPin);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      if (initDone && (newEnabled != enabled || newPin != pin)) {
        detachSensor();  // frees the old pin
        enabled = newEnabled;
        pin     = newPin;
        attachSensor();
      } else {
        enabled = newEnabled;
        pin     = newPin;
      }
      return complete;
    }
};

const char IndoorPage::_name[]    PROGMEM = "Indoor";
const char IndoorPage::_enabled[] PROGMEM = "enabled";
const char IndoorPage::_pin[]     PROGMEM = "pin";
const char IndoorPage::_preset[]  PROGMEM = "preset";

static IndoorPage indoor_page;
REGISTER_USERMOD(indoor_page);
