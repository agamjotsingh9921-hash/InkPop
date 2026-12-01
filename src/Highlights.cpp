#include "Highlights.h"

#include <Arduino.h>
#include <SDCardManager.h>

namespace inkpop {
namespace {
void hlPath(const char* bookPath, char* out, size_t cap) {
  snprintf(out, cap, "/.inkpop/pos/%08lx.hl", static_cast<unsigned long>(pathId(bookPath)));
}
}  // namespace

std::vector<Highlight> loadHighlights(const char* bookPath) {
  std::vector<Highlight> list;
  char path[48];
  hlPath(bookPath, path, sizeof(path));
  FsFile f = SdMan.open(path, O_RDONLY);
  if (!f) return list;
  // One per line: "<chapter> <char> <percent> <text>".
  String line;
  auto finishLine = [&]() {
    unsigned long a = 0, b = 0;
    int pct = 0, used = 0;
    if (sscanf(line.c_str(), "%lu %lu %d %n", &a, &b, &pct, &used) >= 3 && used > 0 && list.size() < kMaxHighlights) {
      Highlight h;
      h.pos.a = static_cast<uint32_t>(a);
      h.pos.b = static_cast<uint32_t>(b);
      h.percent = pct;
      h.text = line.c_str() + used;
      list.push_back(h);
    }
    line = "";
  };
  char buf[256];
  int n;
  while ((n = f.read(buf, sizeof(buf))) > 0) {
    for (int i = 0; i < n; ++i) {
      if (buf[i] == '\n') {
        finishLine();
      } else if (line.length() < kMaxHighlightChars + 40) {
        line += buf[i];
      }
    }
  }
  if (line.length() > 0) finishLine();
  f.close();
  return list;
}

void saveHighlights(const char* bookPath, const std::vector<Highlight>& list) {
  if (!SdMan.exists("/.inkpop/pos")) SdMan.mkdir("/.inkpop/pos", true);
  char path[48];
  hlPath(bookPath, path, sizeof(path));
  FsFile f = SdMan.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) {
    Serial.printf("[inkpop] cannot write %s\n", path);
    return;
  }
  char head[40];
  for (size_t i = 0; i < list.size() && i < kMaxHighlights; ++i) {
    const int n = snprintf(head, sizeof(head), "%lu %lu %d ", static_cast<unsigned long>(list[i].pos.a),
                           static_cast<unsigned long>(list[i].pos.b), list[i].percent);
    f.write(reinterpret_cast<const uint8_t*>(head), static_cast<size_t>(n));
    String t;
    for (size_t k = 0; k < list[i].text.length(); ++k) t += list[i].text[k] == '\n' ? ' ' : list[i].text[k];
    f.write(reinterpret_cast<const uint8_t*>(t.c_str()), t.length());
    f.write(reinterpret_cast<const uint8_t*>("\n"), 1);
  }
  f.close();
}

}  // namespace inkpop
