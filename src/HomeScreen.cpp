#include "HomeScreen.h"

namespace inkpop {
namespace {

constexpr int16_t kPad = 22;
constexpr int16_t kCoverY = 76;

Rect coverRect(const Ui& ui) { return Rect{static_cast<int16_t>((ui.width() - kThumbW) / 2), kCoverY, kThumbW, kThumbH}; }
Rect continueRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(ui.height() - 150), static_cast<int16_t>(ui.width() - 2 * kPad), 62};
}
Rect libraryRect(const Ui& ui, bool hasBook) {
  if (!hasBook) return Rect{kPad, static_cast<int16_t>(ui.height() / 2 + 40), static_cast<int16_t>(ui.width() - 2 * kPad), 62};
  return Rect{kPad, static_cast<int16_t>(ui.height() - 74), static_cast<int16_t>(ui.width() - 2 * kPad), 52};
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

}  // namespace

void drawHome(Ui& ui, const HomeView& view) {
  ui.clear();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, 22, 200, ui.lineHeight(FontTitle)}, "InkPop", FontTitle);
  if (view.battery != nullptr) {
    ui.text(Rect{kPad, 32, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, view.battery, FontSmall,
            TextAlign::Right);
  }

  if (view.bookPath == nullptr) {
    ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 60), static_cast<int16_t>(w - 2 * kPad), 30},
            "Welcome to InkPop", FontUi, TextAlign::Center);
    ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 20), static_cast<int16_t>(w - 2 * kPad), 24},
            "Pick a book to start reading", FontSmall, TextAlign::Center);
    button(ui, libraryRect(ui, false), "Open library", true);
    return;
  }

  // Cover: the saved thumbnail, or a plain title cover until one exists.
  const Rect cover = coverRect(ui);
  if (!drawThumb(ui, view.bookPath, cover.x, cover.y)) {
    drawPlainCover(ui, cover, view.card.title.c_str(), view.card.author.c_str());
  }
  ui.canvas().stroke(cover, Paint::solid(Color::Black), 2);

  // Title and author.
  int16_t y = static_cast<int16_t>(cover.y + cover.height + 14);
  TextStyle titleStyle;
  titleStyle.font = FontUi;
  titleStyle.align = TextAlign::Center;
  titleStyle.maxLines = 2;
  ui.canvas().text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), static_cast<int16_t>(ui.lineHeight(FontUi) * 2)},
                   view.card.title.c_str(), titleStyle);
  y = static_cast<int16_t>(y + ui.lineHeight(FontUi) * 2 + 2);
  if (view.card.author.length() > 0) {
    ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, view.card.author.c_str(),
            FontSmall, TextAlign::Center);
  }

  // Progress: ring + "45% read".
  const int16_t ringY = static_cast<int16_t>(continueRect(ui).y - 30);
  char pct[24];
  snprintf(pct, sizeof(pct), "%d%% read", view.card.percent);
  const int16_t textW = ui.textWidth(FontUi, pct);
  const int16_t ringR = 14;
  const int16_t startX = static_cast<int16_t>((w - (2 * ringR + 12 + textW)) / 2);
  ui.progressRing(static_cast<int16_t>(startX + ringR), ringY, ringR, 5, view.card.percent);
  ui.text(Rect{static_cast<int16_t>(startX + 2 * ringR + 12), static_cast<int16_t>(ringY - ui.lineHeight(FontUi) / 2),
               textW, ui.lineHeight(FontUi)},
          pct, FontUi);

  button(ui, continueRect(ui), "Continue reading", true);
  button(ui, libraryRect(ui, true), "Library", false);
}

HomeHit homeHit(const Ui& ui, bool hasBook, int16_t x, int16_t y) {
  if (inside(libraryRect(ui, hasBook), x, y)) return HomeHit::Library;
  if (hasBook && (inside(continueRect(ui), x, y) || inside(coverRect(ui), x, y))) return HomeHit::Continue;
  return HomeHit::None;
}

}  // namespace inkpop
