#include "Achievements.h"

#include <cmath>

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kRowH = 70;

inline void setPixel(Ui& ui, int16_t lx, int16_t ly, bool black) {
  if (lx < 0 || ly < 0 || lx >= ui.width() || ly >= ui.height()) return;
  const int16_t px = ly;
  const int16_t py = static_cast<int16_t>(ui.panelHeight() - 1 - lx);
  uint8_t& byte = ui.framebuffer()[py * ui.panelWidthBytes() + px / 8];
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (px % 8));
  byte = black ? static_cast<uint8_t>(byte & ~mask) : static_cast<uint8_t>(byte | mask);
}

// Point-in-polygon for the star.
bool inPoly(const float* xs, const float* ys, int n, float x, float y) {
  bool in = false;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    if ((ys[i] > y) != (ys[j] > y) && x < (xs[j] - xs[i]) * (y - ys[i]) / (ys[j] - ys[i]) + xs[i]) in = !in;
  }
  return in;
}
}  // namespace

AchievementState achievement(int i, const AchievementInputs& in) {
  const GlobalStats& g = in.stats;
  const uint32_t weekend = g.weekday[0] + g.weekday[6];
  switch (i) {
    case 0: return {"First page", "Turn your first page", g.pages, 1};
    case 1: return {"Page turner", "Turn 1,000 pages", g.pages, 1000};
    case 2: return {"Paper mountain", "Turn 10,000 pages", g.pages, 10000};
    case 3: return {"First hour", "Read for 1 hour in total", g.seconds / 60, 60};
    case 4: return {"Ten hours", "Read for 10 hours in total", g.seconds / 60, 600};
    case 5: return {"Hundred hours", "Read for 100 hours in total", g.seconds / 3600, 100};
    case 6: return {"The End", "Finish a book", static_cast<uint32_t>(in.finishedBooks), 1};
    case 7: return {"Shelf clearer", "Finish 5 books", static_cast<uint32_t>(in.finishedBooks), 5};
    case 8: return {"Library legend", "Finish 20 books", static_cast<uint32_t>(in.finishedBooks), 20};
    case 9: return {"Explorer", "Start 10 different books", static_cast<uint32_t>(in.startedBooks), 10};
    case 10: return {"Paper boat", "Read 10 days in a row", g.bestStreak, 10};
    case 11: return {"Paper crane", "Read 45 days in a row", g.bestStreak, 45};
    case 12: return {"Paper dragon", "Read 150 days in a row", g.bestStreak, 150};
    case 13: return {"Night owl", "Read 1 hour late at night", g.timeOfDay[3] / 60, 60};
    case 14: return {"Early bird", "Read 1 hour in the morning", g.timeOfDay[0] / 60, 60};
    case 15: return {"Weekend reader", "Read 3 hours on weekends", weekend / 60, 180};
    case 16: return {"Lucky dip", "Open a random pick", in.usedRandomPick ? 1u : 0u, 1};
    case 17: return {"Highlighter", "Save 10 highlights", static_cast<uint32_t>(in.highlights), 10};
  }
  return {"", "", 0, 1};
}

uint32_t unlockedMask(const AchievementInputs& in) {
  uint32_t m = 0;
  for (int i = 0; i < kAchievementCount; ++i) {
    if (achievement(i, in).unlocked()) m |= 1u << i;
  }
  return m;
}

int unlockedCount(uint32_t mask) {
  int n = 0;
  for (; mask != 0; mask &= mask - 1) ++n;
  return n;
}

void drawBadge(Ui& ui, int16_t cx, int16_t cy, int16_t r, bool unlocked, int index) {
  // A seal with 12 scallops; a five-pointed star inside when unlocked.
  float sx[10], sy[10];
  for (int k = 0; k < 10; ++k) {
    const float a = -1.5707963f + k * 3.1415926f / 5;
    const float rr = (k % 2 == 0 ? 0.62f : 0.26f) * r;
    sx[k] = cx + rr * cosf(a);
    sy[k] = cy + rr * sinf(a);
  }
  for (int16_t dy = -r; dy <= r; ++dy) {
    for (int16_t dx = -r; dx <= r; ++dx) {
      const float ang = atan2f(dy, dx);
      const float edge = r * (0.9f + 0.1f * cosf(12 * ang));
      const float d = sqrtf(static_cast<float>(dx * dx + dy * dy));
      if (d > edge) continue;
      const int16_t x = static_cast<int16_t>(cx + dx), y = static_cast<int16_t>(cy + dy);
      if (unlocked) {
        // Black seal, a thin white ring inside the edge, a white star.
        const bool star = inPoly(sx, sy, 10, x + 0.5f, y + 0.5f);
        const bool innerRing = d > edge - 7 && d <= edge - 5;
        setPixel(ui, x, y, !(star || innerRing));
      } else {
        // Locked: a dashed outline only.
        if (d > edge - 2 && (static_cast<int>((ang + 3.2f) * 6) % 2 == 0)) setPixel(ui, x, y, true);
      }
    }
  }
  if (!unlocked) {
    char num[4];
    snprintf(num, sizeof(num), "?");
    ui.text(Rect{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - ui.lineHeight(FontSmall) / 2),
                 static_cast<int16_t>(2 * r), ui.lineHeight(FontSmall)},
            num, FontSmall, TextAlign::Center);
  }
  (void)index;
}

void drawAchievementsPage(Ui& ui, const AchievementInputs& in, int page) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  int16_t y = static_cast<int16_t>(kStatusBarH + 14);
  ui.text(Rect{kPad, y, 30, ui.lineHeight(FontTitle)}, "<", FontTitle);
  ui.text(Rect{static_cast<int16_t>(kPad + 30), y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)},
          "Achievements", FontTitle);
  char count[24];
  snprintf(count, sizeof(count), "%d of %d", unlockedCount(unlockedMask(in)), kAchievementCount);
  ui.text(Rect{kPad, static_cast<int16_t>(y + 12), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, count,
          FontSmall, TextAlign::Right);
  y = static_cast<int16_t>(y + ui.lineHeight(FontTitle) + 10);
  ui.hline(kPad, y, static_cast<int16_t>(w - 2 * kPad), 2);
  y = static_cast<int16_t>(y + 6);

  for (int k = 0; k < kAchievementsPerPage; ++k) {
    const int i = page * kAchievementsPerPage + k;
    if (i >= kAchievementCount) break;
    const AchievementState a = achievement(i, in);
    const int16_t ry = static_cast<int16_t>(y + k * kRowH);
    drawBadge(ui, static_cast<int16_t>(kPad + 26), static_cast<int16_t>(ry + kRowH / 2), 26, a.unlocked(), i);
    const int16_t tx = static_cast<int16_t>(kPad + 66);
    const int16_t tw = static_cast<int16_t>(w - tx - kPad);
    ui.text(Rect{tx, static_cast<int16_t>(ry + 8), tw, ui.lineHeight(FontUi)}, a.name, FontUi);
    ui.text(Rect{tx, static_cast<int16_t>(ry + 12 + ui.lineHeight(FontUi)), tw, ui.lineHeight(FontSmall)},
            a.description, FontSmall);
    // Progress on the right: "Done" or "340 / 1000" with a thin bar.
    char prog[32];
    if (a.unlocked()) {
      snprintf(prog, sizeof(prog), "Done");
    } else {
      snprintf(prog, sizeof(prog), "%lu / %lu", static_cast<unsigned long>(a.value), static_cast<unsigned long>(a.target));
    }
    ui.text(Rect{tx, static_cast<int16_t>(ry + 10), tw, ui.lineHeight(FontSmall)}, prog, FontSmall, TextAlign::Right);
    if (!a.unlocked()) {
      const Rect bar{static_cast<int16_t>(w - kPad - 90), static_cast<int16_t>(ry + 16 + ui.lineHeight(FontSmall)), 90, 8};
      ui.canvas().stroke(bar, Paint::solid(Color::Black), 1, 4);
      const int16_t f = static_cast<int16_t>(bar.width * a.value / a.target);
      if (f > 0) ui.canvas().fill(Rect{bar.x, bar.y, f, bar.height}, Paint::solid(Color::Black), 4);
    }
    ui.hline(tx, static_cast<int16_t>(ry + kRowH - 1), tw);
  }
  const int pages = (kAchievementCount + kAchievementsPerPage - 1) / kAchievementsPerPage;
  char foot[48];
  snprintf(foot, sizeof(foot), ui.hint("Page %d of %d   Swipe: more   Home: back", "Page %d of %d   Side keys: more   Back: home"), page + 1, pages);
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() - 36), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)},
          foot, FontSmall, TextAlign::Center);
}

void drawUnlocked(Ui& ui, const AchievementInputs& in, uint32_t newMask) {
  ui.clear();
  const int16_t w = ui.width();
  const int n = unlockedCount(newMask);
  ui.text(Rect{0, 110, w, ui.lineHeight(FontTitle)}, n == 1 ? "Achievement unlocked!" : "Achievements unlocked!",
          FontTitle, TextAlign::Center);
  int16_t y = 200;
  int shown = 0;
  for (int i = 0; i < kAchievementCount && shown < 4; ++i) {
    if ((newMask & (1u << i)) == 0) continue;
    const AchievementState a = achievement(i, in);
    const int16_t r = n == 1 ? 90 : 40;
    if (n == 1) {
      drawBadge(ui, static_cast<int16_t>(w / 2), static_cast<int16_t>(y + r), r, true, i);
      y = static_cast<int16_t>(y + 2 * r + 30);
      ui.text(Rect{0, y, w, ui.lineHeight(FontTitle)}, a.name, FontTitle, TextAlign::Center);
      ui.text(Rect{0, static_cast<int16_t>(y + ui.lineHeight(FontTitle) + 8), w, ui.lineHeight(FontUi)}, a.description,
              FontUi, TextAlign::Center);
    } else {
      drawBadge(ui, static_cast<int16_t>(kPad + 50), static_cast<int16_t>(y + r), r, true, i);
      ui.text(Rect{static_cast<int16_t>(kPad + 110), static_cast<int16_t>(y + 14), static_cast<int16_t>(w - kPad - 130),
                   ui.lineHeight(FontUi)},
              a.name, FontUi);
      ui.text(Rect{static_cast<int16_t>(kPad + 110), static_cast<int16_t>(y + 18 + ui.lineHeight(FontUi)),
                   static_cast<int16_t>(w - kPad - 130), ui.lineHeight(FontSmall)},
              a.description, FontSmall);
      y = static_cast<int16_t>(y + 2 * r + 30);
    }
    ++shown;
  }
  ui.text(Rect{0, static_cast<int16_t>(ui.height() - 50), w, ui.lineHeight(FontSmall)}, "Press any button", FontSmall,
          TextAlign::Center);
}

}  // namespace inkpop
