#include "ReadingSettings.h"

#include <Arduino.h>
#include <Preferences.h>

namespace inkpop {
namespace {

constexpr const char* kPrefsNamespace = "inkpop";
constexpr int16_t kPad = 22;
constexpr int16_t kBarH = 36;
constexpr int16_t kTouchSlop = 12;
constexpr int16_t kButtonH = 44;

uint8_t clamp100(int v) { return static_cast<uint8_t>(v < 1 ? 1 : (v > 100 ? 100 : v)); }

int16_t shadeTop(const Ui& ui) { return static_cast<int16_t>(ui.height() - kReadingShadeH); }

// Slider bars: 0 = text size, 1 = margins, 2 = line spacing.
Rect sliderRect(const Ui& ui, int i) {
  return Rect{kPad, static_cast<int16_t>(shadeTop(ui) + 100 + i * 80), static_cast<int16_t>(ui.width() - 2 * kPad),
              kBarH};
}
int16_t buttonsY(const Ui& ui) { return static_cast<int16_t>(shadeTop(ui) + 330); }
// Segmented buttons: Serif | Sans on the left half, Justify | Left on the right half.
Rect segment(const Ui& ui, int i) {
  const int16_t half = static_cast<int16_t>((ui.width() - 2 * kPad - 16) / 2);
  const int16_t w = static_cast<int16_t>(half / 2);
  const int16_t x = static_cast<int16_t>(kPad + (i / 2) * (half + 16) + (i % 2) * w);
  return Rect{x, buttonsY(ui), w, kButtonH};
}
Rect doneRect(const Ui& ui) {
  return Rect{static_cast<int16_t>(ui.width() - kPad - 100), static_cast<int16_t>(shadeTop(ui) + 22), 100, 40};
}

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 0) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

int valueAt(const Rect& bar, int16_t x) { return clamp100(1 + ((x - bar.x) * 99 + bar.width / 2) / bar.width); }

void slider(Ui& ui, int i, const char* label, int value) {
  const Rect bar = sliderRect(ui, i);
  const int16_t lh = ui.lineHeight(FontUi);
  const int16_t labelY = static_cast<int16_t>(bar.y - lh - 6);
  char text[8];
  snprintf(text, sizeof(text), "%d", value);
  ui.text(Rect{bar.x, labelY, bar.width, lh}, label, FontUi);
  ui.text(Rect{bar.x, labelY, bar.width, lh}, text, FontUi, TextAlign::Right);
  ui.canvas().fill(bar, Paint::solid(Color::White), kBarH / 2);
  const int16_t filled = static_cast<int16_t>(bar.width * value / 100);
  ui.canvas().fill(Rect{bar.x, bar.y, filled < kBarH ? kBarH : filled, bar.height}, Paint::solid(Color::Black),
                   kBarH / 2);
  ui.canvas().stroke(bar, Paint::solid(Color::Black), 2, kBarH / 2);
}

void segmentButton(Ui& ui, const Rect& r, const char* label, bool on) {
  if (on) {
    ui.fill(r, Color::Black);
  } else {
    ui.canvas().stroke(r, Paint::solid(Color::Black), 2);
  }
  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label, FontUi, TextAlign::Center,
          on);
}

}  // namespace

void ReadingSettings::load() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, true)) return;
  textSize = clamp100(prefs.getUChar("rdSize", textSize));
  margins = clamp100(prefs.getUChar("rdMargin", margins));
  lineSpacing = clamp100(prefs.getUChar("rdSpacing", lineSpacing));
  sans = prefs.getBool("rdSans", sans);
  justify = prefs.getBool("rdJustify", justify);
  prefs.end();
}

void ReadingSettings::save() const {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false)) {
    Serial.println("[inkpop] cannot save reading settings");
    return;
  }
  prefs.putUChar("rdSize", textSize);
  prefs.putUChar("rdMargin", margins);
  prefs.putUChar("rdSpacing", lineSpacing);
  prefs.putBool("rdSans", sans);
  prefs.putBool("rdJustify", justify);
  prefs.end();
}

bool isPullUp(int16_t startY, int16_t endY, int16_t screenH) {
  return startY > screenH - screenH / 8 && startY - endY > screenH / 8;
}

void drawReadingShade(Ui& ui, const ReadingSettings& s) {
  const int16_t w = ui.width();
  const int16_t top = shadeTop(ui);
  ui.fill(Rect{0, top, w, kReadingShadeH}, Color::White);
  ui.fill(Rect{0, top, w, 3}, Color::Black);  // edge of the shade
  ui.canvas().fill(Rect{static_cast<int16_t>(w / 2 - 30), static_cast<int16_t>(top + 10), 60, 6},
                   Paint::solid(Color::Black), 3);  // grab handle

  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{kPad, static_cast<int16_t>(top + 30), 260, lh}, "Reading settings", FontUi);
  const Rect done = doneRect(ui);
  ui.canvas().fill(done, Paint::solid(Color::Black), done.height / 2);
  ui.text(Rect{done.x, static_cast<int16_t>(done.y + (done.height - lh) / 2), done.width, lh}, "Done", FontUi,
          TextAlign::Center, true);

  slider(ui, 0, "Text size", s.textSize);
  slider(ui, 1, "Margins", s.margins);
  slider(ui, 2, "Line spacing", s.lineSpacing);

  segmentButton(ui, segment(ui, 0), "Serif", !s.sans);
  segmentButton(ui, segment(ui, 1), "Sans", s.sans);
  segmentButton(ui, segment(ui, 2), "Justify", s.justify);
  segmentButton(ui, segment(ui, 3), "Left", !s.justify);

  ui.text(Rect{kPad, static_cast<int16_t>(buttonsY(ui) + kButtonH + 14), static_cast<int16_t>(w - 2 * kPad),
               ui.lineHeight(FontSmall)},
          "Changes apply when you close this", FontSmall, TextAlign::Center);
}

ReadingTap readingShadeHit(const Ui& ui, int16_t x, int16_t y) {
  ReadingTap tap;
  if (y < shadeTop(ui)) {
    tap.hit = ReadingHit::Outside;
    return tap;
  }
  if (inside(doneRect(ui), x, y, 8)) {
    tap.hit = ReadingHit::Done;
    return tap;
  }
  const ReadingHit sliders[3] = {ReadingHit::TextSize, ReadingHit::Margins, ReadingHit::LineSpacing};
  for (int i = 0; i < 3; ++i) {
    if (inside(sliderRect(ui, i), x, y, kTouchSlop)) {
      tap.hit = sliders[i];
      tap.value = valueAt(sliderRect(ui, i), x);
      return tap;
    }
  }
  const ReadingHit segs[4] = {ReadingHit::Serif, ReadingHit::Sans, ReadingHit::Justify, ReadingHit::Left};
  for (int i = 0; i < 4; ++i) {
    if (inside(segment(ui, i), x, y, 6)) {
      tap.hit = segs[i];
      return tap;
    }
  }
  return tap;
}

int readingSliderValue(const Ui& ui, int16_t x) { return valueAt(sliderRect(ui, 0), x); }

}  // namespace inkpop
