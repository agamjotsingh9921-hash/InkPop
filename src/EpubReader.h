#pragma once
// EPUB book reader built on the FreeInkBook engine.
//
// Each chapter is laid out once into a cache file in the book's own folder on
// the SD card (/.inkpop/<id>/). Opening a chapter that is already cached and
// turning pages only reads small page records, so page turns are quick. The
// cache rebuilds itself automatically if the layout settings change.

#include <FreeInkBook.h>
#include <WString.h>
#include <cache/PageCache.h>
#include <layout/ChapterLayout.h>
#include <render/TtfFont.h>
#include <text/Hyphenator.h>

#include "BookIo.h"
#include "Covers.h"
#include "Highlights.h"
#include "ReadingSettings.h"
#include "Ui.h"

namespace inkpop {

class EpubReader {
 public:
  // Shows progress while a book is prepared the first time it's opened:
  // `percent` goes 0..100.
  using BusyCallback = void (*)(const char* message, int percent);

  // Lays out one more piece of a chapter that isn't prepared yet, so the
  // whole book gets ready while it's being read (call when idle). Returns
  // true while there is more to do.
  bool backgroundWork();
  // Why the last open() failed, in plain words ("" when it didn't).
  const char* error() const { return error_; }
  void release();  // frees the working memory (X3: lent to Wi-Fi while Beam is on)
  bool begin();  // allocates memory and loads the fonts (again after release on the X3)
  // Page size in portrait pixels (the screen's size); call before begin().
  static void setPageSize(int16_t w, int16_t h) {
    pageW_ = w;
    pageH_ = h;
  }
  // Text size, margins, spacing, font and alignment for books opened after
  // this call (reopen the current book to apply them to it).
  void setSettings(const ReadingSettings& settings);
  // `start` (optional) is a position saved earlier with position().
  bool open(const char* path, const String& title, BusyCallback busy, const ReadingPosition* start = nullptr);
  void close();
  bool isOpen() const { return open_; }

  void render(Ui& ui);
  bool nextPage();
  bool prevPage();

  // Chapter and character offset of the current page; stays valid when the
  // layout changes (font size, margins), unlike page numbers. The cover page
  // is stored as chapter kCoverPosition.
  static constexpr uint32_t kCoverPosition = 0xFFFFFFFFu;
  // A position whose character offset has this bit set holds a fraction of
  // the chapter (0..65535) instead, e.g. one imported from CrossInk.
  static constexpr uint32_t kFractionFlag = 0x80000000u;
  ReadingPosition position() const;
  int percent() const;  // rough progress through the whole book
  const String& title() const { return title_; }
  String author() const;
  // Table of contents.
  size_t tocCount() const;
  const char* tocTitle(size_t i) const;
  uint8_t tocDepth(size_t i) const;
  int currentToc() const;  // entry for the page being read, or -1
  bool jumpToToc(size_t i);
  bool jumpToPercent(int percent);
  bool jumpTo(const ReadingPosition& pos);  // e.g. a bookmark
  // Search: every place in the book where `query` appears (letters compared
  // without case), at most `max`, in reading order. `progress` (optional) is
  // told how far it got (0..100). The reading position is kept.
  struct SearchHit {
    ReadingPosition pos;
    String chapter;  // chapter name, from the contents
    String snippet;  // a little text around the match
    int percent;     // where in the book
  };
  using SearchProgress = void (*)(int percent);
  std::vector<SearchHit> search(const char* query, size_t max, SearchProgress progress);
  const char* chapterTitle() const;  // current chapter's name, or ""
  // Page within the current chapter (as the contents list counts chapters,
  // even when several share one file of the book) and that chapter's length.
  uint32_t chapterPage() const;
  uint32_t chapterPages() const;
  bool onCover() const { return onCover_; }

  // --- Highlights ---------------------------------------------------------
  // Words on the page last rendered, in reading order.
  int wordCount() const { return static_cast<int>(words_.size()); }
  int wordAt(int16_t x, int16_t y) const;  // -1 when not on a word
  String wordsText(int first, int last) const;
  // Words shown selected (inverted) on the next render; -1 clears.
  void setSelection(int first, int last) {
    selFirst_ = first;
    selLast_ = last;
  }
  // Highlights of the open book, underlined wherever they appear.
  void setHighlights(const std::vector<Highlight>* list) { highlights_ = list; }

  // Draws the cover into the framebuffer and saves it as the home-screen
  // thumbnail (the caller redraws the screen afterwards).
  void makeThumb(Ui& ui);
  // Saves the cover thumbnail of a book that isn't open, without preparing
  // its pages (for the bookshelves). Draws into the framebuffer: redraw the
  // screen afterwards. False if the book couldn't be read.
  bool makeThumbFor(const char* path, Ui& ui);

 private:
  bool loadChapter(size_t spine);    // opens a chapter's page cache (laying it out if needed)
  bool layoutChapter(size_t spine);  // writes a chapter's page cache
  bool chapterCached(size_t spine);
  bool prepareBook();                // lays out every chapter not cached yet
  void findCover();
  void renderCover(Ui& ui);
  // Draws the book's cover picture into `area`: filling it (cropping at most
  // maxCropPct of the picture) or, with fill false, whole. False if it can't.
  bool drawCoverImage(Ui& ui, const freeink::ui::Rect& area, bool fill, int maxCropPct);
 public:
  // Draws a JPG or PNG file from the SD card over the whole screen (wallpapers),
  // filling it when the shape is close, else whole. False if it can't.
  bool drawPictureFile(Ui& ui, const char* path);
 private:
  size_t firstChapter() const;       // first readable chapter (skips a cover-only one)
  // The book's parts, or for plain text (txt_) its single chapter and no contents.
  bool txt_ = false;
  size_t spineCount() const;
  size_t tocTotal() const;
  const freeink::book::TocEntry* tocAt(size_t i) const;
  const freeink::book::ManifestItem* spineAt(size_t s) const;
  int spineForHref(const char* href) const;

  // Working memory (PSRAM). Sizes follow the engine's guidance: the book
  // arena holds the ZIP catalog and table of contents, the scratch arena is
  // reused by layout and rendering, the glyph arena caches rasterized letters.
#if INKPOP_LITE
  // X3 (no PSRAM, ~200 KB free): small budgets, regular and italic faces only
  // (bold is drawn by the engine), and everything is freed while no book is
  // open so Wi-Fi (Beam) has room.
#ifndef INKPOP_LITE_BOOK_KB  // overridable for memory tests
#define INKPOP_LITE_BOOK_KB 32
#endif
#ifndef INKPOP_LITE_SCRATCH_KB
#define INKPOP_LITE_SCRATCH_KB 104
#endif
  static constexpr size_t kBookArena = INKPOP_LITE_BOOK_KB * 1024;
  static constexpr size_t kScratchArena = INKPOP_LITE_SCRATCH_KB * 1024;
  static constexpr size_t kIndexArena = 12 * 1024;  // page lists of long chapters (also used while laying out)
  static constexpr size_t kGlyphArena = 12 * 1024;  // per face (smaller font tables, see platformio.ini)
  static constexpr int kFaces = 2;
#else
  static constexpr size_t kBookArena = 512 * 1024;
  static constexpr size_t kScratchArena = 512 * 1024;
  static constexpr size_t kIndexArena = 128 * 1024;
  static constexpr size_t kGlyphArena = 96 * 1024;  // per face
  static constexpr int kFaces = 8;
#endif
  static constexpr size_t kBgParseArena = 96 * 1024;  // background layout: inflate + XML
  void* mem_[3 + 8] = {};

  bool ready_ = false;
  const char* error_ = "";
  static inline int16_t pageW_ = 480;
  static inline int16_t pageH_ = 800;
  bool open_ = false;
  String title_;
  BusyCallback busy_ = nullptr;

  SdBookSource source_;
  SdCacheStorage cache_;
  freeink::book::Book book_;
  freeink::book::Arena bookArena_;
  freeink::book::Arena scratch_;
  freeink::book::Arena indexArena_;
  freeink::book::Arena glyphArenas_[8];
  freeink::book::TtfFont faces_[8];   // serif regular/bold/italic/bold-italic, then sans
  freeink::book::FontChain fonts_[2];  // [0] serif, [1] sans
  ReadingSettings settings_;
  freeink::book::FontChain& activeFonts() { return fonts_[settings_.sans ? 1 : 0]; }
  int16_t marginX() const { return settings_.marginPx(); }
  freeink::book::LayoutParams params_;
  freeink::book::Hyphenator hyphenator_;  // English word breaking for justified text
  uint32_t generation_ = 0;

  freeink::book::PageCacheReader chapter_;
  size_t spine_ = 0;
  uint32_t page_ = 0;
  const char* coverHref_ = nullptr;  // cover image inside the book, if any
  const BuiltinCover* builtin_ = nullptr;  // InkPop's design for a shipped classic
  String path_;
  bool onCover_ = false;             // showing the cover page
  // Where each chapter starts in the book, by size (bytes of its text file),
  // so progress counts long chapters for more than title pages: spineStart_[s]
  // is the size of all chapters before s; the last entry is the whole book.
  std::vector<uint32_t> spineStart_;
  // Which file of the book each contents entry is in (-1 = none); filled on
  // first use after opening.
  mutable std::vector<int16_t> tocSpine_;
  int tocSpine(size_t i) const;
  int tocPage(size_t i) const;  // first page of entry i in the loaded file, or -1
  void chapterRange(uint32_t* first, uint32_t* end) const;
  void measureChapters();
  // Empty pages are passed over when turning pages (at most this many in a row).
  static constexpr int kMaxBlankSkip = 12;
  bool pageBlank(uint32_t index);
  bool stepPage();  // to the next page, into the next chapter at the end
  void markMissingPictures(Ui& ui, const freeink::book::Page& page);
  // Characters of text in each chapter once laid out (all ones = not known yet).
  // They don't depend on the text size, so they're kept in one small file per
  // book ("sizes") and survive layout changes.
  std::vector<uint32_t> chars_;
  bool charsDirty_ = false;
  void loadSizes();
  size_t sizesChecked_ = 0;  // chapters whose saved size has been looked up
  bool fillKnownSizes();     // reads sizes of chapters prepared earlier; true while working
  void saveSizes();
  // Background layout of the chapters not prepared yet (not on the X3).
  freeink::book::ChapterLayoutSession bgSession_;
  freeink::book::PageCacheWriter bgWriter_;
  freeink::book::Arena bgScratch_;
  freeink::book::Arena bgParse_;
  freeink::book::Arena bgIndex_;
  void* bgMem_[3] = {};
  int bgSpine_ = -1;        // chapter being laid out in the background, or -1
  bool bgAllDone_ = false;  // every chapter is prepared
  void stopBackground();    // abandons a half-done background chapter
  // How far through the current chapter the page ends (0..65536).
  uint32_t chapterFraction() const;

  struct PageWord {
    int16_t x, top, w, h;
    uint16_t start, len;  // in pageText_
  };
  void buildWords(const freeink::book::Page& page);
  void drawMarks(Ui& ui);
  std::vector<PageWord> words_;
  String pageText_;
  int selFirst_ = -1, selLast_ = -1;
  const std::vector<Highlight>* highlights_ = nullptr;
};

}  // namespace inkpop
