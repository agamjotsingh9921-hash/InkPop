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
  void* bookMem = allocLarge(kBookArena);
  void* scratchMem = allocLarge(kScratchArena);
  void* indexMem = allocLarge(kIndexArena);
  if (bookMem == nullptr || scratchMem == nullptr || indexMem == nullptr) {
    Serial.println("[inkpop] not enough memory for the EPUB engine");
    return false;
  }
  bookArena_.init(bookMem, kBookArena);
  scratch_.init(scratchMem, kScratchArena);
  indexArena_.init(indexMem, kIndexArena);

  const FaceStyle styles[4] = {FaceStyle::Regular, FaceStyle::Bold, FaceStyle::Italic, FaceStyle::BoldItalic};
  const uint8_t flags[4] = {freeink::font::StyleNone, freeink::font::StyleBold, freeink::font::StyleItalic,
                            static_cast<uint8_t>(freeink::font::StyleBold | freeink::font::StyleItalic)};
  for (int f = 0; f < 2; ++f) {  // serif, then sans
    for (int i = 0; i < 4; ++i) {
      const int k = f * 4 + i;
      const uint8_t* data = nullptr;
      uint32_t len = 0;
      void* mem = allocLarge(kGlyphArena);
      if (mem == nullptr || !bookFace(styles[i], f == 1, &data, &len)) {
        Serial.printf("[inkpop] book font %d unavailable\n", k);
        return false;
      }
      glyphArenas_[k].init(mem, kGlyphArena);
      if (!faces_[k].init(data, len, glyphArenas_[k])) {
        Serial.printf("[inkpop] book font %d failed to load\n", k);
        return false;
      }
      fonts_[f].add(&faces_[k], flags[i]);
    }
  }

  params_.pageWidth = 480;  // portrait, as the reader is held
  params_.pageHeight = 800;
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

bool coverRow(void* user, uint16_t y, const uint8_t* gray, uint16_t width) {
  const auto* t = static_cast<const CoverTarget*>(user);
  uint8_t bits[64];  // 1 = black, MSB first; up to 512 pixels
  if (width > 512) width = 512;
  ditherRowOrdered(gray, width, y, bits);
  const int16_t ly = static_cast<int16_t>(t->y0 + y);
  for (uint16_t i = 0; i < width; ++i) {
    const int16_t lx = static_cast<int16_t>(t->x0 + i);
    // Logical portrait (lx, ly) -> panel (ly, panelH - 1 - lx).
    const int16_t px = ly;
    const int16_t py = static_cast<int16_t>(t->panelH - 1 - lx);
    if (px < 0 || py < 0 || py >= t->panelH) continue;
    uint8_t& byte = t->fb[py * t->panelWB + px / 8];
    const uint8_t mask = static_cast<uint8_t>(0x80 >> (px % 8));
    if (bits[i / 8] & (0x80 >> (i % 8))) {
      byte = static_cast<uint8_t>(byte & ~mask);  // black
    } else {
      byte = static_cast<uint8_t>(byte | mask);   // white
    }
  }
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
  } else {
    Serial.printf("[inkpop] cannot read page %u\n", static_cast<unsigned>(page_));
  }
  // Page numbers count pages in the current chapter, so say so.
  char pageInfo[40];
  snprintf(pageInfo, sizeof(pageInfo), "Ch. %u \xC2\xB7 %u/%u", static_cast<unsigned>(spine_ - firstChapter() + 1),
           static_cast<unsigned>(page_ + 1), static_cast<unsigned>(chapter_.pageCount()));
  ui.drawReaderStatusBar();
  drawBookFooter(ui, marginX(), title_.c_str(), pageInfo, percent());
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
  // Inverse of percent(): whole chapters, then a share of one.
  const uint64_t scaled = static_cast<uint64_t>(percent) * book_.spineCount() * 65536u / 100u;
  size_t s = static_cast<size_t>(scaled >> 16);
  uint32_t frac = static_cast<uint32_t>(scaled & 0xFFFF);
  if (s >= book_.spineCount()) {
    s = book_.spineCount() - 1;
    frac = 0xFFFF;
  }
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

void EpubReader::makeThumb(Ui& ui) {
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

int EpubReader::percent() const {
  if (onCover_) return 0;
  // Whole chapters before this one plus the share of this one.
  const size_t chapters = book_.spineCount() > 0 ? book_.spineCount() : 1;
  const uint32_t pages = chapter_.pageCount() > 0 ? chapter_.pageCount() : 1;
  return static_cast<int>((spine_ * 100 + ((page_ + 1) * 100) / pages) / chapters);
}

}  // namespace inkpop
