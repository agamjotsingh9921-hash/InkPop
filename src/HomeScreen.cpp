#include "HomeScreen.h"

#include "Origami.h"

namespace inkpop {
namespace {

constexpr int16_t kPad = 16;
constexpr int16_t kCoverY = kStatusBarH + 18;
constexpr int16_t kStatRowH = 66;

Rect coverRect() { return Rect{kPad, kCoverY, kThumbW, kThumbH}; }
Rect statsRect(const Ui& ui) {
  const int16_t x = static_cast<int16_t>(kPad + kThumbW + 18);
  return Rect{x, kCoverY, static_cast<int16_t>(ui.width() - x - kPad), kThumbH};
}
Rect continueRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(ui.height() - 146), static_cast<int16_t>(ui.width() - 2 * kPad), 62};
}
Rect libraryRect(const Ui& ui, bool hasBook) {
  if (!hasBook) {
    return Rect{kPad, static_cast<int16_t>(ui.height() / 2 + 40), static_cast<int16_t>(ui.width() - 2 * kPad), 62};
  }
  return Rect{kPad, static_cast<int16_t>(ui.height() - 72), static_cast<int16_t>((ui.width() - 2 * kPad - 12) * 3 / 5), 52};
}
Rect settingsRect(const Ui& ui, bool hasBook) {
  const Rect lib = libraryRect(ui, hasBook);
  if (!hasBook) {
    return Rect{static_cast<int16_t>(ui.width() / 2 - 90), static_cast<int16_t>(lib.y + lib.height + 16), 180, 48};
  }
  const int16_t x = static_cast<int16_t>(lib.x + lib.width + 12);
  return Rect{x, lib.y, static_cast<int16_t>(ui.width() - kPad - x), lib.height};
}

void focusFrame(Ui& ui, const Rect& r) {
  ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 5), static_cast<int16_t>(r.y - 5), static_cast<int16_t>(r.width + 10),
                          static_cast<int16_t>(r.height + 10)},
                     Paint::solid(Color::Black), 3, 12);
}

bool inside(const Rect& r, int16_t x, int16_t y) {
  return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

void button(Ui& ui, const Rect& r, const char* label, bool filled) {
  if (filled) {
    ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
  } else {
    ui.canvas().stroke(r, Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2));
  }
  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label, FontUi, TextAlign::Center,
          filled);
}

// One stat: a big value with a small label under it.
void stat(Ui& ui, const Rect& col, int row, const char* value, const char* label) {
  const int16_t y = static_cast<int16_t>(col.y + row * kStatRowH);
  ui.text(Rect{col.x, y, col.width, ui.lineHeight(FontTitle)}, value, FontTitle, TextAlign::Right);
  ui.text(Rect{col.x, static_cast<int16_t>(y + ui.lineHeight(FontTitle) - 4), col.width, ui.lineHeight(FontSmall)},
          label, FontSmall, TextAlign::Right);
}

// The Origami Fold streak: the paper figure with the streak and the next fold.
constexpr int16_t kOrigamiH = 84;
void streakBox(Ui& ui, int16_t y, uint16_t streak, int bestOrigami, bool readToday) {
  const int stage = origamiStageFor(streak);
  drawOrigamiProgress(ui, streak, kPad, y, kOrigamiH);
  const int16_t tx = static_cast<int16_t>(kPad + kOrigamiH + 12);
  constexpr int16_t kBadge = 54;  // your best figure, at the right
  const bool badge = bestOrigami >= 1;
  const int16_t tw = static_cast<int16_t>(ui.width() - tx - kPad - (badge ? kBadge + 10 : 0));
  if (badge) {
    const int16_t bx = static_cast<int16_t>(ui.width() - kPad - kBadge);
    drawOrigami(ui, bestOrigami, bx, static_cast<int16_t>(y + 2), kBadge);
    ui.text(Rect{static_cast<int16_t>(bx - 8), static_cast<int16_t>(y + kBadge + 4), static_cast<int16_t>(kBadge + 16),
                 ui.lineHeight(FontSmall)},
            "Best", FontSmall, TextAlign::Center);
  }
  char text[64];
  if (streak == 0) {
    snprintf(text, sizeof(text), "No streak yet");
  } else {
    snprintf(text, sizeof(text), streak == 1 ? "1-day streak" : "%u-day streak", static_cast<unsigned>(streak));
  }
  ui.text(Rect{tx, static_cast<int16_t>(y + 10), tw, ui.lineHeight(FontUi)}, text, FontUi);
  if (streak == 0) {
    snprintf(text, sizeof(text), "Read today to make the first fold");
  } else if (!readToday) {
    snprintf(text, sizeof(text), "Read today to keep your streak");
  } else if (origamiNextDays(stage) > 0) {
    const unsigned left = origamiNextDays(stage) - streak;
    snprintf(text, sizeof(text), "%s  \xC2\xB7  %s in %u day%s", origamiName(stage), origamiNextName(stage), left,
             left == 1 ? "" : "s");
  } else {
    snprintf(text, sizeof(text), "%s  \xC2\xB7  fully folded!", origamiName(stage));
  }
  ui.text(Rect{tx, static_cast<int16_t>(y + 14 + ui.lineHeight(FontUi)), tw, ui.lineHeight(FontSmall)}, text, FontSmall);
}

// A horizontal bar chart row: label, bar, value.
void barRow(Ui& ui, int16_t y, const char* label, uint32_t value, uint32_t max) {
  const int16_t w = ui.width();
  const int16_t labelW = 110;
  const int16_t barX = static_cast<int16_t>(kPad + labelW);
  const int16_t barW = static_cast<int16_t>(w - barX - kPad - 80);
  ui.text(Rect{kPad, y, labelW, ui.lineHeight(FontSmall)}, label, FontSmall);
  const int16_t filled = max > 0 ? static_cast<int16_t>(static_cast<uint64_t>(barW) * value / max) : 0;
  ui.canvas().stroke(Rect{barX, static_cast<int16_t>(y + 3), barW, 14}, Paint::solid(Color::Black), 1);
  if (filled > 0) ui.fill(Rect{barX, static_cast<int16_t>(y + 3), filled, 14}, Color::Black);
  char v[16];
  formatDuration(value, v, sizeof(v));
  ui.text(Rect{static_cast<int16_t>(barX + barW + 8), y, 72, ui.lineHeight(FontSmall)}, v, FontSmall,
          TextAlign::Right);
}

}  // namespace

void drawHome(Ui& ui, const HomeView& view) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();

  if (view.bookPath == nullptr) {
    ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 80), static_cast<int16_t>(w - 2 * kPad),
                 ui.lineHeight(FontTitle)},
            "Welcome to InkPop", FontTitle, TextAlign::Center);
    ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 20), static_cast<int16_t>(w - 2 * kPad), 24},
            "Pick a book to start reading", FontSmall, TextAlign::Center);
    button(ui, libraryRect(ui, false), "Open library", true);
    button(ui, settingsRect(ui, false), "Settings", false);
    if (view.focus >= 0) focusFrame(ui, view.focus == 0 ? libraryRect(ui, false) : settingsRect(ui, false));
    return;
  }

  // Cover on the left: the saved thumbnail, or a plain title cover.
  const Rect cover = coverRect();
  if (!drawThumb(ui, view.bookPath, cover.x, cover.y)) {
    drawPlainCover(ui, cover, view.card.title.c_str(), view.card.author.c_str());
  }
  ui.canvas().stroke(cover, Paint::solid(Color::Black), 2);

  // Stats column on the right.
  const Rect col = statsRect(ui);
  const StatsSummary s = summarize(view.stats, view.card.percent);
  char pct[8];
  snprintf(pct, sizeof(pct), "%d%%", view.card.percent);
  stat(ui, col, 0, s.readTime, "Reading time");
  stat(ui, col, 1, s.timeLeft, "Time left");
  stat(ui, col, 2, pct, "Progress");
  stat(ui, col, 3, s.dailyAvg, "Daily average");
  stat(ui, col, 4, s.pagesPerMin, "Pages / min");
  stat(ui, col, 5, s.finish, "Est. finish");

  // Title, author, streak.
  int16_t y = static_cast<int16_t>(cover.y + cover.height + 12);
  TextStyle titleStyle;
  titleStyle.font = FontUi;
  titleStyle.maxLines = 2;
  ui.canvas().text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), static_cast<int16_t>(ui.lineHeight(FontUi) * 2)},
                   view.card.title.c_str(), titleStyle);
  y = static_cast<int16_t>(y + ui.lineHeight(FontUi) * 2);
  if (view.card.author.length() > 0) {
    ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, view.card.author.c_str(),
            FontSmall);
  }
  ui.progressRing(static_cast<int16_t>(w - kPad - 12), static_cast<int16_t>(y + 10), 12, 4, view.card.percent);
  streakBox(ui, static_cast<int16_t>(continueRect(ui).y - kOrigamiH - 10), view.streak, view.bestOrigami, view.readToday);

  button(ui, continueRect(ui), "Continue reading", true);
  button(ui, libraryRect(ui, true), "Library", false);
  button(ui, settingsRect(ui, true), "Settings", false);
  if (view.focus >= 0) {
    const Rect targets[4] = {continueRect(ui), libraryRect(ui, true), settingsRect(ui, true), statsRect(ui)};
    focusFrame(ui, targets[view.focus > 3 ? 0 : view.focus]);
  }
}

int homeFocusCount(bool hasBook) { return hasBook ? 4 : 2; }

HomeHit homeFocusHit(bool hasBook, int focus) {
  if (!hasBook) return focus == 0 ? HomeHit::Library : HomeHit::Settings;
  static const HomeHit kOrder[4] = {HomeHit::Continue, HomeHit::Library, HomeHit::Settings, HomeHit::Stats};
  return kOrder[focus < 0 || focus > 3 ? 0 : focus];
}

HomeHit homeHit(const Ui& ui, bool hasBook, int16_t x, int16_t y) {
  if (inside(libraryRect(ui, hasBook), x, y)) return HomeHit::Library;
  if (inside(settingsRect(ui, hasBook), x, y)) return HomeHit::Settings;
  if (!hasBook) return HomeHit::None;
  if (inside(statsRect(ui), x, y)) return HomeHit::Stats;
  if (inside(continueRect(ui), x, y) || inside(coverRect(), x, y)) return HomeHit::Continue;
  return HomeHit::None;
}

// Stats page bottom: Achievements (left, wider) and Origami (right).
Rect achievementsRect(const Ui& ui) {
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - 12) * 3 / 5);
  return Rect{kPad, static_cast<int16_t>(ui.height() - 66), w, 52};
}
Rect origamiRect(const Ui& ui) {
  const Rect a = achievementsRect(ui);
  const int16_t x = static_cast<int16_t>(a.x + a.width + 12);
  return Rect{x, a.y, static_cast<int16_t>(ui.width() - kPad - x), a.height};
}

bool statsAchievementsHit(const Ui& ui, int16_t x, int16_t y) { return inside(achievementsRect(ui), x, y); }
bool statsOrigamiHit(const Ui& ui, int16_t x, int16_t y) { return inside(origamiRect(ui), x, y); }

void drawStatsPage(Ui& ui, const GlobalStats& g, const HomeView& current, int achieved, int achievements) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  int16_t y = static_cast<int16_t>(kStatusBarH + 14);
  ui.text(Rect{kPad, y, 30, ui.lineHeight(FontTitle)}, "<", FontTitle);
  ui.text(Rect{static_cast<int16_t>(kPad + 30), y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)},
          "Reading stats", FontTitle);
  y = static_cast<int16_t>(y + ui.lineHeight(FontTitle) + 10);
  ui.hline(kPad, y, static_cast<int16_t>(w - 2 * kPad), 2);
  y = static_cast<int16_t>(y + 16);

  // Four totals in a 2x2 grid.
  char total[16], pages[16], streak[16], best[16];
  formatDuration(g.seconds, total, sizeof(total));
  snprintf(pages, sizeof(pages), "%lu", static_cast<unsigned long>(g.pages));
  snprintf(streak, sizeof(streak), "%u days", static_cast<unsigned>(g.streak));
  snprintf(best, sizeof(best), "%u days", static_cast<unsigned>(g.bestStreak));
  const char* values[4] = {total, pages, streak, best};
  const char* labels[4] = {"Total reading", "Pages turned", "Current streak", "Best streak"};
  const int16_t cellW = static_cast<int16_t>((w - 2 * kPad) / 2);
  for (int i = 0; i < 4; ++i) {
    const int16_t cx = static_cast<int16_t>(kPad + (i % 2) * cellW);
    const int16_t cy = static_cast<int16_t>(y + (i / 2) * 66);
    ui.text(Rect{cx, cy, cellW, ui.lineHeight(FontTitle)}, values[i], FontTitle);
    ui.text(Rect{cx, static_cast<int16_t>(cy + ui.lineHeight(FontTitle) - 4), cellW, ui.lineHeight(FontSmall)},
            labels[i], FontSmall);
  }
  y = static_cast<int16_t>(y + 2 * 66 + 10);

  // When you read: time of day and day of week.
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, "Time of day", FontUi);
  y = static_cast<int16_t>(y + ui.lineHeight(FontUi) + 6);
  const char* tod[4] = {"Morning", "Afternoon", "Evening", "Night"};
  uint32_t maxTod = 1;
  for (uint32_t v : g.timeOfDay) maxTod = v > maxTod ? v : maxTod;
  for (int i = 0; i < 4; ++i) barRow(ui, static_cast<int16_t>(y + i * 26), tod[i], g.timeOfDay[i], maxTod);
  y = static_cast<int16_t>(y + 4 * 26 + 12);

  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, "Day of week", FontUi);
  y = static_cast<int16_t>(y + ui.lineHeight(FontUi) + 6);
  const char* dow[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
  uint32_t maxDow = 1;
  for (uint32_t v : g.weekday) maxDow = v > maxDow ? v : maxDow;
  for (int i = 0; i < 7; ++i) {
    const int idx = (i + 1) % 7;  // weekday[] starts on Sunday; list Monday first
    barRow(ui, static_cast<int16_t>(y + i * 26), dow[i], g.weekday[idx], maxDow);
  }
  y = static_cast<int16_t>(y + 7 * 26 + 8);

  char ach[48];
  snprintf(ach, sizeof(ach), "Achievements %d/%d", achieved, achievements);
  button(ui, achievementsRect(ui), ach, true);
  button(ui, origamiRect(ui), "Origami", false);
  if (current.bookPath != nullptr && y + 40 < achievementsRect(ui).y) {
    char line[96];
    char read[16];
    formatDuration(current.stats.seconds, read, sizeof(read));
    snprintf(line, sizeof(line), "%s: %s over %u sessions", current.card.title.c_str(), read,
             static_cast<unsigned>(current.stats.sessions));
    ui.hline(kPad, y, static_cast<int16_t>(w - 2 * kPad));
    ui.text(Rect{kPad, static_cast<int16_t>(y + 8), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, line,
            FontSmall);
  }
}

}  // namespace inkpop
