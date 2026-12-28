// Auto return
//
// Brings the panels back to the clock loop -- preset 10 "Auto": date -> time -> weather ->
// animation -> greeting -- after someone has left it from the app:
//   - automatically, 10 minutes after the last change made away from the loop. Every
//     change restarts the wait, so someone still trying effects isn't interrupted;
//   - at once, on a short press of the button on GPIO12, which also ends night mode.
//
// Night mode: holding the button for 1 s dims everything to `night-bri` (default 40, about
// a sixth of the light at the loop's 90 -- WLED brightness is gamma-corrected). Every page
// of the loop sets its own brightness, so instead of setting it once the mod puts the
// night brightness back on every state change (in onStateChange, which WLED calls before it
// applies the brightness, so no bright frame slips through). It lasts until the next short
// press, or a reboot. Switching off and on from the app keeps it.
//
// Dimmed hours: from dim-from to dim-to o'clock local time (22 to 7), nothing is shown
// brighter than `night-bri`. The hours are compared with the clock all the time instead of
// acting once at 22:00, so a reboot in the night comes back dimmed as soon as the time is
// known. Only the brightness is touched: the loop goes on, "off" stays off, and at 7:00 the
// brightness from before comes back. A short press or {"night":false} ends night mode but
// not these hours. Exception: while preset full-preset (18, the new_year usermod's
// countdown and midnight fireworks) is up, its own brightness is kept.
//
// "Away" means the Auto playlist isn't running: an effect or another preset was picked
// (picking an effect stops a playlist in WLED). The timer holds while the panels are
// switched off -- off stays off, and switching back on starts the 10 minutes -- and while
// a realtime stream (DDP, E1.31, ...) drives them.
//
// The button is read here rather than set up as a WLED button, on purpose. WLED hard-wires
// its button #0: hold 5 s opens the WiFi AP, hold 10 s *erases all settings*. GPIO12 once
// sat in that slot, and a long press factory-reset the board. Here a press of any length
// is safe. Leave GPIO12 out of LED Preferences -> Buttons; if a WLED button takes the pin,
// the Info page says "GPIO12 taken by: Button".
//
// Wiring: GPIO12 -> button -> GND, internal pull-up. GPIO12 is a strapping pin (MTDI: high
// at reset selects 1.8 V flash and the board won't boot), so never wire it to 3.3 V. The
// pull-up is only switched on after boot, and a reset puts the pin back to its pull-down.
//
// ESP32-C3 build: GPIO12 is one of the C3's flash pins, so the build sets
// AUTO_RETURN_PIN=-1 (no button) and AUTO_RETURN_NIGHT_BRI=2 (the pages run at 8 there).
// Wire a button to a free pin (GPIO3 suits: pin -> button -> GND) and set the pin below.
//
// Settings (Config -> Usermods -> AutoReturn): enabled, preset, minutes, pin (-1 = no
// button), night-bri, dim-on, dim-from, dim-to, full-preset (0 = no exception). Status, night mode, and the presses seen, on the Info page.
// JSON state:
//   {"AutoReturn":{"pin":12}}      move the button (-1 = none); saved
//   {"AutoReturn":{"night":true}}  night mode on / off, as a long / short press would
//   {"AutoReturn":{"test-s":30}}   return after 30 s instead of the minutes (0 = off); for
//                                  testing, not saved, cleared on reboot
//   {"AutoReturn":{"test-hour":12}} pretend it's this hour for the dimming (-1 = the real
//                                  one); for testing, not saved, cleared on reboot

#include "wled.h"

#ifndef AUTO_RETURN_PIN
  #define AUTO_RETURN_PIN 12
#endif
#ifndef AUTO_RETURN_NIGHT_BRI
  #define AUTO_RETURN_NIGHT_BRI 40
#endif

class AutoReturn : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];
    static const char _minutes[];
    static const char _pin[];
    static const char _nightBri[];
    static const char _dimOn[];
    static const char _dimFrom[];
    static const char _dimTo[];
    static const char _fullPreset[];

    static constexpr uint32_t DEBOUNCE_MS = 50;    // a level must hold this long to count
    static constexpr uint32_t LONG_MS     = 1000;  // held this long: night mode instead

    bool     enabled  = true;
    uint8_t  preset   = 10;   // the loop: the "Auto" playlist
    uint16_t minutes  = 10;
    int8_t   pin      = AUTO_RETURN_PIN;
    uint8_t  nightBri = AUTO_RETURN_NIGHT_BRI;
    bool     dimOn    = true;   // dimmed hours
    uint8_t  dimFrom  = 22;
    uint8_t  dimTo    = 7;
    uint8_t  fullPreset = 18;   // never dimmed by the hours: the New Year show
    int8_t   testHour = -1;
    uint8_t  dayBri   = 0;      // brightness before the hours dimmed it; 0 = not dimmed
    uint32_t lastDimCheck = 0;
    bool     night    = false;
    bool     pinOk    = false;
    bool     initDone = false;

    bool     rawLast  = HIGH;   // button: released = HIGH (pull-up)
    uint32_t rawSince = 0;
    bool     pressed  = false;  // debounced
    uint32_t pressedAt = 0;
    bool     longDone = false;  // this press already acted as a long press
    uint16_t presses  = 0;      // short
    uint16_t holds    = 0;      // long: night mode

    uint32_t lastChange = 0;  // millis() of the last state change (or of holding the timer)
    uint16_t testS      = 0;  // test override of the wait, in seconds
    uint16_t returns    = 0;  // automatic returns since boot

    uint32_t waitMs() const { return testS ? testS * 1000UL : minutes * 60000UL; }
    bool inLoop() const     { return currentPlaylist == preset; }
    bool holding() const    { return inLoop() || bri == 0 || realtimeMode != REALTIME_MODE_INACTIVE; }

    bool dimHours() const {
      if (!enabled || !dimOn || dimFrom == dimTo) return false;
      int h = testHour;
      if (h < 0) {
        if (toki.getTimeSource() <= TOKI_TS_BAD) return false;  // time not known yet
        h = hour(localTime);
      }
      return dimFrom < dimTo ? (h >= dimFrom && h < dimTo) : (h >= dimFrom || h < dimTo);
    }

    // Bring `bri` in line with the dimmed hours; true if it changed. Night mode goes first.
    // briLast goes along: WLED stores it just before onStateChange, and it's what the app
    // shows and what switching back on restores.
    bool fitBriToHours() {
      if (night) return false;
      if (dimHours() && !(fullPreset && currentPreset == fullPreset)) {
        if (bri <= nightBri) return false;  // off, or dim enough already
        dayBri = bri;
        bri    = briLast = nightBri;
        return true;
      }
      if (!dayBri) return false;
      const uint8_t back = dayBri;
      dayBri = 0;
      if (bri == 0 && briLast == nightBri) briLast = back;  // off: for when it's switched on
      if (bri != nightBri) return false;                    // changed meanwhile: leave it
      bri = briLast = back;
      return true;
    }

    void goBack() {
      night = false;                                 // the loop's pages bring their brightness back
      applyPreset(preset, CALL_MODE_BUTTON_PRESET);  // applied from WLED's own loop, shortly
      lastChange = millis();
    }

    void nightMode() {
      night = true;
      bri   = nightBri;  // also switches the panels on if they were off
      stateUpdated(CALL_MODE_BUTTON);
    }

    void attachPin() {
      pinOk = false;
      if (!enabled || pin < 0) return;
      if (!PinManager::allocatePin(pin, false, PinOwner::UM_Unspecified)) return;
      pinMode(pin, INPUT_PULLUP);
      pinOk    = true;
      rawLast  = digitalRead(pin);
      pressed  = rawLast == LOW;  // held at boot: not a press...
      longDone = pressed;         // ...short or long
      rawSince = millis();
    }

    void detachPin() {
      if (pinOk) PinManager::deallocatePin(pin, PinOwner::UM_Unspecified);
      pinOk = false;
    }

  public:
    void setup() override {
      attachPin();
      lastChange = millis();
      initDone   = true;
    }

    void loop() override {
      if (!enabled) return;
      const uint32_t now = millis();

      if (now - lastDimCheck >= 250) {
        lastDimCheck = now;
        if (fitBriToHours()) {
          const uint32_t keep = lastChange;    // the clock's doing, not someone's:
          stateUpdated(CALL_MODE_NO_NOTIFY);   // don't restart the wait
          lastChange = keep;
        }
      }
      if (!preset) return;

      if (pinOk) {
        const bool raw = digitalRead(pin);
        if (raw != rawLast) {
          rawLast  = raw;
          rawSince = now;
        } else if (now - rawSince >= DEBOUNCE_MS && (raw == LOW) != pressed) {
          pressed = raw == LOW;
          if (pressed) {
            pressedAt = now;
            longDone  = false;
          } else if (!longDone) {  // released before LONG_MS: a short press
            presses++;
            goBack();
          }
        }
        if (pressed && !longDone && now - pressedAt >= LONG_MS) {  // act while still held
          longDone = true;
          holds++;
          nightMode();
        }
      }

      if (holding()) {
        lastChange = now;
      } else if (now - lastChange >= waitMs()) {
        returns++;
        applyPreset(preset);  // applied from WLED's own loop, shortly
        lastChange = now;
      }
    }

    // Any change to the state -- from the app, a preset, the playlist -- restarts the wait.
    // In night mode, it also gets the night brightness back (but leaves "off" alone), and
    // in the dimmed hours it's capped.
    void onStateChange(uint8_t mode) override {
      lastChange = millis();
      if (night && bri && bri != nightBri) bri = nightBri;
      fitBriToHours();
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }

      String s;
      if (night) { s = F("night mode (bri "); s += nightBri; s += F("), "); }
      else if (dimHours()) {
        s += dayBri ? F("dimmed") : F("dimmed hours");
        s += F(" until "); s += dimTo; s += F(":00, ");
      }
      if (inLoop())                                     s += F("in the loop");
      else if (bri == 0)                                s += F("off: waits until switched on");
      else if (realtimeMode != REALTIME_MODE_INACTIVE)  s += F("realtime stream: waits");
      else {
        const uint32_t idle = millis() - lastChange;
        const uint32_t left = idle < waitMs() ? waitMs() - idle : 0;
        s += F("back to the loop in ");
        if (left >= 60000) { s += (left + 59999) / 60000; s += F(" min"); }
        else               { s += (left + 999) / 1000;    s += F(" s"); }
      }
      if (testS)   { s += F(" (test: "); s += testS; s += F(" s)"); }
      if (returns) { s += F(", returned "); s += returns; s += F("x"); }
      info.add(s);

      JsonArray btn = user.createNestedArray(F("Loop button"));
      if (pin < 0) btn.add(F("none"));
      else {
        String b = F("GPIO");
        b += pin;
        if (!pinOk) { b += F(" taken by: "); b += PinManager::getPinOwnerName(pin); }
        else {
          b += F(", short "); b += presses; b += F("x, long (night) "); b += holds; b += F("x");
          if (pressed) b += F(" (held now)");
        }
        btn.add(b);
      }
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull()) return;
      if (!cmd["night"].isNull()) {
        if (cmd["night"].as<bool>()) nightMode();
        else                         goBack();
      }
      if (!cmd["test-s"].isNull()) {
        testS      = cmd["test-s"];
        lastChange = millis();
      }
      if (!cmd["test-hour"].isNull()) testHour = constrain(cmd["test-hour"].as<int>(), -1, 23);
      int8_t newPin = pin;
      if (getJsonValue(cmd[FPSTR(_pin)], newPin) && newPin != pin) {
        detachPin();
        pin = newPin;
        attachPin();
        configNeedsWrite = true;  // persist to cfg.json
      }
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_preset)]  = preset;
      top[FPSTR(_minutes)] = minutes;
      top[FPSTR(_pin)]      = pin;
      top[FPSTR(_nightBri)] = nightBri;
      top[FPSTR(_dimOn)]      = dimOn;
      top[FPSTR(_dimFrom)]    = dimFrom;
      top[FPSTR(_dimTo)]      = dimTo;
      top[FPSTR(_fullPreset)] = fullPreset;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool   newEnabled = enabled;
      int8_t newPin     = pin;
      bool complete = getJsonValue(top[FPSTR(_enabled)], newEnabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      complete &= getJsonValue(top[FPSTR(_minutes)], minutes);
      complete &= getJsonValue(top[FPSTR(_pin)], newPin);
      complete &= getJsonValue(top[FPSTR(_nightBri)], nightBri);
      complete &= getJsonValue(top[FPSTR(_dimOn)], dimOn);
      complete &= getJsonValue(top[FPSTR(_dimFrom)], dimFrom);
      complete &= getJsonValue(top[FPSTR(_dimTo)], dimTo);
      complete &= getJsonValue(top[FPSTR(_fullPreset)], fullPreset);
      dimFrom %= 24;  // 24 = midnight
      dimTo   %= 24;
      if (nightBri < 1) nightBri = 1;
      if (minutes < 1) minutes = 1;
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

const char AutoReturn::_name[]    PROGMEM = "AutoReturn";
const char AutoReturn::_enabled[] PROGMEM = "enabled";
const char AutoReturn::_preset[]  PROGMEM = "preset";
const char AutoReturn::_minutes[] PROGMEM = "minutes";
const char AutoReturn::_pin[]     PROGMEM = "pin";
const char AutoReturn::_nightBri[] PROGMEM = "night-bri";
const char AutoReturn::_dimOn[]      PROGMEM = "dim-on";
const char AutoReturn::_dimFrom[]    PROGMEM = "dim-from";
const char AutoReturn::_dimTo[]      PROGMEM = "dim-to";
const char AutoReturn::_fullPreset[] PROGMEM = "full-preset";

static AutoReturn auto_return;
REGISTER_USERMOD(auto_return);
