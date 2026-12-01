#pragma once
// How books look: text size, margins, line spacing, font and alignment.
// Saved on the reader and shown in the "reading shade" that slides up from the
// bottom of the screen.

#include <cstdint>

#include "Ui.h"

namespace inkpop {

struct ReadingSettings {
  uint8_t textSize = 40;     // 1..100 (mapped to a pixel size by bodySizePx())
  uint8_t margins = 30;      // 1..100 (mapped by marginPx())
  uint8_t lineSpacing = 40;  // 1..100 (mapped by lineSpacingPct())
  bool sans = false;         // false = Serif, true = Sans
  bool justify = true;       // false = left aligned

  uint16_t bodySizePx() const { return static_cast<uint16_t>(14 + (textSize - 1) * 32 / 99); }        // 14..46 px
  int16_t marginPx() const { return static_cast<int16_t>(8 + (margins - 1) * 64 / 99); }              // 8..72 px
  uint16_t lineSpacingPct() const { return static_cast<uint16_t>(85 + (lineSpacing - 1) * 95 / 99); }  // 85..180 %

  bool operator==(const ReadingSettings& o) const {
    return textSize == o.textSize && margins == o.margins && lineSpacing == o.lineSpacing && sans == o.sans &&
           justify == o.justify;
  }
  bool operator!=(const ReadingSettings& o) const { return !(*this == o); }

  void load();
  void save() const;
};

// ------------------------------------------------------------------ shade

// The reading shade covers the bottom of the screen; the page stays visible above.
constexpr int16_t kReadingShadeH = 430;

// A swipe that starts near the bottom edge and moves up opens the shade.
bool isPullUp(int16_t startY, int16_t endY, int16_t screenH);

void drawReadingShade(Ui& ui, const ReadingSettings& s);

enum class ReadingHit : uint8_t { None, TextSize, Margins, LineSpacing, Serif, Sans, Justify, Left, Done, Outside };
struct ReadingTap {
  ReadingHit hit = ReadingHit::None;
  int value = 0;  // 1..100 for the sliders
};
ReadingTap readingShadeHit(const Ui& ui, int16_t x, int16_t y);

// Value (1..100) for a finger at `x` on one of the three sliders (dragging).
int readingSliderValue(const Ui& ui, int16_t x);

}  // namespace inkpop
