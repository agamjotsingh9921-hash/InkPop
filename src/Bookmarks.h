#pragma once
// Bookmarks: saved spots in a book, kept in /.inkpop/pos/<id>.bmk.

#include <vector>

#include "BookIo.h"

namespace inkpop {

struct Bookmark {
  ReadingPosition pos;
  int percent = 0;
};

constexpr size_t kMaxBookmarks = 20;

std::vector<Bookmark> loadBookmarks(const char* bookPath);
void saveBookmarks(const char* bookPath, const std::vector<Bookmark>& marks);

}  // namespace inkpop
