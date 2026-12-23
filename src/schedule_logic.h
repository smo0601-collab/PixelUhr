#pragma once
// Portable decisions for alarms, reminders, updates and access. No Arduino
// dependencies; covered by tests/firmware-tests.cpp.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "calendar_logic.h"

namespace schedule {

// ---- Reminders for calendar events -----------------------------------------
// `alert` is the lead time in minutes before the event starts; all-day events
// start at 00:00, so 300 means 19:00 on the evening before and -480 means
// 08:00 on the day itself.
constexpr int16_t NO_ALERT = INT16_MIN;
constexpr int16_t MIN_ALERT = -1439;
constexpr int16_t MAX_ALERT = 10080;  // one week

inline bool alertDue(int year, int month, int day, uint8_t repeat, uint8_t interval, int16_t minute, int16_t alert,
                     int32_t today, int minuteOfDay) {
  if (alert == NO_ALERT || today == cal::NO_DAY) return false;
  const int32_t start = minute >= 0 ? minute : 0;
  // now + alert is the event start this reminder would belong to.
  const int32_t target = minuteOfDay + alert - start;
  if (target % 1440 != 0) return false;
  const int32_t eventDay = today + target / 1440;
  return cal::nextOccurrence(year, month, day, repeat, interval, eventDay) == eventDay;
}

// A timed event is over one hour after its start; the next occurrence counts then.
constexpr int EVENT_VISIBLE_AFTER_START = 60;
inline bool eventOverToday(int16_t minute, int minuteOfDay) {
  return minute >= 0 && minuteOfDay >= minute + EVENT_VISIBLE_AFTER_START;
}

// ---- Alarms ------------------------------------------------------------------
// days: bit 0 = Sunday ... bit 6 = Saturday; 0 = once, at the next occasion.
inline bool alarmOnWeekday(uint8_t days, int weekday) { return days == 0 || (days & (1 << weekday)); }

inline bool isLegalHoliday(int32_t day, const char *region) {
  if (day == cal::NO_DAY) return false;
  int y, m, d;
  cal::civilFromDays(day, y, m, d);
  cal::Holiday list[40];
  const size_t count = cal::germanHolidays(y, region, false, list, 40);
  for (size_t i = 0; i < count; i++) {
    if (list[i].legal && list[i].day == day) return true;
  }
  return false;
}

// Minutes until the alarm rings within the next 24 hours, or -1 if it does not
// ring on that day. An alarm in the current minute counts as 0.
inline int minutesUntilAlarm(int alarmMinute, uint8_t days, bool skipHolidays, const char *region,
                             int32_t today, int minuteOfDay) {
  const bool tomorrow = alarmMinute < minuteOfDay;
  const int32_t day = today + (tomorrow ? 1 : 0);
  if (!alarmOnWeekday(days, cal::weekday(day))) return -1;
  if (skipHolidays && isLegalHoliday(day, region)) return -1;
  return alarmMinute - minuteOfDay + (tomorrow ? 1440 : 0);
}

// Brightness of the sunrise light, 0 (off) ... 255 (alarm time).
inline uint8_t sunriseLevel(int secondsUntilAlarm, uint8_t sunriseMinutes) {
  const int span = sunriseMinutes * 60;
  if (!span || secondsUntilAlarm < 0 || secondsUntilAlarm >= span) return 0;
  const int level = (span - secondsUntilAlarm) * 255 / span;
  return static_cast<uint8_t>(level < 1 ? 1 : level);
}

// ---- Ambient light ---------------------------------------------------------
// Maps a smoothed sensor reading to a brightness between `low` and `high`.
// `dark` and `bright` are the readings at both ends, in either order.
inline uint8_t ambientBrightness(int reading, int dark, int bright, uint8_t low, uint8_t high) {
  if (low > high) low = high;
  if (dark == bright) return high;
  float position = static_cast<float>(reading - dark) / static_cast<float>(bright - dark);
  if (position < 0) position = 0;
  if (position > 1) position = 1;
  return static_cast<uint8_t>(low + position * (high - low) + 0.5f);
}

// ---- Firmware upload ---------------------------------------------------------
// Checks an uploaded image while it streams: ESP image header, chip id and the
// PixelUhr version marker, which may be split across two chunks.
class FirmwareCheck {
 public:
  enum Result : uint8_t { OK, NOT_AN_IMAGE, FULL_FLASH_IMAGE, WRONG_CHIP, FOREIGN };

  void reset() { headerSize_ = 0; matched_ = 0; found_ = false; }

  void feed(const uint8_t *data, size_t length) {
    for (size_t i = 0; i < length; i++) {
      const uint8_t c = data[i];
      if (headerSize_ < sizeof(header_)) header_[headerSize_++] = c;
      if (found_) {
        if (headerSize_ == sizeof(header_)) return;
        continue;
      }
      // The marker's first letter does not occur again inside it, so
      // restarting at 0 or 1 never misses a match.
      if (c == static_cast<uint8_t>(marker()[matched_])) {
        if (!marker()[++matched_]) found_ = true;
      } else {
        matched_ = c == static_cast<uint8_t>(marker()[0]) ? 1 : 0;
      }
    }
  }

  bool headerComplete() const { return headerSize_ == sizeof(header_); }

  Result header() const {
    if (headerSize_ < sizeof(header_)) return NOT_AN_IMAGE;
    // The first 4 KB of the complete USB image are erased flash (0xFF).
    if (header_[0] == 0xFF) return FULL_FLASH_IMAGE;
    if (header_[0] != 0xE9) return NOT_AN_IMAGE;
    if (header_[12] != 0 || header_[13] != 0) return WRONG_CHIP;  // 0 = ESP32
    return OK;
  }

  Result result() const {
    const Result head = header();
    return head != OK ? head : found_ ? OK : FOREIGN;
  }

 private:
  static const char *marker() { return "PIXELUHR_FIRMWARE_VERSION="; }
  uint8_t header_[16] = {};
  uint8_t headerSize_ = 0;
  uint8_t matched_ = 0;
  bool found_ = false;
};

// ---- Host header ---------------------------------------------------------------
// Without an admin password a web page on the internet could reach the clock
// through DNS rebinding: the browser then sends the foreign name as Host. Only
// IP addresses, plain names and local domains are accepted in that case.
inline bool hostIsLocal(const char *host) {
  if (!host || !*host) return true;  // HTTP/1.0 clients
  char name[80];
  size_t n = 0;
  if (*host == '[') return true;  // IPv6 literal
  bool numeric = true, dot = false;
  for (const char *p = host; *p && *p != ':'; p++) {
    if (n + 1 >= sizeof(name)) return false;
    const char c = *p >= 'A' && *p <= 'Z' ? static_cast<char>(*p + 32) : *p;
    if (c == '.') dot = true;
    else if (c < '0' || c > '9') numeric = false;
    name[n++] = c;
  }
  if (n && name[n - 1] == '.') --n;
  name[n] = 0;
  if (numeric || !dot) return true;
  static const char *const suffixes[] = {".local", ".fritz.box", ".lan", ".home", ".home.arpa", ".internal",
                                         ".localdomain", ".speedport.ip", ".intern"};
  for (const char *suffix : suffixes) {
    const size_t length = strlen(suffix);
    if (n > length && strcmp(name + n - length, suffix) == 0) return true;
  }
  return false;
}

}  // namespace schedule
