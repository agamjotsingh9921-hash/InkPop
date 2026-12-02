#include "Sheet.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kButtonH = 52;
constexpr int16_t kGap = 12;

int16_t sheetTop(const Ui& ui, int count) {
  return static_cast<int16_t>(ui.height() - (110 + count * (kButtonH + kGap) + 20));
}
Rect buttonRect(const Ui& ui, int count, int i) {
  return Rect{kPad, static_cast<int16_t>(sheetTop(ui, count) + 110 + i * (kButtonH + kGap)),
              static_cast<int16_t>(ui.width() - 2 * kPad), kButtonH};
}
}  // namespace

void drawSheet(Ui& ui, const char* title, const char* message, const char* const* buttons, int count, int danger,
               int focus) {
  const int16_t top = sheetTop(ui, count);
  const int16_t w = ui.width();
  ui.fill(Rect{0, top, w, static_cast<int16_t>(ui.height() - top)}, Color::White);
  ui.fill(Rect{0, top, w, 3}, Color::Black);
  ui.canvas().fill(Rect{static_cast<int16_t>(w / 2 - 30), static_cast<int16_t>(top + 9), 60, 6}, Paint::solid(Color::Black),
                   3);
  TextStyle ts;
  ts.font = FontUi;
  ts.maxLines = 1;
  ui.canvas().text(Rect{kPad, static_cast<int16_t>(top + 28), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)},
                   title, ts);
  if (message != nullptr) {
    TextStyle ms;
    ms.font = FontSmall;
    ms.maxLines = 2;
    ui.canvas().text(Rect{kPad, static_cast<int16_t>(top + 32 + ui.lineHeight(FontUi)), static_cast<int16_t>(w - 2 * kPad),
                          static_cast<int16_t>(ui.lineHeight(FontSmall) * 2)},
                     message, ms);
  }
  for (int i = 0; i < count; ++i) {
    const Rect r = buttonRect(ui, count, i);
    const bool filled = i == danger;
    if (filled) {
      ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
    } else {
      ui.canvas().stroke(r, Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2));
    }
    const int16_t lh = ui.lineHeight(FontUi);
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, buttons[i], FontUi,
            TextAlign::Center, filled);
    if (i == focus) {
      ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 5), static_cast<int16_t>(r.y - 5),
                              static_cast<int16_t>(r.width + 10), static_cast<int16_t>(r.height + 10)},
                         Paint::solid(Color::Black), 3, static_cast<uint8_t>(r.height / 2 + 5));
    }
  }
}

int sheetHit(const Ui& ui, int count, int16_t x, int16_t y) {
  if (y < sheetTop(ui, count)) return -2;
  for (int i = 0; i < count; ++i) {
    const Rect r = buttonRect(ui, count, i);
    if (x >= r.x && x < r.x + r.width && y >= r.y - 6 && y < r.y + r.height + 6) return i;
  }
  return -1;
}

}  // namespace inkpop
