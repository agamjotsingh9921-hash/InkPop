#include "TxtReader.h"

#include <SDCardManager.h>

namespace inkpop {
namespace {

constexpr int16_t kMarginX = 26;
constexpr int16_t kMarginTop = kStatusBarH + 12;
constexpr int16_t kFooterH = kBookFooterH;

bool isSpace(char c) { return c == ' ' || c == '\t'; }

// Length of the UTF-8 sequence that starts with byte `c` (1 for invalid bytes).
size_t utf8Len(unsigned char c) {
  if (c >= 0xF0) return 4;
  if (c >= 0xE0) return 3;
  if (c >= 0xC0) return 2;
  return 1;
}

// Copies `len` bytes of UTF-8 text into `out`, replacing typographic
// characters the book font doesn't carry (curly quotes, dashes, ellipsis) with
// plain equivalents and dropping invisible ones. Returns the bytes written.
// Plain replacement for a 3-byte UTF-8 punctuation sequence E2 80 xx, or
// nullptr to keep the original bytes.
const char* punctuationReplacement(unsigned char last) {
  switch (last) {
    case 0x98: case 0x99: case 0x9A: case 0x9B: return "'";   // ‘ ’ ‚ ‛
    case 0x9C: case 0x9D: case 0x9E: case 0x9F: return "\"";  // “ ” „ ‟
    case 0x90: case 0x91: case 0x92: case 0x93: return "-";   // hyphens, en dash
    case 0x94: case 0x95: return "--";                         // em dash, bar
    case 0xA6: return "...";                                   // …
    case 0xA2: return "\xC2\xB7";                              // • -> ·
    case 0x8B: case 0x8C: case 0x8D: return "";               // zero-width spaces
    default: return nullptr;
  }
}

size_t normalizeInto(char* out, size_t cap, const char* src, size_t len) {
  size_t o = 0;
  for (size_t i = 0; i < len;) {
    const unsigned char c = static_cast<unsigned char>(src[i]);
    const unsigned char b1 = i + 1 < len ? static_cast<unsigned char>(src[i + 1]) : 0;
    const unsigned char b2 = i + 2 < len ? static_cast<unsigned char>(src[i + 2]) : 0;
    const char* rep = nullptr;
    if (c == 0xE2 && b1 == 0x80 && i + 2 < len) {
      rep = punctuationReplacement(b2);
    } else if (c == 0xEF && b1 == 0xBB && b2 == 0xBF) {
      rep = "";  // stray byte-order mark
    }
    const size_t consumed = 3;
    if (rep != nullptr) {
      const size_t rl = strlen(rep);
      if (o + rl >= cap) break;
      memcpy(out + o, rep, rl);
      o += rl;
      i += consumed;
    } else {
      if (o + 1 >= cap) break;
      out[o++] = src[i++];
    }
  }
  return o;
}

}  // namespace

bool TxtReader::open(const char* path, const String& title, const ReadingPosition* start) {
  close();
  if (!SdMan.openFileForRead("TXT", path, file_)) {
    Serial.printf("[inkpop] cannot open %s\n", path);
    return false;
  }
  size_ = file_.fileSize();
  title_ = title;
  pageStarts_.clear();
  pageStarts_.reserve(256);

  // Skip a UTF-8 byte-order mark if the file has one.
  uint32_t first = 0;
  char bom[3];
  if (size_ >= 3 && file_.read(bom, 3) == 3 && static_cast<unsigned char>(bom[0]) == 0xEF &&
      static_cast<unsigned char>(bom[1]) == 0xBB && static_cast<unsigned char>(bom[2]) == 0xBF) {
    first = 3;
  }
  first_ = first;
  // Resume at a saved byte offset; earlier pages are found again when needed.
  pageStarts_.push_back(start != nullptr && start->a > first && start->a < size_ ? start->a : first);
  page_ = 0;
  open_ = true;
  Serial.printf("[inkpop] opened %s (%u bytes)\n", path, static_cast<unsigned>(size_));
  return true;
}

void TxtReader::close() {
  if (file_) file_.close();
  open_ = false;
}

void TxtReader::render(Ui& ui) {
  ui.clear();
  const Rect area{kMarginX, kMarginTop, static_cast<int16_t>(ui.width() - 2 * kMarginX),
                  static_cast<int16_t>(ui.height() - kMarginTop - kFooterH)};
  ui_ = &ui;
  area_ = area;
  nextStart_ = layoutPage(ui, pageStarts_[page_], area, true);
  ui.drawReaderStatusBar();
  drawBookFooter(ui, kMarginX, title_.c_str(), "", percent());
}

ReadingPosition TxtReader::position() const {
  ReadingPosition pos;
  pos.a = pageStarts_[page_];
  return pos;
}

int TxtReader::percent() const {
  return size_ > 0 ? static_cast<int>((static_cast<uint64_t>(pageStarts_[page_]) * 100) / size_) : 0;
}

bool TxtReader::findPageBefore(uint32_t target, uint32_t* out) {
  if (ui_ == nullptr || target <= first_) return false;
  // Start a few pages back, at the beginning of a line, and lay pages out
  // (without drawing) until one reaches the target; that one comes before it.
  constexpr uint32_t kLookBack = 6000;
  uint32_t s = target > first_ + kLookBack ? target - kLookBack : first_;
  if (s > first_ && file_.seekSet(s)) {
    const size_t n = file_.read(chunk_, kChunk);
    for (size_t i = 0; i < n && s + i < target; ++i) {
      if (chunk_[i] == '\n') {
        s += static_cast<uint32_t>(i + 1);
        break;
      }
    }
  }
  for (int guard = 0; guard < 200; ++guard) {
    const uint32_t next = layoutPage(*ui_, s, area_, false);
    if (next >= target || next <= s) {
      *out = s;
      return s < target;
    }
    s = next;
  }
  return false;
}

bool TxtReader::nextPage() {
  if (nextStart_ >= size_ || nextStart_ <= pageStarts_[page_]) return false;
  if (page_ + 1 == pageStarts_.size()) pageStarts_.push_back(nextStart_);
  ++page_;
  return true;
}

bool TxtReader::prevPage() {
  if (page_ > 0) {
    --page_;
    return true;
  }
  // Resumed in the middle of the book: work out the page before this one.
  uint32_t before = 0;
  if (!findPageBefore(pageStarts_[0], &before)) return false;
  pageStarts_.insert(pageStarts_.begin(), before);
  return true;
}

uint32_t TxtReader::layoutPage(Ui& ui, const uint32_t start, const Rect area, const bool draw) {
  if (!file_.seekSet(start)) {
    Serial.printf("[inkpop] seek to %u failed\n", static_cast<unsigned>(start));
    return start;
  }
  const size_t n = file_.read(chunk_, kChunk);
  const bool reachesEof = start + n >= size_;

  const int16_t lh = ui.lineHeight(FontBook);
  const int maxLines = area.height / lh;
  int lines = 0;

  char line[kMaxLine];
  size_t lineLen = 0;
  size_t i = 0;

  auto commit = [&]() {
    line[lineLen] = '\0';
    if (draw) ui.text(Rect{area.x, static_cast<int16_t>(area.y + lines * lh), area.width, lh}, line, FontBook);
    ++lines;
    lineLen = 0;
  };
  auto fits = [&](const char* s) { return ui.textWidth(FontBook, s) <= area.width; };

  while (i < n && lines < maxLines) {
    const char c = chunk_[i];
    if (c == '\r') {
      ++i;
      continue;
    }
    if (c == '\n') {
      commit();
      ++i;
      continue;
    }
    if (isSpace(c)) {
      ++i;  // spaces are re-inserted between words; leading spaces are dropped
      continue;
    }

    // Find the end of the next word.
    size_t end = i;
    while (end < n && !isSpace(chunk_[end]) && chunk_[end] != '\n' && chunk_[end] != '\r') ++end;
    if (end == n && !reachesEof && end - i < n) break;  // word may continue in the next chunk
    char word[kMaxLine];
    const size_t wordLen = normalizeInto(word, sizeof(word), chunk_ + i, end - i);
    if (wordLen == 0) {
      i = end;  // the "word" was only invisible characters
      continue;
    }

    // Try the word on the current line.
    char candidate[kMaxLine];
    const size_t sep = lineLen > 0 ? 1 : 0;
    if (lineLen + sep + wordLen < kMaxLine) {
      memcpy(candidate, line, lineLen);
      if (sep) candidate[lineLen] = ' ';
      memcpy(candidate + lineLen + sep, word, wordLen);
      candidate[lineLen + sep + wordLen] = '\0';
      if (fits(candidate)) {
        memcpy(line, candidate, lineLen + sep + wordLen);
        lineLen += sep + wordLen;
        i = end;
        continue;
      }
    }

    if (lineLen > 0) {
      commit();  // the word starts the next line
      continue;
    }

    // A single word wider than the page: break it between characters.
    while (i < end) {
      const size_t cl = utf8Len(static_cast<unsigned char>(chunk_[i]));
      if (lineLen + cl >= kMaxLine) break;
      memcpy(line + lineLen, chunk_ + i, cl);
      line[lineLen + cl] = '\0';
      if (lineLen > 0 && !fits(line)) break;
      lineLen += cl;
      i += cl;
    }
    commit();
  }
  if (lines < maxLines && lineLen > 0) commit();

  return start + static_cast<uint32_t>(i);
}

}  // namespace inkpop
