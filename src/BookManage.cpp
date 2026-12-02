#include "BookManage.h"

#include <Arduino.h>
#include <SDCardManager.h>

#include "BookIo.h"

namespace inkpop {
namespace {
void removePosFile(const char* bookPath, const char* ext) {
  char path[48];
  snprintf(path, sizeof(path), "/.inkpop/pos/%08lx.%s", static_cast<unsigned long>(pathId(bookPath)), ext);
  if (SdMan.exists(path)) SdMan.remove(path);
}
}  // namespace

void resetBookProgress(const char* bookPath) {
  removePosFile(bookPath, "txt");  // reading position
  removePosFile(bookPath, "inf");  // title, author, progress, finished
  removePosFile(bookPath, "sta");  // reading time for this book
}

bool deleteBookFiles(const char* bookPath) {
  // The page cache folder is named from the file's size, so read it first.
  uint64_t size = 0;
  {
    FsFile f = SdMan.open(bookPath, O_RDONLY);
    if (f) {
      size = f.fileSize();
      f.close();
    }
  }
  if (!SdMan.remove(bookPath)) {
    Serial.printf("[inkpop] cannot delete %s\n", bookPath);
    return false;
  }
  static const char* const kExts[] = {"txt", "inf", "sta", "thm", "bmk", "hl"};
  for (const char* ext : kExts) removePosFile(bookPath, ext);
  if (size > 0) {
    char folder[40];
    snprintf(folder, sizeof(folder), "/.inkpop/%08lx", static_cast<unsigned long>(bookCacheId(bookPath, size)));
    if (SdMan.exists(folder)) SdMan.removeDir(folder);
  }
  return true;
}

void clearLastBook() {
  if (SdMan.exists("/.inkpop/last.txt")) SdMan.remove("/.inkpop/last.txt");
}

}  // namespace inkpop
