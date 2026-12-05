#pragma once
// English dictionary: looks words up in /dictionary/english.dict on the SD card
// (made from WordNet by tools/make_dictionary.py), and the panel that shows a
// meaning over the page.

#include <WString.h>

#include "Ui.h"

namespace inkpop {

struct Definition {
  String word;  // the word as found (base form, e.g. "run" for "running")
  String text;  // "#noun" lines, "1. ..." meanings, quoted examples
};

enum class LookupResult : uint8_t { Found, NotFound, NoDictionary };

// `raw` is the word as it appears in the book (any case, with punctuation).
LookupResult lookUp(const char* raw, Definition* out);

// The panel: the word, its meanings, and two buttons (Highlight, Close).
// `focus` frames a button for buttons-only readers (-1 none).
void drawDefinition(Ui& ui, const char* shownWord, LookupResult result, const Definition& def, int focus);
int definitionHit(const Ui& ui, int16_t x, int16_t y);  // 0 Highlight, 1 Close, -1 none (outside the panel = close)
int16_t definitionTop(const Ui& ui);

}  // namespace inkpop
