#include "Keyboard.h"

#include <cstring>

namespace inkpop {
namespace {

constexpr int16_t kPad = 10;
constexpr int16_t kKeyH = 54;
constexpr int16_t kGap = 6;
constexpr int kRows = 4;

const char* const kLetters[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
// Bottom row and the backspace at the end of the third row are special keys.
struct Key {
  char code;
  const char* label;
  int row;
  float col;    // left edge in key widths
  float width;  // in key widths
};

constexpr int kKeyCount = 10 + 9 + 7 + 1 + 3;

Key keyAt(int i) {
  if (i < 10) return Key{kLetters[0][i], nullptr, 0, static_cast<float>(i), 1};
  if (i < 19) return Key{kLetters[1][i - 10], nullptr, 1, 0.5f + (i - 10), 1};
  if (i < 26) return Key{kLetters[2][i - 19], nullptr, 2, 1.0f + (i - 19), 1};
  if (i == 26) return Key{kKeyBackspace, "Del", 2, 8.1f, 1.9f};
  if (i == 27) return Key{kKeyCancel, "Cancel", 3, 0, 2.5f};
  if (i == 28) return Key{' ', "space", 3, 2.6f, 4.8f};
  return Key{kKeyDone, "Search", 3, 7.5f, 2.5f};
}

int16_t top(const Ui& ui) { return static_cast<int16_t>(ui.height() - keyboardHeight()); }

Rect keyRect(const Ui& ui, const Key& k) {
  const float unit = static_cast<float>(ui.width() - 2 * kPad) / 10.0f;
  const int16_t x = static_cast<int16_t>(kPad + k.col * unit + kGap / 2);
  const int16_t w = static_cast<int16_t>(k.width * unit - kGap);
  return Rect{x, static_cast<int16_t>(top(ui) + 10 + k.row * (kKeyH + kGap)), w, kKeyH};
}

}  // namespace

int keyboardKeyCount() { return kKeyCount; }
char keyboardKey(int index) { return index >= 0 && index < kKeyCount ? keyAt(index).code : 0; }
int16_t keyboardHeight() { return static_cast<int16_t>(10 + kRows * (kKeyH + kGap) + 10); }

int keyboardMove(int index, int dx, int dy) {
  if (index < 0 || index >= kKeyCount) return 0;
  if (dx != 0) return (index + dx + kKeyCount) % kKeyCount;
  const Key k = keyAt(index);
  const int row = (k.row + dy + kRows) % kRows;
  const float center = k.col + k.width / 2;
  int best = index;
  float bestDist = 1e9f;
  for (int i = 0; i < kKeyCount; ++i) {
    const Key o = keyAt(i);
    if (o.row != row) continue;
    const float d = o.col + o.width / 2 - center;
    const float dist = d < 0 ? -d : d;
    if (dist < bestDist) {
      bestDist = dist;
      best = i;
    }
  }
  return best;
}

void drawKeyboard(Ui& ui, int focus) {
  const int16_t y0 = top(ui);
  ui.fill(Rect{0, y0, ui.width(), keyboardHeight()}, Color::White);
  ui.hline(0, y0, ui.width(), 2);
  const int16_t lh = ui.lineHeight(FontUi);
  for (int i = 0; i < kKeyCount; ++i) {
    const Key k = keyAt(i);
    const Rect r = keyRect(ui, k);
    const bool dark = k.code == kKeyDone || i == focus;
    if (dark) {
      ui.canvas().fill(r, Paint::solid(Color::Black), 8);
    } else {
      ui.canvas().stroke(r, Paint::solid(Color::Black), 2, 8);
    }
    char label[8];
    if (k.label != nullptr) {
      strncpy(label, k.label, sizeof(label) - 1);
      label[sizeof(label) - 1] = '\0';
    } else {
      label[0] = k.code;
      label[1] = '\0';
    }
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label,
            k.label != nullptr ? FontSmall : FontUi, TextAlign::Center, dark);
    if (i == focus && k.code == kKeyDone) {
      // The dark Search key with the focus gets a ring around it.
      ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 3), static_cast<int16_t>(r.y - 3),
                              static_cast<int16_t>(r.width + 6), static_cast<int16_t>(r.height + 6)},
                         Paint::solid(Color::Black), 2, 10);
    }
  }
}

char keyboardHit(const Ui& ui, int16_t x, int16_t y) {
  for (int i = 0; i < kKeyCount; ++i) {
    const Key k = keyAt(i);
    const Rect r = keyRect(ui, k);
    if (x >= r.x - kGap / 2 && x < r.x + r.width + kGap / 2 && y >= r.y - kGap / 2 && y < r.y + r.height + kGap / 2) {
      return k.code;
    }
  }
  return 0;
}

}  // namespace inkpop
