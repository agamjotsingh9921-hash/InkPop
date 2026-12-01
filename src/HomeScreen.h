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
};

void drawHome(Ui& ui, const HomeView& view);

enum class HomeHit : uint8_t { None, Continue, Library, Stats, Settings };
HomeHit homeHit(const Ui& ui, bool hasBook, int16_t x, int16_t y);

// The reading-stats page: totals, streaks, and when you read.
void drawStatsPage(Ui& ui, const GlobalStats& global, const HomeView& current, int achieved, int achievements);
// The "Achievements" button at the bottom of the stats page.
bool statsAchievementsHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
