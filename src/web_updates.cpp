#include <ArduinoJson.h>
#include <Update.h>

#include "app_state.h"
#include "schedule_logic.h"
#include "web_updates.h"

static String firmwareUpdateError;
static bool firmwareUpdateStarted = false;
static bool firmwareUpdateComplete = false;
// The request that owns the running upload; others must not disturb it.
static AsyncWebServerRequest *uploadOwner = nullptr;
static schedule::FirmwareCheck firmwareCheck;

static const char *firmwareCheckError(schedule::FirmwareCheck::Result result) {
  switch (result) {
    case schedule::FirmwareCheck::FULL_FLASH_IMAGE:
      return "Das ist das Komplett-Image für die USB-Installation. Bitte die Datei pixeluhr-firmware-….bin verwenden.";
    case schedule::FirmwareCheck::WRONG_CHIP:
      return "Diese Firmware ist für einen anderen ESP32-Typ.";
    case schedule::FirmwareCheck::FOREIGN:
      return "Die Datei ist keine PixelUhr-Firmware.";
    default:
      return "Die Datei ist keine gültige ESP32-Firmware.";
  }
}

void handleFirmwareUpdateUpload(
  AsyncWebServerRequest *request,
  String filename,
  size_t index,
  uint8_t *data,
  size_t len,
  bool final) {
  if (!isAdminAuthorized(request)) {
    return;
  }

  if (index == 0 && !uploadOwner) {
    uploadOwner = request;
    // A connection that breaks off must not leave a half-finished update
    // behind, otherwise the next attempt would be refused.
    request->onDisconnect([request]() {
      if (uploadOwner != request) return;
      uploadOwner = nullptr;
      if (!firmwareUpdateComplete && Update.isRunning()) {
        Update.abort();
        Serial.println("Firmware upload aborted");
      }
    });
    serviceFirmwareConfirm(true);
    firmwareCheck.reset();
    firmwareUpdateStarted = true;
    firmwareUpdateComplete = false;
    firmwareUpdateError = "";
    String lowerFilename = filename;
    lowerFilename.toLowerCase();
    if (filename.length() == 0 || !lowerFilename.endsWith(".bin")) {
      firmwareUpdateError = "Firmware-Datei muss eine .bin-Datei sein.";
      return;
    }
    if (Update.isRunning()) Update.abort();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      firmwareUpdateError = Update.errorString();
      return;
    }
  }
  if (uploadOwner != request) return;

  if (firmwareUpdateError.length() == 0 && len > 0) {
    const bool headerKnown = firmwareCheck.headerComplete();
    firmwareCheck.feed(data, len);
    if (!headerKnown && firmwareCheck.headerComplete() && firmwareCheck.header() != schedule::FirmwareCheck::OK) {
      firmwareUpdateError = firmwareCheckError(firmwareCheck.header());
      return;
    }
    const size_t written = Update.write(data, len);
    if (written != len) {
      firmwareUpdateError = Update.errorString();
    }
  }

  if (final && firmwareUpdateError.length() == 0) {
    const schedule::FirmwareCheck::Result result = firmwareCheck.result();
    if (result != schedule::FirmwareCheck::OK) {
      firmwareUpdateError = firmwareCheckError(result);
    } else if (!Update.end(true)) {
      firmwareUpdateError = Update.errorString();
    } else {
      firmwareUpdateComplete = true;
      firmwareSwitched = true;
    }
  }
}

void handleFirmwareUpdateDone(AsyncWebServerRequest *request) {
  if (!requireAdminAuth(request)) return;
  if (uploadOwner && uploadOwner != request) {
    return sendJsonError(request, 409, "Es läuft bereits ein Update.");
  }

  JsonDocument doc;
  if (!firmwareUpdateStarted) {
    firmwareUpdateError = "Keine Firmware-Datei empfangen.";
  } else if (!firmwareUpdateComplete && firmwareUpdateError.length() == 0) {
    firmwareUpdateError = "Firmware-Upload wurde nicht abgeschlossen.";
  }

  if (!firmwareUpdateComplete || firmwareUpdateError.length() > 0) {
    if (Update.isRunning()) Update.abort();
    firmwareUpdateStarted = false;
    doc["ok"] = false;
    doc["error"] = firmwareUpdateError.length() > 0 ? firmwareUpdateError : Update.errorString();
    String body;
    serializeJson(doc, body);
    request->send(400, "application/json", body);
    return;
  }

  doc["ok"] = true;
  doc["restart"] = true;
  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
  scheduleRestart(1200);
}

// Starts the version that ran before the last update. Settings are shared.
void handleFirmwareRollback(AsyncWebServerRequest *request) {
  if (!requireAdminAuth(request)) return;
  serviceFirmwareConfirm(true);
  if (uploadOwner || Update.isRunning() || !Update.canRollBack() || !Update.rollBack()) {
    return sendJsonError(request, 409, "Es ist keine vorherige Version vorhanden.");
  }
  firmwareSwitched = true;
  request->send(200, "application/json", "{\"ok\":true}");
  scheduleRestart(1200);
}
