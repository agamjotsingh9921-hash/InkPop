#pragma once
// Achievements: badges earned from reading (pages, time, finished books,
// streaks, when you read...). Worked out from the saved stats, so nothing
// extra has to be tracked except a few small counters.

#include <cstdint>

#include "ReadingStats.h"
#include "Ui.h"

namespace inkpop {

struct AchievementInputs {
  GlobalStats stats;
  int finishedBooks = 0;
  int startedBooks = 0;
  int bookmarks = 0;     // in the open book (counted when bookmarks change)
  int highlights = 0;    // all highlights saved
  bool usedRandomPick = false;
  bool usedBeam = false;
};

constexpr int kAchievementCount = 18;

struct AchievementState {
  const char* name;
  const char* description;
  uint32_t value;   // progress so far
  uint32_t target;  // needed to unlock
  bool unlocked() const { return value >= target; }
};

AchievementState achievement(int i, const AchievementInputs& in);
// Bit i set = achievement i unlocked.
uint32_t unlockedMask(const AchievementInputs& in);
int unlockedCount(uint32_t mask);

// The achievements page, `page` 0 or 1 (9 per page).
constexpr int kAchievementsPerPage = 9;
void drawAchievementsPage(Ui& ui, const AchievementInputs& in, int page);
// The "Achievement unlocked" screen for the achievements in `newMask`.
void drawUnlocked(Ui& ui, const AchievementInputs& in, uint32_t newMask);

// Small badge: a seal with a star when unlocked, a dashed ring when not.
void drawBadge(Ui& ui, int16_t cx, int16_t cy, int16_t r, bool unlocked, int index);

}  // namespace inkpop
