#include "SettingsScreen.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kTop = kStatusBarH + 70;
constexpr int16_t kRowH = 70;
constexpr int16_t kSegH = 40;

struct Row {
  const char* label;
  int count;
  const char* options[5];
};
const Row kRows[kSettingsRows] = {
    {"Sleep after", 5, {"5 min", "10", "20", "30", "Never"}},
    {"Full refresh every", 4, {"page", "5", "10", "20"}},
    {"Page-turn buttons", 2, {"Normal", "Swapped"}},
    {"Clock & battery while reading", 2, {"Show", "Hide"}},
    {"Sleep screen", 3, {"Wallpaper", "Book cover", "InkPop"}},
    {"Clock", 2, {"12-hour", "24-hour"}},
    {"Library view", 2, {"Bookshelves", "List"}},
    {"Dark mode", 2, {"Off", "On"}},
};

int current(const DeviceSettings& s, int row) {
  switch (row) {
    case 0: return s.sleepChoice;
    case 1: return s.refreshChoice;
    case 2: return s.swapButtons ? 1 : 0;
    case 3: return s.statusBar ? 0 : 1;
    case 4: return s.sleepPicture;
    case 5: return s.clock24 ? 1 : 0;
    case 6: return s.listLibrary ? 1 : 0;
    case 7: return s.dark ? 1 : 0;
  }
  return 0;
}

Rect segRect(const Ui& ui, int row, int i) {
  const int n = kRows[row].count;
  const int16_t total = static_cast<int16_t>(ui.width() - 2 * kPad);
  const int16_t w = static_cast<int16_t>(total / n);
  return Rect{static_cast<int16_t>(kPad + i * w), static_cast<int16_t>(kTop + row * kRowH + 29),
              static_cast<int16_t>(i == n - 1 ? total - w * (n - 1) : w), kSegH};
}
}  // namespace

void drawSettingsScreen(Ui& ui, const DeviceSettings& s, const SettingsInfo& info, int selectedRow) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  const int16_t titleY = static_cast<int16_t>(kStatusBarH + 16);
  ui.text(Rect{kPad, titleY, 40, ui.lineHeight(FontTitle)}, "<", FontTitle);
  ui.text(Rect{static_cast<int16_t>(kPad + 30), titleY, 300, ui.lineHeight(FontTitle)}, "Settings", FontTitle);
  ui.hline(kPad, static_cast<int16_t>(kTop - 12), static_cast<int16_t>(w - 2 * kPad), 2);

  for (int r = 0; r < kSettingsRows; ++r) {
    const int16_t y = static_cast<int16_t>(kTop + r * kRowH);
    if (r == selectedRow) {
      ui.fill(Rect{static_cast<int16_t>(kPad - 12), static_cast<int16_t>(y + 4), 5, 20}, Color::Black);
    }
    ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontUi)}, kRows[r].label, FontUi);
    const int on = current(s, r);
    for (int i = 0; i < kRows[r].count; ++i) {
      const Rect seg = segRect(ui, r, i);
      if (i == on) {
        ui.fill(seg, Color::Black);
      } else {
        ui.canvas().stroke(seg, Paint::solid(Color::Black), 1);
      }
      ui.text(Rect{seg.x, static_cast<int16_t>(seg.y + (seg.height - ui.lineHeight(FontSmall)) / 2), seg.width,
                   ui.lineHeight(FontSmall)},
              kRows[r].options[i], FontSmall, TextAlign::Center, i == on);
    }
  }

  // About box.
  const int16_t ay = static_cast<int16_t>(kTop + kSettingsRows * kRowH + 4);
  const Rect box{kPad, ay, static_cast<int16_t>(w - 2 * kPad), static_cast<int16_t>(ui.height() - ay - 50)};
  ui.canvas().stroke(box, Paint::solid(Color::Black), 2, 10);
  char line[64];
  snprintf(line, sizeof(line), "InkPop %s", info.version);
  ui.text(Rect{static_cast<int16_t>(box.x + 14), static_cast<int16_t>(box.y + 10), static_cast<int16_t>(box.width - 28),
               ui.lineHeight(FontUi)},
          line, FontUi);
  snprintf(line, sizeof(line), "%d books  \xC2\xB7  %s", info.books, info.clockLine);
  ui.text(Rect{static_cast<int16_t>(box.x + 14), static_cast<int16_t>(box.y + 14 + ui.lineHeight(FontUi)),
               static_cast<int16_t>(box.width - 28), ui.lineHeight(FontSmall)},
          line, FontSmall);
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() - 36), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)},
          ui.hint("Tap a choice   Buttons: move / change   Home: back", "Side keys: move   Left/Right: change   Back: done"), FontSmall, TextAlign::Center);
}

SettingsTap settingsHit(const Ui& ui, int16_t x, int16_t y) {
  SettingsTap t;
  if (y < kTop - 12 && x < 160) {
    t.back = true;
    return t;
  }
  for (int r = 0; r < kSettingsRows; ++r) {
    for (int i = 0; i < kRows[r].count; ++i) {
      const Rect seg = segRect(ui, r, i);
      if (x >= seg.x && x < seg.x + seg.width && y >= seg.y - 8 && y < seg.y + seg.height + 8) {
        t.row = r;
        t.option = i;
        return t;
      }
    }
  }
  return t;
}

void applySetting(DeviceSettings& s, int row, int option) {
  switch (row) {
    case 0: s.sleepChoice = static_cast<uint8_t>(option); break;
    case 1: s.refreshChoice = static_cast<uint8_t>(option); break;
    case 2: s.swapButtons = option == 1; break;
    case 3: s.statusBar = option == 0; break;
    case 4: s.sleepPicture = static_cast<uint8_t>(option); break;
    case 5: s.clock24 = option == 1; break;
    case 6: s.listLibrary = option == 1; break;
    case 7: s.dark = option == 1; break;
  }
}

void stepSetting(DeviceSettings& s, int row, int delta) {
  const int n = kRows[row].count;
  applySetting(s, row, (current(s, row) + delta + n) % n);
}

}  // namespace inkpop
