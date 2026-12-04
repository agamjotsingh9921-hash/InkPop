#include "DeviceSettings.h"

#include <Preferences.h>

namespace inkpop {

void DeviceSettings::load() {
  Preferences p;
  if (!p.begin("inkpop", true)) return;
  sleepChoice = p.getUChar("stSleep", sleepChoice);
  refreshChoice = p.getUChar("stRefresh", refreshChoice);
  swapButtons = p.getBool("stSwap", swapButtons);
  statusBar = p.getBool("stBar", statusBar);
  coverSleep = p.getBool("stCoverSl", coverSleep);
  // Before 1.2 there were two choices (book cover / InkPop art).
  sleepPicture = p.getUChar("stSleepPic", coverSleep ? 0 : 2);
  clock24 = p.getBool("st24h", clock24);
  listLibrary = p.getBool("stList", listLibrary);
  dark = p.getBool("dark", dark);
  p.end();
  if (sleepChoice >= kSleepChoices) sleepChoice = 1;
  if (refreshChoice >= kRefreshChoices) refreshChoice = 2;
}

void DeviceSettings::save() const {
  Preferences p;
  if (!p.begin("inkpop", false)) return;
  p.putUChar("stSleep", sleepChoice);
  p.putUChar("stRefresh", refreshChoice);
  p.putBool("stSwap", swapButtons);
  p.putBool("stBar", statusBar);
  p.putBool("stCoverSl", coverSleep);
  p.putUChar("stSleepPic", sleepPicture);
  p.putBool("st24h", clock24);
  p.putBool("stList", listLibrary);
  p.putBool("dark", dark);
  p.end();
}

uint32_t DeviceSettings::autoSleepMs() const { return kSleepMinutes[sleepChoice] * 60UL * 1000UL; }
uint8_t DeviceSettings::fullRefreshEvery() const { return kRefreshPages[refreshChoice]; }

}  // namespace inkpop
