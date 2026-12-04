#pragma once
// Finds books on the SD card: the card root plus one level of folders, and
// groups them by folder (e.g. "Books" and "Pushed Books").

#include <WString.h>

#include <cstring>
#include <vector>

namespace inkpop {

enum class BookFormat : uint8_t { Txt, Epub };

// Text kept in the library's shared text blocks (see Library::pool_): a
// pointer instead of a String per book, because the X3 has so little memory
// that a few hundred books' Strings left no room to open a book or start
// Wi-Fi. Reads like a String where the app uses it.
class PoolStr {
 public:
  PoolStr() = default;
  explicit PoolStr(const char* p) : p_(p != nullptr ? p : "") {}
  const char* c_str() const { return p_; }
  size_t length() const { return strlen(p_); }
  operator String() const { return String(p_); }
  bool operator==(const char* o) const { return o != nullptr && strcmp(p_, o) == 0; }
  bool operator==(const String& o) const { return strcmp(p_, o.c_str()) == 0; }
  bool operator==(const PoolStr& o) const { return p_ == o.p_ || strcmp(p_, o.p_) == 0; }

 private:
  const char* p_ = "";
};

struct Book {
  PoolStr path;    // full path on the card, e.g. "/Books/003_frankenstein.epub"
  PoolStr title;   // readable title made from the file name, e.g. "Frankenstein"
  PoolStr folder;  // top-level folder, e.g. "Books"; empty for the card root (shared by its books)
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
  // Frees the book list (X3: so the book engine can take its memory first).
  void unload();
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
  // Copies text into the shared blocks; the pointer stays valid until the
  // next scan. Blocks are never moved, only added.
  const char* keep(const char* text);
  const char* keepFolder(const char* name);  // the same pointer for the same folder name
  void clearPool();
  std::vector<char*> pool_;
  size_t poolUsed_ = 0;  // bytes used in the last block
  std::vector<const char*> folderNames_;
  void buildFolders();
  static constexpr size_t kMaxBooks = 500;
  std::vector<Book> books_;
  std::vector<Folder> folders_;
  bool mounted_ = false;
  bool cardOk_ = false;
};

}  // namespace inkpop
