#include "EpubReader.h"

#include <Arduino.h>
#include <layout/ChapterLayout.h>
#include <render/PageRenderer.h>

namespace inkpop {
namespace {

using namespace freeink::book;

constexpr int16_t kMarginX = 26;
constexpr int16_t kMarginTop = 24;
constexpr int16_t kFooterH = kBookFooterH;
constexpr uint16_t kBodySizePx = 26;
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
  for (int i = 0; i < 4; ++i) {
    const uint8_t* data = nullptr;
    uint32_t len = 0;
    void* mem = allocLarge(kGlyphArena);
    if (mem == nullptr || !bookFace(styles[i], &data, &len)) {
      Serial.printf("[inkpop] book font %d unavailable\n", i);
      return false;
    }
    glyphArenas_[i].init(mem, kGlyphArena);
    if (!faces_[i].init(data, len, glyphArenas_[i])) {
      Serial.printf("[inkpop] book font %d failed to load\n", i);
      return false;
    }
    fonts_.add(&faces_[i], flags[i]);
  }

  params_.pageWidth = 480;  // portrait, as the reader is held
  params_.pageHeight = 800;
  params_.marginLeft = kMarginX;
  params_.marginRight = kMarginX;
  params_.marginTop = kMarginTop;
  params_.marginBottom = kFooterH + 8;
  params_.baseSizePx = kBodySizePx;
  params_.defaultAlign = freeink::book::TextAlign::Justify;
  params_.font = &fonts_;
  ready_ = true;
  return true;
}

bool EpubReader::open(const char* path, const String& title, BusyCallback busy, const ReadingPosition* start) {
  close();
  if (!ready_ && !begin()) return false;
  busy_ = busy;
  title_ = title;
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
  generation_ = layoutGenerationHash(params_, kFontFingerprint);

  char folder[40];
  snprintf(folder, sizeof(folder), "/.inkpop/%08lx", static_cast<unsigned long>(bookId(path, source_.size())));
  if (!cache_.openFolder(folder)) {
    source_.close();
    return false;
  }
  Serial.printf("[inkpop] EPUB \"%s\": %u chapters\n", title_.c_str(), static_cast<unsigned>(book_.spineCount()));

  // Resume at a saved position when there is one.
  if (start != nullptr && start->a < book_.spineCount() && loadChapter(start->a) && chapter_.pageCount() > 0) {
    page_ = chapter_.pageForChar(start->b);
    if (page_ >= chapter_.pageCount()) page_ = chapter_.pageCount() - 1;
    open_ = true;
    return true;
  }
  // Otherwise start at the first chapter that has any pages (covers can be empty).
  for (size_t s = 0; s < book_.spineCount(); ++s) {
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

void EpubReader::close() {
  cache_.close();
  source_.close();
  open_ = false;
}

bool EpubReader::loadChapter(size_t spine) {
  const ManifestItem* item = book_.spineItem(spine);
  if (item == nullptr) return false;
  const ZipEntry* entry = book_.zip().find(item->href);
  if (entry == nullptr) {
    Serial.printf("[inkpop] chapter %u missing from the book\n", static_cast<unsigned>(spine));
    return false;
  }

  char name[64];
  pageCacheName(static_cast<uint16_t>(spine), generation_, name, sizeof(name));
  indexArena_.reset();
  if (chapter_.open(cache_, name, generation_, indexArena_) != BookStatus::Ok) {
    if (busy_ != nullptr) busy_("Preparing chapter...");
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
    indexArena_.reset();
    if (chapter_.open(cache_, name, generation_, indexArena_) != BookStatus::Ok) {
      Serial.println("[inkpop] chapter cache unreadable after layout");
      return false;
    }
  }
  spine_ = spine;
  return true;
}

void EpubReader::render(Ui& ui) {
  ui.clear();
  scratch_.reset();
  Page page{};
  if (chapter_.readPage(page_, scratch_, &page) == BookStatus::Ok) {
    // The canvas and the engine share the panel framebuffer; the engine
    // rotates into it the same way the canvas does (portrait = 90 degrees CW).
    const FrameTarget frame{ui.framebuffer(), ui.panelWidth(), ui.panelHeight(), ui.panelWidthBytes(),
                            FrameFormat::Mono1Dithered, FrameRotation::Portrait};
    const BookStatus rs = PageRenderer::render(page, fonts_, source_, book_.zip(), scratch_, frame);
    if (rs != BookStatus::Ok) Serial.printf("[inkpop] page render: %s\n", bookStatusName(rs));
  } else {
    Serial.printf("[inkpop] cannot read page %u\n", static_cast<unsigned>(page_));
  }
  char pageInfo[24];
  snprintf(pageInfo, sizeof(pageInfo), "%u/%u", static_cast<unsigned>(page_ + 1),
           static_cast<unsigned>(chapter_.pageCount()));
  drawBookFooter(ui, kMarginX, title_.c_str(), pageInfo, percent());
}

bool EpubReader::nextPage() {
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
  if (page_ > 0) {
    --page_;
    return true;
  }
  for (size_t s = spine_; s-- > 0;) {
    if (loadChapter(s) && chapter_.pageCount() > 0) {
      page_ = chapter_.pageCount() - 1;
      return true;
    }
  }
  loadChapter(spine_);
  return false;
}

ReadingPosition EpubReader::position() const {
  ReadingPosition pos;
  pos.a = static_cast<uint32_t>(spine_);
  pos.b = chapter_.pageCount() > 0 ? chapter_.charStart(page_) : 0;
  return pos;
}

int EpubReader::percent() const {
  // Whole chapters before this one plus the share of this one.
  const size_t chapters = book_.spineCount() > 0 ? book_.spineCount() : 1;
  const uint32_t pages = chapter_.pageCount() > 0 ? chapter_.pageCount() : 1;
  return static_cast<int>((spine_ * 100 + ((page_ + 1) * 100) / pages) / chapters);
}

}  // namespace inkpop
