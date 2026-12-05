#pragma once
// Search in book: a box with what you've typed, then either the keyboard
// (typing) or the list of matches (after searching).

#include <vector>

#include "EpubReader.h"
#include "Ui.h"

namespace inkpop {

struct SearchView {
  const char* query;
  bool typing;      // keyboard shown (else results)
  int keyFocus;     // buttons-only: focused key, -1 = none
  const std::vector<EpubReader::SearchHit>* hits;
  int first;        // first match on screen
  int selected;     // buttons-only: focused match, -1 = none
  bool searched;    // a search has run (so "no matches" can be said)
};

constexpr int kSearchMax = 60;  // matches kept per search

int searchRowsPerPage(const Ui& ui);
void drawSearch(Ui& ui, const SearchView& v);
// Results: index of the match tapped, -1 none. -2 = the search box (type
// again), -3 = back.
int searchHit(const Ui& ui, const SearchView& v, int16_t x, int16_t y);

}  // namespace inkpop
