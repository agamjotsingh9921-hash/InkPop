#include "ReadingStats.h"

#include <Arduino.h>
#include <SDCardManager.h>

#include <cstring>

#include "BookIo.h"
#include "Clock.h"

namespace inkpop {
namespace {

constexpr uint32_t kMagic = 0x53504B49;  // "IKPS"
constexpr uint32_t kVersion = 1;
constexpr const char* kGlobalPath = "/.inkpop/stats.bin";
// A gap longer than this between page turns is a break, not reading; it
// still earns a short credit for reading the page itself.
constexpr uint32_t kMaxPageSeconds = 120;
constexpr uint32_t kBreakCredit = 30;

void bookPath(const char* book, char* out, size_t cap) {
  snprintf(out, cap, "/.inkpop/pos/%08lx.sta", static_cast<unsigned long>(pathId(book)));
}

template <typename T>
bool readRecord(const char* path, T* out) {
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return false;
  uint32_t head[2] = {0, 0};
  // Records written by older versions can be shorter (fields were added at
  // the end): the missing fields keep their defaults.
  const bool ok = f.read(head, sizeof(head)) == sizeof(head) && head[0] == kMagic && head[1] == kVersion &&
                  f.read(out, sizeof(T)) >= 16;
  f.close();
  return ok;
}

template <typename T>
void writeRecord(const char* path, const T& value) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) {
    Serial.printf("[inkpop] cannot write %s\n", path);
    return;
  }
  const uint32_t head[2] = {kMagic, kVersion};
  f.write(reinterpret_cast<const uint8_t*>(head), sizeof(head));
  f.write(reinterpret_cast<const uint8_t*>(&value), sizeof(T));
  f.close();
}

// Day number of today, or 0 when the clock isn't set.
uint32_t today(Date* d = nullptr) {
  Date now;
  if (!clock::now(&now)) return 0;
  if (d != nullptr) *d = now;
  return clock::dayNumber(now) + 1;  // +1 so that 0 can mean "unknown"
}

}  // namespace

void formatDuration(uint32_t seconds, char* out, int cap) {
  const uint32_t minutes = (seconds + 30) / 60;
  if (minutes < 60) {
    snprintf(out, cap, "%lu min", static_cast<unsigned long>(minutes));
  } else {
    snprintf(out, cap, "%luh %02lum", static_cast<unsigned long>(minutes / 60), static_cast<unsigned long>(minutes % 60));
  }
}

bool loadBookStats(const char* bookPath_, BookStats* out) {
  char path[48];
  bookPath(bookPath_, path, sizeof(path));
  return readRecord(path, out);
}

bool loadGlobalStats(GlobalStats* out) { return readRecord(kGlobalPath, out); }

void ReadingTracker::start(const char* bookPath_) {
  if (active()) stop();
  path_ = bookPath_;
  book_ = BookStats();
  loadBookStats(bookPath_, &book_);
  global_ = GlobalStats();
  loadGlobalStats(&global_);
  ++book_.sessions;
  const uint32_t day = today();
  if (book_.startDay == 0) book_.startDay = day;
  lastActivityMs_ = millis();
}

void ReadingTracker::credit(uint32_t seconds) {
  if (seconds == 0) return;
  Date now;
  const uint32_t day = today(&now);
  book_.seconds += seconds;
  global_.seconds += seconds;
  if (day != 0) {
    book_.lastDay = day;
    const int bucket = now.hour >= 5 && now.hour < 12 ? 0 : now.hour >= 12 && now.hour < 17 ? 1 : now.hour >= 17 && now.hour < 21 ? 2 : 3;
    global_.timeOfDay[bucket] += seconds;
    global_.weekday[now.weekday % 7] += seconds;
    // Streak: days in a row with at least a minute of reading (opening a
    // book for a moment, or a quick test, doesn't count).
    if (global_.todayDay != day) {
      global_.todayDay = day;
      global_.todaySeconds = 0;
    }
    global_.todaySeconds += seconds;
    if (global_.lastDay != day && global_.todaySeconds >= kStreakDaySeconds) {
      global_.streak = global_.lastDay + 1 == day ? static_cast<uint16_t>(global_.streak + 1) : 1;
      global_.lastDay = day;
      if (global_.streak > global_.bestStreak) global_.bestStreak = global_.streak;
    }
  }
}

void ReadingTracker::pageTurned() {
  if (!active()) return;
  const unsigned long nowMs = millis();
  const uint32_t gap = static_cast<uint32_t>((nowMs - lastActivityMs_) / 1000);
  lastActivityMs_ = nowMs;
  credit(gap <= kMaxPageSeconds ? gap : kBreakCredit);
  ++book_.pages;
  ++global_.pages;
}

void ReadingTracker::save() {
  if (!active()) return;
  char path[48];
  bookPath(path_.c_str(), path, sizeof(path));
  writeRecord(path, book_);
  writeRecord(kGlobalPath, global_);
}

void ReadingTracker::stop() {
  if (!active()) return;
  // Count the page being read when the book closes.
  const uint32_t gap = static_cast<uint32_t>((millis() - lastActivityMs_) / 1000);
  credit(gap <= kMaxPageSeconds ? gap : kBreakCredit);
  save();
  path_ = "";
}

StatsSummary summarize(const BookStats& s, int percent) {
  StatsSummary out;
  formatDuration(s.seconds, out.readTime, sizeof(out.readTime));
  const uint32_t day = today();
  const uint32_t days = s.startDay != 0 && day >= s.startDay ? day - s.startDay + 1 : 1;
  formatDuration(s.seconds / days, out.dailyAvg, sizeof(out.dailyAvg));
  if (s.seconds >= 60) {
    snprintf(out.pagesPerMin, sizeof(out.pagesPerMin), "%.1f", s.pages * 60.0f / s.seconds);
  } else {
    strcpy(out.pagesPerMin, "-");
  }
  if (s.startDay == 0 || day == 0) {
    strcpy(out.started, "-");
  } else if (days <= 1) {
    strcpy(out.started, "Today");
  } else {
    snprintf(out.started, sizeof(out.started), "%lu days", static_cast<unsigned long>(days - 1));
  }
  // Time left from the pace so far: seconds per percent times percent left.
  if (percent >= 2 && percent < 100 && s.seconds >= 120) {
    const uint32_t left = static_cast<uint32_t>(static_cast<uint64_t>(s.seconds) * (100 - percent) / percent);
    formatDuration(left, out.timeLeft, sizeof(out.timeLeft));
    const uint32_t perDay = s.seconds / days;
    if (day != 0 && perDay > 0) {
      const Date finish = clock::fromDayNumber(day - 1 + (left + perDay - 1) / perDay);
      clock::formatDate(finish, out.finish, sizeof(out.finish));
    } else {
      strcpy(out.finish, "-");
    }
  } else {
    strcpy(out.timeLeft, percent >= 100 ? "Done" : "-");
    strcpy(out.finish, "-");
  }
  return out;
}

}  // namespace inkpop
