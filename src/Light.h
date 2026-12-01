#pragma once
// Front light: on/off, brightness and warm/cool mix, saved across sleep.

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
  void changeBrightness(int delta);
  void changeWarmth(int delta);
  void prepareForSleep() { fl_.prepareForDeepSleep(); }

 private:
  void apply();
  void save();

  FrontlightManager fl_;
  bool on_ = false;
  uint8_t brightness_ = 30;
  uint8_t warmth_ = 50;
};

// The light panel screen: big touch targets for on/off, brightness and warmth.
enum class LightAction : uint8_t { None, Toggle, Dimmer, Brighter, Cooler, Warmer, Close };
void drawLightPanel(Ui& ui, const Light& light);
LightAction lightPanelHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
