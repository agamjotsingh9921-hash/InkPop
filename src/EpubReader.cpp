#include "EpubReader.h"

#include <Arduino.h>
#include <layout/ChapterLayout.h>
#include <epub/ImageProbe.h>
#include <render/ImageRenderer.h>
#include <render/PageRenderer.h>

#include "generated/HyphenEnUs.h"

namespace inkpop {
namespace {

using namespace freeink::book;

constexpr int16_t kMarginX = 26;  // cover-title fallback only; pages use the margin setting
constexpr int16_t kMarginTop = kStatusBarH + 12;
constexpr int16_t kFooterH = kBookFooterH;
// Changes whenever the embedded fonts change, so old cached layouts rebuild.
constexpr uint32_t kFontFingerprint = 0x1B5E0001;

// A short, stable folder name for a book: FNV-1a of its path and size.
uint32_t bookId(const char* path, uint64_t size) {
  uint32_t h = 2166136261u;
  for (const char* p = path; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
  for (int i = 0; i < 8; ++i) h = (h ^ static_cast<uint8_t>(size >> (8 * i))) * 16777619u;
  return h;
}

}  // namespace

bool EpubReader::begin() {
  if (ready_) return true;
  mem_[0] = allocLarge(kBookArena);
  mem_[1] = allocLarge(kScratchArena);
  mem_[2] = allocLarge(kIndexArena);
  if (mem_[0] == nullptr || mem_[1] == nullptr || mem_[2] == nullptr) {
    Serial.println("[inkpop] not enough memory for the EPUB engine");
    release();
    return false;
  }
  bookArena_.init(mem_[0], kBookArena);
  scratch_.init(mem_[1], kScratchArena);
  indexArena_.init(mem_[2], kIndexArena);

#if INKPOP_LITE
  // Regular and italic serif; both chains use them (no separate sans).
  const FaceStyle styles[2] = {FaceStyle::Regular, FaceStyle::Italic};
  const uint8_t flags[2] = {freeink::font::StyleNone, freeink::font::StyleItalic};
  fonts_[0] = freeink::book::FontChain();
  fonts_[1] = freeink::book::FontChain();
  for (int k = 0; k < kFaces; ++k) {
    const uint8_t* data = nullptr;
    uint32_t len = 0;
    mem_[3 + k] = allocLarge(kGlyphArena);
    if (mem_[3 + k] == nullptr || !bookFace(styles[k], false, &data, &len)) {
      release();
      return false;
    }
    glyphArenas_[k].init(mem_[3 + k], kGlyphArena);
    faces_[k] = freeink::book::TtfFont();
    if (!faces_[k].init(data, len, glyphArenas_[k])) {
      release();
      return false;
    }
    fonts_[0].add(&faces_[k], flags[k]);
    fonts_[1].add(&faces_[k], flags[k]);
  }
#else
  const FaceStyle styles[4] = {FaceStyle::Regular, FaceStyle::Bold, FaceStyle::Italic, FaceStyle::BoldItalic};
  const uint8_t flags[4] = {freeink::font::StyleNone, freeink::font::StyleBold, freeink::font::StyleItalic,
                            static_cast<uint8_t>(freeink::font::StyleBold | freeink::font::StyleItalic)};
  for (int f = 0; f < 2; ++f) {  // serif, then sans
    for (int i = 0; i < 4; ++i) {
      const int k = f * 4 + i;
      const uint8_t* data = nullptr;
      uint32_t len = 0;
      mem_[3 + k] = allocLarge(kGlyphArena);
      if (mem_[3 + k] == nullptr || !bookFace(styles[i], f == 1, &data, &len)) {
        Serial.printf("[inkpop] book font %d unavailable\n", k);
        return false;
      }
      glyphArenas_[k].init(mem_[3 + k], kGlyphArena);
      if (!faces_[k].init(data, len, glyphArenas_[k])) {
        Serial.printf("[inkpop] book font %d failed to load\n", k);
        return false;
      }
      fonts_[f].add(&faces_[k], flags[i]);
    }
  }
#endif

  params_.pageWidth = pageW_;  // portrait, as the reader is held
  params_.pageHeight = pageH_;
  params_.marginTop = kMarginTop;
  params_.marginBottom = kFooterH + 8;
  if (!hyphenator_.init(k_HyphenEnUs, k_HyphenEnUs_size)) Serial.println("[inkpop] hyphenation patterns unusable");
  ready_ = true;
  setSettings(settings_);
  return true;
}

void EpubReader::setSettings(const ReadingSettings& settings) {
  settings_ = settings;
  params_.marginLeft = settings_.marginPx();
  params_.marginRight = settings_.marginPx();
  params_.baseSizePx = settings_.bodySizePx();
  params_.lineSpacingPct = settings_.lineSpacingPct();
  params_.paragraphSpacingPct = settings_.paragraphSpacingPct();
  params_.defaultAlign = settings_.justify ? freeink::book::TextAlign::Justify : freeink::book::TextAlign::Left;
  params_.font = &activeFonts();
}

bool EpubReader::open(const char* path, const String& title, BusyCallback busy, const ReadingPosition* start) {
  close();
  if (!ready_ && !begin()) return false;
  busy_ = busy;
  title_ = title;
  path_ = path;
  if (!source_.open(path)) {
    Serial.printf("[inkpop] cannot open %s\n", path);
    return false;
  }
  bookArena_.reset();
  scratch_.reset();
  const BookStatus status = book_.open(source_, bookArena_, scratch_);
  if (status != BookStatus::Ok) {
    Serial.printf("[inkpop] EPUB open failed: %s\n", bookStatusName(status));
    source_.close();
    return false;
  }
  if (book_.metadata().title[0] != '\0') title_ = book_.metadata().title;
  params_.language = book_.metadata().language[0] != '\0' ? book_.metadata().language : "en";
  // Break long words at the line end (English patterns), so justified lines
  // don't stretch with big gaps. Other languages keep whole words.
  const bool english = strncasecmp(params_.language, "en", 2) == 0;
  params_.hyphenator = english && hyphenator_.ready() ? &hyphenator_ : nullptr;
  // The font choice is part of the layout; the other settings are in params_.
  generation_ = layoutGenerationHash(params_, kFontFingerprint ^ (settings_.sans ? 0x5A45u : 0u));

  char folder[40];
  snprintf(folder, sizeof(folder), "/.inkpop/%08lx", static_cast<unsigned long>(bookId(path, source_.size())));
  if (!cache_.openFolder(folder)) {
    source_.close();
    return false;
  }
  Serial.printf("[inkpop] EPUB \"%s\": %u chapters\n", title_.c_str(), static_cast<unsigned>(book_.spineCount()));

  // Lay out the whole book now (only the first time it's opened), so page
  // turns never stop to prepare a chapter.
  if (!prepareBook()) {
    close();
    return false;
  }
  findCover();
  builtin_ = coverHref_ == nullptr ? builtinCoverFor(path) : nullptr;
  measureChapters();

  // Resume at a saved position when there is one.
  if (start != nullptr && start->a == kCoverPosition) {
    onCover_ = true;
  } else if (start != nullptr && start->a < book_.spineCount() && loadChapter(start->a) &&
             chapter_.pageCount() > 0) {
    if (start->b & kFractionFlag) {
      const uint32_t frac = start->b & 0xFFFFu;
      page_ = static_cast<uint32_t>((static_cast<uint64_t>(frac) * chapter_.pageCount()) / 65536u);
    } else {
      page_ = chapter_.pageForChar(start->b);
    }
    if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
    open_ = true;
    return true;
  } else {
    onCover_ = true;  // a new book starts at its cover
  }
  // Load the first chapter that has any pages.
  for (size_t s = firstChapter(); s < book_.spineCount(); ++s) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = 0;
      open_ = true;
      return true;
    }
  }
  Serial.println("[inkpop] EPUB has no readable pages");
  close();
  return false;
}

bool EpubReader::chapterCached(size_t spine) {
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  return cache_.exists(name);
}

bool EpubReader::prepareBook() {
  const size_t total = book_.spineCount();
  size_t todo = 0;
  for (size_t s = 0; s < total; ++s) {
    if (!chapterCached(s)) ++todo;
  }
  if (todo == 0) return true;

  Serial.printf("[inkpop] preparing %u of %u chapters\n", static_cast<unsigned>(todo), static_cast<unsigned>(total));
  size_t done = 0;
  int shown = -1;
  for (size_t s = 0; s < total; ++s) {
    if (chapterCached(s)) continue;
    const int pct = static_cast<int>((done * 100) / todo);
    if (busy_ != nullptr && (shown < 0 || pct - shown >= 25)) {  // each e-ink redraw costs time: update every 25%
      busy_("Preparing book...", pct);
      shown = pct;
    }
    if (!layoutChapter(s)) Serial.printf("[inkpop] chapter %u could not be prepared\n", static_cast<unsigned>(s));
    ++done;
  }
  return true;
}

void EpubReader::findCover() {
  coverHref_ = nullptr;
  for (size_t i = 0; i < book_.manifestCount(); ++i) {
    const ManifestItem* m = book_.manifestItem(i);
    if (m == nullptr || !m->isCoverImage || m->mediaType == nullptr) continue;
    if (strstr(m->mediaType, "jpeg") != nullptr || strstr(m->mediaType, "jpg") != nullptr ||
        strstr(m->mediaType, "png") != nullptr) {
      coverHref_ = m->href;
      return;
    }
  }
}

size_t EpubReader::firstChapter() const {
  // Many books start with a chapter that only shows the cover picture; with a
  // real cover page in front, skip it so the cover doesn't appear twice.
  if (coverHref_ == nullptr || book_.spineCount() < 2) return 0;
  const ManifestItem* first = book_.spineItem(0);
  if (first == nullptr) return 0;
  const bool coverish = (first->href != nullptr && (strcasestr(first->href, "cover") != nullptr ||
                                                     strcasestr(first->href, "titlepage") != nullptr)) ||
                        (first->id != nullptr && strcasestr(first->id, "cover") != nullptr);
  return coverish ? 1 : 0;
}

void EpubReader::close() {
  cache_.close();
  source_.close();
  open_ = false;
  onCover_ = false;
  coverHref_ = nullptr;
  builtin_ = nullptr;
#if INKPOP_LITE
  release();  // X3: give the memory back between books
#endif
}

void EpubReader::release() {
  for (void*& m : mem_) {
    if (m != nullptr) freeLarge(m);
    m = nullptr;
  }
  ready_ = false;
}

bool EpubReader::layoutChapter(size_t spine) {
  const ManifestItem* item = book_.spineItem(spine);
  if (item == nullptr) return false;
  const ZipEntry* entry = book_.zip().find(item->href);
  if (entry == nullptr) {
    Serial.printf("[inkpop] chapter %u missing from the book\n", static_cast<unsigned>(spine));
    return false;
  }
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  scratch_.reset();
  PageCacheWriter writer;
  if (!writer.begin(cache_, name, generation_, scratch_)) {
    Serial.println("[inkpop] cannot start chapter cache");
    return false;
  }
  uint32_t totalChars = 0;
  const BookStatus ls =
      ChapterLayout::layout(source_, book_.zip(), *entry, item->href, params_, scratch_, writer, nullptr, &totalChars);
  writer.setTotalChars(totalChars);
  if (!writer.finish() || ls != BookStatus::Ok) {
    Serial.printf("[inkpop] chapter %u layout failed: %s\n", static_cast<unsigned>(spine), bookStatusName(ls));
    return false;
  }
  return true;
}

bool EpubReader::loadChapter(size_t spine) {
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  indexArena_.reset();
  if (chapter_.open(cache_, name, generation_, indexArena_) != BookStatus::Ok) {
    // Not prepared (or the cache was damaged): lay it out now, then retry.
    if (!layoutChapter(spine)) return false;
    indexArena_.reset();
    if (chapter_.open(cache_, name, generation_, indexArena_) != BookStatus::Ok) {
      Serial.println("[inkpop] chapter cache unreadable after layout");
      return false;
    }
  }
  spine_ = spine;
  return true;
}

namespace {

// Draws decoded cover rows into the portrait screen (panel is landscape).
struct CoverTarget {
  uint8_t* fb;
  int16_t panelH;
  int16_t panelWB;
  int16_t x0;
  int16_t y0;
};

// Covers are turned into black and white with Atkinson error diffusion: it
// spreads each pixel's leftover shade over its neighbours (3/4 of it, so
// light areas stay clean), which looks far smoother on e-ink than a fixed dot
// grid. Rows arrive top to bottom; two rows of carried-over shade are kept.
constexpr int kCoverMaxW = 512;
int16_t coverErr[3][kCoverMaxW + 4];

bool coverRow(void* user, uint16_t y, const uint8_t* gray, uint16_t width) {
  const auto* t = static_cast<const CoverTarget*>(user);
  if (width > kCoverMaxW) width = kCoverMaxW;
  if (y == 0) memset(coverErr, 0, sizeof(coverErr));
  int16_t* cur = coverErr[y % 3];
  int16_t* next1 = coverErr[(y + 1) % 3];
  int16_t* next2 = coverErr[(y + 2) % 3];
  memset(next2, 0, sizeof(coverErr[0]));  // the row two below starts fresh
  const int16_t ly = static_cast<int16_t>(t->y0 + y);
  for (uint16_t i = 0; i < width; ++i) {
    int v = gray[i] + cur[i + 1];
    const bool black = v < 128;
    const int err = (v - (black ? 0 : 255)) / 8;
    cur[i + 2] = static_cast<int16_t>(cur[i + 2] + err);
    cur[i + 3] = static_cast<int16_t>(cur[i + 3] + err);
    next1[i] = static_cast<int16_t>(next1[i] + err);
    next1[i + 1] = static_cast<int16_t>(next1[i + 1] + err);
    next1[i + 2] = static_cast<int16_t>(next1[i + 2] + err);
    next2[i + 1] = static_cast<int16_t>(next2[i + 1] + err);
    const int16_t lx = static_cast<int16_t>(t->x0 + i);
    // Logical portrait (lx, ly) -> panel (ly, panelH - 1 - lx).
    const int16_t px = ly;
    const int16_t py = static_cast<int16_t>(t->panelH - 1 - lx);
    if (px < 0 || py < 0 || py >= t->panelH) continue;
    uint8_t& byte = t->fb[py * t->panelWB + px / 8];
    const uint8_t mask = static_cast<uint8_t>(0x80 >> (px % 8));
    byte = black ? static_cast<uint8_t>(byte & ~mask) : static_cast<uint8_t>(byte | mask);
  }
  memset(cur, 0, sizeof(coverErr[0]));  // reused as the row three below
  return true;
}

}  // namespace

void EpubReader::renderCover(Ui& ui) {
  ui.clear();
  const freeink::ui::Rect screen{0, 0, ui.width(), ui.height()};
  if (coverHref_ == nullptr) {
    // No picture in the book: InkPop's own design, or a plain title cover.
    if (!drawBuiltinCover(ui, builtin_, screen)) drawPlainCover(ui, screen, title_.c_str(), author().c_str());
    return;
  }
  const ZipEntry* entry = book_.zip().find(coverHref_);
  ImageInfo info;
  scratch_.reset();
  if (entry == nullptr || probeImage(source_, *entry, scratch_, &info) != BookStatus::Ok ||
      info.kind == ImageInfo::Kind::Unknown || info.width == 0 || info.height == 0) {
    Serial.println("[inkpop] cover image unreadable");
    drawPlainCover(ui, screen, title_.c_str(), author().c_str());
    return;
  }
  // Fit the whole cover on screen, keeping its shape.
  const int32_t sw = ui.width(), sh = ui.height();
  int32_t w = sw, h = static_cast<int32_t>(info.height) * sw / info.width;
  if (h > sh) {
    h = sh;
    w = static_cast<int32_t>(info.width) * sh / info.height;
  }
  PageImage image{coverHref_, static_cast<int16_t>((sw - w) / 2), static_cast<int16_t>((sh - h) / 2),
                  static_cast<uint16_t>(w), static_cast<uint16_t>(h)};
  CoverTarget target{ui.framebuffer(), ui.panelHeight(), ui.panelWidthBytes(), image.x, image.y};
  scratch_.reset();
  const BookStatus rs = ImageRenderer::render(source_, book_.zip(), image, scratch_, coverRow, &target);
  if (rs != BookStatus::Ok) Serial.printf("[inkpop] cover render: %s\n", bookStatusName(rs));
}

void EpubReader::render(Ui& ui) {
  if (onCover_) {
    renderCover(ui);
    return;
  }
  ui.clear();
  scratch_.reset();
  Page page{};
  if (chapter_.readPage(page_, scratch_, &page) == BookStatus::Ok) {
    // The canvas and the engine share the panel framebuffer; the engine
    // rotates into it the same way the canvas does (portrait = 90 degrees CW).
    const FrameTarget frame{ui.framebuffer(), ui.panelWidth(), ui.panelHeight(), ui.panelWidthBytes(),
                            FrameFormat::Mono1Dithered, FrameRotation::Portrait};
    const BookStatus rs = PageRenderer::render(page, activeFonts(), source_, book_.zip(), scratch_, frame);
    if (rs != BookStatus::Ok) Serial.printf("[inkpop] page render: %s\n", bookStatusName(rs));
    buildWords(page);
    drawMarks(ui);
  } else {
    words_.clear();
    Serial.printf("[inkpop] cannot read page %u\n", static_cast<unsigned>(page_));
  }
  // Page numbers count pages in the current chapter, so say so.
  char pageInfo[40];
  snprintf(pageInfo, sizeof(pageInfo), "Ch. %u \xC2\xB7 %u/%u", static_cast<unsigned>(spine_ - firstChapter() + 1),
           static_cast<unsigned>(page_ + 1), static_cast<unsigned>(chapter_.pageCount()));
  ui.drawReaderStatusBar();
  drawBookFooter(ui, marginX(), title_.c_str(), pageInfo, percent());
}

// ------------------------------------------------------------- highlights

namespace {
uint32_t nextCp(const char* s, uint32_t len, uint32_t& i) {
  const uint8_t c = static_cast<uint8_t>(s[i]);
  uint32_t cp = c;
  int extra = 0;
  if (c >= 0xF0) {
    cp = c & 0x07;
    extra = 3;
  } else if (c >= 0xE0) {
    cp = c & 0x0F;
    extra = 2;
  } else if (c >= 0xC0) {
    cp = c & 0x1F;
    extra = 1;
  }
  ++i;
  while (extra-- > 0 && i < len) cp = (cp << 6) | (static_cast<uint8_t>(s[i++]) & 0x3F);
  return cp;
}

// Appends the letters and digits of `s` (lowercased) to `out`, dropping
// spaces, punctuation and hyphens, so text compares the same however it was
// split into lines. `word` is recorded for every letter added.
void appendLetters(const char* s, uint32_t len, int word, String& out, std::vector<int16_t>* owner) {
  for (uint32_t i = 0; i < len; ++i) {
    const uint8_t c = static_cast<uint8_t>(s[i]);
    // Soft hyphen (C2 AD) and Unicode hyphens (E2 80 90/91) don't count.
    if (c == 0xC2 && i + 1 < len && static_cast<uint8_t>(s[i + 1]) == 0xAD) {
      ++i;
      continue;
    }
    if (c == 0xE2 && i + 2 < len && static_cast<uint8_t>(s[i + 1]) == 0x80 &&
        (static_cast<uint8_t>(s[i + 2]) == 0x90 || static_cast<uint8_t>(s[i + 2]) == 0x91)) {
      i += 2;
      continue;
    }
    char add = 0;
    if (c >= 'A' && c <= 'Z') add = static_cast<char>(c + 32);
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80) add = static_cast<char>(c);
    if (add == 0) continue;
    out += add;
    if (owner != nullptr) owner->push_back(static_cast<int16_t>(word));
  }
}

void invertPixel(Ui& ui, int16_t lx, int16_t ly) {
  if (lx < 0 || ly < 0 || lx >= ui.width() || ly >= ui.height()) return;
  const int16_t px = ly;
  const int16_t py = static_cast<int16_t>(ui.panelHeight() - 1 - lx);
  ui.framebuffer()[py * ui.panelWidthBytes() + px / 8] ^= static_cast<uint8_t>(0x80 >> (px % 8));
}
}  // namespace

void EpubReader::buildWords(const Page& page) {
  words_.clear();
  pageText_ = "";
  FontChain& fonts = activeFonts();
  for (uint16_t r = 0; r < page.runCount; ++r) {
    const PageTextRun& run = page.runs[r];
    const int16_t asc = fonts.ascent(run.sizePx);
    const int16_t top = static_cast<int16_t>(run.baselineY - asc);
    const int16_t h = static_cast<int16_t>(run.sizePx + run.sizePx / 5);
    int32_t penX = run.x;
    uint32_t i = 0, prev = 0;
    int32_t wordX = -1;
    uint32_t wordByte = 0;
    auto endWord = [&](uint32_t endByte) {
      if (wordX < 0) return;
      if (pageText_.length() > 0) pageText_ += ' ';
      PageWord w;
      w.x = static_cast<int16_t>(wordX);
      w.top = top;
      w.w = static_cast<int16_t>(penX - wordX);
      w.h = h;
      w.start = static_cast<uint16_t>(pageText_.length());
      for (uint32_t k = wordByte; k < endByte; ++k) pageText_ += run.text[k];
      w.len = static_cast<uint16_t>(endByte - wordByte);
      words_.push_back(w);
      wordX = -1;
    };
    while (i < run.len) {
      const uint32_t at = i;
      const uint32_t cp = nextCp(run.text, run.len, i);
      if (prev != 0) penX += fonts.kerning(prev, cp, run.sizePx, run.styleFlags);
      const bool space = cp == ' ' || cp == 0xA0 || cp == 0x2009 || cp == 0x200A;
      if (space) {
        endWord(at);
      } else if (wordX < 0) {
        wordX = penX;
        wordByte = at;
      }
      penX += fonts.advance(cp, run.sizePx, run.styleFlags);
      prev = cp;
    }
    endWord(run.len);
  }
}

int EpubReader::wordAt(int16_t x, int16_t y) const {
  // Nearest word on the touched line (fingers are wide).
  int best = -1;
  int bestDist = 40;
  for (size_t i = 0; i < words_.size(); ++i) {
    const PageWord& w = words_[i];
    if (y < w.top - 6 || y > w.top + w.h + 6) continue;
    const int d = x < w.x ? w.x - x : (x > w.x + w.w ? x - (w.x + w.w) : 0);
    if (d < bestDist) {
      bestDist = d;
      best = static_cast<int>(i);
    }
  }
  return best;
}

String EpubReader::wordsText(int first, int last) const {
  String out;
  if (first > last) std::swap(first, last);
  for (int i = first; i <= last && i >= 0 && i < static_cast<int>(words_.size()); ++i) {
    if (out.length() > 0) out += ' ';
    for (uint16_t k = 0; k < words_[i].len; ++k) out += pageText_[words_[i].start + k];
    if (out.length() >= kMaxHighlightChars) break;
  }
  return out;
}

void EpubReader::drawMarks(Ui& ui) {
  auto underline = [&](int from, int to) {  // words [from, to]
    for (int i = from; i <= to; ++i) {
      const PageWord& w = words_[i];
      int16_t x1 = static_cast<int16_t>(w.x + w.w);
      // Join the underline to the next word on the same line.
      if (i < to && words_[i + 1].top == w.top && words_[i + 1].x > x1) x1 = words_[i + 1].x;
      const int16_t y = static_cast<int16_t>(w.top + w.h);
      ui.fill(Rect{w.x, y, static_cast<int16_t>(x1 - w.x), 3}, Color::Black);
    }
  };
  if (highlights_ != nullptr && !highlights_->empty() && !words_.empty()) {
    // The page as one run of letters, with the word each letter belongs to.
    String letters;
    std::vector<int16_t> owner;
    owner.reserve(pageText_.length());
    for (size_t i = 0; i < words_.size(); ++i) {
      appendLetters(pageText_.c_str() + words_[i].start, words_[i].len, static_cast<int>(i), letters, &owner);
    }
    const int n = static_cast<int>(letters.length());
    const uint32_t pageChar = chapter_.charStart(page_);
    constexpr int kMinPart = 12;  // letters needed to match a part of a highlight
    for (const Highlight& h : *highlights_) {
      if (h.pos.a != spine_) continue;
      String hl;
      appendLetters(h.text.c_str(), h.text.length(), 0, hl, nullptr);
      const int m = static_cast<int>(hl.length());
      if (m == 0) continue;
      // The whole highlight on this page.
      const int at = letters.indexOf(hl);
      if (at >= 0) {
        underline(owner[at], owner[at + m - 1]);
        continue;
      }
      // Its start at the bottom of this page (it runs onto the next one).
      bool done = false;
      for (int len = (m - 1 < n ? m - 1 : n); len >= kMinPart && !done; --len) {
        if (strncmp(letters.c_str() + n - len, hl.c_str(), len) == 0) {
          underline(owner[n - len], owner[n - 1]);
          done = true;
        }
      }
      // Its end at the top of this page (it began on an earlier page).
      if (done || h.pos.b >= pageChar) continue;
      for (int len = (m - 1 < n ? m - 1 : n); len >= kMinPart; --len) {
        if (strncmp(letters.c_str(), hl.c_str() + m - len, len) == 0) {
          underline(owner[0], owner[len - 1]);
          break;
        }
      }
    }
  }
  if (selFirst_ >= 0 && !words_.empty()) {
    int a = selFirst_, b = selLast_ < 0 ? selFirst_ : selLast_;
    if (a > b) std::swap(a, b);
    if (b >= static_cast<int>(words_.size())) b = static_cast<int>(words_.size()) - 1;
    // One inverted bar per line, from the first to the last selected word on it.
    int i = a;
    while (i <= b) {
      const PageWord& first = words_[i];
      int j = i;
      while (j + 1 <= b && words_[j + 1].top == first.top) ++j;
      const int16_t x0 = static_cast<int16_t>(first.x - 2);
      const int16_t x1 = static_cast<int16_t>(words_[j].x + words_[j].w + 2);
      for (int16_t y = static_cast<int16_t>(first.top - 2); y < first.top + first.h; ++y) {
        for (int16_t x = x0; x < x1; ++x) invertPixel(ui, x, y);
      }
      i = j + 1;
    }
  }
}

bool EpubReader::nextPage() {
  if (onCover_) {  // the first chapter was loaded when the book opened
    onCover_ = false;
    return true;
  }
  if (page_ + 1 < chapter_.pageCount()) {
    ++page_;
    return true;
  }
  for (size_t s = spine_ + 1; s < book_.spineCount(); ++s) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = 0;
      return true;
    }
  }
  loadChapter(spine_);  // end of the book: stay on the last page
  return false;
}

bool EpubReader::prevPage() {
  if (onCover_) return false;
  if (page_ > 0) {
    --page_;
    return true;
  }
  for (size_t s = spine_; s-- > firstChapter();) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = chapter_.pageCount() - 1;
      return true;
    }
  }
  loadChapter(spine_);
  onCover_ = true;  // before the first page comes the cover
  return true;
}

// ------------------------------------------------------- contents and jumps

size_t EpubReader::tocCount() const { return open_ ? book_.tocCount() : 0; }

const char* EpubReader::tocTitle(size_t i) const {
  const TocEntry* e = book_.tocEntry(i);
  return e != nullptr && e->title != nullptr ? e->title : "";
}

uint8_t EpubReader::tocDepth(size_t i) const {
  const TocEntry* e = book_.tocEntry(i);
  return e != nullptr ? e->depth : 0;
}

int EpubReader::spineForHref(const char* href) const {
  if (href == nullptr) return -1;
  for (size_t s = 0; s < book_.spineCount(); ++s) {
    const ManifestItem* item = book_.spineItem(s);
    if (item != nullptr && item->href != nullptr && strcmp(item->href, href) == 0) return static_cast<int>(s);
  }
  return -1;
}

int EpubReader::currentToc() const {
  // The last contents entry whose chapter starts at or before this one.
  int best = -1;
  for (size_t i = 0; i < book_.tocCount(); ++i) {
    const int s = spineForHref(book_.tocEntry(i)->href);
    if (s >= 0 && static_cast<size_t>(s) <= spine_) best = static_cast<int>(i);
  }
  return best;
}

const char* EpubReader::chapterTitle() const {
  const int t = currentToc();
  return t >= 0 ? tocTitle(static_cast<size_t>(t)) : "";
}

bool EpubReader::jumpToToc(size_t i) {
  const TocEntry* e = book_.tocEntry(i);
  if (e == nullptr) return false;
  const int s = spineForHref(e->href);
  if (s < 0 || !loadChapter(static_cast<size_t>(s)) || chapter_.pageCount() == 0) return false;
  onCover_ = false;
  page_ = 0;
  // Land on the exact heading when the entry points inside the chapter.
  uint32_t ch = 0;
  if (e->fragment != nullptr && chapter_.charForAnchor(ZipCatalog::hashPath(e->fragment), &ch)) {
    page_ = chapter_.pageForChar(ch);
    if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
  }
  return true;
}

bool EpubReader::jumpToPercent(int percent) {
  if (book_.spineCount() == 0) return false;
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  // Inverse of percent(): find the chapter holding that share of the book.
  if (spineStart_.size() != book_.spineCount() + 1) measureChapters();
  const uint64_t target = static_cast<uint64_t>(percent) * spineStart_.back() / 100u;
  size_t s = 0;
  while (s + 1 < book_.spineCount() && spineStart_[s + 1] <= target) ++s;
  const uint64_t size = spineStart_[s + 1] - spineStart_[s];
  uint32_t frac = size > 0 ? static_cast<uint32_t>(((target - spineStart_[s]) << 16) / size) : 0;
  if (frac > 0xFFFF) frac = 0xFFFF;
  for (; s < book_.spineCount(); ++s, frac = 0) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      onCover_ = false;
      page_ = static_cast<uint32_t>((static_cast<uint64_t>(frac) * chapter_.pageCount()) >> 16);
      if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
      return true;
    }
  }
  return false;
}

bool EpubReader::jumpTo(const ReadingPosition& pos) {
  if (pos.a == kCoverPosition) {
    onCover_ = true;
    return true;
  }
  if (pos.a >= book_.spineCount() || !loadChapter(pos.a) || chapter_.pageCount() == 0) return false;
  onCover_ = false;
  page_ = chapter_.pageForChar(pos.b);
  if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
  return true;
}

String EpubReader::author() const {
  if (open_ && book_.metadata().author[0] != '\0') return String(book_.metadata().author);
  return String(builtinCoverAuthor(builtin_));
}

bool EpubReader::makeThumbFor(const char* path, Ui& ui) {
  if (open_) return false;
  close();
  if (!ready_ && !begin()) return false;
  path_ = path;
  title_ = "";
  if (!source_.open(path)) return false;
  bookArena_.reset();
  scratch_.reset();
  if (book_.open(source_, bookArena_, scratch_) != BookStatus::Ok) {
    source_.close();
    return false;
  }
  title_ = book_.metadata().title;
  findCover();
  builtin_ = coverHref_ == nullptr ? builtinCoverFor(path) : nullptr;
  makeThumb(ui);
  close();
  return true;
}

void EpubReader::makeThumb(Ui& ui) {
  if (builtin_ != nullptr) {
    forgetThumb(path_.c_str());  // the built-in picture is drawn directly (sharper)
    return;
  }
  if (coverHref_ == nullptr) {
    // No picture in the book: a shrunk title page would be unreadable, so
    // leave an empty marker; shelves then draw a compact title cover.
    markNoCover(path_.c_str());
    return;
  }
  renderCover(ui);
  saveThumbFromScreen(ui, path_.c_str());
}

ReadingPosition EpubReader::position() const {
  ReadingPosition pos;
  if (onCover_) {
    pos.a = kCoverPosition;
    return pos;
  }
  pos.a = static_cast<uint32_t>(spine_);
  pos.b = chapter_.pageCount() > 0 ? chapter_.charStart(page_) : 0;
  return pos;
}

void EpubReader::measureChapters() {
  const size_t n = book_.spineCount();
  spineStart_.assign(n + 1, 0);
  uint32_t total = 0;
  for (size_t s = 0; s < n; ++s) {
    spineStart_[s] = total;
    const ManifestItem* item = book_.spineItem(s);
    const ZipEntry* entry = item != nullptr ? book_.zip().find(item->href) : nullptr;
    // At least a little weight each, so an empty chapter still moves the needle.
    total += entry != nullptr && entry->uncompressedSize > 0 ? entry->uncompressedSize : 1;
  }
  spineStart_[n] = total > 0 ? total : 1;
}

uint32_t EpubReader::chapterFraction() const {
  const uint32_t pages = chapter_.pageCount();
  if (pages == 0) return 0;
  if (page_ + 1 >= pages) return 65536;
  // Where the next page starts, as a share of the chapter's text.
  const uint32_t chars = chapter_.totalChars();
  if (chars > 0) {
    const uint64_t next = chapter_.charStart(page_ + 1);
    return static_cast<uint32_t>(next * 65536u / chars);
  }
  return static_cast<uint32_t>((static_cast<uint64_t>(page_ + 1) << 16) / pages);
}

int EpubReader::percent() const {
  if (onCover_) return 0;
  if (spineStart_.size() != book_.spineCount() + 1 || spine_ >= book_.spineCount()) return 0;
  // The chapters before this one plus how far into this one, weighted by size.
  const uint64_t before = spineStart_[spine_];
  const uint64_t size = spineStart_[spine_ + 1] - spineStart_[spine_];
  const uint64_t done = before + (size * chapterFraction() >> 16);
  int pct = static_cast<int>(done * 100 / spineStart_.back());
  if (pct > 100) pct = 100;
  return pct;
}

}  // namespace inkpop
