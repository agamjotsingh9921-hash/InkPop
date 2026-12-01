#pragma once
// Highlights: passages you mark in a book, kept in /.inkpop/pos/<id>.hl.
// Each one remembers the page it starts on and its words, so it is found
// again after the text size or margins change.

#include <WString.h>

#include <vector>

#include "BookIo.h"

namespace inkpop {

struct Highlight {
  ReadingPosition pos;  // the page it starts on
  int percent = 0;
  String text;          // the highlighted words (up to kMaxHighlightChars)
};

constexpr size_t kMaxHighlights = 60;
constexpr size_t kMaxHighlightChars = 300;

std::vector<Highlight> loadHighlights(const char* bookPath);
void saveHighlights(const char* bookPath, const std::vector<Highlight>& list);

}  // namespace inkpop
