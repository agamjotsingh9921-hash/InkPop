#pragma once
// Draws the library: a title, the list of books with the selection
// highlighted, and a hint line. Scrolls so the selected book stays visible.

#include "Library.h"
#include "Ui.h"

namespace inkpop {

constexpr int16_t kLibraryHeaderH = 76;
constexpr int16_t kLibraryFooterH = 44;
constexpr int16_t kLibraryRowH = 58;

// The "Light" button in the library header.
Rect libraryLightButton(const Ui& ui);

// `topRow` is the first visible row; it is adjusted to keep `selected` on screen.
void drawLibrary(Ui& ui, const Library& library, int selected, int& topRow);

}  // namespace inkpop
