#pragma once
// The home screen: the book you're reading (cover, title, author, progress and
// reading stats) with a big "Continue reading" button, and a way into the
// library. Plus the full reading-stats page.

#include "Covers.h"
#include "ReadingStats.h"
#include "Ui.h"

namespace inkpop {

struct HomeView {
  const char* bookPath;  // nullptr when no book has been opened yet
  BookCard card;
  BookStats stats;
  uint16_t streak = 0;  // days in a row with reading
  int focus = -1;       // buttons-only readers: 0 Continue, 1 Library, 2 Settings, 3 Stats
  bool readToday = true;  // false: the streak is from yesterday and ends unless you read today
  int bestOrigami = -1; // your "best" figure (chosen in the collection, else the best earned), -1 = none yet
};

void drawHome(Ui& ui, const HomeView& view);

enum class HomeHit : uint8_t { None, Continue, Library, Stats, Settings };
HomeHit homeHit(const Ui& ui, bool hasBook, int16_t x, int16_t y);
// The target for a focus index (buttons-only readers).
HomeHit homeFocusHit(bool hasBook, int focus);
int homeFocusCount(bool hasBook);

// The reading-stats page: totals, streaks, and when you read.
void drawStatsPage(Ui& ui, const GlobalStats& global, const HomeView& current, int achieved, int achievements);
// The "Achievements" button at the bottom of the stats page.
bool statsAchievementsHit(const Ui& ui, int16_t x, int16_t y);
bool statsOrigamiHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
