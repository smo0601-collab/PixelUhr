#include <Arduino.h>
#include <WiFi.h>
#include <esp_ota_ops.h>

#include "app_state.h"
#include "features.h"
#include "runtime_policy.h"

// Keeps a freshly installed firmware on probation (see serviceFirmwareConfirm).
extern "C" bool verifyRollbackLater() { return true; }

// Confirms a new firmware after it has run for a minute. If it crashes or hangs
// before that, the bootloader starts the previous version again.
void serviceFirmwareConfirm(bool force) {
  static bool confirmed = false;
  // After an update the call would confirm the new image instead of this one.
  if (confirmed || firmwareSwitched || (!force && millis() < FIRMWARE_CONFIRM_MS)) return;
  confirmed = true;
  esp_ota_mark_app_valid_cancel_rollback();
}

void setup() {
  Serial.begin(115200);
  Serial.printf("PixelUhr %s, Reset: %s\n", FIRMWARE_VERSION, resetReasonText());
  stateMutex = xSemaphoreCreateRecursiveMutex();
  if (!stateMutex) abort();
  keepFirmwareVersionBinaryMarker();
  pinMode(RESET_BUTTON_PIN, INPUT_PULLUP);
  bootStarted = millis();
  loadConfig();
  loadUserData();
  pagesReset();
  seedTimeFromBuild();
  if (authConfigMigrationNeeded) saveConfig();
  setupFastLed();
  setupBuzzer();
  if (config.ldrPin) analogReadResolution(12);
  renderDisplay();

  if (!connectWifi()) {
    startSetupAp();
  }
  startMdns();
  pendingCityResolve = config.resolvedCityName != config.cityName;
  pendingTimeSync = true;
  pendingWeatherFetch = true;
  lastPageSwitch = millis();
  startNetworkWorker();
  setupServer();
}

void loop() {
  serviceSetupAp();
  serviceWifi();
  serviceFirmwareConfirm();
  serviceResetButton();
  bool frameReady = false;
  {
    StateLock lock;
    const uint32_t now = millis();
    if (displayTest && static_cast<int32_t>(now - displayTestUntil) >= 0) displayTest = false;
    if (displayPreviewActive && deadlineReached(now, displayPreviewUntil)) endDisplayPreview(true);
    if (pendingRestart && static_cast<int32_t>(now - restartAt) >= 0) {
      if (pendingFactoryWipe) performFactoryWipe();
      // A restart requested by the user is no crash of a new firmware.
      serviceFirmwareConfirm(true);
      ESP.restart();
    }
    serviceAlarms(now);
    if (!lastRender || now - lastRender >= displayRenderInterval()) {
      lastRender = now;
      frameReady = prepareDisplayFrame();
    }
  }
  // LED output happens outside the state lock (see showDisplayFrame()).
  if (frameReady) showDisplayFrame();
  // Always leave Wi-Fi, the web server and the idle task time between frames.
  delay(10);
}
