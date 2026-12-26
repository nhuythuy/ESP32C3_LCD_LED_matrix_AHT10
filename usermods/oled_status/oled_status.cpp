// OLED status
//
// The ESP32-C3 board's own 0.42" 72x40 SSD1306 OLED, as a small status screen beside the
// LED matrix. Three pages, one after the other every `page-s` seconds (5):
//   - Clock:  the date, a big HH:MM and the seconds -- or "WiFi..." / "NTP..." while the
//             clock has no correct time yet;
//   - Indoor: temperature and humidity from the AHT10 (the indoor_page usermod), or a
//             blinking N/A while no sensor answers;
//   - WiFi:   the network and IP address, or WLED-AP and 4.3.2.1 while the setup access
//             point is up -- the quickest way to find the board.
// Layout as in the other C3 projects: header in 5x7 at baseline 8, values in 6x10 at 24 and
// 38, the clock in logisoso16 (copied from ESP32C3_OLED_Demo's clock page, checked there).
//
// The panel is on WLED's global I2C bus (SDA GPIO5, SCL GPIO6, Config -> Usermods), which
// the AHT10 shares; both are used only from WLED's loop, so they never collide. Nothing is
// drawn if those pins aren't set: u8g2 would otherwise start the bus on the C3's default
// I2C pins, GPIO8 / GPIO9 (the LED and the BOOT button).
//
// A full frame takes ~10 ms at 400 kHz, and WLED's loop (the LED effects) waits for it. So
// a frame is built every 250 ms but sent only when it differs from the one on the panel:
// about once a second on the clock page, or twice for a blinking N/A.
//
// Screen time: the panel is switched off (SSD1306 sleep: dark, <10 uA, nothing sent)
// `on-min` minutes (5) after the last wake, mainly so a clock shown all day doesn't burn
// into the OLED (the current saved is ~1 % of the board's). It wakes for another `on-min`:
//   - at every start;
//   - on a BOOT press (WLED's button #0). While the screen is dark, that press only wakes it:
//     the whole press, held or not, is kept from WLED, so it doesn't also switch the
//     panels off. While it's lit, presses do what they always do and restart the time;
//   - by itself while there's no WiFi or the setup AP is up -- it stays on all that time and
//     for `on-min` after, since that's when the network name and 4.3.2.1 are needed.
// on-min 0 keeps it on. JSON state {"OLED":{"wake":true}} wakes it as a press would.
//
// Settings -> Usermods -> OLED: enabled, flip (rotate 180 degrees), page-s, on-min.

#include "wled.h"
#include <U8g2lib.h>
#include "../indoor_page/indoor_data.h"

namespace {

constexpr uint8_t  OLED_ADDR  = 0x3C;
constexpr uint32_t FRAME_MS   = 250;
constexpr int      W          = 72;
constexpr size_t   FRAME_SIZE = 72 * 40 / 8;
constexpr uint32_t RELEASE_MS = 50;  // released this long: a waking press is over (bounce)

}  // namespace

class OledStatus : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _flip[];
    static const char _pageS[];
    static const char _onMin[];

    bool    enabled = true;
    bool    flip    = false;
    uint8_t pageS   = 5;
    uint8_t onMin   = 5;      // minutes lit after a wake; 0 = always on

    U8G2_SSD1306_72X40_ER_F_HW_I2C *oled = nullptr;
    bool     found     = false;  // answered at OLED_ADDR when started
    uint8_t  shown[FRAME_SIZE];  // what the panel shows now
    bool     shownValid = false;
    uint32_t lastFrame = 0;
    uint32_t sends     = 0;
    bool     initDone  = false;

    // Screen time
    uint32_t wokeAt     = 0;      // last wake: start, BOOT press, no WiFi (refreshed meanwhile)
    bool     timedOut   = false;  // on-min passed since wokeAt (a flag: millis() wraps)
    bool     dark       = false;  // panel switched off
    bool     swallow    = false;  // a waking press is still down / bouncing: not WLED's
    uint32_t releasedAt = 0;      // when that press was let go (0: still held)
    uint32_t wakes      = 0;      // presses that woke the screen, since boot

    enum Page : uint8_t { PAGE_CLOCK, PAGE_INDOOR, PAGE_WIFI, PAGE_COUNT };

    static bool busReady() { return i2c_sda >= 0 && i2c_scl >= 0; }
    static bool offline()  { return !WLED_CONNECTED || apActive; }

    void wake() { wokeAt = millis(); timedOut = false; }

    // For the Info page: " | on, dark in 4:12", " | dark, BOOT wakes it", ...
    String screenState() const {
      if (!onMin)    return F(" | always on");
      if (dark)      return F(" | dark, BOOT wakes it");
      if (offline()) return F(" | on: no WiFi");
      const uint32_t since = wokeAt;  // read before millis(): loop() may move it
      const uint32_t total = uint32_t(onMin) * 60000UL;
      const uint32_t left  = (total - min(millis() - since, total)) / 1000;
      char t[24];
      snprintf(t, sizeof(t), " | on, dark in %u:%02u", unsigned(left / 60), unsigned(left % 60));
      return t;
    }

    // Panel on/off. Before it lights up, the current frame is written while it is still
    // dark (its memory takes writes in sleep), so the frame from before the sleep can't
    // flash up first.
    void setDark(bool d) {
      if (d == dark) return;
      dark = d;
      if (!d) { shownValid = false; render(); lastFrame = millis(); }
      oled->setPowerSave(d);
    }
    static bool blinkOn()  { return (millis() / 500) % 2; }

    void start() {
      if (oled || !enabled || !busReady()) return;
      Wire.beginTransmission(OLED_ADDR);
      found = Wire.endTransmission() == 0;
      // No clock/data pins: u8g2 then calls a plain Wire.begin(), which leaves the bus WLED
      // already started alone.
      oled = new U8G2_SSD1306_72X40_ER_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
      oled->setBusClock(400000);
      oled->begin();
      oled->setFlipMode(flip);
      shownValid = false;
      dark       = false;
      wake();
    }

    void stop() {
      if (!oled) return;
      oled->clearBuffer();
      oled->sendBuffer();
      oled->setPowerSave(1);
      delete oled;
      oled = nullptr;
    }

    void centered(const char *s, int y) {
      const int x = (W - int(oled->getStrWidth(s))) / 2;
      oled->drawStr(max(0, x), y, s);
    }

    // Shrinks the font until `s` fits the 72 px (6x10, 5x7, 4x6), then centres it.
    void fitted(const char *s, int y) {
      static const uint8_t *const fonts[] = {u8g2_font_6x10_tf, u8g2_font_5x7_tf, u8g2_font_4x6_tf};
      for (const uint8_t *f : fonts) {
        oled->setFont(f);
        if (int(oled->getStrWidth(s)) <= W) break;
      }
      centered(s, y);
    }

    void header(const char *s) {
      oled->setFont(u8g2_font_5x7_tf);
      centered(s, 8);
    }

    void drawClock() {
      if (toki.getTimeSource() <= TOKI_TS_BAD) {
        oled->setFont(u8g2_font_6x10_tf);
        if (!WLED_CONNECTED) {
          char dots[4] = {0};
          for (unsigned i = 0; i < (millis() / 500) % 4; i++) dots[i] = '.';
          centered("WiFi", 18);
          centered(dots, 32);
        } else {
          centered("Syncing", 18);
          centered("NTP...", 32);
        }
        return;
      }
      const time_t t = localTime;
      char date[11], hm[6], sec[3];
      snprintf(date, sizeof(date), "%02d.%02d.%04d", day(t), month(t), year(t));
      snprintf(hm, sizeof(hm), "%02d:%02d", hour(t), minute(t));
      snprintf(sec, sizeof(sec), "%02d", second(t));
      header(date);
      oled->setFont(u8g2_font_logisoso16_tn);
      centered(hm, 30);
      oled->setFont(u8g2_font_5x7_tf);
      oled->drawStr(W - oled->getStrWidth(sec), 39, sec);
    }

    void drawIndoor() {
      header("Indoor");
      um_data_t *um = nullptr;
      const bool have = UsermodManager::getUMData(&um, USERMOD_ID_INDOOR) && um &&
                        *static_cast<uint8_t *>(um->u_data[INDOOR_UM_VALID]);
      oled->setFont(u8g2_font_6x10_tf);
      if (!have) {
        if (blinkOn()) centered("N/A", 30);
        return;
      }
      char line[16];
      snprintf(line, sizeof(line), "%.1f\xb0" "C", *static_cast<float *>(um->u_data[INDOOR_UM_TEMP]));
      centered(line, 24);
      snprintf(line, sizeof(line), "%.0f %%RH", *static_cast<float *>(um->u_data[INDOOR_UM_HUM]));
      centered(line, 38);
    }

    void drawWifi() {
      if (apActive) {
        header("Setup AP");
        fitted(apSSID, 24);
        fitted("4.3.2.1", 38);
        return;
      }
      header("WiFi");
      if (!WLED_CONNECTED) {
        oled->setFont(u8g2_font_6x10_tf);
        if (blinkOn()) centered("no WiFi", 30);
        return;
      }
      fitted(WiFi.SSID().c_str(), 24);
      fitted(Network.localIP().toString().c_str(), 38);
    }

    void render() {
      oled->clearBuffer();
      const uint8_t page = (millis() / (uint32_t(max<uint8_t>(pageS, 1)) * 1000)) % PAGE_COUNT;
      switch (page) {
        case PAGE_CLOCK:  drawClock();  break;
        case PAGE_INDOOR: drawIndoor(); break;
        default:          drawWifi();   break;
      }
      const uint8_t *frame = oled->getBufferPtr();
      if (shownValid && memcmp(frame, shown, FRAME_SIZE) == 0) return;  // nothing changed
      oled->sendBuffer();
      memcpy(shown, frame, FRAME_SIZE);
      shownValid = true;
      sends++;
    }

  public:
    void setup() override {
      start();
      initDone = true;
    }

    void loop() override {
      if (!oled) return;
      if (offline()) wake();  // on while there's no WiFi, and on-min after it's back
      if (!timedOut && onMin && millis() - wokeAt >= uint32_t(onMin) * 60000UL) timedOut = true;
      setDark(timedOut);
      if (dark || millis() - lastFrame < FRAME_MS) return;
      lastFrame = millis();
      render();
    }

    // BOOT is WLED's button #0. Returning true keeps this loop's reading of it from WLED.
    bool handleButton(uint8_t b) override {
      if (b != 0 || !oled || !found) return false;  // no screen to wake: BOOT as ever
      const bool     pressed = isButtonPressed(b);
      const uint32_t now     = millis();
      if (swallow) {  // the waking press, to its release and past the contact bounce
        if (pressed)              releasedAt = 0;
        else if (!releasedAt)     releasedAt = now ? now : 1;
        else if (now - releasedAt >= RELEASE_MS) swallow = false;
        return true;
      }
      if (!pressed) return false;
      wake();
      if (!dark) return false;  // lit: the press does what it always does
      swallow    = true;        // dark: it only wakes the screen
      releasedAt = 0;
      wakes++;
      return true;
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (!cmd.isNull() && (cmd["wake"] | false)) wake();
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }
      if (!busReady()) { info.add(F("I2C pins not set")); return; }
      String s = found ? F("72x40 at 0x3C") : F("no answer at 0x3C");
      if (oled) s += screenState();
      s += F(" | "); s += sends; s += F(" frames sent, "); s += wakes; s += F(" BOOT wakes");
      info.add(s);
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_flip)]    = flip;
      top[FPSTR(_pageS)]   = pageS;
      top[FPSTR(_onMin)]   = onMin;
    }

    void appendConfigData(Print& settingsScript) override {
      settingsScript.print(F("addInfo('OLED:on-min',1,'min lit after start, BOOT press or WiFi loss; 0 = always on');"));
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_flip)], flip);
      complete &= getJsonValue(top[FPSTR(_pageS)], pageS);
      complete &= getJsonValue(top[FPSTR(_onMin)], onMin);
      wake();  // a new setting counts from now
      if (oled) {  // changed in the settings page while running
        if (!enabled) stop();
        else { oled->setFlipMode(flip); shownValid = false; }
      } else if (initDone) {
        start();  // enabled in the settings page; at boot setup() does it
      }
      return complete;
    }
};

const char OledStatus::_name[]    PROGMEM = "OLED";
const char OledStatus::_enabled[] PROGMEM = "enabled";
const char OledStatus::_flip[]    PROGMEM = "flip";
const char OledStatus::_pageS[]   PROGMEM = "page-s";
const char OledStatus::_onMin[]   PROGMEM = "on-min";

static OledStatus oled_status;
REGISTER_USERMOD(oled_status);
