#pragma once
// Removing books: resetting one to "not started" (for a book opened by
// mistake), or deleting it from the SD card along with InkPop's files for it.

namespace inkpop {

// Forgets the reading position, progress and reading time of a book. The
// book, its bookmarks and highlights stay.
void resetBookProgress(const char* bookPath);

// Deletes the book file and everything InkPop saved for it (position,
// progress, cover thumbnail, bookmarks, highlights, laid-out pages).
// Returns false if the book file couldn't be removed.
bool deleteBookFiles(const char* bookPath);

// Forgets which book was last open (the Continue button).
void clearLastBook();

}  // namespace inkpop
