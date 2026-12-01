#include "Clock.h"

#include <cstdio>

#if defined(ESP_PLATFORM)
#include <Rtc.h>
#endif

namespace inkpop {
namespace clock {
namespace {

#if defined(ESP_PLATFORM)
freeink::Rtc rtc;
#endif
bool started = false;

const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool leap(uint16_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
uint8_t monthDays(uint16_t y, uint8_t m) {
  static const uint8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return static_cast<uint8_t>(m == 2 && leap(y) ? 29 : kDays[m - 1]);
}

}  // namespace

bool begin() {
#if defined(ESP_PLATFORM)
  started = rtc.begin();
#else
  started = true;
#endif
  return started;
}

bool now(Date* out) {
  if (!started) return false;
#if defined(ESP_PLATFORM)
  freeink::Rtc::DateTime dt;
  if (!rtc.now(dt) || dt.year < 2024) return false;  // never set: don't show a wrong date
  out->year = dt.year;
  out->month = dt.month;
  out->day = dt.day;
  out->hour = dt.hour;
  out->minute = dt.minute;
  out->weekday = dt.weekday;
  return true;
#else
  *out = Date{2026, 12, 5, 10, 52, 6};  // fixed time for desktop previews
  return true;
#endif
}

bool setFromUnix(int64_t localSeconds) {
  if (localSeconds < 1704067200LL) return false;  // before 2024: not a real time
  const int64_t days = localSeconds / 86400;
  const int64_t secs = localSeconds % 86400;
  const Date d = fromDayNumber(static_cast<uint32_t>(days - 10957));  // 10957 days from 1970 to 2000
#if defined(ESP_PLATFORM)
  if (!started) started = rtc.begin();
  if (!started) return false;
  freeink::Rtc::DateTime dt;
  dt.year = d.year;
  dt.month = d.month;
  dt.day = d.day;
  dt.hour = static_cast<uint8_t>(secs / 3600);
  dt.minute = static_cast<uint8_t>((secs / 60) % 60);
  dt.second = static_cast<uint8_t>(secs % 60);
  dt.weekday = static_cast<uint8_t>((days + 4) % 7);  // 1 Jan 1970 was a Thursday
  return rtc.set(dt);
#else
  (void)d;
  (void)secs;
  return true;
#endif
}

uint32_t dayNumber(const Date& d) {
  uint32_t n = 0;
  for (uint16_t y = 2000; y < d.year; ++y) n += leap(y) ? 366 : 365;
  for (uint8_t m = 1; m < d.month; ++m) n += monthDays(d.year, m);
  return n + d.day - 1;
}

Date fromDayNumber(uint32_t day) {
  Date d;
  d.year = 2000;
  while (true) {
    const uint32_t len = leap(d.year) ? 366 : 365;
    if (day < len) break;
    day -= len;
    ++d.year;
  }
  d.month = 1;
  while (day >= monthDays(d.year, d.month)) {
    day -= monthDays(d.year, d.month);
    ++d.month;
  }
  d.day = static_cast<uint8_t>(day + 1);
  return d;
}

void formatDate(const Date& d, char* out, int cap) {
  snprintf(out, cap, "%s %u", kMonths[(d.month - 1) % 12], static_cast<unsigned>(d.day));
}

namespace {
bool use24 = false;
}
void set24Hour(bool on) { use24 = on; }

void formatTime(const Date& d, char* out, int cap) {
  if (use24) {
    snprintf(out, cap, "%02u:%02u", static_cast<unsigned>(d.hour), static_cast<unsigned>(d.minute));
    return;
  }
  const unsigned h12 = d.hour % 12 == 0 ? 12 : d.hour % 12;
  snprintf(out, cap, "%u:%02u %s", h12, static_cast<unsigned>(d.minute), d.hour < 12 ? "AM" : "PM");
}

}  // namespace clock
}  // namespace inkpop
