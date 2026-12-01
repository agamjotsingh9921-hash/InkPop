#pragma once
// Date and time from the X4 Pro's clock chip, plus small calendar helpers
// (day numbers) used by the status bar and reading stats.

#include <cstdint>

namespace inkpop {

struct Date {
  uint16_t year = 2000;
  uint8_t month = 1;  // 1..12
  uint8_t day = 1;
  uint8_t hour = 0;
  uint8_t minute = 0;
  uint8_t weekday = 0;  // 0 = Sunday
};

namespace clock {

bool begin();
// Current date and time; false when the clock isn't set or can't be read.
bool now(Date* out);

// Days since 1 January 2000, and back.
uint32_t dayNumber(const Date& d);
Date fromDayNumber(uint32_t day);

// "Dec 5", "10:52 AM"
void formatDate(const Date& d, char* out, int cap);
void formatTime(const Date& d, char* out, int cap);
// Sets the clock from local time in seconds since 1 Jan 1970 (e.g. a phone's
// time minus its time-zone offset). False if the clock chip can't be written.
bool setFromUnix(int64_t localSeconds);
// 24-hour clock (Settings).
void set24Hour(bool on);

}  // namespace clock
}  // namespace inkpop
