#include "Library.h"

#include <SDCardManager.h>

#include <algorithm>
#include <cctype>
#include <string>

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

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

String Library::prettyTitle(const char* fileName, size_t extLen) {
  const size_t len = strlen(fileName) - extLen;
  std::string out;
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) {
    const char c = fileName[i];
    if (c == '%' && i + 2 < len && hexValue(fileName[i + 1]) >= 0 && hexValue(fileName[i + 2]) >= 0) {
      out += static_cast<char>(hexValue(fileName[i + 1]) * 16 + hexValue(fileName[i + 2]));  // "%20" -> " "
      i += 2;
    } else {
      out += c == '_' ? ' ' : c;
    }
  }
  // Drop a leading catalogue number such as "001 " (from "001_").
  size_t start = 0;
  while (start < out.size() && isdigit(static_cast<unsigned char>(out[start]))) ++start;
  if (start > 0 && start < out.size() && out[start] == ' ') {
    out.erase(0, start + 1);
  }
  // Collapse repeated spaces and trim.
  std::string clean;
  for (const char c : out) {
    if (c == ' ' && (clean.empty() || clean.back() == ' ')) continue;
    clean += c;
  }
  while (!clean.empty() && clean.back() == ' ') clean.pop_back();
  // All-lowercase names ("the time machine") get each word capitalized.
  const bool hasUpper = std::any_of(clean.begin(), clean.end(), [](char c) { return isupper(static_cast<unsigned char>(c)); });
  if (!hasUpper) {
    bool startOfWord = true;
    for (char& c : clean) {
      if (startOfWord && islower(static_cast<unsigned char>(c))) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
      startOfWord = c == ' ';
    }
  }
  return clean.empty() ? String(fileName) : String(clean.c_str());
}

bool Library::mount() {
  if (mounted_) return true;
  for (int attempt = 0; attempt < 3 && !mounted_; ++attempt) {
    if (attempt > 0) delay(300);  // some cards need a moment after power-up
    mounted_ = SdMan.begin();
  }
  Serial.printf("[inkpop] SD card %s\n", mounted_ ? "mounted" : "failed");
  return mounted_;
}

const char* Library::cardProblem() const {
  if (mounted_) return "";
  switch (SdMan.startupError()) {
    case SDCardManager::StartupError::CardNotDetected: return "The card didn't answer. Is it pushed all the way in?";
    case SDCardManager::StartupError::CardCommunicationFailure: return "The card answered but couldn't be read.";
    case SDCardManager::StartupError::VolumeMountFailed: return "The card's format isn't supported (use FAT32 or exFAT).";
    default: return "The card couldn't be started.";
  }
}

namespace {
constexpr size_t kPoolBlock = 4096;
}

void Library::clearPool() {
  for (char* b : pool_) free(b);
  pool_.clear();
  poolUsed_ = 0;
  folderNames_.clear();
}

const char* Library::keep(const char* text) {
  const size_t n = strlen(text) + 1;
  if (pool_.empty() || poolUsed_ + n > kPoolBlock) {
    char* block = static_cast<char*>(malloc(n > kPoolBlock ? n : kPoolBlock));
    if (block == nullptr) return "";
    pool_.push_back(block);
    poolUsed_ = 0;
  }
  char* out = pool_.back() + poolUsed_;
  memcpy(out, text, n);
  poolUsed_ += n;
  return out;
}

const char* Library::keepFolder(const char* name) {
  for (const char* f : folderNames_) {
    if (strcmp(f, name) == 0) return f;
  }
  const char* f = keep(name);
  folderNames_.push_back(f);
  return f;
}

void Library::unload() {
  books_.clear();
  books_.shrink_to_fit();
  folders_.clear();
  folders_.shrink_to_fit();
  clearPool();
}

bool Library::scan() {
  books_.clear();
  books_.shrink_to_fit();
  folders_.clear();
  clearPool();
  mount();
  cardOk_ = mounted_;
  if (!mounted_) return false;

  books_.reserve(64);
  scanFolder("/", "", 0);
  books_.shrink_to_fit();  // no spare room kept on the X3's small memory
  buildFolders();
  Serial.printf("[inkpop] found %u books in %u folders\n", static_cast<unsigned>(books_.size()),
                static_cast<unsigned>(folders_.size()));
  return true;
}

void Library::scanFolder(const char* path, const char* topFolder, int depth) {
  FsFile dir = SdMan.open(path);
  if (!dir || !dir.isDir()) {
    Serial.printf("[inkpop] cannot open folder %s\n", path);
    return;
  }
  char name[256];
  FsFile entry;
  while (books_.size() < kMaxBooks && entry.openNext(&dir, O_RDONLY)) {
#if INKPOP_LITE
    // X3: a huge card can't all fit in memory; stop while there's still
    // enough left for the reader itself.
    if (ESP.getFreeHeap() < 28 * 1024) {
      entry.close();
      break;
    }
#endif
    entry.getName(name, sizeof(name));
    const bool isDir = entry.isDir();
    entry.close();
    if (name[0] == '\0') continue;

    String full = String(path);
    if (!full.endsWith("/")) full += "/";
    full += name;

    if (isDir) {
      // Books in deeper folders are grouped under their top-level folder.
      if (depth < 1 && !skipFolder(name)) scanFolder(full.c_str(), depth == 0 ? name : topFolder, depth + 1);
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
    const String title = prettyTitle(name, extLen);
    books_.push_back(Book{PoolStr(keep(full.c_str())), PoolStr(keep(title.c_str())), PoolStr(keepFolder(topFolder)), format});
  }
  dir.close();
}

void Library::buildFolders() {
  for (int i = 0; i < static_cast<int>(books_.size()); ++i) {
    const PoolStr& f = books_[i].folder;
    auto it = std::find_if(folders_.begin(), folders_.end(), [&](const Folder& x) { return f == x.name; });
    if (it == folders_.end()) {
      folders_.push_back(Folder{String(f.c_str()), {}});
      it = folders_.end() - 1;
    }
    it->books.push_back(i);
  }
  for (Folder& f : folders_) {
    // Keep a numbered collection (001_, 002_...) in file order; sort the rest by title.
    std::sort(f.books.begin(), f.books.end(), [&](int a, int b) {
      return strcasecmp(books_[a].path.c_str(), books_[b].path.c_str()) < 0;
    });
    if (f.name.length() == 0) f.name = "On the SD card";
  }
  // Folders alphabetically, loose books on the card root last.
  std::sort(folders_.begin(), folders_.end(), [](const Folder& a, const Folder& b) {
    const bool aRoot = a.name == "On the SD card", bRoot = b.name == "On the SD card";
    if (aRoot != bRoot) return bRoot;
    return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });
}

}  // namespace inkpop
