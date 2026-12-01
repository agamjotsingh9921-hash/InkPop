#pragma once
// Front light: on/off, brightness and warm/cool mix, saved across sleep, plus
// the pull-down "light shade" drawn over the top of whatever screen is showing.

#include <FrontlightManager.h>

#include "Ui.h"

namespace inkpop {

class Light {
 public:
  void begin();  // restores the saved setting and applies it
  bool available() const { return fl_.present(); }

  bool on() const { return on_; }
  uint8_t brightness() const { return brightness_; }  // 1..100
  uint8_t warmth() const { return warmth_; }          // 0 = cool .. 100 = warm

  void toggle();
  // `save` = false applies the change right away without writing it to flash,
  // for live dragging; call save() when the finger lifts.
  void setBrightness(int percent, bool save = true);  // also switches the light on
  void changeBrightness(int delta) { setBrightness(brightness_ + delta); }
  void setWarmth(int percent, bool save = true);
  void save();
  void prepareForSleep() { fl_.prepareForDeepSleep(); }

 private:
  void apply();

  FrontlightManager fl_;
  bool on_ = false;
  uint8_t brightness_ = 30;
  uint8_t warmth_ = 50;
};

// The quick panel (pulled down from the top): book info while reading, the
// front light, and quick buttons. Everything below it stays visible.
struct ShadeInfo {
  bool reading = false;      // show the book rows
  const char* title = "";
  const char* chapter = "";
  const char* pageLine = "";  // e.g. "Ch. 3 . page 5 of 176 . book 38%"
  bool dark = false;          // dark mode is on
};

int16_t lightShadeHeight(bool reading);

// A swipe that starts near the top edge and moves down opens the shade.
bool isPullDown(int16_t startY, int16_t endY, int16_t screenH);

void drawLightShade(Ui& ui, const Light& light, const ShadeInfo& info);

enum class ShadeHit : uint8_t { None, Toggle, Brightness, Warmth, DarkMode, Home, Settings, Outside };
struct ShadeTap {
  ShadeHit hit = ShadeHit::None;
  int value = 0;  // percent for Brightness / Warmth
};
ShadeTap lightShadeHit(const Ui& ui, bool reading, int16_t x, int16_t y);

// Percent for a finger at `x` on the Brightness or Warmth bar (for dragging;
// the finger may wander off the bar vertically).
int shadeBarPercent(const Ui& ui, ShadeHit bar, int16_t x);

}  // namespace inkpop
