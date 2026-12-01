#pragma once
// "Pick a random book": shows one book from the library (cover, title,
// author) with "Read it" and "Pick another".

#include "Covers.h"
#include "Ui.h"

namespace inkpop {

struct PickView {
  const char* bookPath;
  const char* title;
  const char* author;  // may be empty
  const char* folder;
  int percent;         // -1 = not started
};

void drawPickScreen(Ui& ui, const PickView& view);

enum class PickHit : uint8_t { None, Read, Another, Back };
PickHit pickHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
