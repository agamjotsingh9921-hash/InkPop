#include "EpubReader.h"

#include <cmath>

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
// Part of every saved layout's name: changing it makes all books lay out again
// (2: page lists of files over 128 pages were damaged before).
constexpr uint32_t kFontFingerprint = 0x1B5E0002;

// A short, stable folder name for a book: FNV-1a of its path and size.
uint32_t bookId(const char* path, uint64_t size) { return bookCacheId(path, size); }

constexpr uint32_t kUnknownChars = 0xFFFFFFFFu;  // chapter not laid out yet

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

  params_.pageWidth = pageW_;  // as the reader is held (portrait or landscape)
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
  error_ = "";
  if (!ready_ && !begin()) {
    error_ = "not enough memory";
    return false;
  }
  busy_ = busy;
  title_ = title;
  path_ = path;
  if (!source_.open(path)) {
    Serial.printf("[inkpop] cannot open %s\n", path);
    error_ = "the file couldn't be read";
    return false;
  }
  bookArena_.reset();
  scratch_.reset();
  // Plain-text books (.txt) are one chapter laid out by the same engine, so
  // they get the same reading settings, menu, Go to, bookmarks, highlights
  // and search as EPUBs.
  const size_t plen = strlen(path);
  txt_ = plen > 4 && strcasecmp(path + plen - 4, ".txt") == 0;
  const BookStatus status = txt_ ? BookStatus::Ok : book_.open(source_, bookArena_, scratch_);
  if (status != BookStatus::Ok) {
    Serial.printf("[inkpop] EPUB open failed: %s\n", bookStatusName(status));
    error_ = status == BookStatus::OutOfMemory ? "too big for this reader's memory" : "the book's files look damaged";
    source_.close();
    return false;
  }
  if (!txt_ && book_.metadata().title[0] != '\0') title_ = book_.metadata().title;
  params_.language = !txt_ && book_.metadata().language[0] != '\0' ? book_.metadata().language : "en";
  // Break long words at the line end (English patterns), so justified lines
  // don't stretch with big gaps. Other languages keep whole words.
  const bool english = strncasecmp(params_.language, "en", 2) == 0;
  params_.hyphenator = english && hyphenator_.ready() ? &hyphenator_ : nullptr;
  // The font choice is part of the layout; the other settings are in params_.
  params_.pageWidth = pageW_;  // portrait or landscape, as set before opening
  params_.pageHeight = pageH_;
  generation_ = layoutGenerationHash(params_, kFontFingerprint ^ (settings_.sans ? 0x5A45u : 0u));

  char folder[40];
  snprintf(folder, sizeof(folder), "/.inkpop/%08lx", static_cast<unsigned long>(bookId(path, source_.size())));
  if (!cache_.openFolder(folder)) {
    error_ = "couldn't write to the SD card";
    source_.close();
    return false;
  }
  Serial.printf("[inkpop] EPUB \"%s\": %u chapters\n", title_.c_str(), static_cast<unsigned>(spineCount()));

  // Lay out the whole book now (only the first time it's opened), so page
  // turns never stop to prepare a chapter.
  if (!prepareBook()) {
    close();
    return false;
  }
  if (txt_) {
    coverHref_ = nullptr;
    builtin_ = nullptr;
  } else {
    findCover();
    builtin_ = coverHref_ == nullptr ? builtinCoverFor(path) : nullptr;
  }
  loadSizes();
  sizesChecked_ = 0;
  // Read the sizes of chapters prepared earlier right away (quick: one small
  // read each), so the first page already shows the right progress.
  while (fillKnownSizes()) {
  }
  measureChapters();

  // Resume at a saved position when there is one.
  if (start != nullptr && start->a == kCoverPosition) {
    onCover_ = true;
  } else if (start != nullptr && start->a < spineCount() && loadChapter(start->a) &&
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
    onCover_ = !txt_;  // a new book starts at its cover (plain text has none)
  }
  // Load the first chapter that has any pages.
  for (size_t s = firstChapter(); s < spineCount(); ++s) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = 0;
      open_ = true;
      return true;
    }
  }
  Serial.println("[inkpop] EPUB has no readable pages");
  error_ = "no pages could be laid out";
  close();
  return false;
}

bool EpubReader::chapterCached(size_t spine) {
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  return cache_.exists(name);
}

bool EpubReader::prepareBook() {
#if !INKPOP_LITE
  // The chapter being opened is laid out when it loads; the rest follows in
  // the background while reading (backgroundWork), so opening a book or
  // changing the text size no longer waits for the whole book.
  return true;
#endif
  const size_t total = spineCount();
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
  if (coverHref_ == nullptr || spineCount() < 2) return 0;
  const ManifestItem* first = spineAt(0);
  if (first == nullptr) return 0;
  const bool coverish = (first->href != nullptr && (strcasestr(first->href, "cover") != nullptr ||
                                                     strcasestr(first->href, "titlepage") != nullptr)) ||
                        (first->id != nullptr && strcasestr(first->id, "cover") != nullptr);
  return coverish ? 1 : 0;
}

void EpubReader::close() {
  stopBackground();
  if (charsDirty_ && open_) saveSizes();
  bgAllDone_ = false;
  chars_.clear();
  tocSpine_.clear();
  cache_.close();
  source_.close();
  open_ = false;
  onCover_ = false;
  coverHref_ = nullptr;
  builtin_ = nullptr;
  // The X3 keeps its memory between books (taken at startup, before the
  // library, so the big blocks exist); it's only given up for Wi-Fi.
}

void EpubReader::release() {
  stopBackground();
  for (void*& m : bgMem_) {
    if (m != nullptr) freeLarge(m);
    m = nullptr;
  }
  for (void*& m : mem_) {
    if (m != nullptr) freeLarge(m);
    m = nullptr;
  }
  ready_ = false;
}

bool EpubReader::layoutChapter(size_t spine) {
  stopBackground();  // one cache file is written at a time
  const ManifestItem* item = txt_ ? nullptr : spineAt(spine);
  if (!txt_ && item == nullptr) return false;
  const ZipEntry* entry = txt_ ? nullptr : book_.zip().find(item->href);
  if (!txt_ && entry == nullptr) {
    Serial.printf("[inkpop] chapter %u missing from the book\n", static_cast<unsigned>(spine));
    return false;
  }
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  scratch_.reset();
  // The page list gets its own memory: sharing the layout's scratch memory
  // let the layout reuse it, so in a file of more than 128 pages the first
  // pages were overwritten by the last ones (The Nightingale lost its
  // opening pages). The loaded chapter's index is reopened afterwards.
  indexArena_.reset();
  PageCacheWriter writer;
  if (!writer.begin(cache_, name, generation_, indexArena_)) {
    Serial.println("[inkpop] cannot start chapter cache");
    return false;
  }
  uint32_t totalChars = 0;
  const BookStatus ls =
      txt_ ? ChapterLayout::layoutPlainText(source_, params_, scratch_, writer, nullptr, &totalChars)
           : ChapterLayout::layout(source_, book_.zip(), *entry, item->href, params_, scratch_, writer, nullptr, &totalChars);
  writer.setTotalChars(totalChars);
  if (!writer.finish() || ls != BookStatus::Ok) {
    Serial.printf("[inkpop] chapter %u layout failed: %s\n", static_cast<unsigned>(spine), bookStatusName(ls));
    return false;
  }
  if (spine < chars_.size() && chars_[spine] != totalChars) {
    chars_[spine] = totalChars;
    charsDirty_ = true;
    measureChapters();  // progress now knows this chapter's real size
  }
  return true;
}

void EpubReader::stopBackground() {
  if (bgSpine_ < 0) return;
  bgSession_.abort();
  // The half-written chapter file is useless: close and delete it.
  cache_.endWrite();
  char name[64];
  pageCacheName(static_cast<uint16_t>(bgSpine_), generation_, name, sizeof(name));
  cache_.remove(name);
  bgSpine_ = -1;
}

bool EpubReader::fillKnownSizes() {
  // Chapters laid out earlier (for example by an older InkPop) are already
  // saved, but their text size isn't known yet: read it from the saved file,
  // a few chapters per call, so progress stops guessing from file sizes.
  if (chars_.empty() || sizesChecked_ >= chars_.size()) return false;
  const size_t keepMark = scratch_.mark();
  for (int k = 0; k < 4 && sizesChecked_ < chars_.size(); ++k, ++sizesChecked_) {
    const size_t s = sizesChecked_;
    if (chars_[s] != kUnknownChars) continue;
    char name[64];
    pageCacheName(static_cast<uint16_t>(s), generation_, name, sizeof(name));
    PageCacheReader reader;
    if (reader.open(cache_, name, generation_, scratch_) == BookStatus::Ok) chars_[s] = reader.totalChars();
    scratch_.release(keepMark);
    if (chars_[s] != kUnknownChars) charsDirty_ = true;
  }
  scratch_.release(keepMark);
  if (sizesChecked_ >= chars_.size()) {
    measureChapters();
    if (charsDirty_) saveSizes();
  }
  return true;
}

bool EpubReader::backgroundWork() {
  if (fillKnownSizes()) return true;
#if INKPOP_LITE
  return false;
#else
  if (!open_ || bgAllDone_ || txt_) return false;
  if (bgSpine_ < 0) {
    if (charsDirty_) saveSizes();
    // Next chapter to prepare: the ones after the current chapter first.
    const size_t n = spineCount();
    int next = -1;
    for (size_t k = 1; k <= n && next < 0; ++k) {
      const size_t s = (spine_ + k) % n;
      if (!chapterCached(s)) next = static_cast<int>(s);
    }
    if (next < 0) {
      bgAllDone_ = true;
      measureChapters();
      return false;
    }
    const ManifestItem* item = spineAt(static_cast<size_t>(next));
    const ZipEntry* entry = item != nullptr ? book_.zip().find(item->href) : nullptr;
    if (bgMem_[0] == nullptr) {
      bgMem_[0] = allocLarge(kScratchArena);
      bgMem_[1] = allocLarge(kBgParseArena);
      bgMem_[2] = allocLarge(kIndexArena);
      if (bgMem_[0] == nullptr || bgMem_[1] == nullptr || bgMem_[2] == nullptr) {
        bgAllDone_ = true;  // no room: chapters are prepared when reached instead
        return false;
      }
    }
    bgScratch_.init(bgMem_[0], kScratchArena);
    bgParse_.init(bgMem_[1], kBgParseArena);
    bgIndex_.init(bgMem_[2], kIndexArena);  // the page list, kept apart from the layout's memory
    char name[64];
    pageCacheName(static_cast<uint16_t>(next), generation_, name, sizeof(name));
    if (entry == nullptr || !bgWriter_.begin(cache_, name, generation_, bgIndex_)) {
      // Can't be prepared: leave an empty marker so it isn't tried again.
      if (cache_.beginWrite(name)) cache_.endWrite();
      return true;
    }
    bgSpine_ = next;
    if (bgSession_.begin(source_, &book_.zip(), source_, *entry, item->href, params_, bgScratch_, bgWriter_, &bgParse_) !=
        BookStatus::Ok) {
      stopBackground();
      if (cache_.beginWrite(name)) cache_.endWrite();
      return true;
    }
    return true;
  }
  // A few pages per call keeps each pass short, so buttons stay quick.
  const BookStatus st = bgSession_.step(3);
  if (st != BookStatus::Ok) {
    const int failed = bgSpine_;
    stopBackground();
    char name[64];
    pageCacheName(static_cast<uint16_t>(failed), generation_, name, sizeof(name));
    if (cache_.beginWrite(name)) cache_.endWrite();
    return true;
  }
  if (bgSession_.done()) {
    const uint32_t total = bgSession_.totalChars();
    bgWriter_.setTotalChars(total);
    const bool ok = bgWriter_.finish();
    const size_t s = static_cast<size_t>(bgSpine_);
    bgSpine_ = -1;
    if (ok && s < chars_.size()) {
      chars_[s] = total;
      charsDirty_ = true;
      measureChapters();
    }
  }
  return true;
#endif
}

void EpubReader::loadSizes() {
  const size_t n = spineCount();
  chars_.assign(n, kUnknownChars);
  charsDirty_ = false;
  if (n == 0) return;
  const int32_t want = static_cast<int32_t>(n * sizeof(uint32_t));
  if (cache_.readAt("sizes", 0, chars_.data(), static_cast<uint32_t>(want)) != want) chars_.assign(n, kUnknownChars);
}

void EpubReader::saveSizes() {
  if (bgSpine_ >= 0 || chars_.empty()) return;  // a background chapter is being written
  if (cache_.beginWrite("sizes")) {
    cache_.write(chars_.data(), static_cast<uint32_t>(chars_.size() * sizeof(uint32_t)));
    cache_.endWrite();
    charsDirty_ = false;
  }
}

bool EpubReader::loadChapter(size_t spine) {
  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  indexArena_.reset();
  if (chapter_.open(cache_, name, generation_, indexArena_) != BookStatus::Ok) {
    // Not prepared (or the cache was damaged): lay it out now, then retry.
    if (busy_ != nullptr) busy_("Preparing this chapter...", -1);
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
  freeink::ui::Rect clip;  // only this part of the screen is drawn
  bool landscape = false;  // screen turned sideways (panel's own way round)
};

// Covers are tuned for paper-white e-ink: midtones a little lighter and a
// little more contrast, so fine light lines on dark covers come out as lines
// instead of scattered dots.
uint8_t coverTone[256];
void makeCoverTone() {
  if (coverTone[255] != 0) return;
  for (int v = 0; v < 256; ++v) {
    float f = powf(v / 255.0f, 0.85f);           // lighter midtones
    f = (f - 0.5f) * 1.18f + 0.5f;               // more contrast
    const int o = static_cast<int>(f * 255.0f + 0.5f);
    coverTone[v] = static_cast<uint8_t>(o < 0 ? 0 : (o > 255 ? 255 : o));
  }
}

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
  const bool rowIn = ly >= t->clip.y && ly < t->clip.y + t->clip.height;
  for (uint16_t i = 0; i < width; ++i) {
    int v = coverTone[gray[i]] + cur[i + 1];
    const bool black = v < 128;
    const int err = (v - (black ? 0 : 255)) / 8;
    cur[i + 2] = static_cast<int16_t>(cur[i + 2] + err);
    cur[i + 3] = static_cast<int16_t>(cur[i + 3] + err);
    next1[i] = static_cast<int16_t>(next1[i] + err);
    next1[i + 1] = static_cast<int16_t>(next1[i + 1] + err);
    next1[i + 2] = static_cast<int16_t>(next1[i + 2] + err);
    next2[i + 1] = static_cast<int16_t>(next2[i + 1] + err);
    const int16_t lx = static_cast<int16_t>(t->x0 + i);
    if (!rowIn || lx < t->clip.x || lx >= t->clip.x + t->clip.width) continue;
    // Logical (lx, ly) -> panel: portrait is turned 90 degrees, landscape isn't.
    const int16_t px = t->landscape ? lx : ly;
    const int16_t py = t->landscape ? ly : static_cast<int16_t>(t->panelH - 1 - lx);
    if (px < 0 || py < 0 || py >= t->panelH || px >= t->panelWB * 8) continue;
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
  // Fill the screen when the cover's shape is close to it (a sliver is cut
  // off the sides) instead of leaving white bands; otherwise show it whole.
  if (!drawCoverImage(ui, screen, true, 12) && !drawCoverImage(ui, screen, false, 0)) {
    drawPlainCover(ui, screen, title_.c_str(), author().c_str());
  }
}

namespace {
// A single picture file seen through the engine's container interface: the
// file itself is the one (stored) entry.
class OneFileCatalog : public ZipCatalog {
 public:
  explicit OneFileCatalog(uint32_t size) : entry_(ZipEntryReader::rawEntry(size)) {}
  const ZipEntry* find(const char*) const override { return &entry_; }
  const ZipEntry* findByHash(uint32_t) const override { return &entry_; }

 private:
  ZipEntry entry_;
};
}  // namespace

bool EpubReader::drawPictureFile(Ui& ui, const char* path) {
  if (!ready_ && !begin()) return false;
  SdBookSource file;
  if (!file.open(path)) return false;
  const OneFileCatalog catalog(static_cast<uint32_t>(file.size()));
  const ZipEntry* entry = catalog.find(path);
  ImageInfo info;
  scratch_.reset();
  if (probeImage(file, *entry, scratch_, &info) != BookStatus::Ok || info.kind == ImageInfo::Kind::Unknown ||
      info.width == 0 || info.height == 0) {
    file.close();
    return false;
  }
  const freeink::ui::Rect screen{0, 0, ui.width(), ui.height()};
  bool ok = false;
  for (int pass = 0; pass < 2 && !ok; ++pass) {
    const bool fill = pass == 0;  // fill the screen if only a little is cut off, else whole
    const int32_t aw = screen.width, ah = screen.height;
    int32_t w = aw, h = static_cast<int32_t>(info.height) * aw / info.width;
    if (fill ? h < ah : h > ah) {
      h = ah;
      w = static_cast<int32_t>(info.width) * ah / info.height;
    }
    if (fill) {
      const int32_t cut = w > aw ? (w - aw) * 100 / w : (h > ah ? (h - ah) * 100 / h : 0);
      if (cut > 15) continue;
    }
    ui.clear();
    PageImage image{path, static_cast<int16_t>((aw - w) / 2), static_cast<int16_t>((ah - h) / 2), static_cast<uint16_t>(w),
                    static_cast<uint16_t>(h)};
    makeCoverTone();
    CoverTarget target{ui.framebuffer(), ui.panelHeight(), ui.panelWidthBytes(), image.x, image.y, screen, ui.landscape()};
    scratch_.reset();
    ok = ImageRenderer::render(file, catalog, image, scratch_, coverRow, &target) == BookStatus::Ok;
  }
  file.close();
  return ok;
}

bool EpubReader::drawCoverImage(Ui& ui, const freeink::ui::Rect& area, bool fill, int maxCropPct) {
  const ZipEntry* entry = book_.zip().find(coverHref_);
  ImageInfo info;
  scratch_.reset();
  if (entry == nullptr || probeImage(source_, *entry, scratch_, &info) != BookStatus::Ok ||
      info.kind == ImageInfo::Kind::Unknown || info.width == 0 || info.height == 0) {
    Serial.println("[inkpop] cover image unreadable");
    return false;
  }
  const int32_t aw = area.width, ah = area.height;
  int32_t w = aw, h = static_cast<int32_t>(info.height) * aw / info.width;
  if (fill ? h < ah : h > ah) {
    h = ah;
    w = static_cast<int32_t>(info.width) * ah / info.height;
  }
  if (fill) {
    // How much of the picture would be cut off, in percent of it.
    const int32_t cut = w > aw ? (w - aw) * 100 / w : (h > ah ? (h - ah) * 100 / h : 0);
    if (cut > maxCropPct) return false;
  }
  PageImage image{coverHref_, static_cast<int16_t>(area.x + (aw - w) / 2), static_cast<int16_t>(area.y + (ah - h) / 2),
                  static_cast<uint16_t>(w), static_cast<uint16_t>(h)};
  makeCoverTone();
  CoverTarget target{ui.framebuffer(), ui.panelHeight(), ui.panelWidthBytes(), image.x, image.y, area, ui.landscape()};
  scratch_.reset();
  const BookStatus rs = ImageRenderer::render(source_, book_.zip(), image, scratch_, coverRow, &target);
  if (rs != BookStatus::Ok) {
    Serial.printf("[inkpop] cover render: %s\n", bookStatusName(rs));
    return false;
  }
  return true;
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
                            FrameFormat::Mono1Dithered, ui.landscape() ? FrameRotation::None : FrameRotation::Portrait};
    const BookStatus rs = PageRenderer::render(page, activeFonts(), source_, book_.zip(), scratch_, frame);
    if (rs != BookStatus::Ok) Serial.printf("[inkpop] page render: %s\n", bookStatusName(rs));
    markMissingPictures(ui, page);
    buildWords(page);
    drawMarks(ui);
  } else {
    words_.clear();
    Serial.printf("[inkpop] cannot read page %u\n", static_cast<unsigned>(page_));
  }
  // Page numbers count pages in the current chapter, so say so.
  char pageInfo[40];
  // The footer names the chapter being read (from the contents list) and the
  // page within it; books without contents show the title instead.
  snprintf(pageInfo, sizeof(pageInfo), "%u/%u", static_cast<unsigned>(chapterPage() + 1),
           static_cast<unsigned>(chapterPages()));
  const char* chapter = chapterTitle();
  ui.drawReaderStatusBar();
  drawBookFooter(ui, marginX(), chapter[0] != '\0' ? chapter : title_.c_str(), pageInfo, percent());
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

void EpubReader::markMissingPictures(Ui& ui, const Page& page) {
  // A picture in a format the reader can't draw leaves its space white. Say
  // so instead of showing a mysteriously empty page.
  const uint8_t* fb = ui.framebuffer();
  const int16_t panelH = ui.panelHeight(), rowBytes = ui.panelWidthBytes();
  for (uint16_t m = 0; m < page.imageCount; ++m) {
    const PageImage& im = page.images[m];
    if (im.width < 24 || im.height < 24) continue;
    bool inked = false;
    for (int16_t y = im.y; y < im.y + im.height && !inked; y += 2) {
      for (int16_t x = im.x; x < im.x + im.width && !inked; x += 2) {
        if (x < 0 || y < 0 || x >= ui.width() || y >= ui.height()) continue;
        int16_t px, py;
        ui.toPanel(x, y, &px, &py);
        (void)panelH;
        inked = !(fb[py * rowBytes + px / 8] & (0x80 >> (px % 8)));
      }
    }
    if (inked) continue;
    const Rect box{im.x, im.y, static_cast<int16_t>(im.width), static_cast<int16_t>(im.height)};
    ui.canvas().stroke(box, Paint::solid(Color::Black), 2, 6);
    const int16_t lh = ui.lineHeight(FontSmall);
    ui.text(Rect{box.x, static_cast<int16_t>(box.y + (box.height - lh) / 2), box.width, lh}, "Picture can't be shown",
            FontSmall, TextAlign::Center);
  }
}

bool EpubReader::pageBlank(uint32_t index) {
  // Nothing to see: no pictures and only spaces (books sometimes leave empty
  // pages around page breaks or spacer blocks).
  const size_t mark = scratch_.mark();
  Page page{};
  bool blank = false;
  if (chapter_.readPage(index, scratch_, &page) == BookStatus::Ok && page.imageCount == 0) {
    blank = true;
    for (uint16_t r = 0; r < page.runCount && blank; ++r) {
      const PageTextRun& run = page.runs[r];
      for (uint16_t i = 0; i < run.len; ++i) {
        const uint8_t c = static_cast<uint8_t>(run.text[i]);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        if (c == 0xC2 && i + 1 < run.len && static_cast<uint8_t>(run.text[i + 1]) == 0xA0) {  // no-break space
          ++i;
          continue;
        }
        blank = false;
        break;
      }
    }
  }
  scratch_.release(mark);
  return blank;
}

bool EpubReader::stepPage() {
  if (page_ + 1 < chapter_.pageCount()) {
    ++page_;
    return true;
  }
  for (size_t s = spine_ + 1; s < spineCount(); ++s) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = 0;
      return true;
    }
  }
  loadChapter(spine_);  // end of the book: stay on the last page
  return false;
}

bool EpubReader::nextPage() {
  if (onCover_) {  // the first chapter was loaded when the book opened
    onCover_ = false;
    for (int k = 0; k < kMaxBlankSkip && pageBlank(page_); ++k) {
      if (!stepPage()) break;
    }
    return true;
  }
  const size_t fromSpine = spine_;
  const uint32_t fromPage = page_;
  if (!stepPage()) return false;
  // Pass over empty pages; at the very end, stay where we were.
  for (int k = 0; k < kMaxBlankSkip && pageBlank(page_); ++k) {
    if (!stepPage()) {
      if (loadChapter(fromSpine)) page_ = fromPage;
      return false;
    }
  }
  return true;
}

bool EpubReader::prevPage() {
  if (onCover_) return false;
  for (int k = 0; k <= kMaxBlankSkip; ++k) {
    bool moved = false;
    if (page_ > 0) {
      --page_;
      moved = true;
    } else {
      for (size_t s = spine_; s-- > firstChapter();) {
        if (loadChapter(s) && chapter_.pageCount() > 0) {
          page_ = chapter_.pageCount() - 1;
          moved = true;
          break;
        }
      }
    }
    if (!moved) {
      loadChapter(spine_);
      onCover_ = true;  // before the first page comes the cover
      return true;
    }
    if (!pageBlank(page_)) return true;
  }
  return true;
}

// ------------------------------------------------------- contents and jumps

size_t EpubReader::tocCount() const { return open_ ? tocTotal() : 0; }

size_t EpubReader::spineCount() const { return txt_ ? 1 : book_.spineCount(); }
size_t EpubReader::tocTotal() const { return txt_ ? 0 : book_.tocCount(); }
const TocEntry* EpubReader::tocAt(size_t i) const { return txt_ ? nullptr : book_.tocEntry(i); }
const ManifestItem* EpubReader::spineAt(size_t s) const { return txt_ ? nullptr : book_.spineItem(s); }

const char* EpubReader::tocTitle(size_t i) const {
  const TocEntry* e = tocAt(i);
  return e != nullptr && e->title != nullptr ? e->title : "";
}

uint8_t EpubReader::tocDepth(size_t i) const {
  const TocEntry* e = tocAt(i);
  return e != nullptr ? e->depth : 0;
}

int EpubReader::spineForHref(const char* href) const {
  if (href == nullptr) return -1;
  for (size_t s = 0; s < spineCount(); ++s) {
    const ManifestItem* item = spineAt(s);
    if (item != nullptr && item->href != nullptr && strcmp(item->href, href) == 0) return static_cast<int>(s);
  }
  return -1;
}

int EpubReader::tocSpine(size_t i) const {
  if (tocSpine_.size() != tocTotal()) {
    tocSpine_.assign(tocTotal(), -1);
    for (size_t k = 0; k < tocSpine_.size(); ++k) {
      const TocEntry* e = tocAt(k);
      tocSpine_[k] = static_cast<int16_t>(e != nullptr ? spineForHref(e->href) : -1);
    }
  }
  return i < tocSpine_.size() ? tocSpine_[i] : -1;
}

int EpubReader::tocPage(size_t i) const {
  if (tocSpine(i) != static_cast<int>(spine_) || chapter_.pageCount() == 0) return -1;
  const TocEntry* e = tocAt(i);
  if (e == nullptr) return -1;
  if (e->fragment == nullptr || e->fragment[0] == '\0') return 0;
  uint32_t ch = 0;
  if (!chapter_.charForAnchor(ZipCatalog::hashPath(e->fragment), &ch)) return -1;
  uint32_t p = chapter_.pageForChar(ch);
  return static_cast<int>(p < chapter_.pageCount() ? p : chapter_.pageCount() - 1);
}

int EpubReader::currentToc() const {
  // The last contents entry that starts at or before this page. Several
  // entries can share one file (Troy has a dozen chapters in one), so inside
  // the file their headings' positions decide.
  if (!open_) return -1;
  int best = -1;
  for (size_t i = 0; i < tocTotal(); ++i) {
    const int s = tocSpine(i);
    if (s < 0) continue;
    if (static_cast<size_t>(s) < spine_) {
      best = static_cast<int>(i);
    } else if (static_cast<size_t>(s) == spine_ && !onCover_) {
      const int p = tocPage(i);
      if (p >= 0 && static_cast<uint32_t>(p) <= page_) best = static_cast<int>(i);
    }
  }
  return best;
}

const char* EpubReader::chapterTitle() const {
  const int t = currentToc();
  return t >= 0 ? tocTitle(static_cast<size_t>(t)) : "";
}

void EpubReader::chapterRange(uint32_t* first, uint32_t* end) const {
  *first = 0;
  *end = chapter_.pageCount();
  const int t = currentToc();
  if (t < 0 || tocSpine(static_cast<size_t>(t)) != static_cast<int>(spine_)) return;
  const int start = tocPage(static_cast<size_t>(t));
  if (start > 0) *first = static_cast<uint32_t>(start);
  for (size_t i = static_cast<size_t>(t) + 1; i < tocTotal(); ++i) {
    if (tocSpine(i) != static_cast<int>(spine_)) continue;
    const int p = tocPage(i);
    if (p > static_cast<int>(*first)) {
      *end = static_cast<uint32_t>(p);
      return;
    }
  }
}

uint32_t EpubReader::chapterPage() const {
  uint32_t first = 0, end = 0;
  chapterRange(&first, &end);
  return page_ >= first ? page_ - first : page_;
}

uint32_t EpubReader::chapterPages() const {
  uint32_t first = 0, end = 0;
  chapterRange(&first, &end);
  return end > first ? end - first : chapter_.pageCount();
}

bool EpubReader::jumpToToc(size_t i) {
  const TocEntry* e = tocAt(i);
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
  if (spineCount() == 0) return false;
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  // Inverse of percent(): find the chapter holding that share of the book.
  if (spineStart_.size() != spineCount() + 1) measureChapters();
  const uint64_t target = static_cast<uint64_t>(percent) * spineStart_.back() / 100u;
  size_t s = 0;
  while (s + 1 < spineCount() && spineStart_[s + 1] <= target) ++s;
  const uint64_t size = spineStart_[s + 1] - spineStart_[s];
  uint32_t frac = size > 0 ? static_cast<uint32_t>(((target - spineStart_[s]) << 16) / size) : 0;
  if (frac > 0xFFFF) frac = 0xFFFF;
  for (; s < spineCount(); ++s, frac = 0) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      onCover_ = false;
      page_ = static_cast<uint32_t>((static_cast<uint64_t>(frac) * chapter_.pageCount()) >> 16);
      if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
      return true;
    }
  }
  return false;
}

namespace {
// Lowercase for comparing: ASCII letters, and the common accented Latin
// letters folded to their plain letter (so "cafe" finds "café").
void foldText(const char* in, uint32_t len, String& out) {
  for (uint32_t i = 0; i < len; ++i) {
    uint8_t c = static_cast<uint8_t>(in[i]);
    if (c == 0xC3 && i + 1 < len) {
      const uint8_t d = static_cast<uint8_t>(in[i + 1]) | 0x20;  // lower case of the accented letter
      char plain = 0;
      if (d >= 0xA0 && d <= 0xA5) plain = 'a';
      else if (d == 0xA7) plain = 'c';
      else if (d >= 0xA8 && d <= 0xAB) plain = 'e';
      else if (d >= 0xAC && d <= 0xAF) plain = 'i';
      else if (d == 0xB1) plain = 'n';
      else if ((d >= 0xB2 && d <= 0xB6) || d == 0xB8) plain = 'o';
      else if (d >= 0xB9 && d <= 0xBC) plain = 'u';
      if (plain != 0) {
        out += plain;
        ++i;
        continue;
      }
    }
    if (c >= 'A' && c <= 'Z') c = static_cast<uint8_t>(c - 'A' + 'a');
    out += static_cast<char>(c);
  }
}
}  // namespace

// Book text uses curly quotes, dashes and ellipses that the screen font
// for menus lacks; plain versions read the same.
String plainPunctuation(const String& in) {
  String out;
  for (unsigned i = 0; i < in.length(); ++i) {
    const uint8_t c = static_cast<uint8_t>(in[i]);
    if (c == 0xE2 && i + 2 < in.length() && static_cast<uint8_t>(in[i + 1]) == 0x80) {
      const uint8_t d = static_cast<uint8_t>(in[i + 2]);
      const char* rep = d == 0x98 || d == 0x99 ? "'" : d == 0x9C || d == 0x9D ? "\"" : d == 0x93 || d == 0x94 ? "-"
                        : d == 0xA6 ? "..." : nullptr;
      if (rep != nullptr) {
        out += rep;
        i += 2;
        continue;
      }
    }
    out += static_cast<char>(c);
  }
  return out;
}

std::vector<EpubReader::SearchHit> EpubReader::search(const char* query, size_t max, SearchProgress progress) {
  std::vector<SearchHit> hits;
  String needle;
  foldText(query, static_cast<uint32_t>(strlen(query)), needle);
  needle.trim();
  if (!open_ || needle.length() == 0) return hits;
  const ReadingPosition keep = position();
  const bool keepCover = onCover_;
  const size_t n = spineCount();
  int shown = -1;
  for (size_t s = firstChapter(); s < n && hits.size() < max; ++s) {
    const int pct = static_cast<int>(s * 100 / (n > 0 ? n : 1));
    if (progress != nullptr && pct / 10 != shown / 10) {
      shown = pct;
      progress(pct);
    }
    if (!loadChapter(s)) continue;
    onCover_ = false;
    String prevTail;  // the end of the previous page, so a match across pages is found
    for (uint32_t p = 0; p < chapter_.pageCount() && hits.size() < max; ++p) {
      const size_t mark = scratch_.mark();
      Page page{};
      if (chapter_.readPage(p, scratch_, &page) != BookStatus::Ok) {
        scratch_.release(mark);
        continue;
      }
      String raw, folded;
      for (uint16_t r = 0; r < page.runCount; ++r) {
        if (raw.length() > 0) raw += ' ';
        raw.concat(page.runs[r].text, page.runs[r].len);
      }
      scratch_.release(mark);
      foldText(raw.c_str(), raw.length(), folded);
      const int tail = static_cast<int>(prevTail.length());
      String hay = prevTail + folded;
      int from = 0;
      while (hits.size() < max) {
        const int at = hay.indexOf(needle, from);
        if (at < 0) break;
        from = at + static_cast<int>(needle.length());
        if (at + static_cast<int>(needle.length()) <= tail) continue;  // found on the previous page already
        SearchHit h;
        h.pos.a = static_cast<uint32_t>(s);
        h.pos.b = chapter_.charStart(p);
        page_ = p;
        h.chapter = chapterTitle();
        h.percent = percent();
        // Snippet from the page's own text, roughly around the match.
        const int pos = at - tail < 0 ? 0 : at - tail;
        int start = pos - 30, end = pos + static_cast<int>(needle.length()) + 40;
        if (start < 0) start = 0;
        if (end > static_cast<int>(raw.length())) end = static_cast<int>(raw.length());
        while (start > 0 && (static_cast<uint8_t>(raw[start]) & 0xC0) == 0x80) --start;  // don't split a letter
        while (end < static_cast<int>(raw.length()) && (static_cast<uint8_t>(raw[end]) & 0xC0) == 0x80) ++end;
        h.snippet = plainPunctuation((start > 0 ? "..." : "") + raw.substring(start, end) +
                                     (end < static_cast<int>(raw.length()) ? "..." : ""));
        hits.push_back(h);
      }
      const int keepTail = static_cast<int>(needle.length()) - 1;
      prevTail = folded.length() > static_cast<unsigned>(keepTail) ? folded.substring(folded.length() - keepTail) : folded;
    }
  }
  if (progress != nullptr) progress(100);
  // Back to where the reader was.
  if (keepCover) {
    jumpTo(ReadingPosition{kCoverPosition, 0});
  } else {
    jumpTo(keep);
  }
  return hits;
}

bool EpubReader::jumpTo(const ReadingPosition& pos) {
  if (pos.a == kCoverPosition) {
    onCover_ = true;
    return true;
  }
  if (pos.a >= spineCount() || !loadChapter(pos.a) || chapter_.pageCount() == 0) return false;
  onCover_ = false;
  page_ = chapter_.pageForChar(pos.b);
  if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
  return true;
}

String EpubReader::author() const {
  if (open_ && !txt_ && book_.metadata().author[0] != '\0') return String(book_.metadata().author);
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
  // The picture is drawn straight at thumbnail size (one smooth pass) rather
  // than shrunk from the full-screen cover, which made it grainy.
  ui.clear();
  const freeink::ui::Rect thumb{0, 0, kThumbW, kThumbH};
  if (drawCoverImage(ui, thumb, true, 30) || drawCoverImage(ui, thumb, false, 0)) {
    saveThumbRegion(ui, path_.c_str(), 0, 0);
  } else {
    markNoCover(path_.c_str());
  }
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
  // Each chapter counts by how much text it holds once laid out, so cover
  // pages, maps, picture pages and heavy markup don't eat into progress (by
  // file size, Troy showed 14% one page after its cover). Chapters not laid
  // out yet are estimated from their file size until they are.
  const size_t n = spineCount();
  spineStart_.assign(n + 1, 0);
  if (chars_.size() != n) chars_.assign(n, kUnknownChars);
  uint64_t knownChars = 0, knownBytes = 0;
  std::vector<uint32_t> bytes(n, 0);
  for (size_t s = 0; s < n; ++s) {
    const ManifestItem* item = spineAt(s);
    const ZipEntry* entry = item != nullptr ? book_.zip().find(item->href) : nullptr;
    bytes[s] = entry != nullptr ? entry->uncompressedSize : 0;
    // The text-to-file ratio comes from chapters that hold text (a picture
    // page has a big file and no text).
    if (chars_[s] != kUnknownChars && chars_[s] > 0) {
      knownChars += chars_[s];
      knownBytes += bytes[s];
    }
  }
  // The book starts at the first page with text: a cover page and any files
  // in front of it that hold no text (picture pages, empty or style-only
  // files, which can be huge) count for nothing, so the first page reads 0%.
  size_t start = firstChapter();
  while (start < n && chars_[start] == 0) ++start;
  uint32_t total = 0;
  for (size_t s = 0; s < n; ++s) {
    spineStart_[s] = total;
    // The others count at least a little, so a picture page still moves the
    // needle.
    if (s < start) continue;
    uint32_t w = chars_[s];
    if (w == kUnknownChars) {
      // Not laid out yet: text is roughly half the file in most books.
      w = knownBytes > 0 ? static_cast<uint32_t>(bytes[s] * knownChars / knownBytes) : bytes[s] / 2;
    }
    total += w > 0 ? w : 1;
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
  if (spineStart_.size() != spineCount() + 1 || spine_ >= spineCount()) return 0;
  // The chapters before this one plus how far into this one, weighted by size.
  const uint64_t before = spineStart_[spine_];
  const uint64_t size = spineStart_[spine_ + 1] - spineStart_[spine_];
  const uint64_t done = before + (size * chapterFraction() >> 16);
  int pct = static_cast<int>(done * 100 / spineStart_.back());
  if (pct > 100) pct = 100;
  return pct;
}

}  // namespace inkpop
