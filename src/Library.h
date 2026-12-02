#pragma once
// Finds books on the SD card: the card root plus one level of folders, and
// groups them by folder (e.g. "Books" and "Pushed Books").

#include <WString.h>

#include <vector>

namespace inkpop {

enum class BookFormat : uint8_t { Txt, Epub };

struct Book {
  String path;    // full path on the card, e.g. "/Books/003_frankenstein.epub"
  String title;   // readable title made from the file name, e.g. "Frankenstein"
  String folder;  // top-level folder, e.g. "Books"; empty for the card root
  BookFormat format;
};

struct Folder {
  String name;               // display name
  std::vector<int> books;    // indexes into Library::books(), sorted by title
};

class Library {
 public:
  // Mounts the card if needed and rescans. Returns false if the card failed.
  bool scan();
  const std::vector<Book>& books() const { return books_; }
  const std::vector<Folder>& folders() const { return folders_; }
  bool cardOk() const { return cardOk_; }
  // Starts the SD card (a few tries). On readers where the card shares the
  // display's SPI bus (X3) this must run before the display starts.
  bool mount();
  // Why the card didn't start, in plain words ("" when it did).
  const char* cardProblem() const;

  // Turns a file name into a readable title: decodes "%20", drops a leading
  // "001_" number, swaps "_" for spaces and capitalizes all-lowercase names.
  static String prettyTitle(const char* fileName, size_t extLen);

 private:
  void scanFolder(const char* path, const char* topFolder, int depth);
  void buildFolders();
  static constexpr size_t kMaxBooks = 500;
  std::vector<Book> books_;
  std::vector<Folder> folders_;
  bool mounted_ = false;
  bool cardOk_ = false;
};

}  // namespace inkpop
