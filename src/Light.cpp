#include "Light.h"

#include <Arduino.h>
#include <Preferences.h>

namespace inkpop {
namespace {

constexpr const char* kPrefsNamespace = "inkpop";
constexpr int16_t kPad = 22;
constexpr int16_t kBarH = 40;    // touch area of a slider (the drawn track is thinner)
constexpr int16_t kTrackH = 14;  // drawn track
constexpr int16_t kKnobR = 14;   // round knob at the current value
constexpr int16_t kInfoH = 100;  // book rows at the top while reading
constexpr int16_t kTouchSlop = 18;  // extra touch area around each bar

uint8_t clampPercent(int v, int lo) { return static_cast<uint8_t>(v < lo ? lo : (v > 100 ? 100 : v)); }

// Top of the light section: below the status bar and, while reading, the book rows.
int16_t base(bool reading) { return static_cast<int16_t>(kStatusBarH + (reading ? kInfoH : 0)); }
int16_t brightnessY(bool reading) { return static_cast<int16_t>(base(reading) + 98); }
int16_t warmthY(bool reading) { return static_cast<int16_t>(base(reading) + 184); }
Rect toggleRect(const Ui& ui, bool reading) {
  return Rect{static_cast<int16_t>(ui.width() - kPad - 110), static_cast<int16_t>(base(reading) + 12), 110, 44};
}
Rect quickRect(const Ui& ui, bool reading, int i) {  // 0 = Dark mode, 1 = Home, 2 = Settings
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - 2 * 10) / 3);
  return Rect{static_cast<int16_t>(kPad + i * (w + 10)), static_cast<int16_t>(base(reading) + 246), w, 48};
}
Rect barRect(const Ui& ui, int16_t y) { return Rect{kPad, y, static_cast<int16_t>(ui.width() - 2 * kPad), kBarH}; }

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 0) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

// Percent for a finger at `x` along a bar, rounded to steps of 5 and clamped.
int percentAt(const Rect& bar, int16_t x) {
  // Matches where bar() draws the knob: the track's ends sit a knob-radius in.
  const int usable = bar.width - 2 * kKnobR;
  const int raw = ((x - bar.x - kKnobR) * 100 + usable / 2) / usable;
  const int stepped = ((raw + 2) / 5) * 5;
  return stepped < 0 ? 0 : (stepped > 100 ? 100 : stepped);
}

// A slim track, filled up to the value, with a round knob there.
void bar(Ui& ui, const Rect& r, int percent) {
  ui.fill(r, Color::White);
  const int16_t usable = static_cast<int16_t>(r.width - 2 * kKnobR);
  const int16_t knobX = static_cast<int16_t>(r.x + kKnobR + usable * percent / 100);
  const Rect track{r.x, static_cast<int16_t>(r.y + (r.height - kTrackH) / 2), r.width, kTrackH};
  ui.canvas().fill(Rect{track.x, track.y, static_cast<int16_t>(knobX - track.x), track.height}, Paint::solid(Color::Black),
                   kTrackH / 2);
  ui.canvas().stroke(track, Paint::solid(Color::Black), 2, kTrackH / 2);
  const Rect knob{static_cast<int16_t>(knobX - kKnobR), static_cast<int16_t>(r.y + r.height / 2 - kKnobR),
                  static_cast<int16_t>(2 * kKnobR), static_cast<int16_t>(2 * kKnobR)};
  ui.canvas().fill(knob, Paint::solid(Color::White), kKnobR);
  ui.canvas().stroke(knob, Paint::solid(Color::Black), 3, kKnobR);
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

int16_t lightShadeHeight(bool reading) { return static_cast<int16_t>(base(reading) + 330); }

bool isPullDown(int16_t startY, int16_t endY, int16_t screenH) {
  return startY < screenH / 8 && endY - startY > screenH / 8;
}

void drawLightShade(Ui& ui, const Light& light, const ShadeInfo& info) {
  const int16_t w = ui.width();
  const int16_t h = lightShadeHeight(info.reading);
  const bool r = info.reading;
  ui.fill(Rect{0, 0, w, h}, Color::White);
  ui.drawStatusBar();
  ui.fill(Rect{0, static_cast<int16_t>(h - 3), w, 3}, Color::Black);  // edge of the shade
  const int16_t lh = ui.lineHeight(FontUi);
  const int16_t sh = ui.lineHeight(FontSmall);

  if (r) {  // what you're reading
    const int16_t y = static_cast<int16_t>(kStatusBarH + 10);
    ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), lh}, info.title, FontUi);
    ui.text(Rect{kPad, static_cast<int16_t>(y + lh + 2), static_cast<int16_t>(w - 2 * kPad), sh}, info.chapter, FontSmall);
    ui.text(Rect{kPad, static_cast<int16_t>(y + lh + sh + 8), static_cast<int16_t>(w - 2 * kPad), sh}, info.pageLine,
            FontSmall);
    ui.hline(kPad, static_cast<int16_t>(base(true) - 4), static_cast<int16_t>(w - 2 * kPad));
  }

  ui.text(Rect{kPad, static_cast<int16_t>(base(r) + 22), 240, lh}, "Front light", FontUi);
  if (!light.available()) {
    ui.text(Rect{kPad, static_cast<int16_t>(base(r) + 120), static_cast<int16_t>(w - 2 * kPad), lh},
            "This reader has no front light", FontUi, TextAlign::Center);
  } else {
    const Rect t = toggleRect(ui, r);
    if (light.on()) {
      ui.canvas().fill(t, Paint::solid(Color::Black), t.height / 2);
    } else {
      ui.canvas().stroke(t, Paint::solid(Color::Black), 2, t.height / 2);
    }
    ui.text(Rect{t.x, static_cast<int16_t>(t.y + (t.height - lh) / 2), t.width, lh}, light.on() ? "On" : "Off", FontUi,
            TextAlign::Center, light.on());

    char value[24];
    snprintf(value, sizeof(value), "%u%%", light.brightness());
    row(ui, static_cast<int16_t>(brightnessY(r) - 34), "Brightness", value);
    bar(ui, barRect(ui, brightnessY(r)), light.brightness());
    snprintf(value, sizeof(value), "%u%% warm", light.warmth());
    row(ui, static_cast<int16_t>(warmthY(r) - 34), "Warmth", value);
    bar(ui, barRect(ui, warmthY(r)), light.warmth());
  }

  // Quick buttons.
  for (int i = 0; i < 3; ++i) {
    const Rect q = quickRect(ui, r, i);
    const bool on = i == 0 && info.dark;
    if (on) {
      ui.canvas().fill(q, Paint::solid(Color::Black), q.height / 2);
    } else {
      ui.canvas().stroke(q, Paint::solid(Color::Black), 2, q.height / 2);
    }
    ui.text(Rect{q.x, static_cast<int16_t>(q.y + (q.height - lh) / 2), q.width, lh},
            i == 0 ? (info.dark ? "Dark: on" : "Dark mode") : (i == 1 ? "Home" : "Settings"), FontUi, TextAlign::Center, on);
  }

  // Grab handle, a hint that the shade can be pushed back up.
  ui.canvas().fill(Rect{static_cast<int16_t>(w / 2 - 30), static_cast<int16_t>(h - 20), 60, 6},
                   Paint::solid(Color::Black), 3);
}

ShadeTap lightShadeHit(const Ui& ui, bool reading, int16_t x, int16_t y) {
  ShadeTap tap;
  if (y >= lightShadeHeight(reading)) {
    tap.hit = ShadeHit::Outside;
  } else if (inside(toggleRect(ui, reading), x, y, 8)) {
    tap.hit = ShadeHit::Toggle;
  } else if (inside(barRect(ui, brightnessY(reading)), x, y, kTouchSlop)) {
    tap.hit = ShadeHit::Brightness;
    tap.value = percentAt(barRect(ui, brightnessY(reading)), x);
  } else if (inside(barRect(ui, warmthY(reading)), x, y, kTouchSlop)) {
    tap.hit = ShadeHit::Warmth;
    tap.value = percentAt(barRect(ui, warmthY(reading)), x);
  } else if (inside(quickRect(ui, reading, 0), x, y, 6)) {
    tap.hit = ShadeHit::DarkMode;
  } else if (inside(quickRect(ui, reading, 1), x, y, 6)) {
    tap.hit = ShadeHit::Home;
  } else if (inside(quickRect(ui, reading, 2), x, y, 6)) {
    tap.hit = ShadeHit::Settings;
  }
  return tap;
}

int shadeBarPercent(const Ui& ui, ShadeHit, int16_t x) {
  return percentAt(barRect(ui, brightnessY(false)), x);  // both bars share x and width
}

}  // namespace inkpop
