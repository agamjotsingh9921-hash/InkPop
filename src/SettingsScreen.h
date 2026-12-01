#pragma once
// The Settings page: rows of choices, plus an "About" box.

#include "DeviceSettings.h"
#include "Ui.h"

namespace inkpop {

struct SettingsInfo {
  const char* version;
  int books;
  const char* clockLine;  // e.g. "Clock: set" or "Clock not set - use Beam"
};

void drawSettingsScreen(Ui& ui, const DeviceSettings& s, const SettingsInfo& info, int selectedRow);

constexpr int kSettingsRows = 6;
struct SettingsTap {
  int row = -1;     // -1 = none
  int option = -1;  // which choice in the row
  bool back = false;
};
SettingsTap settingsHit(const Ui& ui, int16_t x, int16_t y);

// Applies option `option` of row `row` to the settings.
void applySetting(DeviceSettings& s, int row, int option);
// Moves the choice of `row` by +1 / -1 (buttons).
void stepSetting(DeviceSettings& s, int row, int delta);

}  // namespace inkpop
