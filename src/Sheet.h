#pragma once
// A small panel that slides over the bottom of the current screen with a
// title, an optional message and a few buttons (book menu, "Delete?" question).

#include "Ui.h"

namespace inkpop {

// `danger` is the index of a button drawn filled (the risky one), or -1.
void drawSheet(Ui& ui, const char* title, const char* message, const char* const* buttons, int count, int danger,
               int focus = -1);
// Which button is at (x, y): its index, -2 for outside the panel, -1 for none.
int sheetHit(const Ui& ui, int count, int16_t x, int16_t y);

}  // namespace inkpop
