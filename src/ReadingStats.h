#pragma once
// Reading statistics: time spent reading (only while pages are turning), pages,
// sessions, start date and streaks, per book and across all books. Saved on
// the SD card in /.inkpop/.

#include <WString.h>

#include <cstdint>

namespace inkpop {

struct BookStats {
  uint32_t seconds = 0;   // active reading time
  uint32_t pages = 0;     // page turns
  uint16_t sessions = 0;  // times the book was opened
  uint32_t startDay = 0;  // day number (Clock.h) of the first session; 0 = unknown
  uint32_t lastDay = 0;
};

struct GlobalStats {
  uint32_t seconds = 0;
  uint32_t pages = 0;
  uint32_t timeOfDay[4] = {0, 0, 0, 0};  // morning, afternoon, evening, night (seconds)
  uint32_t weekday[7] = {0, 0, 0, 0, 0, 0, 0};  // Sunday..Saturday (seconds)
  uint32_t lastDay = 0;      // last day with reading
  uint16_t streak = 0;       // days in a row, ending on lastDay
  uint16_t bestStreak = 0;
  // Added in 1.2 (older saved stats simply lack them): reading time so far
  // today, so a day counts for the streak only after a real minute of it.
  uint32_t todayDay = 0;
  uint32_t todaySeconds = 0;
};

// Reading needed in a day before it counts for the streak.
constexpr uint32_t kStreakDaySeconds = 60;

// Tracks the open book. Call start() when a book opens, pageTurned() on every
// page turn, and save() whenever the position is saved.
class ReadingTracker {
 public:
  void start(const char* bookPath);
  void pageTurned();
  void save();
  void stop();  // saves and forgets the book

  const BookStats& book() const { return book_; }
  const GlobalStats& global() const { return global_; }
  bool active() const { return path_.length() > 0; }

 private:
  void credit(uint32_t seconds);

  String path_;
  BookStats book_;
  GlobalStats global_;
  unsigned long lastActivityMs_ = 0;
};

// Loads saved stats without tracking (home screen, stats page).
bool loadBookStats(const char* bookPath, BookStats* out);
bool loadGlobalStats(GlobalStats* out);

// Ready-to-show values for a book at `percent` progress.
struct StatsSummary {
  char readTime[16] = "";    // "2h 59m"
  char timeLeft[16] = "";    // "11h 55m", or "-" before there's enough data
  char dailyAvg[16] = "";    // "4 min"
  char pagesPerMin[16] = ""; // "0.9"
  char started[16] = "";     // "40 days" ago, or "Today"
  char finish[16] = "";      // estimated finish date "May 9", or "-"
};
StatsSummary summarize(const BookStats& s, int percent);

void formatDuration(uint32_t seconds, char* out, int cap);  // "2h 59m", "4 min"

}  // namespace inkpop
