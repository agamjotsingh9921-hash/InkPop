#pragma once
// Plain-text book reader. Pages are laid out on the fly from the file: each
// page reads a chunk starting at its first byte, word-wraps it with the real
// font widths, and records where the next page begins. Going back uses the
// recorded page starts, so no pre-pass over the whole book is needed.

#include <SdFat.h>
#include <WString.h>

#include <vector>

#include "Ui.h"

namespace inkpop {

class TxtReader {
 public:
  bool open(const char* path, const String& title);
  void close();
  bool isOpen() const { return open_; }

  // Draws the current page (and its footer) into the canvas.
  void render(Ui& ui);
  bool nextPage();  // false at the end of the book
  bool prevPage();  // false at the first page

 private:
  static constexpr size_t kChunk = 4096;  // more than one page of text
  static constexpr size_t kMaxLine = 512;

  // Lays out and draws the page that starts at `start`; returns the file
  // offset where the following page starts.
  uint32_t layoutPage(Ui& ui, uint32_t start, Rect area);
  void drawFooter(Ui& ui, Rect area);

  FsFile file_;
  String title_;
  uint32_t size_ = 0;
  bool open_ = false;
  std::vector<uint32_t> pageStarts_;
  size_t page_ = 0;
  uint32_t nextStart_ = 0;
  char chunk_[kChunk];
};

}  // namespace inkpop
