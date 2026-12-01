#include "Ui.h"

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
  if (forceFull || fastRefreshes_ >= kFullRefreshEvery) {
    display_.displayBuffer(EInkDisplay::FULL_REFRESH);
    fastRefreshes_ = 0;
  } else {
    display_.displayBuffer(EInkDisplay::FAST_REFRESH);
    ++fastRefreshes_;
  }
}

freeink::ui::Point Ui::touchToCanvas(float nx, float ny) const {
  return freeink::ui::touchToLogical(canvas_->deviceContext(), nx, ny);
}

}  // namespace inkpop
