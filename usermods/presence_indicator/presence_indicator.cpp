// Presence indicator
//
// Reads the OUT pin of a radar presence sensor (Hi-Link LD2410 / LD2412 family: OUT is
// driven HIGH, 3.3 V, while someone is present -- wire it straight to the GPIO, no divider)
// and lights the bottom row of every panel while somebody is detected.
//
// The marker is an overlay drawn on top of whatever is playing -- the date/time cycle, an
// effect picked in the app -- so it never changes presets, playlists or brightness. On the
// 3-panel clock each panel's bottom row is always blank (digits occupy rows 1-5), so the
// marker sits one blank row below each pair of digits without touching them.
//
// Status shows on the app's Info page as "Presence", and in /json/info under "u".
// Settings (Config -> Usermods): enabled, pin. They can also be changed through the JSON
// state API -- {"Presence":{"pin":27}} -- which works over USB serial too, and are saved.
//
// Default pin is GPIO27, not 14: the audioreactive usermod claims its default I2S pins
// (32, 15, 14) at boot even while disabled.

#include "wled.h"

class PresenceIndicator : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _pin[];

    // A level has to hold this long before it counts. The sensor's own output is clean;
    // this only stops a loose wire from flickering the marker.
    static constexpr uint32_t STABLE_MS = 100;
    // More raw level changes per second than this is not a presence output -- it looks
    // like the sensor's serial TX line, which idles high with data bursts.
    static constexpr uint16_t SERIAL_LIKE_EDGES = 5;
    // One-third white, scaled further by WLED brightness. The board runs off USB with a
    // 450 mA limit: three rows of full white would cost ~130 mA by WLED's estimate and make
    // the limiter dim the whole display whenever someone is present. At 1/3 the three rows
    // cost what one full-white row did (~40 mA), and each LED gives off about as much light
    // as a single-colour digit pixel.
    static constexpr uint32_t MARKER_COLOR = 0x555555;

    bool     enabled  = true;
    int8_t   pin      = 27;
    bool     pinOk    = false;
    bool     initDone = false;

    bool     present   = false;  // debounced state
    uint32_t changedAt = 0;      // millis() when `present` last changed
    bool     rawLast   = false;
    uint32_t rawSince  = 0;      // millis() when the raw level last changed

    uint16_t edgeCount       = 0;  // raw level changes in the current 1 s window
    uint16_t edgesPerSec     = 0;
    uint32_t edgeWindowStart = 0;

    void attachPin() {
      pinOk   = false;
      present = false;
      if (!enabled || pin < 0) return;
      if (!PinManager::allocatePin(pin, false, PinOwner::UM_Unspecified)) {
        DEBUG_PRINTF_P(PSTR("Presence: GPIO%d is already in use\n"), pin);
        return;
      }
      pinMode(pin, INPUT_PULLDOWN);  // a disconnected wire reads "nobody", not random noise
      pinOk     = true;
      rawLast   = digitalRead(pin);
      rawSince  = edgeWindowStart = changedAt = millis();
    }

    void detachPin() {
      if (pinOk) PinManager::deallocatePin(pin, PinOwner::UM_Unspecified);
      pinOk   = false;
      present = false;
    }

  public:
    void setup() override {
      attachPin();
      initDone = true;
    }

    void loop() override {
      if (!pinOk) return;
      const uint32_t now = millis();

      const bool raw = digitalRead(pin);
      if (raw != rawLast) {
        rawLast  = raw;
        rawSince = now;
        edgeCount++;
      }
      if (now - edgeWindowStart >= 1000) {
        edgesPerSec     = edgeCount;
        edgeCount       = 0;
        edgeWindowStart = now;
      }

      if (raw != present && now - rawSince >= STABLE_MS) {
        present   = raw;
        changedAt = now;
        strip.trigger();  // redraw now, even if the current effect is static
      }
    }

    void handleOverlayDraw() override {
      if (!pinOk || !present || !strip.isMatrix) return;
      // bottom row of each physical panel, in logical (layout) coordinates
      for (const auto &p : strip.panel) {
        const unsigned y = p.yOffset + p.height - 1;
        for (unsigned x = p.xOffset; x < unsigned(p.xOffset + p.width); x++)
          strip.setPixelColorXY(x, y, MARKER_COLOR);
      }
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));

      if (!enabled) { info.add(F("disabled")); return; }
      if (!pinOk)   { info.add(F("GPIO not available")); return; }

      String s = present ? F("detected") : F("none");
      s += F(" for ");
      s += (millis() - changedAt) / 1000;
      s += F(" s");
      if (edgesPerSec > SERIAL_LIKE_EDGES) s += F(" (signal toggles fast: TX wired instead of OUT?)");
      info.add(s);
    }

    // {"Presence":{"pin":27,"enabled":true}} in a JSON state command: apply and save.
    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;

      bool   newEnabled = enabled;
      int8_t newPin     = pin;
      getJsonValue(cmd[FPSTR(_enabled)], newEnabled);
      getJsonValue(cmd[FPSTR(_pin)], newPin);
      if (newEnabled == enabled && newPin == pin) return;

      detachPin();
      enabled = newEnabled;
      pin     = newPin;
      attachPin();
      strip.trigger();
      configNeedsWrite = true;  // persist to cfg.json
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_pin)]     = pin;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults

      bool   newEnabled = enabled;
      int8_t newPin     = pin;
      getJsonValue(top[FPSTR(_enabled)], newEnabled);
      getJsonValue(top[FPSTR(_pin)], newPin);

      if (initDone && (newEnabled != enabled || newPin != pin)) {
        detachPin();
        enabled = newEnabled;
        pin     = newPin;
        attachPin();
      } else {
        enabled = newEnabled;
        pin     = newPin;
      }
      return true;
    }
};

const char PresenceIndicator::_name[]    PROGMEM = "Presence";
const char PresenceIndicator::_enabled[] PROGMEM = "enabled";
const char PresenceIndicator::_pin[]     PROGMEM = "pin";

static PresenceIndicator presence_indicator;
REGISTER_USERMOD(presence_indicator);
