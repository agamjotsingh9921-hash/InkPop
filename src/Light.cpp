#include "Light.h"

#include <Arduino.h>
#include <Preferences.h>

namespace inkpop {
namespace {

constexpr const char* kPrefsNamespace = "inkpop";
constexpr int16_t kPad = 22;
constexpr int16_t kBarH = 40;
constexpr int16_t kBrightnessBarY = 112;
constexpr int16_t kWarmthBarY = 207;
constexpr int16_t kTouchSlop = 14;  // extra touch area around each bar

uint8_t clampPercent(int v, int lo) { return static_cast<uint8_t>(v < lo ? lo : (v > 100 ? 100 : v)); }

Rect toggleRect(const Ui& ui) { return Rect{static_cast<int16_t>(ui.width() - kPad - 110), 14, 110, 44}; }
Rect barRect(const Ui& ui, int16_t y) { return Rect{kPad, y, static_cast<int16_t>(ui.width() - 2 * kPad), kBarH}; }

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 0) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

// Percent for a finger at `x` along a bar, rounded to steps of 5 and clamped.
int percentAt(const Rect& bar, int16_t x) {
  const int raw = ((x - bar.x) * 100 + bar.width / 2) / bar.width;
  const int stepped = ((raw + 2) / 5) * 5;
  return stepped < 0 ? 0 : (stepped > 100 ? 100 : stepped);
}

void bar(Ui& ui, const Rect& r, int percent) {
  const int16_t filled = static_cast<int16_t>((r.width * percent) / 100);
  ui.canvas().fill(r, Paint::solid(Color::White), kBarH / 2);
  if (filled > 0) {
    ui.canvas().fill(Rect{r.x, r.y, filled < kBarH ? kBarH : filled, r.height}, Paint::solid(Color::Black), kBarH / 2);
  }
  ui.canvas().stroke(r, Paint::solid(Color::Black), 2, kBarH / 2);
}

void row(Ui& ui, int16_t y, const char* label, const char* value) {
  const int16_t lh = ui.lineHeight(FontUi);
  const int16_t w = static_cast<int16_t>(ui.width() - 2 * kPad);
  ui.text(Rect{kPad, y, w, lh}, label, FontUi);
  ui.text(Rect{kPad, y, w, lh}, value, FontUi, TextAlign::Right);
}

}  // namespace

// ------------------------------------------------------------------ light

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

void Light::setBrightness(int percent, bool save) {
  brightness_ = clampPercent(percent, 1);
  on_ = true;  // choosing a brightness implies wanting light
  apply();
  if (save) this->save();
}

void Light::setWarmth(int percent, bool save) {
  warmth_ = clampPercent(percent, 0);
  apply();
  if (save) this->save();
}

// ------------------------------------------------------------------ shade

bool isPullDown(int16_t startY, int16_t endY, int16_t screenH) {
  return startY < screenH / 8 && endY - startY > screenH / 8;
}

void drawLightShade(Ui& ui, const Light& light) {
  const int16_t w = ui.width();
  ui.fill(Rect{0, 0, w, kLightShadeH}, Color::White);
  ui.fill(Rect{0, static_cast<int16_t>(kLightShadeH - 3), w, 3}, Color::Black);  // edge of the shade

  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{kPad, 24, 240, lh}, "Front light", FontUi);
  if (!light.available()) {
    ui.text(Rect{kPad, 120, static_cast<int16_t>(w - 2 * kPad), lh}, "This reader has no front light", FontUi,
            TextAlign::Center);
  } else {
    const Rect t = toggleRect(ui);
    if (light.on()) {
      ui.canvas().fill(t, Paint::solid(Color::Black), t.height / 2);
    } else {
      ui.canvas().stroke(t, Paint::solid(Color::Black), 2, t.height / 2);
    }
    ui.text(Rect{t.x, static_cast<int16_t>(t.y + (t.height - lh) / 2), t.width, lh}, light.on() ? "On" : "Off",
            FontUi, TextAlign::Center, light.on());

    char value[24];
    snprintf(value, sizeof(value), "%u%%", light.brightness());
    row(ui, 78, "Brightness", value);
    bar(ui, barRect(ui, kBrightnessBarY), light.brightness());

    snprintf(value, sizeof(value), "%u%% warm", light.warmth());
    row(ui, 173, "Warmth", value);
    bar(ui, barRect(ui, kWarmthBarY), light.warmth());
  }

  // Grab handle, a hint that the shade can be pushed back up.
  ui.canvas().fill(Rect{static_cast<int16_t>(w / 2 - 30), static_cast<int16_t>(kLightShadeH - 22), 60, 6},
                   Paint::solid(Color::Black), 3);
}

ShadeTap lightShadeHit(const Ui& ui, int16_t x, int16_t y) {
  ShadeTap tap;
  if (y >= kLightShadeH) {
    tap.hit = ShadeHit::Outside;
  } else if (inside(toggleRect(ui), x, y, 8)) {
    tap.hit = ShadeHit::Toggle;
  } else if (inside(barRect(ui, kBrightnessBarY), x, y, kTouchSlop)) {
    tap.hit = ShadeHit::Brightness;
    tap.value = percentAt(barRect(ui, kBrightnessBarY), x);
  } else if (inside(barRect(ui, kWarmthBarY), x, y, kTouchSlop)) {
    tap.hit = ShadeHit::Warmth;
    tap.value = percentAt(barRect(ui, kWarmthBarY), x);
  }
  return tap;
}

}  // namespace inkpop

namespace inkpop {

int shadeBarPercent(const Ui& ui, ShadeHit bar, int16_t x) {
  return percentAt(barRect(ui, bar == ShadeHit::Warmth ? kWarmthBarY : kBrightnessBarY), x);
}

}  // namespace inkpop
