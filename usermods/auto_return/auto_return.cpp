// Auto return
//
// Brings the panels back to the clock loop -- preset 10 "Auto": date -> time -> animation
// -> greeting -- 10 minutes after someone left it from the app. Every change restarts the
// wait, so someone still trying effects isn't interrupted.
//
// "Away" means the Auto playlist isn't running: an effect or another preset was picked
// (picking an effect stops a playlist in WLED). The timer holds while the panels are
// switched off -- off stays off, and switching back on starts the 10 minutes -- and while
// a realtime stream (DDP, E1.31, ...) drives them.
//
// The button that returns to the loop *at once* is not handled here: it is WLED's own
// button #1 on GPIO12 (LED Preferences), with its short / long / double press set to the
// "Auto" preset (Time & Macros). Without those presets a short press on button #1 picks the
// next effect instead, which leaves the loop.
//
// Settings (Config -> Usermods -> AutoReturn): enabled, preset, minutes. Status on the
// Info page. JSON state, for testing (not saved, cleared on reboot):
//   {"AutoReturn":{"test-s":30}}   return after 30 s instead of the minutes (0 = off)

#include "wled.h"

class AutoReturn : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _preset[];
    static const char _minutes[];

    bool     enabled = true;
    uint8_t  preset  = 10;   // the loop: the "Auto" playlist
    uint16_t minutes = 10;

    uint32_t lastChange = 0;  // millis() of the last state change (or of holding the timer)
    uint16_t testS      = 0;  // test override of the wait, in seconds
    uint16_t returns    = 0;  // automatic returns since boot

    uint32_t waitMs() const { return testS ? testS * 1000UL : minutes * 60000UL; }
    bool inLoop() const     { return currentPlaylist == preset; }
    bool holding() const    { return inLoop() || bri == 0 || realtimeMode != REALTIME_MODE_INACTIVE; }

  public:
    void setup() override { lastChange = millis(); }

    void loop() override {
      if (!enabled || !preset) return;
      const uint32_t now = millis();
      if (holding()) {
        lastChange = now;
      } else if (now - lastChange >= waitMs()) {
        returns++;
        applyPreset(preset);  // applied from WLED's own loop, shortly
        lastChange = now;
      }
    }

    // Any change to the state -- from the app, a preset, the playlist -- restarts the wait.
    void onStateChange(uint8_t mode) override { lastChange = millis(); }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled) { info.add(F("disabled")); return; }

      String s;
      if (inLoop())                                     s = F("in the loop");
      else if (bri == 0)                                s = F("off: waits until switched on");
      else if (realtimeMode != REALTIME_MODE_INACTIVE)  s = F("realtime stream: waits");
      else {
        const uint32_t idle = millis() - lastChange;
        const uint32_t left = idle < waitMs() ? waitMs() - idle : 0;
        s = F("back to the loop in ");
        if (left >= 60000) { s += (left + 59999) / 60000; s += F(" min"); }
        else               { s += (left + 999) / 1000;    s += F(" s"); }
      }
      if (testS)   { s += F(" (test: "); s += testS; s += F(" s)"); }
      if (returns) { s += F(", returned "); s += returns; s += F("x"); }
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (cmd.isNull() || cmd["test-s"].isNull()) return;
      testS      = cmd["test-s"];
      lastChange = millis();
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)] = enabled;
      top[FPSTR(_preset)]  = preset;
      top[FPSTR(_minutes)] = minutes;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_preset)], preset);
      complete &= getJsonValue(top[FPSTR(_minutes)], minutes);
      if (minutes < 1) minutes = 1;
      return complete;
    }
};

const char AutoReturn::_name[]    PROGMEM = "AutoReturn";
const char AutoReturn::_enabled[] PROGMEM = "enabled";
const char AutoReturn::_preset[]  PROGMEM = "preset";
const char AutoReturn::_minutes[] PROGMEM = "minutes";

static AutoReturn auto_return;
REGISTER_USERMOD(auto_return);
