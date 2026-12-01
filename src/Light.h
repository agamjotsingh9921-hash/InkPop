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
  void setBrightness(int percent);  // also switches the light on
  void changeBrightness(int delta) { setBrightness(brightness_ + delta); }
  void setWarmth(int percent);
  void prepareForSleep() { fl_.prepareForDeepSleep(); }

 private:
  void apply();
  void save();

  FrontlightManager fl_;
  bool on_ = false;
  uint8_t brightness_ = 30;
  uint8_t warmth_ = 50;
};

// The light shade covers the top of the screen; everything below stays visible.
constexpr int16_t kLightShadeH = 290;

// A swipe that starts near the top edge and moves down opens the shade.
bool isPullDown(int16_t startY, int16_t endY, int16_t screenH);

void drawLightShade(Ui& ui, const Light& light);

enum class ShadeHit : uint8_t { None, Toggle, Brightness, Warmth, Outside };
struct ShadeTap {
  ShadeHit hit = ShadeHit::None;
  int value = 0;  // percent for Brightness / Warmth
};
ShadeTap lightShadeHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
