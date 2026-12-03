#include "Ui.h"

#include <math.h>

#include "Clock.h"
#include <new>

#include "fonts/InkPopBookFont.h"
#include "fonts/InkPopSmallFont.h"
#include "fonts/InkPopTitleFont.h"
#include "fonts/InkPopUiFont.h"

namespace inkpop {

bool Ui::begin() {
  if (display_.getFrameBuffer() == nullptr) return false;
  // Static storage: the canvas lives for the whole run and is created once.
  static freeink::ui::DisplayTarget canvas(display_.getFrameBuffer(), display_.getDisplayWidth(),
                                           display_.getDisplayHeight(), display_.getDisplayWidthBytes(),
                                           freeink::ui::Orientation::Portrait);
  canvas_ = &canvas;
  canvas_->setFont(FontSmall, freeink::ui::kInkPopSmallFont);
  canvas_->setFont(FontUi, freeink::ui::kInkPopUiFont);
  canvas_->setFont(FontTitle, freeink::ui::kInkPopTitleFont);
  canvas_->setFont(FontBook, freeink::ui::kInkPopBookFont);
  return true;
}

void Ui::text(Rect r, const char* s, Font f, TextAlign align, bool inverted) {
  TextStyle style;
  style.font = f;
  style.align = align;
  style.color = inverted ? Color::White : Color::Black;
  style.maxLines = 1;
  canvas_->text(r, s, style);
}

void Ui::hline(int16_t x, int16_t y, int16_t w, uint8_t thickness) {
  canvas_->fill(Rect{x, y, w, thickness}, Paint::solid(Color::Black));
}

void Ui::present(bool forceFull) {
  if (forceFull || fastRefreshes_ + 1 >= fullRefreshEvery_) {
    display_.displayBuffer(EInkDisplay::FULL_REFRESH);
    fastRefreshes_ = 0;
  } else {
    display_.displayBuffer(EInkDisplay::FAST_REFRESH);
    ++fastRefreshes_;
  }
}

void Ui::drawStatusBar(bool inverted) {
  const int16_t w = width();
  const int16_t lh = lineHeight(FontSmall);
  const Rect bar{0, 0, w, kStatusBarH};
  fill(bar, inverted ? Color::Black : Color::White);
  // Kept well inside the edges and low in the bar: the device's frame covers
  // and shades the outermost pixels. Drawn bold so it stays easy to read.
  constexpr int16_t kInset = 30;
  const Rect row{kInset, static_cast<int16_t>(kStatusBarH - lh + 3), static_cast<int16_t>(w - 2 * kInset), lh};
  Date d;
  if (clock::now(&d)) {
    char date[16], time[16];
    clock::formatDate(d, date, sizeof(date));
    clock::formatTime(d, time, sizeof(time));
    boldText(row, date, FontSmall, TextAlign::Left, inverted);
    boldText(row, time, FontSmall, TextAlign::Center, inverted);
  }
  if (batteryText_ != nullptr) {
    const char* b = batteryText_();
    if (b != nullptr) boldText(row, b, FontSmall, TextAlign::Right, inverted);
  }
}

void Ui::boldText(Rect r, const char* s, Font f, TextAlign align, bool inverted) {
  text(r, s, f, align, inverted);
  r.x = static_cast<int16_t>(r.x + 1);
  text(r, s, f, align, inverted);
}

void Ui::progressRing(int16_t cx, int16_t cy, int16_t radius, int16_t thickness, int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  const int outer2 = radius * radius;
  const int inner = radius - thickness;
  const int inner2 = inner * inner;
  const int thinInner2 = (radius - 1) * (radius - 1);
  for (int16_t dy = -radius; dy <= radius; ++dy) {
    for (int16_t dx = -radius; dx <= radius; ++dx) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > outer2 || d2 < inner2) continue;
      // Angle clockwise from 12 o'clock, 0..360.
      float a = atan2f(static_cast<float>(dx), static_cast<float>(-dy)) * 57.29578f;
      if (a < 0) a += 360.0f;
      const bool done = a <= percent * 3.6f;
      // The unread part of the ring is a thin outline only.
      if (done || d2 >= thinInner2) {
        canvas_->fill(Rect{static_cast<int16_t>(cx + dx), static_cast<int16_t>(cy + dy), 1, 1}, Paint::solid(Color::Black));
      }
    }
  }
}

void drawBookFooter(Ui& ui, int16_t marginX, const char* title, const char* pageInfo, int percent) {
  const int16_t w = ui.width();
  const int16_t y = static_cast<int16_t>(ui.height() - kBookFooterH + 8);
  ui.hline(marginX, static_cast<int16_t>(y - 6), static_cast<int16_t>(w - 2 * marginX));

  constexpr int16_t kRingR = 11;
  const int16_t lh = ui.lineHeight(FontSmall);
  ui.progressRing(static_cast<int16_t>(w - marginX - kRingR), static_cast<int16_t>(y + lh / 2), kRingR, 4, percent);

  char right[48];
  if (pageInfo != nullptr && pageInfo[0] != '\0') {
    snprintf(right, sizeof(right), "%s  \xC2\xB7  %d%%", pageInfo, percent);
  } else {
    snprintf(right, sizeof(right), "%d%%", percent);
  }
  const int16_t textRight = static_cast<int16_t>(w - marginX - 2 * kRingR - 10);
  const int16_t rightW = ui.textWidth(FontSmall, right);
  ui.text(Rect{marginX, y, static_cast<int16_t>(textRight - marginX - rightW - 14), lh}, title, FontSmall);
  ui.text(Rect{marginX, y, static_cast<int16_t>(textRight - marginX), lh}, right, FontSmall, TextAlign::Right);
}

freeink::ui::Point Ui::touchToCanvas(float nx, float ny) const {
  return freeink::ui::touchToLogical(canvas_->deviceContext(), nx, ny);
}

}  // namespace inkpop
