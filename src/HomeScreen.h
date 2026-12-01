#pragma once
// The home screen: the book you're reading (cover, title, author, progress)
// with a big "Continue reading" button, and a way into the library.

#include "Covers.h"
#include "Ui.h"

namespace inkpop {

struct HomeView {
  const char* bookPath;  // nullptr when no book has been opened yet
  BookCard card;
  const char* battery;  // e.g. "87%", or nullptr
};

void drawHome(Ui& ui, const HomeView& view);

enum class HomeHit : uint8_t { None, Continue, Library };
HomeHit homeHit(const Ui& ui, bool hasBook, int16_t x, int16_t y);

}  // namespace inkpop
