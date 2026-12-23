#include <ArduinoJson.h>
#include <WiFi.h>

#include "app_state.h"
#include "features.h"
#include "mqtt_link.h"
#include "mqtt_lite.h"
#include "runtime_policy.h"

// MQTT for smart home systems, typically a local broker such as Mosquitto.
// Runs in the network worker task. Only state is copied under the lock; all
// socket work happens without it, so a slow broker never delays the display.
//
// Topics below <base> = pixeluhr-XXXXXX:
//   <base>/status             online / offline (retained, last will)
//   <base>/state              JSON with display, alarm, timer and sensor values
//   <base>/display/set        {"state":"ON","brightness":40}, "ON" or "OFF"
//   <base>/notify             plain text or {"text":"...","icon":"bell",...}
//   <base>/timer/set          seconds, or {"seconds":300,"label":"Tee"}; 0 cancels
//   <base>/alarm/set          STOP or SNOOZE

namespace {

constexpr uint16_t KEEP_ALIVE_S = 120;
constexpr uint32_t PING_MS = 40000;
constexpr uint32_t STATE_MS = 300000;
constexpr uint32_t STATE_CHECK_MS = 1000;
constexpr uint32_t RETRY_MIN_MS = 5000;
constexpr uint32_t RETRY_MAX_MS = 300000;
constexpr uint32_t REPLY_TIMEOUT_MS = 8000;

WiFiClient client;
mqtt::Parser parser(1024);
enum State : uint8_t { OFF, WAITING, CONNECTING, ONLINE, REFUSED, NO_BROKER };
volatile State state = OFF;
volatile bool restartLink = false;
uint32_t nextTry = 0;
uint32_t retryMs = RETRY_MIN_MS;
uint32_t connectStarted = 0;
uint32_t lastPing = 0;
uint32_t lastReceived = 0;
uint32_t lastState = 0;
uint32_t lastStateCheck = 0;
std::string lastStatePayload;
std::string base;

bool send(const mqtt::Bytes &packet) {
  return client.write(packet.data(), packet.size()) == packet.size();
}

bool publish(const std::string &topic, const std::string &payload, bool retain) {
  return send(mqtt::publishPacket(topic, payload, retain));
}

void dropLink(State next) {
  client.stop();
  parser.reset();
  state = next;
  nextTry = millis() + retryMs;
  retryMs = retryMs * 2 > RETRY_MAX_MS ? RETRY_MAX_MS : retryMs * 2;
}

std::string statePayload() {
  JsonDocument doc;
  {
    StateLock lock;
    doc["state"] = displayOn ? "ON" : "OFF";
    doc["brightness"] = displayBrightnessOverride >= 0 ? displayBrightnessOverride : config.brightness;
    doc["alarm"] = alarmRinging() ? "ON" : "OFF";
    doc["timer"] = timerRunning() ? "ON" : "OFF";
    doc["page"] = PAGE_KEYS[pagesCurrentType()];
    // Rounded, otherwise sensor noise would publish every second.
    if (config.ldrPin) doc["light"] = ldrReading() / 64 * 64;
    doc["version"] = FIRMWARE_VERSION;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

// One retained config message per entity below homeassistant/.
bool publishDiscovery() {
  struct Entity {
    const char *component;
    const char *id;
    const char *nameDe;
    const char *nameEn;
    const char *extra;  // JSON members, topics relative to "~"
  };
  static const Entity entities[] = {
    {"light", "display", "Anzeige", "Display",
     R"("schema":"json","cmd_t":"~/display/set","stat_t":"~/state","brightness":true,"supported_color_modes":["brightness"],"icon":"mdi:clock-digital")"},
    {"notify", "message", "Nachricht", "Message", R"("cmd_t":"~/notify","icon":"mdi:message-text")"},
    {"binary_sensor", "alarm", "Wecker klingelt", "Alarm ringing",
     R"("stat_t":"~/state","val_tpl":"{{ value_json.alarm }}","icon":"mdi:alarm")"},
    {"binary_sensor", "timer", "Timer läuft", "Timer running",
     R"("stat_t":"~/state","val_tpl":"{{ value_json.timer }}","icon":"mdi:timer-sand")"},
    {"button", "alarm_stop", "Wecker stoppen", "Stop alarm", R"("cmd_t":"~/alarm/set","pl_prs":"STOP","icon":"mdi:alarm-off")"},
    {"button", "alarm_snooze", "Schlummern", "Snooze", R"("cmd_t":"~/alarm/set","pl_prs":"SNOOZE","icon":"mdi:alarm-snooze")"},
  };
  bool english;
  int brightnessScale;
  String url, name;
  {
    StateLock lock;
    english = config.language == "en";
    brightnessScale = config.fullBrightnessUnlocked ? 255 : SAFE_BRIGHTNESS_MAX;
    url = "http://" + WiFi.localIP().toString();
    name = config.hostname == "pixeluhr" ? String("PixelUhr") : config.hostname;
  }
  for (const Entity &entity : entities) {
    JsonDocument device;
    device["ids"] = base;
    device["name"] = name;
    device["mf"] = "PixelUhr";
    device["mdl"] = "ESP32 LED-Matrix";
    device["sw"] = FIRMWARE_VERSION;
    device["cu"] = url;
    std::string deviceJson;
    serializeJson(device, deviceJson);
    const std::string id = base + "_" + entity.id;
    const std::string payload = "{\"~\":\"" + base + "\",\"name\":\"" + (english ? entity.nameEn : entity.nameDe) +
      "\",\"uniq_id\":\"" + id + "\",\"avty_t\":\"~/status\"," + entity.extra +
      (strcmp(entity.component, "light") == 0 ? ",\"bri_scl\":" + std::to_string(brightnessScale) : std::string()) +
      ",\"dev\":" + deviceJson + "}";
    if (!publish(std::string("homeassistant/") + entity.component + "/" + id + "/config", payload, true)) return false;
  }
  return true;
}

void handleMessage(const std::string &topic, const std::string &payload) {
  if (topic.compare(0, base.size() + 1, base + "/") != 0) return;
  const std::string command = topic.substr(base.size() + 1);
  JsonDocument doc;
  const bool json = !payload.empty() && payload[0] == '{' && !deserializeJson(doc, payload);
  StateLock lock;
  if (command == "notify") {
    Notification note;
    if (json) {
      if (!notificationFromJson(doc.as<JsonObjectConst>(), note)) return;
    } else {
      JsonDocument plain;
      plain["text"] = payload;
      if (!notificationFromJson(plain.as<JsonObjectConst>(), note)) return;
    }
    pagesNotify(note);
  } else if (command == "display/set") {
    const std::string value = json ? std::string(doc["state"] | "") : payload;
    if (value == "ON") displayOn = true;
    else if (value == "OFF") displayOn = false;
    if (json && doc["brightness"].is<int>()) {
      displayBrightnessOverride = constrain(doc["brightness"].as<int>(), 0,
                                            config.fullBrightnessUnlocked ? 255 : static_cast<int>(SAFE_BRIGHTNESS_MAX));
    }
  } else if (command == "timer/set") {
    const long seconds = json ? (doc["seconds"] | -1L) : atol(payload.c_str());
    if (seconds >= 0 && seconds <= 86400) timerStart(seconds, String(doc["label"] | "").substring(0, 40));
  } else if (command == "alarm/set") {
    if (payload == "STOP") alarmStop();
    else if (payload == "SNOOZE") alarmSnooze();
  }
  lastRender = 0;
  lastStateCheck = 0;
}

void openLink() {
  String host, user, password;
  uint16_t port;
  {
    StateLock lock;
    host = config.mqttHost;
    port = config.mqttPort;
    user = config.mqttUser;
    password = config.mqttPassword;
  }
  base = routerHostname().c_str();
  state = CONNECTING;
  if (!client.connect(host.c_str(), port, 5000)) return dropLink(NO_BROKER);
  client.setNoDelay(true);
  parser.reset();
  connectStarted = lastReceived = millis();
  if (!send(mqtt::connectPacket(base, user.c_str(), password.c_str(), base + "/status", "offline", KEEP_ALIVE_S))) {
    dropLink(NO_BROKER);
  }
}

bool goOnline() {
  bool discovery;
  {
    StateLock lock;
    discovery = config.mqttDiscovery;
  }
  uint16_t id = 1;
  for (const char *topic : {"/notify", "/display/set", "/timer/set", "/alarm/set"}) {
    if (!send(mqtt::subscribePacket(id++, base + topic))) return false;
  }
  if (discovery && !publishDiscovery()) return false;
  if (!publish(base + "/status", "online", true)) return false;
  lastStatePayload.clear();
  lastStateCheck = 0;
  retryMs = RETRY_MIN_MS;
  lastPing = millis();
  state = ONLINE;
  Serial.println("MQTT connected");
  return true;
}

}  // namespace

void mqttSettingsChanged() { restartLink = true; }

const char *mqttStateText() {
  switch (state) {
    case ONLINE: return "online";
    case REFUSED: return "refused";
    case NO_BROKER: return "unreachable";
    case OFF: return "off";
    default: return "connecting";
  }
}

void mqttService() {
  bool wanted;
  {
    StateLock lock;
    wanted = config.mqttEnabled && !config.mqttHost.isEmpty() && WiFi.status() == WL_CONNECTED && !pendingRestart;
  }
  if (restartLink || (!wanted && state != OFF)) {
    if (state == ONLINE) {
      publish(base + "/status", "offline", true);
      send(mqtt::disconnectPacket());
    }
    restartLink = false;
    client.stop();
    parser.reset();
    state = OFF;
  }
  if (!wanted) return;
  uint32_t now = millis();
  if (state == OFF) {
    retryMs = RETRY_MIN_MS;
    nextTry = now;
    state = WAITING;
  }
  if (state == WAITING || state == REFUSED || state == NO_BROKER) {
    if (deadlineReached(now, nextTry)) openLink();
    return;
  }

  // Bounded, so a flood of messages cannot keep the worker busy.
  for (int budget = 2048; budget > 0 && client.available(); budget--) {
    if (!parser.feed(static_cast<uint8_t>(client.read()))) {
      if (parser.error()) return dropLink(NO_BROKER);
      continue;
    }
    lastReceived = millis();
    if (parser.type() == mqtt::CONNACK) {
      if (parser.connectResult() != 0) return dropLink(REFUSED);
      if (!goOnline()) return dropLink(NO_BROKER);
    } else {
      std::string topic, payload;
      if (parser.message(topic, payload)) handleMessage(topic, payload);
    }
  }
  now = millis();
  if (!client.connected()) return dropLink(NO_BROKER);
  if (state == CONNECTING) {
    if (now - connectStarted > REPLY_TIMEOUT_MS) dropLink(NO_BROKER);
    return;
  }
  // The ping answer must arrive before the next ping is due.
  if (now - lastReceived > 2 * PING_MS + REPLY_TIMEOUT_MS) return dropLink(NO_BROKER);
  if (now - lastPing >= PING_MS) {
    lastPing = now;
    if (!send(mqtt::pingPacket())) return dropLink(NO_BROKER);
  }
  if (!lastStateCheck || now - lastStateCheck >= STATE_CHECK_MS) {
    lastStateCheck = now ? now : 1;
    const std::string payload = statePayload();
    if (payload != lastStatePayload || now - lastState >= STATE_MS) {
      if (!publish(base + "/state", payload, true)) return dropLink(NO_BROKER);
      lastStatePayload = payload;
      lastState = now;
    }
  }
}
