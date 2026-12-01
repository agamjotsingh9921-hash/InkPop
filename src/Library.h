#pragma once
// Finds books on the SD card: the card root plus one level of folders.

#include <WString.h>

#include <vector>

namespace inkpop {

enum class BookFormat : uint8_t { Txt, Epub };

struct Book {
  String path;   // full path on the card, e.g. "/Books/Dracula.txt"
  String title;  // file name without folder and extension
  BookFormat format;
};

class Library {
 public:
  // Mounts the card if needed and rescans. Returns false if the card failed.
  bool scan();
  const std::vector<Book>& books() const { return books_; }
  bool cardOk() const { return cardOk_; }

 private:
  void scanFolder(const char* path, int depth);
  static constexpr size_t kMaxBooks = 300;
  std::vector<Book> books_;
  bool mounted_ = false;
  bool cardOk_ = false;
};

}  // namespace inkpop
