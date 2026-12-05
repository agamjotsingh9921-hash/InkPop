#pragma once
// How books look: text size, margins, line and paragraph spacing, font and
// alignment. Saved on the reader; changed from the reader menu (ReaderMenu.h).

#include <cstdint>

namespace inkpop {

struct ReadingSettings {
  uint8_t textSize = 40;          // 1..100 (mapped to a pixel size by bodySizePx())
  uint8_t margins = 30;           // 1..100 (mapped by marginPx())
  uint8_t lineSpacing = 40;       // 1..100 (mapped by lineSpacingPct())
  uint8_t paragraphSpacing = 50;  // 1..100 (mapped by paragraphSpacingPct())
  bool sans = false;              // false = Serif, true = Sans
  bool justify = true;            // false = left aligned
  bool landscape = false;         // read with the screen turned sideways

  uint16_t bodySizePx() const { return static_cast<uint16_t>(14 + (textSize - 1) * 32 / 99); }        // 14..46 px
  int16_t marginPx() const { return static_cast<int16_t>(8 + (margins - 1) * 64 / 99); }              // 8..72 px
  uint16_t lineSpacingPct() const { return static_cast<uint16_t>(85 + (lineSpacing - 1) * 95 / 99); }  // 85..180 %
  uint16_t paragraphSpacingPct() const { return static_cast<uint16_t>((paragraphSpacing - 1) * 200 / 99); }  // 0..200 %

  // Defaults for the Layout tab's "Reset" button.
  void resetLayout() {
    margins = 30;
    paragraphSpacing = 50;
  }

  bool operator==(const ReadingSettings& o) const {
    return textSize == o.textSize && margins == o.margins && lineSpacing == o.lineSpacing &&
           paragraphSpacing == o.paragraphSpacing && sans == o.sans && justify == o.justify && landscape == o.landscape;
  }
  bool operator!=(const ReadingSettings& o) const { return !(*this == o); }

  void load();
  void save() const;
};

}  // namespace inkpop
