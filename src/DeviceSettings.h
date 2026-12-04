#pragma once
// Device settings (the Settings page), saved in NVS.

#include <cstdint>

namespace inkpop {

struct DeviceSettings {
  uint8_t sleepChoice = 1;    // index into kSleepMinutes
  uint8_t refreshChoice = 2;  // index into kRefreshPages
  bool swapButtons = false;   // swap the page-turn buttons
  bool statusBar = true;      // clock and battery at the top while reading
  bool coverSleep = true;     // (old setting, read once to set sleepPicture)
  uint8_t sleepPicture = 0;   // sleep screen: 0 wallpaper (falls back to the book cover), 1 book cover, 2 InkPop art
  bool clock24 = false;       // 24-hour clock
  bool listLibrary = false;   // library as a text list (else bookshelves)
  bool dark = false;          // dark mode (also in the top panel on touch readers)

  void load();
  void save() const;
  // 0 = never.
  uint32_t autoSleepMs() const;
  uint8_t fullRefreshEvery() const;
};

constexpr int kSleepChoices = 5;
constexpr uint8_t kSleepMinutes[kSleepChoices] = {5, 10, 20, 30, 0};
constexpr int kRefreshChoices = 4;
constexpr uint8_t kRefreshPages[kRefreshChoices] = {1, 5, 10, 20};

}  // namespace inkpop
