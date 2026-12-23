#include "app_state.h"
#include "display_internal.h"
#include "features.h"
#include "runtime_policy.h"
#include "schedule_logic.h"
#include "text_layout.h"

// Alarms with LED signal and an active piezo buzzer, plus the hourly chime.
// Everything is non-blocking: loop() calls serviceAlarms() every iteration.

namespace {

enum BuzzerPattern : uint8_t { BUZZ_NONE, BUZZ_ALARM, BUZZ_CHIME, BUZZ_TEST };

struct Ring {
  bool active = false;
  uint32_t startedMs = 0;
  // Copy of the alarm, so editing or deleting it does not affect the ringing.
  AlarmEntry alarm;
};

Ring ring;
bool snoozePending = false;
uint32_t snoozeAt = 0;
int32_t lastTriggerKey = -1;

// Kitchen timer
bool timerActive = false;
uint32_t timerEndsAt = 0;
String timerLabel;
int lastChimeHour = -1;
uint32_t chimeUntil = 0;
uint32_t lastCheck = 0;

BuzzerPattern pattern = BUZZ_NONE;
uint32_t patternStarted = 0;
uint8_t buzzerPinActive = 0;
bool buzzerLevel = false;

bool validBuzzerPin(uint8_t pin) {
  static const uint8_t allowed[] = {4, 5, 13, 14, 16, 17, 19, 21, 22, 23, 25, 26, 27, 32, 33};
  if (pin == config.dataPin) return false;
  for (uint8_t candidate : allowed) {
    if (candidate == pin) return true;
  }
  return false;
}

void buzzerWrite(bool on) {
  if (!buzzerPinActive || on == buzzerLevel) return;
  buzzerLevel = on;
  digitalWrite(buzzerPinActive, (on != config.buzzerActiveLow) ? HIGH : LOW);
}

void startPattern(BuzzerPattern next, uint32_t now) {
  if (!buzzerPinActive) return;
  pattern = next;
  patternStarted = now;
}

// Returns whether the buzzer should sound `elapsed` ms into a pattern; sets
// `finished` when a one-shot pattern is over.
bool patternLevel(BuzzerPattern p, uint32_t elapsed, bool &finished) {
  finished = false;
  switch (p) {
    case BUZZ_ALARM: {
      const uint32_t phase = elapsed % 1560;  // 4 x (120 on, 120 off), then 600 ms silence
      return phase < 960 && (phase % 240) < 120;
    }
    case BUZZ_CHIME:
      if (elapsed >= 400) { finished = true; return false; }
      return (elapsed % 200) < 80;
    case BUZZ_TEST:
      if (elapsed >= 1050) { finished = true; return false; }
      return (elapsed % 350) < 200;
    default:
      finished = true;
      return false;
  }
}

void startRing(const AlarmEntry &alarm, uint32_t now) {
  ring.active = true;
  ring.alarm = alarm;
  ring.startedMs = now;
  snoozePending = false;
  if (alarm.buzzer) startPattern(BUZZ_ALARM, now);
  lastRender = 0;
  Serial.println("Alarm ringing");
}

// Reminders the user attached to calendar events.
void serviceReminders(int32_t today, int minuteOfDay, uint32_t now) {
  bool any = false;
  for (const CalendarEvent &event : calendarEvents) {
    if (!event.enabled || !schedule::alertDue(event.year, event.month, event.day, event.repeat, event.interval,
                                              event.minute, event.alert, today, minuteOfDay)) continue;
    Notification note;
    note.text = reminderText(event, today, minuteOfDay);
    note.icon = eventIcon(event.type);
    note.color = event.color;
    note.repeats = 3;
    note.wake = true;
    pagesNotify(note);
    any = true;
  }
  if (any) startPattern(BUZZ_TEST, now);
}

}  // namespace

void setupBuzzer() {
  const uint8_t next = validBuzzerPin(config.buzzerPin) ? config.buzzerPin : 0;
  if (buzzerPinActive && buzzerPinActive != next) {
    digitalWrite(buzzerPinActive, config.buzzerActiveLow ? HIGH : LOW);
    pinMode(buzzerPinActive, INPUT);
  }
  buzzerPinActive = next;
  if (!buzzerPinActive) return;
  pinMode(buzzerPinActive, OUTPUT);
  buzzerLevel = true;
  buzzerWrite(false);
}

bool alarmRinging() { return ring.active; }

bool alarmStop() {
  const bool was = ring.active || snoozePending;
  ring.active = false;
  snoozePending = false;
  if (pattern == BUZZ_ALARM) pattern = BUZZ_NONE;
  buzzerWrite(false);
  lastRender = 0;
  return was;
}

bool alarmSnooze() {
  if (!ring.active) return false;
  const uint8_t minutes = ring.alarm.snoozeMinutes;
  alarmStop();
  snoozePending = true;
  snoozeAt = millis() + minutes * 60000UL;
  return true;
}

bool buttonStopsAlarm() {
  if (!ring.active && !snoozePending) return false;
  alarmStop();
  return true;
}

// ---- Timer ---------------------------------------------------------------------

void timerStart(uint32_t seconds, const String &label) {
  timerActive = seconds > 0;
  timerEndsAt = millis() + seconds * 1000UL;
  timerLabel = label;
  lastRender = 0;
}

bool timerRunning() { return timerActive; }

uint32_t timerRemainingSeconds() {
  if (!timerActive) return 0;
  const int32_t left = static_cast<int32_t>(timerEndsAt - millis());
  return left > 0 ? (static_cast<uint32_t>(left) + 999) / 1000 : 0;
}

const String &timerName() { return timerLabel; }

void buzzerNotify() { startPattern(BUZZ_CHIME, millis()); }

void buzzerTest() {
  if (!buzzerPinActive) setupBuzzer();
  startPattern(BUZZ_TEST, millis());
}

bool chimeFlashActive(uint32_t now) {
  return chimeUntil && static_cast<int32_t>(chimeUntil - now) > 0;
}

void serviceAlarms(uint32_t now) {
  // Buzzer pattern, evaluated every loop for accurate beeps.
  if (pattern != BUZZ_NONE) {
    bool finished;
    const bool on = patternLevel(pattern, now - patternStarted, finished);
    if (finished) pattern = BUZZ_NONE;
    buzzerWrite(on && !finished);
  }
  if (now - lastCheck < 250) return;
  lastCheck = now;

  if (ring.active && now - ring.startedMs >= ring.alarm.durationMinutes * 60000UL) alarmStop();
  if (snoozePending && deadlineReached(now, snoozeAt)) startRing(AlarmEntry(ring.alarm), now);
  if (timerActive && deadlineReached(now, timerEndsAt)) {
    timerActive = false;
    AlarmEntry done;
    done.label = timerLabel.isEmpty() ? String("Timer") : timerLabel;
    done.durationMinutes = 2;
    done.snoozeMinutes = 1;
    startRing(done, now);
  }
  if (chimeUntil && static_cast<int32_t>(now - chimeUntil) >= 0) {
    chimeUntil = 0;
    lastRender = 0;
  }

  struct tm t;
  if (!clockTime(&t)) return;
  const int32_t key = static_cast<int32_t>(t.tm_yday) * 1440 + t.tm_hour * 60 + t.tm_min;
  if (key != lastTriggerKey) {
    lastTriggerKey = key;
    const int32_t today = cal::daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    const int minute = t.tm_hour * 60 + t.tm_min;
    bool onceDone = false;
    for (AlarmEntry &alarm : alarms) {
      if (!alarm.enabled || schedule::minutesUntilAlarm(alarm.hour * 60 + alarm.minute, alarm.days, alarm.skipHolidays,
                                                        extras.holidayRegion.c_str(), today, minute) != 0) continue;
      startRing(alarm, now);
      if (!alarm.days) {
        alarm.enabled = false;
        onceDone = true;
      }
      break;
    }
    if (onceDone) storeAlarms();
    serviceReminders(today, minute, now);
  }
  if (extras.hourlyChime && t.tm_min == 0 && t.tm_hour != lastChimeHour) {
    lastChimeHour = t.tm_hour;
    const bool window = extras.chimeFrom <= extras.chimeTo
      ? t.tm_hour >= extras.chimeFrom && t.tm_hour <= extras.chimeTo
      : t.tm_hour >= extras.chimeFrom || t.tm_hour <= extras.chimeTo;
    if (window && !ring.active) {
      chimeUntil = now + 900;
      lastRender = 0;
      if (extras.hourlyBeep) startPattern(BUZZ_CHIME, now);
    }
  } else if (t.tm_min != 0) {
    lastChimeHour = -1;
  }
}

// Sunrise light: the matrix brightens from deep red to warm white during the
// minutes before an alarm. Returns 0 while no such alarm is near.
uint8_t sunriseLightLevel() {
  struct tm t;
  if (ring.active || !clockTime(&t)) return 0;
  const int32_t today = cal::daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  uint8_t level = 0;
  for (const AlarmEntry &alarm : alarms) {
    if (!alarm.enabled || !alarm.sunriseMinutes) continue;
    const int minutes = schedule::minutesUntilAlarm(alarm.hour * 60 + alarm.minute, alarm.days, alarm.skipHolidays,
                                                    extras.holidayRegion.c_str(), today, t.tm_hour * 60 + t.tm_min);
    if (minutes <= 0) continue;
    level = max(level, schedule::sunriseLevel(minutes * 60 - t.tm_sec, alarm.sunriseMinutes));
  }
  return level;
}

void drawAlarm(uint32_t now) {
  const bool phase = (now / 300) % 2;
  if (ring.alarm.flash) {
    const CRGB bg = phase ? CRGB(90, 20, 0) : CRGB(10, 2, 0);
    for (int y = 0; y < config.height; y++)
      for (int x = 0; x < config.width; x++) px(x, y, bg);
  }
  const int wobble = ((now / 150) % 4 == 1) ? 1 : ((now / 150) % 4 == 3) ? -1 : 0;
  drawMessageIcon(ICON_BELL, 0 + wobble, (config.height - 8) / 2, 0);
  struct tm t;
  String text;
  if (clockTime(&t)) {
    char buffer[12];
    snprintf(buffer, sizeof(buffer), "%02d:%02d", t.tm_hour, t.tm_min);
    text = buffer;
  }
  const int left = MESSAGE_ICON_W + 1;
  const bool showLabel = !ring.alarm.label.isEmpty() && ((now - ring.startedMs) / 3000) % 2 == 1;
  if (showLabel) {
    const int width = textPixelWidth(ring.alarm.label.c_str(), textlayout::FONT_LARGE);
    const int area = config.width - left;
    int x = left + (area - width) / 2;
    if (width > area) x = left + area - static_cast<int>(((now - ring.startedMs) % 3000) * (area + width) / 3000);
    drawTextClipped(ring.alarm.label.c_str(), x, textTopY(textlayout::FONT_LARGE), textlayout::FONT_LARGE,
                    CRGB(255, 220, 120), left, config.width, false);
  } else {
    const int width = textPixelWidth(text.c_str(), textlayout::FONT_SMALL);
    drawTextClipped(text.c_str(), left + (config.width - left - width) / 2, textTopY(textlayout::FONT_SMALL),
                    textlayout::FONT_SMALL, CRGB(255, 220, 120), left, config.width, false);
  }
}
