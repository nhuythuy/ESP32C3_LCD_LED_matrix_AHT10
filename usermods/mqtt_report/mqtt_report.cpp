// MQTT report
//
// Sends the node's readings to an MQTT broker over TLS (HiveMQ Cloud, port 8883). WLED's own
// MQTT client has no TLS, and the ESP-IDF this WLED builds on has TLS compiled out of its
// mbedTLS (CONFIG_MBEDTLS_TLS_DISABLED), so this brings BearSSL (library ESP_SSLClient) and
// a small MQTT client (library MQTT). Both block while they work, so they live in a task of
// their own: loop() only decides what to send when, and hands it over.
//
// Topics, with the board's full MAC address (lower case, no colons) as its fixed ID:
//   nodes/<mac>/data     the readings, retained, QoS 1:
//     {"ts":"2026-12-29T09:15:00.000Z",
//      "fs":{"temperature":17.9,"humidity":51,"human_detected":0},
//      "node":{"ssid":"...","bssid":"...","ip":"...","rssi":-62}}
//   nodes/<mac>/status   "online" / "offline", retained; the broker itself sends "offline"
//                        when the board goes silent.
//
// - ts is UTC. ts and fs are the envelope of the sibling nodes (ESP32C3_OLED_Demo, ...).
//   Whatever isn't known is null: ts before the clock is set, a field without its sensor.
// - human_detected follows the green corners: 1 until 30 s (Presence hold) after the last
//   detection.
// - Sent every interval-s seconds (300), and at once when human_detected changes.
// - "node" says where the board is. It's sent once: with the first report after a start, and
//   again only after the access point (ssid, bssid) or the IP address changed. It's repeated
//   until the broker has confirmed it.
//
// Broker and login: mqtt_secrets.h in this folder (git-ignored, see mqtt_secrets.example.h).
// The broker's certificate is checked against isrg_root_x1.h, its dates too, so nothing
// connects before the clock is set.
//
// Settings -> Usermods -> MqttReport: enabled, interval-s. Status on the Info page.
// JSON state: {"MqttReport":{"send":true}}   report now

#include "wled.h"
#include <WiFiClient.h>
#include <ESP_SSLClient.h>
#include <MQTT.h>
#include "isrg_root_x1.h"
#include "../indoor_page/indoor_data.h"
#include "../presence_indicator/presence_data.h"

#if __has_include("mqtt_secrets.h")
  #include "mqtt_secrets.h"
#else
  static const char *MQTT_HOST = "";
  static const char *MQTT_USER = "";
  static const char *MQTT_PASS = "";
#endif

namespace {
constexpr int      BROKER_PORT   = 8883;
constexpr uint32_t SETTLE_MS     = 15000;  // after a start, wait this long for the sensors
constexpr uint32_t MIN_GAP_MS    = 1000;   // between two reports
constexpr uint32_t RETRY_MS      = 30000;  // between two attempts to connect
constexpr uint32_t MIN_HEAP      = 60000;  // TLS takes ~20 KB of it; WLED needs the rest
constexpr int      KEEPALIVE_S   = 60;
constexpr int      REPLY_MS      = 10000;  // the broker's time to answer
// One TLS record has to fit: the broker's largest is its certificate chain, 4.1 KB, and it
// doesn't negotiate smaller ones.
constexpr int      TLS_RX = 8192, TLS_TX = 1024;
constexpr uint32_t TASK_STACK    = 10240;  // BearSSL needs ~6 KB of stack
constexpr uint16_t INTERVAL_MIN  = 10, INTERVAL_MAX = 3600;
constexpr uint8_t  HUMAN_UNKNOWN = 255;    // nothing reported yet
}  // namespace

class MqttReport : public Usermod {
  private:
    static const char _name[];
    static const char _enabled[];
    static const char _interval[];

    bool     enabled   = true;
    uint16_t intervalS = 300;

    TaskHandle_t task = nullptr;
    char clientId[24]    = "";
    char dataTopic[32]   = "";
    char statusTopic[32] = "";

    // Handover of one report: loop() fills it and sets Ready; the task sends it and sets Done
    // or Failed; loop() looks at the result and frees it. Each side writes only in its turn.
    enum Slot : uint8_t { Free, Ready, Done, Failed };
    volatile uint8_t slot = Free;
    char     payload[448];
    uint8_t  slotHuman = HUMAN_UNKNOWN;
    String   slotPlace;                 // ssid|bssid|ip in this report, "" = without

    // Written by the task.
    volatile bool     connected = false;
    volatile bool     cameUp    = false;  // connected since loop() last looked
    volatile int      errTls    = 0;      // BearSSL's error at the last attempt, 0 = none
    volatile int      errMqtt   = 0;      // the MQTT client's, 0 = none
    volatile int      errLogin  = 0;      // the broker's refusal, 0 = none
    volatile uint32_t stackLeft = 0;

    uint32_t lastSend  = 0;     // millis() of the last report handed over
    uint32_t sent      = 0;     // confirmed by the broker
    uint32_t failed    = 0;
    uint8_t  lastHuman = HUMAN_UNKNOWN;
    bool     sendNow   = false;
    uint32_t lastPlaceCheck = 0;
    String   placeSent;         // ssid|bssid|ip the broker has confirmed

    static void taskMain(void *arg) { static_cast<MqttReport *>(arg)->run(); }

    // The task: keeps the connection up and sends what loop() hands over.
    void run() {
      WiFiClient    tcp;
      ESP_SSLClient tls;
      MQTTClient    mqtt(64, 640);
      tls.setClient(&tcp);
      tls.setCACert(ISRG_ROOT_X1);
      tls.setBufferSizes(TLS_RX, TLS_TX);
      tls.setSSLVersion(BR_TLS12, BR_TLS12);
      mqtt.begin(MQTT_HOST, BROKER_PORT, tls);
      mqtt.setOptions(KEEPALIVE_S, true, REPLY_MS);
      mqtt.setWill(statusTopic, "offline", true, 1);
      uint32_t lastTry = 0;
      for (;;) {
        vTaskDelay(pdMS_TO_TICKS(50));
        if (mqtt.connected() && enabled && WLED_CONNECTED) {
          mqtt.loop();
          if (slot == Ready) {
            const bool ok = mqtt.publish(dataTopic, payload, strlen(payload), true, 1);  // waits for the broker
            if (!ok) errMqtt = mqtt.lastError();
            slot = ok ? Done : Failed;
          }
          continue;
        }
        if (connected) {
          connected = false;
          errMqtt   = mqtt.lastError();
          // A clean goodbye keeps the broker from sending "offline", so say it here.
          if (!enabled && mqtt.connected()) {
            mqtt.publish(statusTopic, "offline", true, 1);
            mqtt.disconnect();
          }
          tls.stop();
        }
        if (slot == Ready) slot = Failed;
        if (!enabled || !WLED_CONNECTED || !timeKnown()) continue;
        if (lastTry && millis() - lastTry < RETRY_MS) continue;
        if (ESP.getFreeHeap() < MIN_HEAP) continue;
        lastTry = millis();
        if (!lastTry) lastTry = 1;
        tls.setX509Time(toki.getTime().sec);
        const bool ok = mqtt.connect(clientId, MQTT_USER, MQTT_PASS);
        stackLeft = uxTaskGetStackHighWaterMark(nullptr);
        if (!ok) {
          errTls   = tls.getLastSSLError();
          errMqtt  = mqtt.lastError();
          errLogin = mqtt.lastError() == LWMQTT_CONNECTION_DENIED ? mqtt.returnCode() : 0;
          tls.stop();
          continue;
        }
        errTls = errMqtt = errLogin = 0;
        mqtt.publish(statusTopic, "online", true, 1);
        cameUp = connected = true;
      }
    }

    void start() {
      snprintf(clientId, sizeof(clientId), "node-%s", escapedMac.c_str());
      snprintf(dataTopic, sizeof(dataTopic), "nodes/%s/data", escapedMac.c_str());
      snprintf(statusTopic, sizeof(statusTopic), "nodes/%s/status", escapedMac.c_str());
      // Priority 1, as WLED's loop: the TLS handshake shares the CPU with the panels.
      if (xTaskCreate(taskMain, "mqtt_report", TASK_STACK, this, 1, &task) != pdPASS) task = nullptr;
    }

    static const __FlashStringHelper *restartReason() {
      switch (esp_reset_reason()) {
        case ESP_RST_POWERON:  return F("power on");
        case ESP_RST_SW:       return F("software");
        case ESP_RST_PANIC:    return F("crash");
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:      return F("watchdog");
        case ESP_RST_BROWNOUT: return F("supply voltage dropped");
        default:               return F("reset");
      }
    }

    static bool timeKnown() { return toki.getTimeSource() > TOKI_TS_BAD; }

    static uint8_t human() {
      um_data_t *d = nullptr;
      if (!UsermodManager::getUMData(&d, USERMOD_ID_PRESENCE) || !d) return PRESENCE_NO_SENSOR;
      return *static_cast<uint8_t *>(d->u_data[PRESENCE_UM_STATE]);
    }

    static bool indoor(float &temp, float &hum) {
      um_data_t *d = nullptr;
      if (!UsermodManager::getUMData(&d, USERMOD_ID_INDOOR) || !d) return false;
      temp = *static_cast<float *>(d->u_data[INDOOR_UM_TEMP]);
      hum  = *static_cast<float *>(d->u_data[INDOOR_UM_HUM]);
      return *static_cast<uint8_t *>(d->u_data[INDOOR_UM_VALID]);
    }

    static String place() {
      return WiFi.SSID() + '|' + WiFi.BSSIDstr() + '|' + WiFi.localIP().toString();
    }

    void report() {
      lastSend = millis();
      sendNow  = false;
      StaticJsonDocument<768> doc;
      if (timeKnown()) {
        const Toki::Time t = toki.getTime();
        const time_t s = t.sec;
        char ts[32];
        snprintf(ts, sizeof(ts), "%04d-%02d-%02dT%02d:%02d:%02d.%03uZ", year(s), month(s), day(s),
                 hour(s), minute(s), second(s), unsigned(t.ms));
        doc["ts"] = String(ts);
      } else doc["ts"] = nullptr;

      JsonObject fs = doc.createNestedObject("fs");
      float temp = 0, hum = 0;
      if (indoor(temp, hum)) {
        fs[F("temperature")] = serialized(String(temp, 1));
        fs[F("humidity")]    = int(lroundf(hum));
      } else {
        fs[F("temperature")] = nullptr;
        fs[F("humidity")]    = nullptr;
      }
      const uint8_t h = human();
      if (h == PRESENCE_NO_SENSOR) fs[F("human_detected")] = nullptr;
      else                         fs[F("human_detected")] = int(h == PRESENCE_SOMEONE);

      const String here = place();
      slotPlace = here != placeSent ? here : String();
      if (slotPlace.length()) {
        JsonObject node = doc.createNestedObject("node");
        node["ssid"]     = WiFi.SSID();
        node[F("bssid")] = WiFi.BSSIDstr();
        node["ip"]       = WiFi.localIP().toString();
        node[F("rssi")]  = WiFi.RSSI();
      }

      serializeJson(doc, payload, sizeof(payload));
      slotHuman = h;
      slot      = Ready;
    }

  public:
    void setup() override {}

    void loop() override {
      if (!task) {
        static uint32_t lastTry = 0;
        if (!enabled || !*MQTT_HOST || !WLED_CONNECTED) return;
        if (lastTry && millis() - lastTry < RETRY_MS) return;
        lastTry = millis();
        start();
        return;
      }
      if (slot == Ready) return;  // on its way
      if (slot == Done) {
        sent++;
        lastHuman = slotHuman;
        if (slotPlace.length()) placeSent = slotPlace;
        slot = Free;
      } else if (slot == Failed) {
        failed++;
        sendNow = true;  // a fresh one, once connected
        slot    = Free;
      }
      if (!enabled || !connected || !WLED_CONNECTED) return;
      if (cameUp) {
        cameUp  = false;
        sendNow = true;  // what changed while it was away
      }
      const uint32_t now = millis();
      if (lastSend && now - lastSend < MIN_GAP_MS) return;
      if (!sent && now < SETTLE_MS) {  // the first report: with every sensor in it, if possible
        float t, h;
        if (!indoor(t, h) || human() == PRESENCE_NO_SENSOR) return;
      }
      if (now - lastPlaceCheck >= 5000) {
        lastPlaceCheck = now;
        if (place() != placeSent) sendNow = true;
      }
      if (sendNow || human() != lastHuman || now - lastSend >= intervalS * 1000UL) report();
    }

    void addToJsonInfo(JsonObject& root) override {
      JsonObject user = root["u"];
      if (user.isNull()) user = root.createNestedObject("u");
      JsonArray info = user.createNestedArray(FPSTR(_name));
      if (!enabled)    { info.add(F("disabled")); return; }
      if (!*MQTT_HOST) { info.add(F("no broker: built without mqtt_secrets.h")); return; }
      String s = connected ? F("connected") : F("not connected");
      if (errLogin)     { s += F(", refused by the broker (code "); s += errLogin; s += ')'; }
      else if (errTls)  { s += F(", TLS error "); s += errTls; }
      else if (errMqtt) { s += F(", MQTT error "); s += errMqtt; }
      else if (!connected && !timeKnown()) s += F(", waiting for the time");
      if (sent || failed) {
        s += F(" | "); s += sent; s += F(" sent, "); s += failed; s += F(" failed, last ");
        s += (millis() - lastSend) / 1000; s += F(" s ago");
      }
      if (stackLeft) { s += F(" | stack left "); s += stackLeft; }
      if (dataTopic[0]) { s += F(" | "); s += dataTopic; }
      s += F(" | last restart: "); s += restartReason();
      info.add(s);
    }

    void readFromJsonState(JsonObject& root) override {
      JsonObject cmd = root[FPSTR(_name)];
      if (!cmd.isNull() && cmd["send"].as<bool>()) sendNow = true;
    }

    void addToConfig(JsonObject& root) override {
      JsonObject top = root.createNestedObject(FPSTR(_name));
      top[FPSTR(_enabled)]  = enabled;
      top[FPSTR(_interval)] = intervalS;
    }

    bool readFromConfig(JsonObject& root) override {
      JsonObject top = root[FPSTR(_name)];
      if (top.isNull()) return false;  // not in cfg.json yet: WLED saves the defaults
      bool complete = getJsonValue(top[FPSTR(_enabled)], enabled);
      complete &= getJsonValue(top[FPSTR(_interval)], intervalS);
      intervalS = constrain(intervalS, INTERVAL_MIN, INTERVAL_MAX);
      return complete;
    }
};

const char MqttReport::_name[]     PROGMEM = "MqttReport";
const char MqttReport::_enabled[]  PROGMEM = "enabled";
const char MqttReport::_interval[] PROGMEM = "interval-s";

static MqttReport mqtt_report;
REGISTER_USERMOD(mqtt_report);
