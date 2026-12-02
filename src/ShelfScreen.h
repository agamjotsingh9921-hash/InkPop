#pragma once
// The library as bookshelves: each folder is its own shelf with a row of
// covers (books being read first) and an "All" tile; above the shelves,
// Continue, Surprise me and Beam. Inside a folder, the books are a grid of
// covers with All / Reading / Finished / New filters.

#include <vector>

#include "Ui.h"

namespace inkpop {

struct ShelfBook {
  const char* path;
  const char* title;
  const char* author;  // may be ""
  int percent;         // -1 = not started
  bool done;
};

struct Shelf {
  const char* name;
  int total;                    // books in the folder
  std::vector<ShelfBook> books;  // the first few, shown as covers
};

constexpr int kShelfCovers = 4;     // covers per shelf (then the "All" tile)
constexpr int kShelvesPerPage = 2;

struct ShelvesView {
  const char* subtitle;  // e.g. "46 books"
  bool hasContinue;
  std::vector<Shelf> shelves;
  int firstShelf = 0;  // first shelf on screen
  int selected = -1;   // target chosen with the buttons (see shelfTargets), -1 = none
  const char* emptyHint = nullptr;
  int16_t screenW = 480;  // set from the screen (528 on the X3)
};

enum class ShelfHitKind : uint8_t { None, Continue, Pick, Beam, Book, All };
struct ShelfHit {
  ShelfHitKind kind = ShelfHitKind::None;
  int shelf = -1;  // index into view.shelves
  int book = -1;   // index into that shelf's books
};

// Everything on screen that can be chosen with the buttons, in order.
std::vector<ShelfHit> shelfTargets(const ShelvesView& view);
void drawShelves(Ui& ui, const ShelvesView& view);
ShelfHit shelvesHit(const Ui& ui, const ShelvesView& view, int16_t x, int16_t y);

constexpr int kGridPerPage = 12;  // 4 across, 3 down

struct GridView {
  const char* title;
  const char* subtitle;
  const char* const* chips;
  int chipCount;
  int chipSelected;
  std::vector<ShelfBook> books;  // all books after the filter
  int first = 0;                 // first book on screen
  int selected = -1;
  int chipFocus = -1;  // buttons-only readers: the filter button with the focus frame
  // Select mode: tick books to delete several at once.
  bool selectMode = false;
  std::vector<uint8_t> checked;  // one per book in `books`
  int checkedCount = 0;
  const char* empty;
};

void drawGrid(Ui& ui, const GridView& view);
int gridHit(const Ui& ui, const GridView& view, int16_t x, int16_t y);  // book index or -1
bool gridSelectHit(const Ui& ui, int16_t x, int16_t y);  // the "Select" / "Done" button
bool gridDeleteHit(const Ui& ui, int16_t x, int16_t y);  // "Delete (n)" in select mode

}  // namespace inkpop
