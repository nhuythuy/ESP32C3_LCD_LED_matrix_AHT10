// Presence indicator
//
// Reads the OUT pin of a presence sensor and lights the matrix's four corner LEDs green
// while somebody is detected, and for HOLD (30 s) after: two on the leftmost panel, two on
// the rightmost. Either sensor works, with no setting:
//   - a radar (Hi-Link LD2410 / LD2412 family): OUT is driven HIGH, 3.3 V, while anyone is
//     there, even sitting still, and ~5 s after they leave (the radar's own default);
//   - an SR602 PIR: OUT is driven HIGH, 3.3 V, for 2.5 s after the last movement.
// On one wire the two look the same, so the type isn't detected: the hold makes them behave
// alike instead. A PIR's output drops as soon as someone sits still; with the hold the
// corners stay lit as long as they move at least once every 30 s. On a radar the hold only
// delays the corners going out after someone leaves.
// Wire OUT straight to the GPIO, no divider: on the classic-ESP32 build a divider left the
// high level below the input threshold and the marker flickered.
//
// The marker is an overlay drawn on top of whatever is playing -- the clock loop, an effect
// picked in the app -- so it never changes presets, playlists or brightness.
//
// Sensor or no sensor, the firmware is the same: every 10 ms the pin is read once with the
// internal pull-up and once with the pull-down. A sensor drives its output, so both reads
// agree; a pin with nothing on it follows the pull and they disagree. Only a pin that has
// read as driven for a whole second counts as a sensor, and only then does a high light the
// corners. So a board without the radar shows nothing, and a spike on its bare pin can't
// flash them either. A plain pull-down alone wouldn't be enough: a floating button input of
// this board family measured one phantom press in ~85 s, and on a bare pin the pull-down
// read is all that would separate "high" from "low".
//
// Status shows on the app's Info page as "Presence", and in /json/info under "u".
// Settings (Config -> Usermods): enabled, pin, hold (seconds, 0-3600). They can also be
// changed through the JSON state API -- {"Presence":{"pin":4}}, {"Presence":{"hold":10}} --
// which works over USB serial too, and are saved.
// {"Presence":{"test":true}} lights the corners without a sensor (not saved; false ends it).
//
// Default pin GPIO4 (PRESENCE_PIN): free on the C3 board and not a strapping pin.

#include "wled.h"
#include "presence_data.h"
#include <driver/gpio.h>

#ifndef PRESENCE_PIN
  #define PRESENCE_PIN 4
#endif
#ifndef PRESENCE_HOLD_S
  #define PRESENCE_HOLD_S 30
#endif

class PresenceIndicator : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _pin[];
    static const char _hold[];

    enum class Level : uint8_t { Low, High, Floating };

    static constexpr uint32_t SAMPLE_MS = 10;  // probe this often
    static constexpr uint32_t PROBE_US  = 20;  // settle time after switching the pull (a
                                               // loose wire charges in ~1-2 us at ~45k)
    // A level has to hold this long before it counts. The sensor's own output is clean;
    // this only stops a loose wire from flickering the marker.
    static constexpr uint32_t STABLE_MS = 100;
    // A pin counts as having a sensor once one driven level has held this long, and loses it
    // once it has floated this long. A radar holds its output for seconds, so this is reached
    // within a second of power-up; a bare pin never gets there.
    static constexpr uint32_t SENSOR_MS = 1000;
    // More level changes per second than this is not a presence output -- it looks like the
    // sensor's serial TX line, which idles high with data bursts.
    static constexpr uint16_t SERIAL_LIKE_EDGES = 5;
    // Green, scaled by WLED brightness like everything else. Four LEDs: no measurable load.
    static constexpr uint32_t DOT_COLOR = RGBW32(0, 255, 0, 0);
    static constexpr uint16_t HOLD_MAX_S = 3600;

    bool     enabled  = true;
    int8_t   pin      = PRESENCE_PIN;
    uint16_t holdS    = PRESENCE_HOLD_S;  // corners stay lit this long after the last detection
    bool     pinOk    = false;
    bool     initDone = false;
    bool     test     = false;  // corners on regardless of the sensor (not saved)

    bool     present    = false;  // debounced: the sensor says someone is there (only ever with `sensor`)
    uint32_t changedAt  = 0;      // millis() when `present` last changed
    bool     seen       = false;  // `present` has been true since the pin was attached
    uint32_t lastSeen   = 0;      // millis() when `present` was last true
    bool     lit        = false;  // the corners are on: `present`, or within the hold after it
    bool     sensor     = false;  // debounced: something drives the pin
    Level    lvlLast    = Level::Floating;
    uint32_t lvlSince   = 0;      // millis() when the probed level last changed
    uint32_t lastSample = 0;

    // Shared with mqtt_report (presence_data.h).
    um_data_t *umData  = nullptr;
    uint8_t    umState = PRESENCE_NO_SENSOR;

    uint16_t edgeCount       = 0;  // level changes in the current 1 s window
    uint16_t edgesPerSec     = 0;
    uint32_t edgeWindowStart = 0;

    // Reads the pin under the pull-up, then under the pull-down, where it is left to rest.
    // Only the pull is switched; the pin stays an input throughout.
    Level probe() const {
      const gpio_num_t g = gpio_num_t(pin);
      gpio_set_pull_mode(g, GPIO_PULLUP_ONLY);
      delayMicroseconds(PROBE_US);
      const bool up = gpio_get_level(g);
      gpio_set_pull_mode(g, GPIO_PULLDOWN_ONLY);
      delayMicroseconds(PROBE_US);
      const bool down = gpio_get_level(g);
      if (up && down)   return Level::High;
      if (!up && !down) return Level::Low;
      return Level::Floating;  // followed the pull: nothing drives it
    }

    void attachPin() {
      pinOk   = false;
      present = sensor = seen = lit = false;
      if (!enabled || pin < 0) return;
      if (!PinManager::allocatePin(pin, false, PinOwner::UM_Unspecified)) {
        DEBUG_PRINTF_P(PSTR("Presence: GPIO%d is already in use\n"), pin);
        return;
      }
      pinMode(pin, INPUT_PULLDOWN);  // an input from here on; probe() only switches the pull
      pinOk    = true;
      lvlLast  = probe();
      lvlSince = edgeWindowStart = changedAt = lastSample = millis();
    }

    void detachPin() {
      if (pinOk) {
        pinMode(pin, INPUT);
        PinManager::deallocatePin(pin, PinOwner::UM_Unspecified);
      }
      pinOk   = false;
      present = sensor = seen = lit = false;
    }

  public:
    void setup() override {
      umData = new um_data_t;
      umData->u_size = PRESENCE_UM_SIZE;
      umData->u_type = new um_types_t[PRESENCE_UM_SIZE]{UMT_BYTE};
      umData->u_data = new void *[PRESENCE_UM_SIZE]{&umState};
      attachPin();
      initDone = true;
    }

    uint16_t getId() override { return USERMOD_ID_PRESENCE; }

    bool getUMData(um_data_t **data) override {
      if (!data || !umData) return false;
      umState = !sensor ? PRESENCE_NO_SENSOR : lit ? PRESENCE_SOMEONE : PRESENCE_NOBODY;
      *data   = umData;
      return true;
    }

    void loop() override {
      if (!pinOk) return;
      const uint32_t now = millis();
      if (now - lastSample < SAMPLE_MS) return;
      lastSample = now;

      const Level lvl = probe();
      if (lvl != lvlLast) {
        if ((lvl == Level::High) != (lvlLast == Level::High)) edgeCount++;
        lvlLast  = lvl;
        lvlSince = now;
      }
      if (now - edgeWindowStart >= 1000) {
        edgesPerSec     = edgeCount;
        edgeCount       = 0;
        edgeWindowStart = now;
      }

      const bool driven = lvl != Level::Floating;
      if (driven != sensor && now - lvlSince >= SENSOR_MS) sensor = driven;

      bool want = present;  // kept until a level has held STABLE_MS
      if (!sensor) want = false;
      else if (now - lvlSince >= STABLE_MS) want = lvl == Level::High;
      if (want != present) {
        present   = want;
        changedAt = now;
      }
      if (present) {
        seen     = true;
        lastSeen = now;
      }

      const bool on = sensor && (present || (seen && now - lastSeen < uint32_t(holdS) * 1000));
      if (on != lit) {
        lit = on;
        strip.trigger();  // redraw now, even if the current effect is static
      }
    }

    void handleOverlayDraw() override {
      if (!(lit || test) || !strip.isMatrix) return;
      const unsigned r = Segment::maxWidth - 1, b = Segment::maxHeight - 1;
      strip.setPixelColorXY(0, 0, DOT_COLOR);
      strip.setPixelColorXY(0, b, DOT_COLOR);
      strip.setPixelColorXY(r, 0, DOT_COLOR);
      strip.setPixelColorXY(r, b, DOT_COLOR);
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));

      // This runs in the web server's task, so loop() may move changedAt meanwhile: read it
      // before the clock, or a change in between makes the age wrap to ~4 million seconds.
      const uint32_t since  = changedAt;
      const uint32_t seenAt = lastSeen;
      const uint32_t now    = millis();
      const uint32_t age    = now - since;
      const uint32_t gone   = now - seenAt;
      const uint32_t holdMs = uint32_t(holdS) * 1000;

      String s;
      if (!enabled)    s = F("disabled");
      else if (!pinOk) { s = F("GPIO"); s += int(pin); s += F(" not available"); }
      else if (sensor) {
        s  = present ? F("detected") : F("nobody");
        s += F(" for ");
        s += age / 1000;
        s += F(" s");
        if (!present && lit && gone < holdMs) {
          s += F(", corners on "); s += (holdMs - gone + 999) / 1000; s += F(" s more");
        }
        if (edgesPerSec > SERIAL_LIKE_EDGES) s += F(" (signal toggles fast: TX wired instead of OUT?)");
      } else {
        s = F("no sensor on GPIO"); s += int(pin);
      }
      if (test) s += F(" | test: corners on");
      info.add(s);
    }

    // {"Presence":{"pin":4,"enabled":true,"hold":30}} in a JSON state command: apply and save.
    // {"Presence":{"test":true}}: corners on without a sensor, not saved.
    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;

      if (!cmd["test"].isNull()) {
        test = cmd["test"];
        strip.trigger();
      }
      if (!cmd[FPSTR(_hold)].isNull()) {
        const uint16_t h = constrain(cmd[FPSTR(_hold)].as<int>(), 0, int(HOLD_MAX_S));
        if (h != holdS) {
          holdS = h;  // loop() applies it at the next probe
          configNeedsWrite = true;
        }
      }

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
      top[FPSTR(_hold)]    = holdS;
    }

    void appendConfigData(Print& settingsScript) override {
      settingsScript.print(F("addInfo('Presence:hold',1,'s the corners stay on after the last detection');"));
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults

      bool   newEnabled = enabled;
      int8_t newPin     = pin;
      bool complete = getJsonValue(top[FPSTR(_enabled)], newEnabled);
      complete &= getJsonValue(top[FPSTR(_pin)], newPin);
      int h = holdS;
      complete &= getJsonValue(top[FPSTR(_hold)], h);  // missing (older cfg.json): saved with the default
      holdS = constrain(h, 0, int(HOLD_MAX_S));

      if (initDone && (newEnabled != enabled || newPin != pin)) {
        detachPin();
        enabled = newEnabled;
        pin     = newPin;
        attachPin();
      } else {
        enabled = newEnabled;
        pin     = newPin;
      }
      return complete;
    }
};

const char PresenceIndicator::_name[]    PROGMEM = "Presence";
const char PresenceIndicator::_enabled[] PROGMEM = "enabled";
const char PresenceIndicator::_pin[]     PROGMEM = "pin";
const char PresenceIndicator::_hold[]    PROGMEM = "hold";

static PresenceIndicator presence_indicator;
REGISTER_USERMOD(presence_indicator);
