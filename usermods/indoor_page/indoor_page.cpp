// Indoor page
//
// Reads an AHT10 temperature + humidity sensor on WLED's I2C bus and draws the "Indoor"
// page (preset 16) in the weather page's digits:
//   - 32 or more columns: temperature and humidity side by side, e.g. "22°  45%";
//   - narrower (the 24x8 build): a house and the temperature for 3 s, then a drop and the
//     humidity for 3 s, as there is no room for both.
// Colours: one per field, so they read apart at a glance -- temperature orange, humidity
// blue (the blue of the water drop).
//
// The page shows only while the sensor answers. With no sensor, or no good reading for
// 3 minutes, it is skipped, like the weather page without weather.
//
// Wiring: the AHT10 shares the OLED's bus -- SDA GPIO5, SCL GPIO6, VIN 3V3, GND. Those are
// WLED's global I2C pins (Config -> Usermods, top of the page; I2CSDAPIN / I2CSCLPIN in
// the build). Address 0x38 (ADDR pin low) or 0x39, found by itself.
//
// Reading: every 10 s, without blocking WLED's loop: the measurement is started, and its
// result collected ~80 ms later on a later pass of the loop. (Libraries such as AHTxx wait
// out those 80 ms in delay(), which stalls the LED effects.)
//
// The readings go to the Info page, and to other usermods (the OLED) through getUMData();
// see indoor_data.h.
//
// Settings -> Usermods -> Indoor: enabled, preset (16).
// JSON state (not saved), to see the page without a sensor:
//   {"Indoor":{"temp":21.5,"hum":38}}   show these values instead of the sensor's
//   {"Indoor":{"preview":false}}        back to the sensor

#include "wled.h"
#include "../weather_page/weather_art.h"  // digits and degree mark, shared with the weather page
#include "indoor_art.h"
#include "indoor_data.h"

namespace {

constexpr uint32_t FIRST_READ_MS = 1000;              // the AHT10 needs ~40 ms after power-up
constexpr uint32_t READ_MS       = 10UL * 1000;
constexpr uint32_t RETRY_MS      = 10UL * 1000;       // after a failed read / no sensor
constexpr uint32_t MEASURE_MS    = 80;                // datasheet: >= 75 ms per measurement
constexpr uint32_t BUSY_GIVEUP_MS = 500;              // still busy after this: failed read
constexpr uint32_t STALE_MS      = 3UL * 60 * 1000;   // no good reading for this long: hide
constexpr uint32_t PHASE_MS      = 3000;              // narrow layout: temperature, then humidity

constexpr uint8_t AHT_ADDR[]     = {0x38, 0x39};
constexpr uint8_t AHT_CMD_INIT[] = {0xE1, 0x08, 0x00};  // calibrate (AHT10)
constexpr uint8_t AHT_CMD_MEAS[] = {0xAC, 0x33, 0x00};  // start a measurement
constexpr uint8_t AHT_BUSY       = 0x80;
constexpr uint8_t AHT_CALIBRATED = 0x08;

// Value colours, one per field.
constexpr uint32_t COL_TEMP = RGBW32(255, 110,   0, 0);  // orange
constexpr uint32_t COL_HUM  = RGBW32(  0,  90, 255, 0);  // blue, as the drop icon

constexpr int SIDE_GAP = 3;  // blank columns between temperature and humidity

}  // namespace

class IndoorPage : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];

    bool    enabled = true;
    uint8_t preset  = 16;

    // AHT10
    uint8_t  addr       = 0;      // 0 = not found (yet)
    bool     initSent   = false;  // calibration command sent since the sensor was found
    bool     measuring  = false;
    uint32_t measureAt  = 0;
    uint32_t nextReadAt = 0;

    float    tempC = 0, humidity = 0;
    uint32_t readAt = 0;  // millis() of the last good reading; 0 = none yet
    uint32_t reads = 0, fails = 0;

    uint8_t  lastPreset  = 0;
    bool     advanced    = false;
    uint32_t pageSince   = 0;
    uint32_t lastTrigger = 0;

    bool     preview  = false;
    float    testTemp = 21, testHum = 40;

    // Shared with the OLED (indoor_data.h).
    um_data_t *umData = nullptr;
    float      umTemp = 0, umHum = 0;
    uint8_t    umValid = 0;

    static bool busReady() { return i2c_sda >= 0 && i2c_scl >= 0; }

    static bool write(uint8_t a, const uint8_t *cmd, size_t n) {
      Wire.beginTransmission(a);
      Wire.write(cmd, n);
      return Wire.endTransmission() == 0;
    }

    static uint8_t probe() {
      for (uint8_t a : AHT_ADDR) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) return a;
      }
      return 0;
    }

    void failed() {
      fails++;
      measuring  = false;
      nextReadAt = millis() + RETRY_MS;
    }

    void lost() {  // stopped answering: look for it again next time
      addr = 0;
      failed();
    }

    void serviceSensor() {
      if (!busReady()) return;
      const uint32_t now = millis();
      if (!measuring) {
        if (int32_t(now - nextReadAt) < 0) return;
        if (!addr) {
          addr = probe();
          if (!addr) { failed(); return; }
          initSent = false;
        }
        if (Wire.requestFrom(addr, uint8_t(1)) != 1) { lost(); return; }
        const uint8_t status = Wire.read();
        if (!(status & AHT_CALIBRATED) && !initSent) {
          if (!write(addr, AHT_CMD_INIT, sizeof(AHT_CMD_INIT))) { lost(); return; }
          initSent   = true;
          nextReadAt = now + 20;  // calibration takes ~10 ms
          return;
        }
        if (!write(addr, AHT_CMD_MEAS, sizeof(AHT_CMD_MEAS))) { lost(); return; }
        measuring = true;
        measureAt = now;
        nextReadAt = now + MEASURE_MS;
        return;
      }
      if (int32_t(now - nextReadAt) < 0) return;
      uint8_t b[6];
      if (Wire.requestFrom(addr, uint8_t(6)) != 6) { lost(); return; }
      for (uint8_t &v : b) v = Wire.read();
      if (b[0] & AHT_BUSY) {
        if (now - measureAt > BUSY_GIVEUP_MS) { failed(); return; }
        nextReadAt = now + 10;  // not done yet: look again shortly
        return;
      }
      measuring = false;
      const uint32_t rawH = (uint32_t(b[1]) << 12) | (uint32_t(b[2]) << 4) | (b[3] >> 4);
      const uint32_t rawT = (uint32_t(b[3] & 0x0F) << 16) | (uint32_t(b[4]) << 8) | b[5];
      const float h = rawH * 100.0f / 1048576.0f;
      const float t = rawT * 200.0f / 1048576.0f - 50.0f;
      // All-zero or all-ones frames come from a confused sensor or bus, not the room.
      if (rawH == 0 || rawT == 0 || rawH == 0xFFFFF || rawT == 0xFFFFF || t < -40 || t > 85 || h > 100) {
        failed();
        return;
      }
      tempC      = t;
      humidity   = h;
      readAt     = now | 1;
      nextReadAt = now + READ_MS;
      reads++;
    }

    bool haveReading() const {
      return preview || (readAt && millis() - readAt < STALE_MS);
    }
    float shownTemp() const { return preview ? testTemp : tempC; }
    float shownHum() const  { return preview ? testHum : humidity; }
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

    static void drawRows(const char *const *rows, int x0, int nRows, uint32_t fixedColor = 0) {
      for (int y = 0; y < nRows; y++)
        for (int x = 0; rows[y][x]; x++) {
          const char c = rows[y][x];
          if (c == '.' || x0 + x < 0 || x0 + x >= int(Segment::maxWidth)) continue;
          strip.setPixelColorXY(x0 + x, y, fixedColor ? fixedColor : colorOf(c));
        }
    }

    // A number and its unit (degree mark or percent sign) in the weather page's digits: the
    // number in the field's colour, the unit in the shared unit colour (wx::UNIT_COLOR).
    struct Value {
      const char *const *glyphs[4];
      int n = 0;
      int width = 0;
      const char *const *unit;
      Value(int value, const char *const *u) : unit(u) {
        char text[5];
        snprintf(text, sizeof(text), "%d", value);
        for (const char *p = text; *p && n < 4; p++) {
          glyphs[n] = wx::DIGITS[*p == '-' ? 10 : *p - '0'];
          width += strlen(glyphs[n][0]) + 1;
          n++;
        }
        width += strlen(unit[0]);
      }
      void draw(int x, uint32_t col) const {
        for (int i = 0; i < n; i++) {
          drawRows(glyphs[i], x, wx::DIGIT_ROWS, col);
          x += strlen(glyphs[i][0]) + 1;
        }
        drawRows(unit, x, wx::DIGIT_ROWS, wx::UNIT_COLOR);
      }
    };

  public:
    void setup() override {
      nextReadAt = millis() + FIRST_READ_MS;
      umData = new um_data_t;
      umData->u_size = INDOOR_UM_SIZE;
      umData->u_type = new um_types_t[INDOOR_UM_SIZE]{UMT_FLOAT, UMT_FLOAT, UMT_BYTE};
      umData->u_data = new void *[INDOOR_UM_SIZE]{&umTemp, &umHum, &umValid};
    }

    void loop() override {
      if (!enabled) return;
      serviceSensor();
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
      const int   ti  = constrain(int(lroundf(shownTemp())), -99, 99);
      const int   hi  = constrain(int(lroundf(shownHum())), 0, 99);  // "100%" would not fit
      const Value tv(ti, wx::DEGREE), hv(hi, indoor::PERCENT);
      const int   w = Segment::maxWidth;
      if (tv.width + 1 + hv.width <= w) {
        // Room for both: temperature on the left, humidity on the right, centred together.
        const int gap = min(SIDE_GAP, w - tv.width - hv.width);
        const int x   = (w - tv.width - gap - hv.width) / 2;
        tv.draw(x, COL_TEMP);
        hv.draw(x + tv.width + gap, COL_HUM);
        return;
      }
      // Too narrow: icon in x 0..6, the value centred in the columns right of it, in turn.
      const bool  showTemp = (millis() - pageSince) / PHASE_MS % 2 == 0;
      const Value &v       = showTemp ? tv : hv;
      const int   room     = max(16, w - 8);
      drawRows(showTemp ? indoor::HOUSE : indoor::DROP, 0, indoor::ICON);
      v.draw(8 + max(0, (room - v.width) / 2), showTemp ? COL_TEMP : COL_HUM);
    }

    uint16_t getId() override { return USERMOD_ID_INDOOR; }

    bool getUMData(um_data_t **data) override {
      if (!data || !umData || !enabled) return false;
      umTemp  = shownTemp();
      umHum   = shownHum();
      umValid = haveReading();
      *data   = umData;
      return true;
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      String s;
      if (!busReady()) {
        s += F("I2C pins not set (Config -> Usermods, global I2C: SDA 5, SCL 6)");
      } else if (readAt) {
        s += String(tempC, 1); s += F(" C, "); s += String(humidity, 0); s += F(" %, ");
        s += (millis() - readAt) / 1000; s += F(" s ago | AHT10 at 0x"); s += String(addr ? addr : AHT_ADDR[0], HEX);
        s += F(" | "); s += reads; s += F(" reads, "); s += fails; s += F(" failed");
      } else {
        s += F("no AHT10 answering on I2C (SDA "); s += i2c_sda; s += F(", SCL "); s += i2c_scl;
        s += F(", "); s += fails; s += F(" tries)");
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
      top[FPSTR(_preset)]  = preset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      return complete;
    }
};

const char IndoorPage::_name[]    PROGMEM = "Indoor";
const char IndoorPage::_enabled[] PROGMEM = "enabled";
const char IndoorPage::_preset[]  PROGMEM = "preset";

static IndoorPage indoor_page;
REGISTER_USERMOD(indoor_page);
