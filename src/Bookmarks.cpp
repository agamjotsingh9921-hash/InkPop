#include "Bookmarks.h"

#include <Arduino.h>
#include <SDCardManager.h>

namespace inkpop {
namespace {

void marksPath(const char* bookPath, char* out, size_t cap) {
  snprintf(out, cap, "/.inkpop/pos/%08lx.bmk", static_cast<unsigned long>(pathId(bookPath)));
}

}  // namespace

std::vector<Bookmark> loadBookmarks(const char* bookPath) {
  std::vector<Bookmark> marks;
  char path[48];
  marksPath(bookPath, path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return marks;
  char text[kMaxBookmarks * 40 + 1];
  const int n = f.read(text, sizeof(text) - 1);
  f.close();
  if (n <= 0) return marks;
  text[n] = '\0';
  marks.reserve(kMaxBookmarks);
  // One bookmark per line: "<chapter> <char> <percent>".
  for (char* line = strtok(text, "\n"); line != nullptr && marks.size() < kMaxBookmarks; line = strtok(nullptr, "\n")) {
    unsigned long a = 0, b = 0;
    int pct = 0;
    if (sscanf(line, "%lu %lu %d", &a, &b, &pct) == 3) {
      Bookmark m;
      m.pos.a = static_cast<uint32_t>(a);
      m.pos.b = static_cast<uint32_t>(b);
      m.percent = pct;
      marks.push_back(m);
    }
  }
  return marks;
}

void saveBookmarks(const char* bookPath, const std::vector<Bookmark>& marks) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  char path[48];
  marksPath(bookPath, path, sizeof(path));
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) {
    Serial.printf("[inkpop] cannot write %s\n", path);
    return;
  }
  char line[48];
  for (size_t i = 0; i < marks.size() && i < kMaxBookmarks; ++i) {
    const int n = snprintf(line, sizeof(line), "%lu %lu %d\n", static_cast<unsigned long>(marks[i].pos.a),
                           static_cast<unsigned long>(marks[i].pos.b), marks[i].percent);
    f.write(reinterpret_cast<const uint8_t*>(line), static_cast<size_t>(n));
  }
  f.close();
}

}  // namespace inkpop
