#pragma once
// The library screens: a list of folders, or the books inside one folder.
// Both are the same scrolling list with a header, a scroll bar and a hint line.

#include <vector>

#include "Library.h"
#include "Ui.h"

namespace inkpop {

constexpr int16_t kLibraryHeaderH = 100;  // status bar + title
constexpr int16_t kLibraryFooterH = 44;
constexpr int16_t kLibraryRowH = 58;
constexpr int16_t kBackButtonW = 170;  // tap area of "< Library" in the header

struct ListRow {
  const char* label;
  const char* tag;  // small text on the right, e.g. "EPUB" or "30 books"
};

struct ListView {
  const char* title;     // header title
  const char* subtitle;  // small text next to the title, e.g. "16 books"
  bool backArrow;        // show "<" before the title (inside a folder)
  const char* hint;      // footer hint
  const char* empty;     // message when there are no rows (nullptr = none)
  const char* corner;    // small text at the top right, e.g. battery "87%" (nullptr = none)
};

// Rows that fit on one screen.
int libraryRowsPerPage(const Ui& ui);

// Draws the list. `topRow` is the first visible row and is adjusted so
// `selected` stays on screen.
void drawList(Ui& ui, const ListView& view, const std::vector<ListRow>& rows, int selected, int& topRow);

}  // namespace inkpop
