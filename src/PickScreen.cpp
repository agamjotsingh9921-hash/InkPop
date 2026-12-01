#include "PickScreen.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kCoverY = 84;
constexpr int16_t kButtonH = 56;

Rect coverRect(const Ui& ui) { return Rect{static_cast<int16_t>((ui.width() - kThumbW) / 2), kCoverY, kThumbW, kThumbH}; }
Rect anotherRect(const Ui& ui) {
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - 16) / 2);
  return Rect{kPad, static_cast<int16_t>(ui.height() - 70 - kButtonH), w, kButtonH};
}
Rect readRect(const Ui& ui) {
  const Rect a = anotherRect(ui);
  return Rect{static_cast<int16_t>(a.x + a.width + 16), a.y, a.width, kButtonH};
}
bool inside(const Rect& r, int16_t x, int16_t y) {
  return x >= r.x && x < r.x + r.width && y >= r.y - 8 && y < r.y + r.height + 8;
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

void drawPickScreen(Ui& ui, const PickView& v) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, static_cast<int16_t>(kStatusBarH + 14), 40, ui.lineHeight(FontUi)}, "<", FontUi);
  ui.text(Rect{kPad, static_cast<int16_t>(kStatusBarH + 14), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)},
          "Your random pick", FontUi, TextAlign::Center);

  // The cover, with a small "card" shadow so it looks like it was drawn from a deck.
  const Rect c = coverRect(ui);
  ui.fill(Rect{static_cast<int16_t>(c.x + 8), static_cast<int16_t>(c.y + 8), c.width, c.height}, Color::Black);
  ui.fill(c, Color::White);
  const BuiltinCover* builtin = builtinCoverFor(v.bookPath);
  if (!drawThumb(ui, v.bookPath, c.x, c.y) && !(builtin != nullptr && drawBuiltinCover(ui, builtin, c))) {
    drawPlainCover(ui, c, v.title, v.author);
  }
  ui.canvas().stroke(c, Paint::solid(Color::Black), 2, 0);

  int16_t y = static_cast<int16_t>(c.y + c.height + 22);
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, v.title, FontUi, TextAlign::Center);
  y = static_cast<int16_t>(y + ui.lineHeight(FontUi) + 6);
  char line[120];
  const char* status = v.percent < 0 ? "Not started" : nullptr;
  char pct[24];
  if (v.percent >= 0) {
    snprintf(pct, sizeof(pct), "%d%% read", v.percent);
    status = pct;
  }
  if (v.author != nullptr && v.author[0] != '\0') {
    snprintf(line, sizeof(line), "%s  \xC2\xB7  %s", v.author, status);
  } else {
    snprintf(line, sizeof(line), "%s  \xC2\xB7  %s", v.folder, status);
  }
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, line, FontSmall, TextAlign::Center);

  button(ui, anotherRect(ui), "Pick another", false);
  button(ui, readRect(ui), "Read it", true);
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() - 40), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)},
          "Left: another   Right: read   Home: back", FontSmall, TextAlign::Center);
}

PickHit pickHit(const Ui& ui, int16_t x, int16_t y) {
  if (inside(readRect(ui), x, y)) return PickHit::Read;
  if (inside(anotherRect(ui), x, y)) return PickHit::Another;
  if (y < kCoverY && x < 120) return PickHit::Back;
  if (inside(coverRect(ui), x, y)) return PickHit::Read;
  return PickHit::None;
}

}  // namespace inkpop
