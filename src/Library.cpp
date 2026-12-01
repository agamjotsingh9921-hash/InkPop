#include "Library.h"

#include <SDCardManager.h>

#include <algorithm>

namespace inkpop {
namespace {

bool endsWithIgnoreCase(const char* s, const char* suffix) {
  const size_t n = strlen(s), m = strlen(suffix);
  return n >= m && strcasecmp(s + n - m, suffix) == 0;
}

bool skipFolder(const char* name) {
  return name[0] == '.' || strcasecmp(name, "System Volume Information") == 0 ||
         strcasecmp(name, "LOST.DIR") == 0;
}

}  // namespace

bool Library::scan() {
  books_.clear();
  if (!mounted_) {
    mounted_ = SdMan.begin();
    Serial.printf("[inkpop] SD card %s\n", mounted_ ? "mounted" : "failed");
  }
  cardOk_ = mounted_;
  if (!mounted_) return false;

  books_.reserve(64);
  scanFolder("/", 0);
  std::sort(books_.begin(), books_.end(),
            [](const Book& a, const Book& b) { return strcasecmp(a.title.c_str(), b.title.c_str()) < 0; });
  Serial.printf("[inkpop] found %u books\n", static_cast<unsigned>(books_.size()));
  return true;
}

void Library::scanFolder(const char* path, int depth) {
  FsFile dir = SdMan.open(path);
  if (!dir || !dir.isDir()) {
    Serial.printf("[inkpop] cannot open folder %s\n", path);
    return;
  }
  char name[256];
  FsFile entry;
  while (books_.size() < kMaxBooks && entry.openNext(&dir, O_RDONLY)) {
    entry.getName(name, sizeof(name));
    const bool isDir = entry.isDir();
    entry.close();
    if (name[0] == '\0') continue;

    String full = String(path);
    if (!full.endsWith("/")) full += "/";
    full += name;

    if (isDir) {
      if (depth < 1 && !skipFolder(name)) scanFolder(full.c_str(), depth + 1);
      continue;
    }
    if (name[0] == '.') continue;  // macOS "._" files and other hidden files

    BookFormat format;
    size_t extLen;
    if (endsWithIgnoreCase(name, ".txt")) {
      format = BookFormat::Txt;
      extLen = 4;
    } else if (endsWithIgnoreCase(name, ".epub")) {
      format = BookFormat::Epub;
      extLen = 5;
    } else {
      continue;
    }
    String title = String(name);
    title.remove(title.length() - extLen);
    books_.push_back(Book{full, title, format});
  }
  dir.close();
}

}  // namespace inkpop
