#include "Light.h"

#include <Arduino.h>
#include <Preferences.h>

namespace inkpop {
namespace {

constexpr const char* kPrefsNamespace = "inkpop";
constexpr int16_t kPad = 22;
constexpr int16_t kRowY0 = 70;    // row 0 is the on/off button; steppers are rows 1 and 2
constexpr int16_t kRowGap = 150;  // distance between control rows
constexpr int16_t kBtnH = 72;
constexpr int16_t kBtnW = 110;

uint8_t clampPercent(int v, int lo) { return static_cast<uint8_t>(v < lo ? lo : (v > 100 ? 100 : v)); }

Rect rowRect(const Ui& ui, int row) {
  return Rect{kPad, static_cast<int16_t>(kRowY0 + row * kRowGap), static_cast<int16_t>(ui.width() - 2 * kPad), kBtnH};
}
Rect minusRect(const Ui& ui, int row) {
  const Rect r = rowRect(ui, row);
  return Rect{r.x, static_cast<int16_t>(r.y + 30), kBtnW, kBtnH};
}
Rect plusRect(const Ui& ui, int row) {
  const Rect r = rowRect(ui, row);
  return Rect{static_cast<int16_t>(r.x + r.width - kBtnW), static_cast<int16_t>(r.y + 30), kBtnW, kBtnH};
}
Rect closeRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(ui.height() - 110), static_cast<int16_t>(ui.width() - 2 * kPad), kBtnH};
}
bool inside(const Rect& r, int16_t x, int16_t y) {
  return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

void button(Ui& ui, const Rect& r, const char* label, bool filled) {
  if (filled) {
    ui.fill(r, Color::Black);
  } else {
    ui.canvas().stroke(r, Paint::solid(Color::Black), 2, 10);
  }
  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label, FontUi, TextAlign::Center,
          filled);
}

// One "label  [-]  value  [+]" control.
void stepper(Ui& ui, int row, const char* label, const char* value, const char* minus, const char* plus) {
  const Rect r = rowRect(ui, row);
  ui.text(Rect{r.x, r.y, r.width, ui.lineHeight(FontUi)}, label, FontUi);
  button(ui, minusRect(ui, row), minus, false);
  button(ui, plusRect(ui, row), plus, false);
  const int16_t lh = ui.lineHeight(FontTitle);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + 30 + (kBtnH - lh) / 2), r.width, lh}, value, FontTitle,
          TextAlign::Center);
}

}  // namespace

void Light::begin() {
  fl_.begin();
  Preferences prefs;
  if (prefs.begin(kPrefsNamespace, true)) {
    on_ = prefs.getBool("lightOn", false);
    brightness_ = clampPercent(prefs.getUChar("lightLvl", 30), 1);
    warmth_ = clampPercent(prefs.getUChar("lightWarm", 50), 0);
    prefs.end();
  }
  apply();
  Serial.printf("[inkpop] front light %s, %u%%, warmth %u%%\n", fl_.present() ? "present" : "absent", brightness_,
                warmth_);
}

void Light::apply() {
  fl_.setColorTemperature(warmth_);
  fl_.setBrightness(on_ ? brightness_ : 0);
}

void Light::save() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    Serial.println("[inkpop] cannot save light settings");
    return;
  }
  prefs.putBool("lightOn", on_);
  prefs.putUChar("lightLvl", brightness_);
  prefs.putUChar("lightWarm", warmth_);
  prefs.end();
}

void Light::toggle() {
  on_ = !on_;
  apply();
  save();
}

void Light::changeBrightness(int delta) {
  brightness_ = clampPercent(brightness_ + delta, 1);
  on_ = true;  // adjusting the brightness implies wanting light
  apply();
  save();
}

void Light::changeWarmth(int delta) {
  warmth_ = clampPercent(warmth_ + delta, 0);
  apply();
  save();
}

void drawLightPanel(Ui& ui, const Light& light) {
  ui.clear();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, 24, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)}, "Front light", FontTitle);
  ui.hline(kPad, 70, static_cast<int16_t>(w - 2 * kPad), 2);

  if (!light.available()) {
    ui.text(Rect{kPad, 200, static_cast<int16_t>(w - 2 * kPad), 30}, "This reader has no front light", FontUi,
            TextAlign::Center);
  } else {
    // Row 0: on/off as one wide button.
    const Rect toggle{kPad, 90, static_cast<int16_t>(w - 2 * kPad), kBtnH};
    button(ui, toggle, light.on() ? "Light is ON  \xC2\xB7  tap to turn off" : "Light is OFF  \xC2\xB7  tap to turn on",
           light.on());

    char value[16];
    snprintf(value, sizeof(value), "%u%%", light.brightness());
    stepper(ui, 1, "Brightness", value, "Dimmer", "Brighter");
    snprintf(value, sizeof(value), "%u%%", light.warmth());
    stepper(ui, 2, "Warmth", value, "Cooler", "Warmer");
  }

  button(ui, closeRect(ui), "Done", true);
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() - 32), static_cast<int16_t>(w - 2 * kPad),
               ui.lineHeight(FontSmall)},
          "Left / Right: brightness     Power: done", FontSmall, TextAlign::Center);
}

LightAction lightPanelHit(const Ui& ui, int16_t x, int16_t y) {
  if (inside(closeRect(ui), x, y)) return LightAction::Close;
  if (inside(Rect{kPad, 90, static_cast<int16_t>(ui.width() - 2 * kPad), kBtnH}, x, y)) return LightAction::Toggle;
  if (inside(minusRect(ui, 1), x, y)) return LightAction::Dimmer;
  if (inside(plusRect(ui, 1), x, y)) return LightAction::Brighter;
  if (inside(minusRect(ui, 2), x, y)) return LightAction::Cooler;
  if (inside(plusRect(ui, 2), x, y)) return LightAction::Warmer;
  return LightAction::None;
}

}  // namespace inkpop
