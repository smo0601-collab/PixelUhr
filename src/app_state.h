#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <FastLED.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include "weather_data.h"
#include "admin_auth.h"
#include "weather_models.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

constexpr uint16_t MAX_LEDS = 512;
constexpr uint8_t DEFAULT_WIDTH = 32;
constexpr uint8_t DEFAULT_HEIGHT = 8;
constexpr uint8_t DEFAULT_WIRING_MODE = 3;
constexpr uint8_t DEFAULT_WEATHER_INTERVAL_HALF_HOURS = 4;
constexpr uint32_t WEATHER_INTERVAL_STEP_MS = 30UL * 60UL * 1000UL;
constexpr uint8_t SAFE_BRIGHTNESS_MAX = 102;
constexpr uint32_t WEATHER_RETRY_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t NTP_INTERVAL_MS = 24UL * 60UL * 60UL * 1000UL;
constexpr uint32_t NTP_RETRY_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t HTTP_TIMEOUT_MS = 8000;
constexpr uint32_t BOOT_GREETING_MS = 9000;
constexpr int LEFT_SLOT_X = 1;
constexpr int VALUE_SLOT_X = 13;
constexpr int VALUE_SLOT_W = 18;
constexpr int RIGHT_ICON_X = 21;
constexpr int LEFT_VALUE_X = 1;
constexpr int LEFT_VALUE_W = 18;
constexpr const char *DEFAULT_ADMIN_USERNAME = "admin";
// Factory default: user "admin" with an empty password (no password needed
// until the owner sets one; it can be removed again later).
constexpr const char *DEFAULT_ADMIN_PASSWORD = "";
constexpr const char *DEFAULT_LANGUAGE = "de";
constexpr const char *DEFAULT_WIFI_COUNTRY = "DE";
constexpr const char *DEFAULT_SETUP_AP_PASSWORD = "pixeluhr";
constexpr const char *SETUP_AP_SSID_PREFIX = "PixelUhr-Setup-";
#define FIRMWARE_VERSION_TEXT "1.1.0"
constexpr const char *FIRMWARE_VERSION = FIRMWARE_VERSION_TEXT;
extern const char FIRMWARE_VERSION_BINARY_MARKER[];
// 1: plain admin password in NVS. 2: salted PBKDF2-HMAC-SHA256 hash.
constexpr uint8_t AUTH_CONFIG_VERSION = 2;
constexpr uint8_t MIN_ADMIN_PASSWORD_LENGTH = 8;
constexpr uint8_t MIN_SETUP_AP_PASSWORD_LENGTH = 8;
constexpr uint8_t MAX_SETUP_AP_PASSWORD_LENGTH = 63;
constexpr uint32_t ADMIN_HASH_ITERATIONS = 1000;
constexpr uint32_t DISPLAY_PREVIEW_MS = 120000;
// The ESP32 DevKit BOOT button; holding it resets the clock to factory state.
constexpr uint8_t RESET_BUTTON_PIN = 0;
constexpr uint32_t RESET_BUTTON_NOTICE_MS = 3000;
constexpr uint32_t RESET_BUTTON_HOLD_MS = 10000;
// A new firmware must run this long before the previous one is given up.
constexpr uint32_t FIRMWARE_CONFIRM_MS = 60000;
// Without Wi-Fi: reconnect every minute, open the setup network after 10 minutes.
constexpr uint32_t WIFI_RECONNECT_MS = 60000;
constexpr uint32_t WIFI_LOST_SETUP_MS = 10UL * 60UL * 1000UL;
constexpr uint16_t DEFAULT_MAX_MILLIAMPS = 2000;
constexpr uint8_t TRANSITION_MAX = 3;  // 0 none, 1 fade, 2 slide, 3 wipe

struct AppConfig {
  String ssid;
  String password;
  String adminUsername = DEFAULT_ADMIN_USERNAME;
  // Empty hash means the factory default password is active.
  String adminPasswordSalt;
  String adminPasswordHash;
  String setupApPassword = DEFAULT_SETUP_AP_PASSWORD;
  String language = DEFAULT_LANGUAGE;
  String wifiCountry = DEFAULT_WIFI_COUNTRY;
  String hostname = "pixeluhr";
  String cityName = "Berlin";
  String locationLabel = "Berlin, Deutschland";
  String timezone = "CET-1CEST,M3.5.0,M10.5.0/3";
  float latitude = 52.52;
  float longitude = 13.41;
  uint8_t weatherProvider = WEATHER_PROVIDER_OPEN_METEO;
  uint8_t weatherIntervalHalfHours = DEFAULT_WEATHER_INTERVAL_HALF_HOURS;
  // Open-Meteo model id from weather_models.h; empty uses best_match.
  String weatherModel;
  String openWeatherApiKey;
  String weatherApiKey;
  String resolvedCityName;
  bool wifiPowerSave = true;
  uint8_t width = DEFAULT_WIDTH;
  uint8_t height = DEFAULT_HEIGHT;
  uint8_t dataPin = 18;
  uint8_t brightness = 64;
  bool fullBrightnessUnlocked = false;
  uint8_t wiringMode = DEFAULT_WIRING_MODE;
  uint8_t origin = 0;
  uint8_t displayMode = 0;
  uint8_t temperatureUnit = 0;
  bool weatherIconEnabled = true;
  uint8_t hourFormat = 24;
  bool colorRgb = false;
  uint8_t pageSeconds = 8;
  // The time page stays twice as long as the date and weather pages by default.
  uint8_t timePageSeconds = 16;
  bool autoPage = true;
  uint8_t selectedPage = 0;
  uint8_t nightBrightness = 16;
  uint8_t nightStart = 22;
  uint8_t nightEnd = 7;
  uint32_t colorWeekday = 0x50B4FF;
  uint32_t colorText = 0xFFF5BE;
  uint32_t colorPoint = 0x50B4FF;
  uint32_t colorColon = 0xF8D66D;
  uint8_t colorGradientMode = 0;
  // Page sequence "key:seconds,..." (see features.h); 0 seconds = default.
  String pageOrder = "clock:0,date:0,weather:0,warning:0,events:0,texts:0";
  // 0: night by the hours above, 1: from sunset to sunrise.
  uint8_t nightMode = 0;
  // Active piezo buzzer: GPIO (0 = none) and whether LOW switches it on.
  uint8_t buzzerPin = 25;
  bool buzzerActiveLow = false;
  uint8_t transition = 1;
  // LED power budget in mA (0 = unlimited); FastLED dims frames above it.
  uint16_t maxMilliamps = DEFAULT_MAX_MILLIAMPS;
  // Light sensor on an ADC1 pin (32-39, 0 = none) and its readings in the
  // dark and in a bright room; the order depends on the voltage divider.
  uint8_t ldrPin = 0;
  uint16_t ldrDark = 200;
  uint16_t ldrBright = 3000;
  // MQTT broker, optionally with Home Assistant discovery.
  bool mqttEnabled = false;
  String mqttHost;
  uint16_t mqttPort = 1883;
  String mqttUser;
  String mqttPassword;
  bool mqttDiscovery = true;
};

// Visual settings that /api/display/preview may change temporarily.
struct DisplayPreviewFields {
  uint8_t brightness;
  uint8_t nightBrightness;
  bool fullBrightnessUnlocked;
  uint8_t displayMode;
  uint8_t temperatureUnit;
  bool weatherIconEnabled;
  uint8_t hourFormat;
  uint32_t colorWeekday;
  uint32_t colorText;
  uint32_t colorPoint;
  uint32_t colorColon;
  uint8_t colorGradientMode;
  bool autoPage;
  uint8_t selectedPage;
  uint8_t pageSeconds;
  uint8_t timePageSeconds;
  uint8_t nightMode;
};

struct WeatherState : WeatherReading {
  uint32_t lastFetch = 0;
  uint32_t lastAttempt = 0;
  uint32_t retryAfterMs = WEATHER_RETRY_MS;
  uint32_t cacheUntil = 0;
  String lastModified;
  bool busy = false;
  uint32_t fetchDurationMs = 0;
  String lastError;
};

extern Preferences prefs;
extern AsyncWebServer server;
extern AppConfig config;
extern WeatherState weather;
extern CRGB leds[MAX_LEDS];
extern CRGB displayFrame[MAX_LEDS];
extern uint16_t ledCount;
extern uint8_t currentPage;
extern uint32_t lastPageSwitch;
extern uint32_t lastRender;
extern uint32_t lastNtpSync;
extern uint32_t lastNtpAttempt;
extern bool displayTest;
extern uint32_t displayTestUntil;
extern bool setupMode;
extern uint32_t bootStarted;
extern bool forceTextGradient;
extern bool authConfigMigrationNeeded;
extern bool pendingCityResolve;
extern bool pendingWeatherFetch;
extern bool pendingTimeSync;
extern bool pendingRestart;
extern uint32_t restartAt;
extern SemaphoreHandle_t stateMutex;
extern uint32_t weatherRevision;
extern bool networkWorkerReady;
extern bool displayPreviewActive;
extern uint32_t displayPreviewUntil;
extern DisplayPreviewFields displayPreviewBackup;
extern bool pendingFactoryWipe;
extern uint8_t resetCountdownSeconds;
// Switched by the overview page or MQTT; not stored, back to normal after a restart.
extern bool displayOn;
extern int16_t displayBrightnessOverride;  // -1 = configured brightness

// Hold only while copying/publishing shared state, never during HTTPS.
class StateLock {
 public:
  StateLock() { xSemaphoreTakeRecursive(stateMutex, portMAX_DELAY); }
  ~StateLock() { xSemaphoreGiveRecursive(stateMutex); }
  StateLock(const StateLock &) = delete;
  StateLock &operator=(const StateLock &) = delete;
};

void loadConfig();
void saveConfig();
void normalizeHardwareConfig();
DisplayPreviewFields captureDisplayPreviewFields(const AppConfig &source);
void applyDisplayPreviewFields(AppConfig &target, const DisplayPreviewFields &fields);
void endDisplayPreview(bool restore);
void keepFirmwareVersionBinaryMarker();
CRGB packedColor(uint32_t value);
String colorToHex(uint32_t value);
uint32_t parseColor(String value, uint32_t fallback);
String sanitizeHostname(String input);
String normalizeLanguage(String value);
String normalizeWifiCountry(String value);

bool connectWifi();
void startSetupAp();
void serviceSetupAp();
String deviceSuffix();
String routerHostname();
String setupApSsid();
void startMdns();
void syncTime();
uint32_t lastConfirmedNtpSync();
void startNetworkWorker();
uint32_t networkWorkerStackFree();
const char *resetReasonText();
void applyWifiPowerSave();
void seedTimeFromBuild();
bool timeIsReasonable();
// True once the time came from NTP, the browser or survived a restart. The
// build time only seeds the TLS date check and must never reach the display.
bool clockIsSet();
bool clockTime(struct tm *out);
void setClockFromBrowser(int64_t epochSeconds);
void serviceWifi();
void serviceFirmwareConfirm(bool force = false);
// Set once another firmware slot is selected for the next start.
extern bool firmwareSwitched;
int ldrReading();

void setupFastLed();
void renderDisplay();
// Draws the frame under the state lock; returns true if it must be sent.
bool prepareDisplayFrame();
void showDisplayFrame();
uint32_t displayRenderInterval();
bool isNightTime();
float displayTemperature(float celsius);
String temperatureUnitText();
void drawBitmapIcon(int x, int y, const uint32_t *icon);

void fetchWeather();
bool resolveCity();
String urlEncode(const String &input);
String timezoneFromIana(const String &iana);
int normalizeOpenWeatherCode(int code);
int normalizeBrightSkyIcon(const char *icon);
void configureWeatherClient(WiFiClientSecure &client, uint8_t weatherProvider);

bool adminPasswordIsDefault();
bool adminCredentialsValid();
bool setAdminPassword(const String &password);
void resetAdminCredentials();
bool migratePlainAdminPassword(const String &password);
void invalidateAdminAuthCache();
bool isAdminAuthorized(AsyncWebServerRequest *request);
bool requireAdminAuth(AsyncWebServerRequest *request);
bool recoveryCodeActive();
String recoveryCodeText();
void handleRecoveryStart(AsyncWebServerRequest *request);
void handleRecoveryFinish(AsyncWebServerRequest *request);
void serviceResetButton();
void performFactoryWipe();
void sendJsonError(AsyncWebServerRequest *request, int code, const String &message);
void scheduleRestart(uint32_t delayMs = 800);
void setupServer();
