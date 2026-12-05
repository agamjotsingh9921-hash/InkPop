// InkPop 0.3: book list, TXT and EPUB reading, front light.
//
// Screens: splash -> library (books on the SD card) -> reader.
// X4 Pro controls:
//   Library: Left/Right move, tap a book or press Power to open.
//   Reader:  Right / tap right side = next page, Left / tap left side = previous,
//            Home key or Power = back to library.
//   Swipe down from the top edge (library or reader) for the front light shade:
//            tap the bars to set brightness/warmth, Left/Right = brightness,
//            swipe up, tap below it, Power or Home = close.
//   Anywhere: hold Power for 1 second to sleep.

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <Preferences.h>
#include <XteinkDetect.h>

#include "Clock.h"
#include "EpubReader.h"
#include "HomeScreen.h"
#include "Achievements.h"
#include "Beam.h"
#include "BookManage.h"
#include "Sheet.h"
#include "BeamScreen.h"
#include "Highlights.h"
#include "Origami.h"
#include "Keyboard.h"
#include "Dictionary.h"
#include "SearchScreen.h"
#include <SDCardManager.h>
#include "PickScreen.h"
#include "SettingsScreen.h"
#include "ShelfScreen.h"
#include "Library.h"
#include "Light.h"
#include "ReaderMenu.h"
#include "ReadingSettings.h"
#include "ReadingStats.h"
#include "LibraryScreen.h"
#include "TxtReader.h"
#include "Ui.h"
#include "generated/kSleepScreen.h"
#include "generated/kSplashScreen.h"

using inkpop::Book;
using inkpop::BookFormat;
using inkpop::Color;
using inkpop::Rect;
using inkpop::TextAlign;

// Book layout and rendering need more stack than Arduino's default. Must be at
// global scope so it overrides the framework's default.
#if INKPOP_LITE
SET_LOOP_TASK_STACK_SIZE(20 * 1024);  // X3: RAM is tight
#else
SET_LOOP_TASK_STACK_SIZE(32 * 1024);
#endif

namespace {

constexpr unsigned long kSleepHoldMs = 1000;
constexpr int kSaveEveryPages = 10;  // also save the reading position every N page turns
constexpr int16_t kPad = 22;
using inkpop::kLibraryFooterH;
using inkpop::kLibraryHeaderH;
using inkpop::kLibraryRowH;

const auto& kPins = BoardConfig::ACTIVE.display;
EInkDisplay display(kPins.sclk, kPins.mosi, kPins.cs, kPins.dc, kPins.rst, kPins.busy);
InputManager input;
inkpop::Ui ui(display);
inkpop::Library library;
inkpop::TxtReader reader;
inkpop::EpubReader epub;
bool readingEpub = false;  // which reader the Reader screen shows
inkpop::Light light;
BatteryMonitor battery;
inkpop::ReadingTracker tracker;  // reading time and pages for the open book

enum class Screen : uint8_t { Home, Library, Reader, Notice, Stats, Chapters, Pick, Settings, Fold, Achievements, HighlightList, Beam, BookActions, ConfirmDelete, Origami, Search };
Screen screen = Screen::Library;
bool shadeOpen = false;  // the light shade is drawn over the current screen
bool darkMode = false;   // white text on black, saved across sleep
// The reader menu (slides up from the bottom while reading). Look changes go
// to menu.draft and are applied when it closes, since applying re-prepares.
inkpop::ReadingSettings settings;
inkpop::MenuState menu;
bool menuOpen = false;
inkpop::MenuHit menuDrag = inkpop::MenuHit::None;
int menuGotoStart = -1;  // Go to value when the menu opened
int autoTurn = 0;                // auto page turn choice (index into kAutoTurnSeconds), 0 = off
unsigned long lastAutoTurn = 0;  // when the page last turned by itself
int menuDrawnValue = -1;  // slider value last drawn while dragging
std::vector<inkpop::Bookmark> marks;  // bookmarks of the open book
std::vector<inkpop::Highlight> highlights;  // highlights of the open book
// Highlighting: 0 = off, 1 = tap the first word, 2 = tap the last word, 3 = save?
int hlStep = 0;
bool hlLookup = false;  // the word cursor is choosing a word to look up (dictionary)
int hlFirst = -1, hlLast = -1;
int hlSel = 0, hlTop = 0;  // highlights list position
int chapterSel = 0, chapterTop = 0;   // chapter list position
// Bar being dragged in the light shade (None when no finger is on a bar).
inkpop::ShadeHit dragging = inkpop::ShadeHit::None;
int dragValue = -1;
// Library position: openFolder is -1 on the folder list, else an index into
// library.folders(). Each level remembers its own selection and scroll.
int openFolder = -1;
int folderSel = 0, folderTop = 0;
int bookSel = 0, bookTop = 0;
// Reading status of every book, from its saved card: -1 = not started,
// else percent read; bookDone marks finished books. Filled after a scan.
std::vector<int8_t> bookPercent;
std::vector<uint8_t> bookDone;
// Filter buttons in a folder: All / Reading / Finished / New.
enum BookFilter : int { FilterAll, FilterReading, FilterFinished, FilterNew, FilterCount };
const char* const kFilterNames[FilterCount] = {"All", "Reading", "Finished", "New"};
int bookFilter = FilterAll;
int pickIndex = -1;  // book shown on the random-pick screen
inkpop::DeviceSettings device;  // the Settings page
void setDarkMode(bool on);
// Readers without a touchscreen (X4 Classic) are driven by buttons alone:
// screens then show a focus frame that the keys move.
bool buttonsOnly() { return !input.hasTouch(); }
int homeFocus = 0;        // buttons-only home screen
bool gridChipMode = false; // buttons-only: the focus is on the filter buttons
int hlCursor = 0;         // buttons-only highlighting: the word under the cursor
int settingsRow = 0;            // row moved with the buttons
Screen settingsFrom = Screen::Home;  // where Settings goes back to
int achievementsPage = 0;
inkpop::AchievementInputs achievementInputs();
String notice;  // message shown on the Notice screen
String currentBook;   // path of the open book ("" when none)
int lastBookIndex = -1;  // book shown as "Continue" at the top of the library
int pageTurns = 0;
unsigned long lastActivity = 0;

// The splash and sleep pictures are 800x480 panel bitmaps (480x800 upright).
// Copied as-is on the X4; on other screens (the X3's 528x792) each upright
// pixel is placed through the screen's own layout, centered.
void showImage(const uint8_t* image) {
  constexpr int kSrcW = 480, kSrcH = 800, kSrcRow = 800 / 8;
  // Upright screen = panel turned: width is the panel height and vice versa.
  const int screenW = display.getDisplayHeight(), screenH = display.getDisplayWidth();
  if (display.getBufferSize() == sizeof(kSplashScreen) && screenW == kSrcW) {
    memcpy(display.getFrameBuffer(), image, sizeof(kSplashScreen));
  } else {
    uint8_t* fb = display.getFrameBuffer();
    memset(fb, 0xFF, display.getBufferSize());
    const int ox = (screenW - kSrcW) / 2, oy = (screenH - kSrcH) / 2;
    const int rowBytes = display.getDisplayWidthBytes(), panelH = display.getDisplayHeight();
    for (int ly = 0; ly < kSrcH; ++ly) {
      const int dy = ly + oy;
      if (dy < 0 || dy >= screenH) continue;
      for (int lx = 0; lx < kSrcW; ++lx) {
        const int dx = lx + ox;
        if (dx < 0 || dx >= screenW) continue;
        // Source: upright (lx, ly) is panel (ly, 479 - lx).
        const int spy = kSrcW - 1 - lx;
        if (image[spy * kSrcRow + ly / 8] & (0x80 >> (ly % 8))) continue;  // white
        const int py = panelH - 1 - dx;
        fb[py * rowBytes + dy / 8] &= static_cast<uint8_t>(~(0x80 >> (dy % 8)));
      }
    }
  }
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
}

// Saves where the open book is, so it reopens at the same page.
void saveReadingPosition() {
  if (currentBook.length() == 0) return;
  inkpop::savePosition(currentBook.c_str(), readingEpub ? epub.position() : reader.position());
  tracker.save();
  // Title, author and progress for the home screen (keeping "finished").
  inkpop::BookCard card;
  inkpop::loadBookCard(currentBook.c_str(), &card);
  card.title = readingEpub ? epub.title() : (lastBookIndex >= 0 ? library.books()[lastBookIndex].title : String(""));
  card.author = readingEpub ? epub.author() : String("");
  card.percent = readingEpub ? epub.percent() : reader.percent();
  inkpop::saveBookCard(currentBook.c_str(), card);
  if (lastBookIndex >= 0 && lastBookIndex < static_cast<int>(bookPercent.size())) {
    bookPercent[lastBookIndex] = static_cast<int8_t>(card.percent);
    bookDone[lastBookIndex] = card.finished ? 1 : 0;
  }
}

// Reads every book's saved card to know which are new, being read or finished.
void loadBookStatus() {
  const auto& books = library.books();
  bookPercent.assign(books.size(), -1);
  bookDone.assign(books.size(), 0);
  for (size_t i = 0; i < books.size(); ++i) {
    inkpop::BookCard card;
    if (inkpop::loadBookCard(books[i].path.c_str(), &card)) {
      bookPercent[i] = static_cast<int8_t>(card.percent < 0 ? 0 : (card.percent > 100 ? 100 : card.percent));
      bookDone[i] = card.finished ? 1 : 0;
    }
  }
}

bool isFinished(int i) { return i >= 0 && i < static_cast<int>(bookDone.size()) && bookDone[i] != 0; }
bool isStarted(int i) { return i >= 0 && i < static_cast<int>(bookPercent.size()) && bookPercent[i] >= 0; }

// Marks the open book finished (or not) and saves it.
void setFinished(bool finished) {
  if (currentBook.length() == 0) return;
  inkpop::BookCard card;
  if (!inkpop::loadBookCard(currentBook.c_str(), &card)) return;
  card.finished = finished;
  inkpop::saveBookCard(currentBook.c_str(), card);
  if (lastBookIndex >= 0 && lastBookIndex < static_cast<int>(bookDone.size())) bookDone[lastBookIndex] = finished;
}

// Sleep screen: your own /sleep.bmp, else the cover of the book you're
// reading, else InkPop's sleep image. A small label says it's asleep.
// The next picture from the "wallpapers" folder (JPG, PNG or BMP), a
// different one each time the reader sleeps. False if there are none.
bool drawNextWallpaper() {
  std::vector<String> pictures;
  FsFile dir = SdMan.open("/wallpapers", O_RDONLY);
  if (!dir || !dir.isDir()) return false;
  FsFile entry;
  char name[128];
  while (pictures.size() < 200 && entry.openNext(&dir, O_RDONLY)) {
    entry.getName(name, sizeof(name));
    const bool isDir = entry.isDir();
    entry.close();
    String n(name);
    n.toLowerCase();
    if (isDir || name[0] == '.') continue;
    if (n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png") || n.endsWith(".bmp")) {
      pictures.push_back(String("/wallpapers/") + name);
    }
  }
  dir.close();
  if (pictures.empty()) return false;
  std::sort(pictures.begin(), pictures.end(), [](const String& a, const String& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  Preferences prefs;
  uint16_t next = 0;
  if (prefs.begin("inkpop", false)) next = prefs.getUShort("wpNext", 0);
  // Try each picture once from the next one on (a broken file is skipped).
  for (size_t k = 0; k < pictures.size(); ++k) {
    const size_t i = (next + k) % pictures.size();
    String lower = pictures[i];
    lower.toLowerCase();
    ui.clear();
    const bool ok = lower.endsWith(".bmp") ? inkpop::drawBmpFile(ui, pictures[i].c_str())
                                           : epub.drawPictureFile(ui, pictures[i].c_str());
    if (ok) {
      prefs.putUShort("wpNext", static_cast<uint16_t>((i + 1) % pictures.size()));
      prefs.end();
      return true;
    }
  }
  prefs.end();
  return false;
}

void drawSleepScreen() {
  ui.clear();
  // 0: wallpaper (or the old /sleep.bmp), then the book cover; 1: book cover; 2: InkPop art.
  bool drawn = false;
  if (device.sleepPicture == 0) drawn = drawNextWallpaper() || inkpop::drawSleepPicture(ui);
  if (!drawn && device.sleepPicture <= 1 && lastBookIndex >= 0) drawn = inkpop::drawThumbFullScreen(ui, library.books()[lastBookIndex].path.c_str());
  if (!drawn) {
    showImage(kSleepScreen);
    return;
  }
  const int16_t w = ui.width();
  const Rect pill{static_cast<int16_t>(w / 2 - 110), static_cast<int16_t>(ui.height() - 64), 220, 40};
  ui.canvas().fill(pill, inkpop::Paint::solid(Color::White), 20);
  ui.canvas().stroke(pill, inkpop::Paint::solid(Color::Black), 2, 20);
  ui.text(Rect{pill.x, static_cast<int16_t>(pill.y + (pill.height - ui.lineHeight(inkpop::FontSmall)) / 2), pill.width,
               ui.lineHeight(inkpop::FontSmall)},
          "Sleeping  \xC2\xB7  press Power", inkpop::FontSmall, TextAlign::Center);
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
}

void applyOrientation(bool landscape);
[[noreturn]] void goToSleep() {
  Serial.println("[inkpop] going to sleep");
  applyOrientation(false);  // the sleep screen is upright
  saveReadingPosition();
  tracker.stop();
  // Remember whether a book was open, so waking up goes straight back to it.
  if (currentBook.length() > 0) inkpop::saveLastBook(currentBook.c_str(), screen == Screen::Reader);
  reader.close();
  epub.close();
  light.prepareForSleep();
  drawSleepScreen();
  display.deepSleep();
  input.prepareForDeepSleep();
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

// ---------------------------------------------------------------- library

bool inFolderList() { return openFolder < 0; }

// The folder list (with Continue, Pick a random book and Beam at the top)
// is always there when a card is in.
bool hasFolderList() { return library.cardOk(); }

int& listSel() { return inFolderList() ? folderSel : bookSel; }

bool passesFilter(int book) {
  switch (bookFilter) {
    case FilterReading: return isStarted(book) && !isFinished(book);
    case FilterFinished: return isFinished(book);
    case FilterNew: return !isStarted(book) && !isFinished(book);
    default: return true;
  }
}

// Books of the open folder that pass the filter (indexes into library.books()).
std::vector<int> shownBooks() {
  std::vector<int> out;
  if (inFolderList()) return out;
  for (const int i : library.folders()[openFolder].books) {
    if (passesFilter(i)) out.push_back(i);
  }
  return out;
}
int& listTop() { return inFolderList() ? folderTop : bookTop; }

// The folder list starts with a "Continue" row for the last book read.
int continueRows() { return inFolderList() && lastBookIndex >= 0 ? 1 : 0; }
// Then a "Pick a random book" row.
int pickRows() { return inFolderList() && !library.books().empty() ? 1 : 0; }
// And "Beam books from your phone".
int beamRows() { return inFolderList() && library.cardOk() ? 1 : 0; }
int headRows() { return continueRows() + pickRows() + beamRows(); }
// Filter buttons show inside a folder.
bool listHasChips() { return !inFolderList(); }

int listCount() {
  if (inFolderList()) return headRows() + static_cast<int>(library.folders().size());
  return static_cast<int>(shownBooks().size());
}

// ------------------------------------------------------------ bookshelves

bool shelvesMode() { return !device.listLibrary && library.cardOk(); }
int shelfFirst = 0;  // first shelf on screen
int shelfSel = -1;   // button selection among the shelf targets
int gridFirst = 0;   // first book on screen inside a folder
int gridSel = -1;
// Removing books: the book whose menu is open, select mode in a folder, and
// the books waiting for "Delete?" to be answered (library indexes).
int actionBook = -1;
bool selectMode = false;
std::vector<uint8_t> checkedBooks;  // by library index
std::vector<int> pendingDelete;
std::vector<std::vector<int>> shelfBookIndex;  // library index of each cover on each shelf

// Books of a folder in shelf order: being read (furthest first), then new, then finished.
std::vector<int> shelfOrder(const inkpop::Folder& f) {
  std::vector<int> reading, fresh, done;
  for (const int i : f.books) {
    if (isFinished(i)) done.push_back(i);
    else if (isStarted(i)) reading.push_back(i);
    else fresh.push_back(i);
  }
  std::stable_sort(reading.begin(), reading.end(), [](int a, int b) { return bookPercent[a] > bookPercent[b]; });
  reading.insert(reading.end(), fresh.begin(), fresh.end());
  reading.insert(reading.end(), done.begin(), done.end());
  return reading;
}

// Title and author for a cover; keeps the strings alive until the next call.
inkpop::ShelfBook shelfBook(int i, std::vector<String>& keep) {
  const Book& b = library.books()[i];
  inkpop::BookCard card;
  String author;
  if (inkpop::loadBookCard(b.path.c_str(), &card)) author = card.author;
  else if (const inkpop::BuiltinCover* c = inkpop::builtinCoverFor(b.path.c_str())) author = inkpop::builtinCoverAuthor(c);
  keep.push_back(author);
  return inkpop::ShelfBook{b.path.c_str(), b.title.c_str(), keep.back().c_str(), isStarted(i) ? bookPercent[i] : -1,
                           isFinished(i)};
}

inkpop::ShelvesView shelvesView() {
  static char subtitle[24];
  static std::vector<String> keep;
  keep.clear();
  keep.reserve(inkpop::kShelvesPerPage * inkpop::kShelfCovers + 1);
  inkpop::ShelvesView v;
  snprintf(subtitle, sizeof(subtitle), "%u books", static_cast<unsigned>(library.books().size()));
  v.subtitle = subtitle;
  v.hasContinue = lastBookIndex >= 0;
  v.screenW = ui.width();
  v.emptyHint = library.books().empty() ? ui.hint("No books yet - tap Beam books", "No books yet - choose Beam books") : nullptr;
  shelfBookIndex.clear();
  const int folderCount = static_cast<int>(library.folders().size());
  if (shelfFirst >= folderCount) shelfFirst = 0;
  v.shelves.reserve(folderCount);
  shelfBookIndex.reserve(folderCount);
  // Only the shelves on screen get their books and cards (each card is a file
  // on the SD card; a big library has hundreds of shelves).
  for (int s = 0; s < folderCount; ++s) {
    const inkpop::Folder& f = library.folders()[s];
    inkpop::Shelf shelf{f.name.c_str(), static_cast<int>(f.books.size()), {}};
    std::vector<int> order;
    if (s >= shelfFirst && s < shelfFirst + inkpop::kShelvesPerPage) {
      order = shelfOrder(f);
      if (order.size() > static_cast<size_t>(inkpop::kShelfCovers)) order.resize(inkpop::kShelfCovers);
      for (const int i : order) shelf.books.push_back(shelfBook(i, keep));
    }
    shelfBookIndex.push_back(std::move(order));
    v.shelves.push_back(std::move(shelf));
  }
  v.firstShelf = shelfFirst;
  v.selected = shelfSel;
  return v;
}

inkpop::GridView gridView() {
  static char subtitle[24];
  static std::vector<String> keep;
  keep.clear();
  const inkpop::Folder& f = library.folders()[openFolder];
  std::vector<int> shown = shownBooks();
  keep.reserve(shown.size());
  inkpop::GridView v;
  v.title = f.name.c_str();
  snprintf(subtitle, sizeof(subtitle), f.books.size() == 1 ? "%u book" : "%u books", static_cast<unsigned>(f.books.size()));
  v.subtitle = subtitle;
  v.chips = kFilterNames;
  v.chipCount = FilterCount;
  v.chipSelected = bookFilter;
  for (const int i : shown) v.books.push_back(shelfBook(i, keep));
  static const char* const kEmpty[FilterCount] = {"This folder is empty", "No books in progress here",
                                                  "No finished books here yet", "You've started every book here"};
  v.empty = kEmpty[bookFilter];
  if (gridFirst >= static_cast<int>(v.books.size())) gridFirst = 0;
  v.first = gridFirst;
  v.selected = gridChipMode ? -1 : gridSel;
  v.chipFocus = gridChipMode ? bookFilter : -1;
  v.selectMode = selectMode;
  if (selectMode) {
    if (checkedBooks.size() != library.books().size()) checkedBooks.assign(library.books().size(), 0);
    for (const int i : shown) {
      v.checked.push_back(checkedBooks[i]);
      if (checkedBooks[i]) ++v.checkedCount;
    }
  }
  return v;
}

void drawLibrary() {
  if (shelvesMode()) {
    if (inFolderList()) {
      inkpop::drawShelves(ui, shelvesView());
    } else {
      inkpop::drawGrid(ui, gridView());
    }
    return;
  }
  std::vector<inkpop::ListRow> rows;
  inkpop::ListView view{};
  char subtitle[24];
  static std::vector<String> tags;  // keeps tag strings alive while drawing
  tags.clear();

  if (!library.cardOk()) {
    static String problem;
    problem = String("No SD card found. ") + library.cardProblem();
    view = {"Library", nullptr, false, ui.hint("Tap or press OK to try again", "Press OK to try again"), problem.c_str(), nullptr};
  } else if (inFolderList()) {
    const auto& folders = library.folders();
    tags.reserve(folders.size());
    for (const auto& f : folders) {
      tags.push_back(String(static_cast<int>(f.books.size())) + (f.books.size() == 1 ? " book" : " books"));
    }
    if (continueRows() > 0) rows.push_back({library.books()[lastBookIndex].title.c_str(), "Continue"});
    if (pickRows() > 0) rows.push_back({"Pick a random book", "Surprise me"});
    if (beamRows() > 0) rows.push_back({"Beam books from your phone", "Wi-Fi"});
    for (size_t i = 0; i < folders.size(); ++i) rows.push_back({folders[i].name.c_str(), tags[i].c_str()});
    snprintf(subtitle, sizeof(subtitle), "%u books", static_cast<unsigned>(library.books().size()));
    view = {"Library", subtitle, false, library.books().empty() ? ui.hint("No books yet - tap Beam to send some", "No books yet - choose Beam to send some") : ui.hint("Tap to open", "OK: open"), nullptr, nullptr};
  } else {
    const inkpop::Folder& f = library.folders()[openFolder];
    const std::vector<int> shown = shownBooks();
    tags.reserve(shown.size());
    for (const int i : shown) {
      // Tag: "Done", "42%", or "New" (TXT books also say so).
      String tag = isFinished(i) ? String("Done") : (isStarted(i) ? String(bookPercent[i]) + "%" : String("New"));
      if (library.books()[i].format == BookFormat::Txt) tag += "  TXT";
      tags.push_back(tag);
    }
    for (size_t k = 0; k < shown.size(); ++k) rows.push_back({library.books()[shown[k]].title.c_str(), tags[k].c_str()});
    snprintf(subtitle, sizeof(subtitle), f.books.size() == 1 ? "%u book" : "%u books",
             static_cast<unsigned>(f.books.size()));
    static const char* const kEmpty[FilterCount] = {"This folder is empty", "No books in progress here",
                                                    "No finished books here yet", "You've started every book here"};
    view = {f.name.c_str(), subtitle, hasFolderList(), hasFolderList() ? ui.hint("Home: folders   Swipe: scroll", "Back: folders   OK: open") : ui.hint("Swipe: scroll", "OK: open"),
            kEmpty[bookFilter], nullptr};
    view.chips = kFilterNames;
    view.chipCount = FilterCount;
    view.chipSelected = bookFilter;
  }
  inkpop::drawList(ui, view, rows, listSel(), listTop());
}

void showLibrary(bool full = false) {
  screen = Screen::Library;
  drawLibrary();
  ui.present(full);
}

void showNotice(const char* message, const char* detail = nullptr) {
  screen = Screen::Notice;
  notice = message;
  ui.clear();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 40), static_cast<int16_t>(w - 2 * kPad), 40},
          notice.c_str(), inkpop::FontUi, TextAlign::Center);
  int16_t y = static_cast<int16_t>(ui.height() / 2 + 10);
  if (detail != nullptr && detail[0] != '\0') {
    ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), 24}, detail, inkpop::FontSmall, TextAlign::Center);
    y = static_cast<int16_t>(y + 34);
  }
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), 24}, "Press any button to go back", inkpop::FontSmall,
          TextAlign::Center);
  ui.present();
}

void renderBook() {
  if (readingEpub) {
    epub.render(ui);
  } else {
    reader.render(ui);
  }
}

// Shown while a book or chapter is prepared: a message, and a bar when the
// share done is known.
void showBusy(const char* message, int percent) {
  ui.clear();
  const int16_t w = ui.width();
  const int16_t y = static_cast<int16_t>(ui.height() / 2 - 40);
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), 30}, message, inkpop::FontUi, TextAlign::Center);
  if (percent >= 0) {
    const Rect bar{static_cast<int16_t>(kPad + 40), static_cast<int16_t>(y + 50), static_cast<int16_t>(w - 2 * kPad - 80),
                   18};
    ui.canvas().stroke(bar, inkpop::Paint::solid(Color::Black), 2, 9);
    const int16_t filled = static_cast<int16_t>(bar.width * percent / 100);
    if (filled > 0) ui.canvas().fill(Rect{bar.x, bar.y, filled < 18 ? 18 : filled, bar.height}, inkpop::Paint::solid(Color::Black), 9);
    ui.text(Rect{kPad, static_cast<int16_t>(y + 84), static_cast<int16_t>(w - 2 * kPad), 24},
            "Only once for each text size and font", inkpop::FontSmall, TextAlign::Center);
  }
  ui.present();
}

int findBook(const char* path) {
  const auto& books = library.books();
  for (size_t i = 0; i < books.size(); ++i) {
    if (books[i].path == path) return static_cast<int>(i);
  }
  return -1;
}

// ------------------------------------------------------------------- home

const char* batteryText() {
  static char text[8];
  uint16_t pct = 0;
  if (!battery.readPercentageChecked(pct)) return nullptr;
  snprintf(text, sizeof(text), "%u%%", pct);
  return text;
}

bool hasCurrentBook() { return lastBookIndex >= 0; }

// Your "best" figure: the one chosen in the collection if it's earned,
// otherwise the best one earned so far (-1 before the first fold).
int origamiChoice() {
  Preferences prefs;
  int chosen = -1;
  if (prefs.begin("inkpop", true)) {
    chosen = prefs.getChar("oriBest", -1);
    prefs.end();
  }
  return chosen;
}
int bestOrigami(uint16_t bestStreak) {
  if (bestStreak == 0) return -1;
  const int chosen = origamiChoice();
  if (chosen >= 0 && chosen < inkpop::origamiCount() && bestStreak >= inkpop::origamiDays(chosen)) return chosen;
  return inkpop::origamiStageFor(bestStreak);
}

int origamiFocus = 0;  // buttons-only: the figure with the focus frame
void showOrigami() {
  screen = Screen::Origami;
  inkpop::GlobalStats g;
  inkpop::loadGlobalStats(&g);
  inkpop::drawOrigamiCollection(ui, g.bestStreak, bestOrigami(g.bestStreak), buttonsOnly() ? origamiFocus : -1);
  ui.present();
}
// Makes an earned figure your best (does nothing for one not earned yet).
void chooseOrigami(int stage) {
  inkpop::GlobalStats g;
  inkpop::loadGlobalStats(&g);
  if (stage < 0 || stage >= inkpop::origamiCount() || g.bestStreak < inkpop::origamiDays(stage) || g.bestStreak == 0) return;
  Preferences prefs;
  if (prefs.begin("inkpop", false)) {
    prefs.putChar("oriBest", static_cast<int8_t>(stage));
    prefs.end();
  }
}

inkpop::HomeView homeView() {
  inkpop::HomeView view{};
  view.focus = buttonsOnly() ? homeFocus : -1;
  if (hasCurrentBook()) {
    const Book& b = library.books()[lastBookIndex];
    view.bookPath = b.path.c_str();
    if (!inkpop::loadBookCard(b.path.c_str(), &view.card)) view.card.title = b.title;
    inkpop::loadBookStats(b.path.c_str(), &view.stats);
  }
  inkpop::GlobalStats g;
  if (inkpop::loadGlobalStats(&g)) {
    // The streak still counts if the last reading day was today or yesterday.
    inkpop::Date now;
    const uint32_t today = inkpop::clock::now(&now) ? inkpop::clock::dayNumber(now) + 1 : 0;
    // (It isn't over until a whole day passes without reading.)
    view.streak = today != 0 && g.lastDay + 1 >= today ? g.streak : 0;
    view.readToday = today != 0 && g.lastDay == today;
    view.bestOrigami = bestOrigami(g.bestStreak);
  }
  return view;
}

void drawHome() { inkpop::drawHome(ui, homeView()); }

void showStats() {
  screen = Screen::Stats;
  inkpop::GlobalStats g;
  inkpop::loadGlobalStats(&g);
  const inkpop::AchievementInputs in = achievementInputs();
  inkpop::drawStatsPage(ui, g, homeView(), inkpop::unlockedCount(inkpop::unlockedMask(in)), inkpop::kAchievementCount);
  ui.present();
}

// ----------------------------------------------------------- achievements

bool prefFlag(const char* key) {
  Preferences prefs;
  if (!prefs.begin("inkpop", true)) return false;
  const bool v = prefs.getBool(key, false);
  prefs.end();
  return v;
}

void setPrefFlag(const char* key) {
  Preferences prefs;
  if (!prefs.begin("inkpop", false)) return;
  prefs.putBool(key, true);
  prefs.end();
}

inkpop::AchievementInputs achievementInputs() {
  inkpop::AchievementInputs in;
  inkpop::loadGlobalStats(&in.stats);
  for (size_t i = 0; i < bookPercent.size(); ++i) {
    if (isFinished(static_cast<int>(i))) ++in.finishedBooks;
    if (isStarted(static_cast<int>(i))) ++in.startedBooks;
  }
  Preferences prefs;
  if (prefs.begin("inkpop", true)) {
    in.highlights = static_cast<int>(prefs.getUInt("hlCount", 0));
    prefs.end();
  }
  in.usedRandomPick = prefFlag("usedPick");
  in.usedBeam = prefFlag("usedBeam");
  return in;
}

void showAchievements() {
  screen = Screen::Achievements;
  inkpop::drawAchievementsPage(ui, achievementInputs(), achievementsPage);
  ui.present(true);
}

// Shows newly unlocked achievements once. Returns true if it showed some
// (the Fold screen then waits for a button).
bool celebrateAchievements() {
  const inkpop::AchievementInputs in = achievementInputs();
  const uint32_t mask = inkpop::unlockedMask(in);
  Preferences prefs;
  if (!prefs.begin("inkpop", false)) return false;
  const uint32_t seen = prefs.getUInt("achv", 0);
  if ((mask | seen) != seen) prefs.putUInt("achv", mask | seen);
  prefs.end();
  const uint32_t fresh = mask & ~seen;
  if (fresh == 0) return false;
  inkpop::drawUnlocked(ui, in, fresh);
  ui.present(true);
  screen = Screen::Fold;
  return true;
}

// Plays the fold animation once when the streak reaches a new origami shape.
// Returns true if it played (the Fold screen then waits for a button).
bool celebrateFold() {
  const uint16_t streak = homeView().streak;
  const int stage = inkpop::origamiStageFor(streak);
  Preferences prefs;
  if (!prefs.begin("inkpop", false)) return false;
  const int shown = prefs.getUChar("oriStage", 0);
  if (stage != shown) prefs.putUChar("oriStage", static_cast<uint8_t>(stage));
  prefs.end();
  // Only a finished figure (Paper hat and up) gets the celebration; the
  // folds in between show on the home screen as the figure takes shape.
  if (stage <= shown || stage < 2) return false;  // same shape, broken streak, or just the first fold
  inkpop::playFoldAnimation(ui, shown, stage, streak);
  screen = Screen::Fold;
  return true;
}

void showHome(bool full = false) {
  if (celebrateFold() || celebrateAchievements()) return;
  screen = Screen::Home;
  drawHome();
  ui.present(full);
}

// Books are read upright or sideways (Text tab); everything else is upright.
void applyOrientation(bool landscape) {
  if (ui.landscape() == landscape) return;
  ui.setLandscape(landscape);
  inkpop::EpubReader::setPageSize(ui.width(), ui.height());
}

void openBook(const Book& b) {
  // TXT books are read by the same engine as EPUBs (one chapter, no cover),
  // so they have the same settings, menu, bookmarks, highlights and search.
  const bool isEpub = b.format == BookFormat::Epub;
  readingEpub = true;
  inkpop::ReadingPosition saved;
  bool resume = inkpop::loadPosition(b.path.c_str(), &saved);
  if (resume && !isEpub && saved.b == 0 && saved.a != inkpop::EpubReader::kCoverPosition) {
    // Saved by the old TXT reader (1.1 and before): a byte offset in .a.
    // Characters are close to bytes for most text, so it lands near there.
    saved.b = saved.a;
    saved.a = 0;
  }
  inkpop::CrossInkPosition old;
  // InkPop's own position only counts if you've actually started reading here;
  // a position still on the cover or the opening page lets CrossInk's win.
  const bool barelyStarted = resume && isEpub &&
                             (saved.a == inkpop::EpubReader::kCoverPosition || (saved.a <= 1 && saved.b < 200));
  if ((!resume || barelyStarted) && isEpub && inkpop::importCrossInkPosition(b.path.c_str(), &old) &&
      (!resume || saved.a == inkpop::EpubReader::kCoverPosition || old.spine > saved.a)) {
    // First time in InkPop: continue where CrossInk left off (same chapter,
    // same share of the chapter; page layouts differ between the two).
    saved.a = old.spine;
    const uint32_t frac = old.pageCount > 0 ? (old.page * 65536u) / old.pageCount : 0;
    saved.b = inkpop::EpubReader::kFractionFlag | (frac > 0xFFFF ? 0xFFFF : frac);
    resume = true;
  }
  const inkpop::ReadingPosition* start = resume ? &saved : nullptr;
  applyOrientation(settings.landscape);
  const bool ok = readingEpub ? epub.open(b.path.c_str(), b.title, showBusy, start)
                              : reader.open(b.path.c_str(), b.title, start);
  if (!ok) {
    // Say why, with the free memory: it tells a tester's photo what went wrong.
    static char why[96];
    if (readingEpub) {
      snprintf(why, sizeof(why), "Reason: %s (free memory %u KB)", epub.error(),
               static_cast<unsigned>(ESP.getFreeHeap() / 1024));
      showNotice(isEpub ? "Couldn't open this EPUB" : "Couldn't open this book", why);
    } else {
      showNotice("Couldn't open this book");
    }
    return;
  }
  currentBook = b.path;
  hlStep = 0;
  epub.setSelection(-1, -1);
  highlights = readingEpub ? inkpop::loadHighlights(b.path.c_str()) : std::vector<inkpop::Highlight>();
  epub.setHighlights(&highlights);
  lastBookIndex = findBook(b.path.c_str());
  pageTurns = 0;
  tracker.start(b.path.c_str());
  inkpop::saveLastBook(b.path.c_str(), true);
  // The first time a book opens, keep a small copy of its cover for the home
  // screen (TXT books get a plain title cover drawn on the fly instead).
  if (readingEpub && !inkpop::hasThumb(b.path.c_str())) epub.makeThumb(ui);
  saveReadingPosition();
  screen = Screen::Reader;
  renderBook();
  ui.present(true);
}

// --------------------------------------------------------------- settings

void applyDeviceSettings() {
  ui.setFullRefreshEvery(device.fullRefreshEvery());
  inkpop::Ui::setReaderStatusBar(device.statusBar);
  inkpop::clock::set24Hour(device.clock24);
}

void drawSettings() {
  inkpop::Date d;
  inkpop::SettingsInfo info{INKPOP_VERSION, static_cast<int>(library.books().size()),
                            inkpop::clock::now(&d) ? "clock is set" : "clock not set yet"};
  inkpop::drawSettingsScreen(ui, device, info, settingsRow);
}

void showSettings() {
  if (screen != Screen::Settings) settingsFrom = screen == Screen::Reader ? Screen::Reader : Screen::Home;
  screen = Screen::Settings;
  drawSettings();
  ui.present(true);
}

void changeSetting(int row, int option, int delta) {
  if (option >= 0) inkpop::applySetting(device, row, option);
  else inkpop::stepSetting(device, row, delta);
  device.save();
  applyDeviceSettings();
  settingsRow = row;
  if (row == 7 && device.dark != darkMode) {
    setDarkMode(device.dark);  // the whole screen flips: full refresh
    drawSettings();
    ui.present(true);
    return;
  }
  drawSettings();
  ui.present();
}

// ------------------------------------------------------------------- beam

unsigned long beamDrawnAt = 0;
uint32_t beamDrawnVersion = 0;

// Redraws Beam's status line, at most about once a second (also called from
// inside a file transfer).
void beamChanged() {
  if (screen != Screen::Beam) return;
  if (millis() - beamDrawnAt < 1000 && inkpop::beam::status().current.length() > 0) return;
  beamDrawnAt = millis();
  beamDrawnVersion = inkpop::beam::status().version;
  inkpop::drawBeamStatus(ui);
  ui.present();
}

void showBeam() {
  // Folders books can go to: the top of the card, every book folder, and "Pushed Books".
  std::vector<String> folders;
  folders.push_back("");
  auto add = [&](const String& f) {
    for (const String& x : folders) {
      if (x.equalsIgnoreCase(f)) return;
    }
    folders.push_back(f);
  };
  add("Pushed Books");
  for (const Book& b : library.books()) {
    if (b.folder.length() > 0) add(b.folder);
  }
  screen = Screen::Beam;
  ui.clear();
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 20), static_cast<int16_t>(ui.width() - 2 * kPad), 30},
          "Starting Wi-Fi...", inkpop::FontUi, TextAlign::Center);
  ui.present();
  inkpop::beam::setOnChange(beamChanged);
#if INKPOP_LITE
  epub.release();  // X3: Wi-Fi needs the book engine's memory while Beam is on
#endif
  const bool ok = inkpop::beam::start(folders);
  if (ok) setPrefFlag("usedBeam");
  inkpop::drawBeamScreen(ui, ok);
  beamDrawnVersion = inkpop::beam::status().version;
  ui.present(true);
}

// Rescans the card (after Beam added books), keeping the current book.
void rescanLibrary(bool keepFolder = false, bool engineFirst = false) {
  const String last = lastBookIndex >= 0 ? library.books()[lastBookIndex].path : String("");
  const String folder = keepFolder && openFolder >= 0 ? library.folders()[openFolder].name : String("");
#if INKPOP_LITE
  if (engineFirst) {
    // X3 after Wi-Fi: the book engine takes its big blocks back before the
    // book list is loaded again, or they might not fit any more.
    library.unload();
    epub.begin();
  }
#endif
  (void)engineFirst;
  library.scan();
  loadBookStatus();
  lastBookIndex = last.length() > 0 ? findBook(last.c_str()) : -1;
  openFolder = -1;
  for (size_t i = 0; folder.length() > 0 && i < library.folders().size(); ++i) {
    if (library.folders()[i].name == folder) openFolder = static_cast<int>(i);
  }
  folderSel = folderTop = bookSel = bookTop = 0;
  gridFirst = 0;
  gridSel = -1;
  checkedBooks.clear();
}

// ------------------------------------------------------------ remove books

const char* const kActionsStarted[3] = {"Remove from Reading", "Delete book", "Cancel"};
const char* const kActionsNew[2] = {"Delete book", "Cancel"};

bool actionBookStarted() { return isStarted(actionBook) || isFinished(actionBook); }

void showBookActions(int book) {
  actionBook = book;
  screen = Screen::BookActions;
  drawLibrary();
  const bool started = actionBookStarted();
  inkpop::drawSheet(ui, library.books()[book].title.c_str(),
                    started ? "Opened by mistake? Remove from Reading puts it back to New." : nullptr,
                    started ? kActionsStarted : kActionsNew, started ? 3 : 2, -1);
  ui.present();
}

void showConfirmDelete() {
  screen = Screen::ConfirmDelete;
  drawLibrary();
  char title[64];
  if (pendingDelete.size() == 1) {
    snprintf(title, sizeof(title), "Delete \"%s\"?", library.books()[pendingDelete[0]].title.c_str());
  } else {
    snprintf(title, sizeof(title), "Delete %u books?", static_cast<unsigned>(pendingDelete.size()));
  }
  static const char* const kButtons[2] = {"Delete", "Cancel"};
  inkpop::drawSheet(ui, title, "This removes them from the SD card. It can't be undone.", kButtons, 2, 0);
  ui.present();
}

void resetActionBook() {
  inkpop::resetBookProgress(library.books()[actionBook].path.c_str());
  if (actionBook == lastBookIndex) {
    inkpop::clearLastBook();
    lastBookIndex = -1;
  }
  bookPercent[actionBook] = -1;
  bookDone[actionBook] = 0;
  showLibrary();
}

void deletePending() {
  ui.clear();
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 20), static_cast<int16_t>(ui.width() - 2 * kPad), 30},
          "Deleting...", inkpop::FontUi, TextAlign::Center);
  ui.present();
  int deleted = 0;
  for (const int i : pendingDelete) {
    const String path = library.books()[i].path;
    if (i == lastBookIndex) {
      inkpop::clearLastBook();
      lastBookIndex = -1;
    }
    if (inkpop::deleteBookFiles(path.c_str())) ++deleted;
  }
  pendingDelete.clear();
  selectMode = false;
  rescanLibrary(true);
  showLibrary(true);
}

void closeBeam() {
  const int received = inkpop::beam::status().received;
  inkpop::beam::stop();
#if INKPOP_LITE
  rescanLibrary(false, true);  // the book engine's memory was lent to Wi-Fi
#else
  if (received > 0) rescanLibrary();
#endif
  showLibrary(true);
}

// ------------------------------------------------------------ random pick

// Chooses a random book, preferring ones you haven't finished and not the
// one already shown (or the one you're reading).
void choosePick() {
  const int n = static_cast<int>(library.books().size());
  if (n == 0) return;
  std::vector<int> pool;
  for (int i = 0; i < n; ++i) {
    if (!isFinished(i) && i != pickIndex && i != lastBookIndex) pool.push_back(i);
  }
  if (pool.empty()) {
    for (int i = 0; i < n; ++i) {
      if (i != pickIndex) pool.push_back(i);
    }
  }
  if (pool.empty()) pool.push_back(0);
  pickIndex = pool[esp_random() % pool.size()];
}

void drawPick() {
  const Book& b = library.books()[pickIndex];
  inkpop::BookCard card;
  const bool hasCard = inkpop::loadBookCard(b.path.c_str(), &card);
  const inkpop::BuiltinCover* builtin = inkpop::builtinCoverFor(b.path.c_str());
  String author = hasCard ? card.author : String(builtin != nullptr ? inkpop::builtinCoverAuthor(builtin) : "");
  inkpop::PickView v{b.path.c_str(), b.title.c_str(), author.c_str(), b.folder.c_str(),
                     isStarted(pickIndex) ? bookPercent[pickIndex] : -1};
  inkpop::drawPickScreen(ui, v);
}

void showPick(bool another) {
  if (another || pickIndex < 0 || pickIndex >= static_cast<int>(library.books().size())) choosePick();
  if (pickIndex < 0) return;
  screen = Screen::Pick;
  drawPick();
  ui.present(true);
}

// What a shelf target does when chosen.
void openShelfTarget(const inkpop::ShelfHit& hit) {
  switch (hit.kind) {
    case inkpop::ShelfHitKind::Continue:
      if (lastBookIndex >= 0) openBook(library.books()[lastBookIndex]);
      break;
    case inkpop::ShelfHitKind::Pick: showPick(true); break;
    case inkpop::ShelfHitKind::Beam: showBeam(); break;
    case inkpop::ShelfHitKind::Book:
      if (hit.shelf >= 0 && hit.shelf < static_cast<int>(shelfBookIndex.size()) && hit.book >= 0 &&
          hit.book < static_cast<int>(shelfBookIndex[hit.shelf].size())) {
        openBook(library.books()[shelfBookIndex[hit.shelf][hit.book]]);
      }
      break;
    case inkpop::ShelfHitKind::All:
      openFolder = hit.shelf;
      gridFirst = 0;
      gridSel = -1;
      showLibrary();
      break;
    default: break;
  }
}

// Library input while it shows bookshelves. Returns after handling.
void shelvesInput(bool left, bool right, bool power, bool home, bool tapped, const freeink::ui::Point& tap, bool swipeUp,
                  bool swipeDown) {
  // Nothing pressed: nothing to do. (This runs on every pass of the main
  // loop; building the shelves reads book cards from the SD card, which on
  // the X3 is slow enough that quick button presses were missed.)
  const bool sideKey = buttonsOnly() && (input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_DOWN));
  if (!(left || right || power || home || tapped || swipeUp || swipeDown || sideKey)) return;
  if (inFolderList()) {
    inkpop::ShelvesView v = shelvesView();
    const std::vector<inkpop::ShelfHit> targets = inkpop::shelfTargets(v);
    const int shelves = static_cast<int>(v.shelves.size());
    if (home) {
      showHome();
    } else if (tapped) {
      const inkpop::ShelfHit hit = inkpop::shelvesHit(ui, v, tap.x, tap.y);
      if (hit.kind != inkpop::ShelfHitKind::None) openShelfTarget(hit);
    }
    // Buttons-only readers: the side keys turn shelf pages, left/right move
    // the focus (and carry on to the next or previous page at the ends).
    bool pageNext = false, pagePrev = false;
    if (buttonsOnly()) {
      pageNext = input.wasPressed(InputManager::BTN_DOWN);
      pagePrev = input.wasPressed(InputManager::BTN_UP);
      if (device.swapButtons) std::swap(pageNext, pagePrev);
      if (pageNext || pagePrev) left = right = false;
    }
    const int n = static_cast<int>(targets.size());
    if (home || tapped) {
    } else if (buttonsOnly() && right && shelfSel == n - 1 && shelfFirst + inkpop::kShelvesPerPage < shelves) {
      swipeUp = true;
    } else if (buttonsOnly() && left && shelfSel == 0 && shelfFirst > 0) {
      swipeDown = true;
    } else if ((left || right) && !targets.empty()) {
      shelfSel = shelfSel < 0 ? (right ? 0 : n - 1) : (shelfSel + (right ? 1 : -1) + n) % n;
      showLibrary();
      return;
    } else if (power && !targets.empty()) {
      openShelfTarget(targets[shelfSel < 0 ? 0 : shelfSel]);
      return;
    }
    if (pageNext) swipeUp = true;
    if (pagePrev) swipeDown = true;
    if (home || tapped) {
    } else if (swipeUp && shelfFirst + inkpop::kShelvesPerPage < shelves) {
      shelfFirst += inkpop::kShelvesPerPage;
      shelfSel = -1;
      showLibrary();
    } else if (swipeDown && shelfFirst > 0) {
      shelfFirst = shelfFirst > inkpop::kShelvesPerPage ? shelfFirst - inkpop::kShelvesPerPage : 0;
      shelfSel = -1;
      showLibrary();
    }
    return;
  }
  // Inside a folder: the grid of covers.
  const std::vector<int> shown = shownBooks();
  const int n = static_cast<int>(shown.size());
  if (home || (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW)) {
    openFolder = -1;
    showLibrary();
  } else if (tapped && inkpop::chipAt(ui, FilterCount, tap.x, tap.y) >= 0) {
    bookFilter = inkpop::chipAt(ui, FilterCount, tap.x, tap.y);
    gridFirst = 0;
    gridSel = -1;
    showLibrary();
  } else if (tapped) {
    const int i = inkpop::gridHit(ui, gridView(), tap.x, tap.y);
    if (i >= 0 && i < n) openBook(library.books()[shown[i]]);
  } else if ((left || right) && n > 0) {
    gridSel = gridSel < 0 ? gridFirst : (gridSel + (right ? 1 : -1) + n) % n;
    gridFirst = gridSel / inkpop::kGridPerPage * inkpop::kGridPerPage;
    showLibrary();
  } else if (power && n > 0) {
    openBook(library.books()[shown[gridSel < 0 ? gridFirst : gridSel]]);
  } else if (swipeUp && gridFirst + inkpop::kGridPerPage < n) {
    gridFirst += inkpop::kGridPerPage;
    gridSel = -1;
    showLibrary();
  } else if (swipeDown && gridFirst > 0) {
    gridFirst -= inkpop::kGridPerPage;
    gridSel = -1;
    showLibrary();
  }
}

// Opens the selected folder or book.
void openSelected() {
  const int n = listCount();
  if (n == 0 || listSel() < 0 || listSel() >= n) return;
  if (inFolderList()) {
    if (folderSel < continueRows()) {  // the "Continue" row
      openBook(library.books()[lastBookIndex]);
      return;
    }
    if (folderSel < continueRows() + pickRows()) {  // "Pick a random book"
      showPick(true);
      return;
    }
    if (folderSel < headRows()) {  // "Beam books"
      showBeam();
      return;
    }
    openFolder = folderSel - headRows();
    bookSel = 0;
    bookTop = 0;
    showLibrary();
  } else {
    openBook(library.books()[shownBooks()[bookSel]]);
  }
}

void backToFolders() {
  if (!hasFolderList() || inFolderList()) return;
  openFolder = -1;
  showLibrary();
}

void moveSelection(int delta) {
  const int n = listCount();
  if (n == 0) return;
  listSel() = (listSel() + delta + n) % n;
  showLibrary();
}

// Scrolls one screen up or down, moving the selection along.
void scrollPage(int direction) {
  const int n = listCount();
  const int perPage = inkpop::libraryRowsPerPage(ui, listHasChips());
  if (n <= perPage) return;
  int top = listTop() + direction * perPage;
  if (top > n - perPage) top = n - perPage;
  if (top < 0) top = 0;
  if (top == listTop()) return;
  listTop() = top;
  listSel() = top;
  showLibrary();
}

// ------------------------------------------------------------------ light

// Draws the current screen into the framebuffer without refreshing the panel.
void drawScreenUnderShade() {
  if (screen == Screen::Reader) {
    renderBook();
  } else if (screen == Screen::Home) {
    drawHome();
  } else if (screen == Screen::Pick) {
    drawPick();
  } else if (screen == Screen::Settings) {
    drawSettings();
  } else {
    drawLibrary();
  }
}

bool shadeShowsBook() { return screen == Screen::Reader && (epub.isOpen() || reader.isOpen()); }

// `under`: also redraw the screen below the shade (not needed while a bar is
// dragged: the shade covers its own area, so only it is drawn again).
void showShade(bool under = true, bool async = false) {
  shadeOpen = true;
  if (under) drawScreenUnderShade();
  inkpop::ShadeInfo info;
  info.reading = shadeShowsBook();
  info.dark = darkMode;
  char pageLine[80];
  String title;
  if (info.reading) {
    if (readingEpub) {
      title = epub.title();
      info.chapter = epub.chapterTitle();
      if (epub.onCover()) {
        snprintf(pageLine, sizeof(pageLine), "Cover");
      } else {
        snprintf(pageLine, sizeof(pageLine), "Page %u of %u in this chapter  \xC2\xB7  book %d%%",
                 static_cast<unsigned>(epub.chapterPage() + 1), static_cast<unsigned>(epub.chapterPages()),
                 epub.percent());
      }
    } else {
      title = lastBookIndex >= 0 ? library.books()[lastBookIndex].title : String("");
      snprintf(pageLine, sizeof(pageLine), "%d%% read", reader.percent());
    }
    info.title = title.c_str();
    info.pageLine = pageLine;
  }
  inkpop::drawLightShade(ui, light, info);
  if (async) {
    ui.presentAsync();
  } else {
    ui.present();
  }
}

void setDarkMode(bool on) {
  darkMode = on;
  device.dark = on;
  display.setInverted(on);
  Preferences prefs;
  if (prefs.begin("inkpop", false)) {
    prefs.putBool("dark", on);
    prefs.end();
  }
}

void showMenu() {
  menuOpen = true;
  drawScreenUnderShade();
  inkpop::drawReaderMenu(ui, menu);
  ui.present();
}

void openMenu() {
  menu.draft = settings;
  menu.gotoPercent = epub.percent();
  menuGotoStart = menu.gotoPercent;
  menu.autoTurn = autoTurn;
  menu.chapter = epub.chapterTitle();
  menu.chapterCount = epub.tocCount();
  marks = inkpop::loadBookmarks(currentBook.c_str());
  menu.marks = &marks;
  menu.finished = isFinished(lastBookIndex);
  menu.highlightCount = static_cast<int>(highlights.size());
  menu.showFocus = buttonsOnly();
  menu.focus = 0;
  showMenu();
}

// Closes the menu. Applies changed look settings by re-preparing the book at
// the same sentence. Returns false if the book couldn't be reopened.
bool closeMenu(bool redraw = true) {
  menuOpen = false;
  menuDrag = inkpop::MenuHit::None;
  if (menu.draft != settings) {
    settings = menu.draft;
    settings.save();
    epub.setSettings(settings);
    if (screen == Screen::Reader && readingEpub && epub.isOpen() && lastBookIndex >= 0) {
      const inkpop::ReadingPosition pos = epub.position();
      const Book& b = library.books()[lastBookIndex];
      epub.close();
      applyOrientation(settings.landscape);  // turning the screen lays the book out again
      if (!epub.open(b.path.c_str(), b.title, showBusy, &pos)) {
        showNotice("Couldn't reopen the book");
        return false;
      }
    }
  }
  if (redraw) {
    drawScreenUnderShade();
    ui.present(true);
  }
  return true;
}

// Applies a tap or drag on the menu's controls to the menu state.
void applyMenuHit(const inkpop::MenuTap& t) {
  using inkpop::MenuHit;
  auto v = static_cast<uint8_t>(t.value);
  switch (t.hit) {
    case MenuHit::Tab: menu.tab = static_cast<inkpop::MenuTab>(t.index); break;
    case MenuHit::TextSize: menu.draft.textSize = v; break;
    case MenuHit::LineSpacing: menu.draft.lineSpacing = v; break;
    case MenuHit::Margins: menu.draft.margins = v; break;
    case MenuHit::ParagraphSpacing: menu.draft.paragraphSpacing = v; break;
    case MenuHit::GotoPercent: menu.gotoPercent = t.value; break;
    case MenuHit::Serif: menu.draft.sans = false; break;
    case MenuHit::Sans: menu.draft.sans = true; break;
    case MenuHit::Justify: menu.draft.justify = true; break;
    case MenuHit::Left: menu.draft.justify = false; break;
    case MenuHit::Portrait: menu.draft.landscape = false; break;
    case MenuHit::Landscape: menu.draft.landscape = true; break;
    case MenuHit::ResetLayout: menu.draft.resetLayout(); break;
    case MenuHit::AutoTurn:
      menu.autoTurn = t.index;
      autoTurn = t.index;
      lastAutoTurn = millis();
      break;
    default: break;
  }
}

// Shows the book page after a jump (Go to, chapter, bookmark).
// ------------------------------------------------------------- search

void showPageAfterJump(bool ok);
String searchQuery;
std::vector<inkpop::EpubReader::SearchHit> searchHits;
bool searchTyping = true;
bool searchDone = false;  // a search has run
int searchKey = 0;        // buttons-only: key with the focus
int searchFirst = 0;      // first match on screen
int searchSel = -1;       // buttons-only: match with the focus

void showSearch() {
  screen = Screen::Search;
  inkpop::SearchView v{searchQuery.c_str(), searchTyping, buttonsOnly() ? searchKey : -1, &searchHits, searchFirst,
                       buttonsOnly() ? searchSel : -1, searchDone};
  inkpop::drawSearch(ui, v);
  ui.present();
}

void openSearch() {
  searchTyping = true;
  searchKey = 0;
  showSearch();
}

void leaveSearch() {
  screen = Screen::Reader;
  renderBook();
  ui.present(true);
}

void searchProgress(int percent) { showBusy("Searching...", percent); }

void runSearch() {
  String q = searchQuery;
  q.trim();
  if (q.length() == 0) return;
  searchHits = epub.search(q.c_str(), inkpop::kSearchMax, searchProgress);
  searchTyping = false;
  searchDone = true;
  searchFirst = 0;
  searchSel = searchHits.empty() ? -1 : 0;
  showSearch();
}

void openSearchHit(int i) {
  if (i < 0 || i >= static_cast<int>(searchHits.size())) return;
  showPageAfterJump(epub.jumpTo(searchHits[i].pos));
}

// A key on the on-screen keyboard.
void searchKeyPressed(char k) {
  if (k == inkpop::kKeyCancel) {
    leaveSearch();
    return;
  }
  if (k == inkpop::kKeyDone) {
    runSearch();
    return;
  }
  if (k == inkpop::kKeyBackspace) {
    if (searchQuery.length() > 0) searchQuery.remove(searchQuery.length() - 1);
  } else if (searchQuery.length() < 40) {
    searchQuery += k;
  }
  showSearch();
}

void showPageAfterJump(bool ok) {
  screen = Screen::Reader;
  if (!ok) Serial.println("[inkpop] jump failed");
  saveReadingPosition();
  renderBook();
  ui.present(true);
}

// ------------------------------------------------------------- chapters

// ------------------------------------------------------------- highlights

// The bar at the bottom while picking words: a message and buttons.
constexpr int16_t kHlBarH = 76;
Rect hlButton(int i) {  // 0 = Cancel, 1 = Save
  return Rect{static_cast<int16_t>(i == 0 ? kPad : ui.width() - kPad - 130), static_cast<int16_t>(ui.height() - kHlBarH + 16),
              130, 46};
}

void showHighlighting() {
  if (buttonsOnly()) {
    // A word cursor: the start word alone, then the start up to the cursor.
    epub.setSelection(hlStep == 1 ? hlCursor : hlFirst, hlStep == 1 ? hlCursor : (hlStep == 2 ? hlCursor : hlLast));
  } else {
    epub.setSelection(hlFirst, hlStep == 3 ? hlLast : (hlStep == 2 ? hlFirst : -1));
  }
  renderBook();
  const int16_t w = ui.width();
  const int16_t y = static_cast<int16_t>(ui.height() - kHlBarH);
  ui.fill(Rect{0, y, w, kHlBarH}, Color::White);
  ui.fill(Rect{0, y, w, 3}, Color::Black);
  const char* msg = hlStep == 1 ? "Tap the first word" : (hlStep == 2 ? "Now tap the last word" : "Save this highlight?");
  if (buttonsOnly()) {
    msg = hlStep == 1 ? "Move to the first word, OK" : (hlStep == 2 ? "Move to the last word, OK" : "OK: save   Back: cancel");
  }
  if (hlLookup) msg = buttonsOnly() ? "Move to a word, OK to look it up" : "Tap a word to look it up";
  const int16_t lh = ui.lineHeight(inkpop::FontUi);
  ui.text(Rect{static_cast<int16_t>(kPad + 140), static_cast<int16_t>(y + (kHlBarH - lh) / 2 + 2),
               static_cast<int16_t>(w - 2 * kPad - 280), lh},
          msg, inkpop::FontUi, TextAlign::Center);
  for (int i = 0; i < (hlStep == 3 ? 2 : 1); ++i) {
    const Rect r = hlButton(i);
    if (i == 1) ui.canvas().fill(r, inkpop::Paint::solid(Color::Black), 23);
    else ui.canvas().stroke(r, inkpop::Paint::solid(Color::Black), 2, 23);
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, i == 0 ? "Cancel" : "Save",
            inkpop::FontUi, TextAlign::Center, i == 1);
  }
  ui.present();
}

// ---------------------------------------------------------- dictionary

bool defOpen = false;   // the meaning panel is over the page
int defWordIndex = -1;
int defFocus = 1;       // buttons-only: 0 Highlight, 1 Close
String defShown;
inkpop::Definition def;
inkpop::LookupResult defResult = inkpop::LookupResult::NotFound;

void drawDefinitionPanel() {
  renderBook();
  inkpop::drawDefinition(ui, defShown.c_str(), defResult, def, buttonsOnly() ? defFocus : -1);
  ui.present();
}

void showDefinition(int word) {
  if (word < 0) return;
  defWordIndex = word;
  defShown = epub.wordsText(word, word);
  defResult = inkpop::lookUp(defShown.c_str(), &def);
  defOpen = true;
  defFocus = 1;
  epub.setSelection(word, word);  // the word stays marked under the panel
  drawDefinitionPanel();
}

void closeDefinition() {
  defOpen = false;
  epub.setSelection(-1, -1);
  renderBook();
  ui.present();
}

void startHighlighting(int firstWord);
// The panel's buttons: 0 starts a highlight at the word, 1 closes.
void definitionAction(int choice) {
  if (choice == 0) {
    defOpen = false;
    startHighlighting(defWordIndex);
  } else if (choice == 1) {
    closeDefinition();
  }
}

void startHighlighting(int firstWord) {
  if (!readingEpub || epub.onCover()) return;
  hlFirst = firstWord;
  hlLast = -1;
  hlStep = firstWord >= 0 ? 2 : 1;
  hlCursor = firstWord >= 0 ? firstWord : 0;
  showHighlighting();
}

void stopHighlighting() {
  hlStep = 0;
  hlLookup = false;
  epub.setSelection(-1, -1);
  renderBook();
  ui.present(true);
}

void saveHighlight() {
  inkpop::Highlight h;
  h.pos = epub.position();
  h.percent = epub.percent();
  h.text = epub.wordsText(hlFirst, hlLast);
  if (h.text.length() > 0) {
    if (highlights.size() >= inkpop::kMaxHighlights) highlights.erase(highlights.begin());
    highlights.push_back(h);
    inkpop::saveHighlights(currentBook.c_str(), highlights);
    Preferences prefs;
    if (prefs.begin("inkpop", false)) {
      prefs.putUInt("hlCount", prefs.getUInt("hlCount", 0) + 1);  // for the Highlighter achievement
      prefs.end();
    }
  }
  stopHighlighting();
}

// Handles input while picking words. Returns true when it used the input.
bool highlightInput(bool tapped, const freeink::ui::Point& tap, bool anyButton) {
  if (hlStep == 0) return false;
  if (anyButton) {
    stopHighlighting();
    return true;
  }
  if (!tapped) return true;
  auto hitButton = [&](int i) {
    const Rect r = hlButton(i);
    return tap.x >= r.x && tap.x < r.x + r.width && tap.y >= r.y - 10 && tap.y < r.y + r.height + 10;
  };
  if (hitButton(0)) {
    stopHighlighting();
  } else if (hlStep == 3 && hitButton(1)) {
    saveHighlight();
  } else if (tap.y < ui.height() - kHlBarH) {
    const int word = epub.wordAt(tap.x, tap.y);
    if (word < 0) return true;
    if (hlStep == 1 && hlLookup) {
      hlStep = 0;
      hlLookup = false;
      showDefinition(word);
      return true;
    }
    if (hlStep == 1) {
      hlFirst = word;
      hlStep = 2;
    } else {
      hlLast = word;
      if (hlLast < hlFirst) std::swap(hlFirst, hlLast);
      hlStep = 3;
    }
    showHighlighting();
  }
  return true;
}

void showHighlightList() {
  screen = Screen::HighlightList;
  static std::vector<String> labels, tags;
  labels.clear();
  tags.clear();
  std::vector<inkpop::ListRow> rows;
  const int n = static_cast<int>(highlights.size());
  labels.reserve(n);
  tags.reserve(n);
  for (int i = n - 1; i >= 0; --i) {  // newest first
    String l = "\xE2\x80\x9C";
    l += highlights[i].text.length() > 60 ? highlights[i].text.substring(0, 58) + "..." : highlights[i].text;
    l += "\xE2\x80\x9D";
    labels.push_back(l);
    tags.push_back(String(highlights[i].percent) + "%   x");
  }
  for (int i = 0; i < n; ++i) rows.push_back({labels[i].c_str(), tags[i].c_str()});
  inkpop::ListView view{"Highlights", nullptr, true, ui.hint("Tap to go there   x: delete", "OK: go there   Back: book"), "No highlights yet. Open the menu and tap Highlight text, or hold a word.", nullptr};
  if (hlSel >= n) hlSel = n > 0 ? n - 1 : 0;
  inkpop::drawList(ui, view, rows, hlSel, hlTop);
  ui.present();
}

void showChapters() {
  screen = Screen::Chapters;
  static std::vector<String> labels;
  labels.clear();
  std::vector<inkpop::ListRow> rows;
  const size_t n = epub.tocCount();
  labels.reserve(n);
  rows.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    String l;
    for (uint8_t d = 0; d < epub.tocDepth(i) && d < 3; ++d) l += "    ";  // indent sub-chapters
    l += epub.tocTitle(i);
    labels.push_back(l);
  }
  for (size_t i = 0; i < n; ++i) rows.push_back({labels[i].c_str(), nullptr});
  inkpop::ListView view{"Chapters", nullptr, true, ui.hint("Tap a chapter   Home: back", "OK: go there   Back: book"), "This book has no chapter list", nullptr};
  inkpop::drawList(ui, view, rows, chapterSel, chapterTop);
  ui.present();
}

void closeShade() {
  shadeOpen = false;
  drawScreenUnderShade();
  ui.present();
}

// ----------------------------------------------------------------- reader

// Shown once when you turn past the last page; the next page turn back
// shows the last page again.
bool endShown = false;
void showFinished() {
  endShown = true;
  ui.clear();
  const int16_t w = ui.width();
  const int16_t y = static_cast<int16_t>(ui.height() / 2 - 90);
  ui.text(Rect{kPad, y, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(inkpop::FontTitle)}, "The End",
          inkpop::FontTitle, TextAlign::Center);
  String title = lastBookIndex >= 0 ? library.books()[lastBookIndex].title : String("");
  ui.text(Rect{kPad, static_cast<int16_t>(y + 60), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(inkpop::FontUi)},
          title.c_str(), inkpop::FontUi, TextAlign::Center);
  ui.text(Rect{kPad, static_cast<int16_t>(y + 100), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(inkpop::FontSmall)},
          "Marked as finished. Nice reading!", inkpop::FontSmall, TextAlign::Center);
  ui.text(Rect{kPad, static_cast<int16_t>(y + 170), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(inkpop::FontSmall)},
          "Turn back to keep reading   Home: library", inkpop::FontSmall, TextAlign::Center);
  ui.present(true);
}

void turnPage(bool forward) {
  if (endShown) {
    endShown = false;
    renderBook();
    ui.present(true);
    return;
  }
  bool moved;
  if (readingEpub) {
    moved = forward ? epub.nextPage() : epub.prevPage();
  } else {
    moved = forward ? reader.nextPage() : reader.prevPage();
  }
  if (!moved) {
    // Turning past the last page finishes the book.
    if (forward && !isFinished(lastBookIndex)) {
      saveReadingPosition();
      setFinished(true);
      showFinished();
    }
    return;
  }
  tracker.pageTurned();
  if (++pageTurns % kSaveEveryPages == 0) saveReadingPosition();
  renderBook();
  ui.present();
}

void closeBook() {
  applyOrientation(false);
  saveReadingPosition();
  tracker.stop();
  inkpop::saveLastBook(currentBook.c_str(), false);
  currentBook = "";
  reader.close();
  epub.close();
  showHome(true);
}

}  // namespace

void setup() {
  // Must come first: the X4 Pro's power latch (GPIO1) keeps the board on and
  // powers the touch controller.
  BoardConfig::holdPowerRails();
  light.begin();

  Serial.begin(115200);
  Serial.printf("[inkpop] InkPop %s starting\n", INKPOP_VERSION);

#if FREEINK_DEVICE_X3
  // X3: confirm the board and pick the display chip of this production run
  // (UC8253 or the newer UC8279d), then put the display in X3 mode.
  freeink::selectXteinkDevice();
  // The X3's SD card shares the display's SPI bus, and the bus keeps the pins
  // of whoever starts it first: the card (which needs the MISO line) must go
  // before the display, or it can never answer.
  library.mount();
  display.setDisplayX3();
  const bool promoted = false;
#else
  const bool promoted = freeink::applyXteinkDisplayController();
#endif
  display.begin();
  Serial.printf("[inkpop] display controller: %s%s\n",
                display.getControllerName() ? display.getControllerName() : "unknown", promoted ? " (detected)" : "");
  input.begin();
  showImage(kSplashScreen);
  // Waking from sleep starts with Power still held; let go of it first so the
  // release isn't read as "open book" on the library screen.
  freeink::PowerManager::waitForPowerButtonRelease();

  if (!ui.begin()) {
    Serial.println("[inkpop] no framebuffer");
    return;
  }
  ui.setButtonsOnly(buttonsOnly());
  inkpop::EpubReader::setPageSize(ui.width(), ui.height());  // 480x800, or 528x792 on the X3
  inkpop::clock::begin();
  {
    Preferences prefs;
    if (prefs.begin("inkpop", true)) {
      darkMode = prefs.getBool("dark", false);
      prefs.end();
    }
    display.setInverted(darkMode);
  }
  inkpop::Ui::setBatteryText(batteryText);
  settings.load();
  device.load();
  applyDeviceSettings();
  epub.setSettings(settings);
#if INKPOP_LITE
  // X3: the book engine takes its memory before the book list does, so its
  // big blocks always fit (the list is made of many small pieces).
  epub.begin();
#endif
  library.scan();
  loadBookStatus();
  // Cover thumbnails saved by older versions are made again.
  {
    Preferences prefs;
    if (prefs.begin("inkpop", false)) {
      // Version 3: thumbnails trimmed to the picture; books without a cover
      // picture get a title cover. Make every book's thumbnail again.
      // Version 4: drawn straight at thumbnail size (smoother, less grainy).
      if (prefs.getUChar("coverVer", 1) < 4) {
        for (const Book& b : library.books()) inkpop::forgetThumb(b.path.c_str());
        prefs.putUChar("coverVer", 4);
      }
      prefs.end();
    }
  }
  openFolder = -1;
  lastActivity = millis();

  // Start on the home screen with the book you were reading.
  char last[256];
  bool wasOpen = false;
  if (inkpop::loadLastBook(last, sizeof(last), &wasOpen)) lastBookIndex = findBook(last);
  showHome(true);
}

// ------------------------------------------------------------ buttons only

struct Keys {
  bool up, down, left, right, ok, back;
};

void handleMenuTap(const inkpop::MenuTap& hit);

// Moves a focus index by `delta` around `n` items.
int stepFocus(int focus, int delta, int n) { return n <= 0 ? 0 : ((focus + delta) % n + n) % n; }

// Handles the keys on readers without a touchscreen. Returns true when it
// used them; otherwise the shared button handling in loop() runs.
bool buttonsInput(const Keys& k) {
  using inkpop::MenuHit;
  if (!(k.up || k.down || k.left || k.right || k.ok || k.back)) return false;

  if (menuOpen) {
    const std::vector<inkpop::MenuItem> items = inkpop::menuItems(ui, menu);
    const int n = static_cast<int>(items.size());
    if (menu.focus >= n) menu.focus = 0;
    const inkpop::MenuItem& item = items[menu.focus];
    if (k.back) {
      closeMenu();
    } else if (k.up || k.down) {
      menu.focus = stepFocus(menu.focus, k.down ? 1 : -1, n);
      showMenu();
    } else if ((k.left || k.right) && inkpop::isMenuSlider(item.hit)) {
      applyMenuHit(inkpop::menuSliderStep(menu, item, k.right ? 1 : -1));
      showMenu();
    } else if ((k.left || k.right) && item.hit == MenuHit::Mark) {
      inkpop::MenuTap t = inkpop::menuItemTap(menu, item);
      t.hit = MenuHit::DeleteMark;  // left/right on a bookmark deletes it
      menu.focus = 0;
      handleMenuTap(t);
    } else if (k.left || k.right) {
      menu.tab = static_cast<inkpop::MenuTab>(stepFocus(static_cast<int>(menu.tab), k.right ? 1 : -1, 4));
      menu.focus = 0;
      showMenu();
    } else if (k.ok) {
      handleMenuTap(inkpop::menuItemTap(menu, item));
    }
    return true;
  }

  switch (screen) {
    case Screen::Reader:
      if (defOpen) {
        if (k.back) {
          closeDefinition();
        } else if (k.left || k.right || k.up || k.down) {
          defFocus = 1 - defFocus;
          drawDefinitionPanel();
        } else if (k.ok) {
          definitionAction(defFocus);
        }
        return true;
      }
      if (hlStep > 0) {
        const int n = epub.wordCount();
        if (k.back) {
          stopHighlighting();
        } else if (k.ok) {
          if (hlStep == 1 && hlLookup) {
            hlStep = 0;
            hlLookup = false;
            showDefinition(hlCursor);
          } else if (hlStep == 1) {
            hlFirst = hlCursor;
            hlStep = 2;
            showHighlighting();
          } else if (hlStep == 2) {
            hlLast = hlCursor;
            if (hlLast < hlFirst) std::swap(hlFirst, hlLast);
            hlStep = 3;
            showHighlighting();
          } else {
            saveHighlight();
          }
        } else if (hlStep < 3 && n > 0) {
          // Up/Down step one word, Left/Right jump eight.
          const int delta = k.up ? -1 : (k.down ? 1 : (k.left ? -8 : 8));
          hlCursor += delta;
          if (hlCursor < 0) hlCursor = 0;
          if (hlCursor >= n) hlCursor = n - 1;
          showHighlighting();
        }
        return true;
      }
      if (k.ok) {
        if (readingEpub && epub.isOpen()) openMenu();  // TXT books have no menu yet: OK does nothing
        return true;
      }
      return false;  // page turns and Back are shared

    case Screen::Home: {
      const int n = inkpop::homeFocusCount(hasCurrentBook());
      if (k.up || k.down || k.left || k.right) {
        homeFocus = stepFocus(homeFocus, (k.down || k.right) ? 1 : -1, n);
        showHome();
      } else if (k.ok) {
        const inkpop::HomeHit hit = inkpop::homeFocusHit(hasCurrentBook(), homeFocus);
        if (hit == inkpop::HomeHit::Continue) openBook(library.books()[lastBookIndex]);
        else if (hit == inkpop::HomeHit::Library) showLibrary();
        else if (hit == inkpop::HomeHit::Settings) showSettings();
        else if (hit == inkpop::HomeHit::Stats) showStats();
      } else {
        return false;
      }
      return true;
    }

    case Screen::Settings:
      if (k.up || k.down) {
        settingsRow = stepFocus(settingsRow, k.down ? 1 : -1, inkpop::kSettingsRows);
        drawSettings();
        ui.present();
      } else if (k.left || k.right) {
        changeSetting(settingsRow, -1, k.right ? 1 : -1);
      } else if (k.ok) {
        settingsRow = stepFocus(settingsRow, 1, inkpop::kSettingsRows);
        drawSettings();
        ui.present();
      } else {
        return false;
      }
      return true;

    case Screen::Library:
      if (!shelvesMode() || inFolderList()) return false;  // shelves and the list use the shared keys
      {
        // The cover grid: Left/Right one book, Up/Down a row; Up from the top
        // row reaches the filter buttons.
        const int n = static_cast<int>(shownBooks().size());
        if (gridChipMode) {
          if (k.left || k.right) {
            bookFilter = stepFocus(bookFilter, k.right ? 1 : -1, FilterCount);
            gridFirst = 0;
            gridSel = -1;
            showLibrary();
          } else if (k.down || k.ok) {
            gridChipMode = false;
            gridSel = n > 0 ? 0 : -1;
            showLibrary();
          } else if (k.back) {
            gridChipMode = false;
            openFolder = -1;
            showLibrary();
          }
          return true;
        }
        if (k.up && (gridSel < 0 || gridSel < 4)) {
          gridChipMode = true;
          showLibrary();
          return true;
        }
        if ((k.up || k.down) && n > 0) {
          int sel = (gridSel < 0 ? 0 : gridSel) + (k.down ? 4 : -4);
          if (sel >= n) sel = n - 1;
          if (sel < 0) sel = 0;
          gridSel = sel;
          gridFirst = gridSel / inkpop::kGridPerPage * inkpop::kGridPerPage;
          showLibrary();
          return true;
        }
        if (k.ok && n > 0) {
          openBook(library.books()[shownBooks()[gridSel < 0 ? 0 : gridSel]]);
          return true;
        }
        return false;  // Left/Right and Back are shared
      }

    default:
      if (k.ok) {
        // OK does what Power does on the other screens (open / choose).
        return false;
      }
      return false;
  }
}

// Acts on a tap (or an OK press) on the reader menu.
void handleMenuTap(const inkpop::MenuTap& hit) {
  using inkpop::MenuHit;
  switch (hit.hit) {
    case MenuHit::None: break;
    case MenuHit::Done:
    case MenuHit::Outside:
      // A new Go to position counts even without pressing Go.
      if (menu.gotoPercent != menuGotoStart) {
        if (closeMenu(false)) showPageAfterJump(epub.jumpToPercent(menu.gotoPercent));
      } else {
        closeMenu();
      }
      break;
    case MenuHit::Go:
      if (closeMenu(false)) showPageAfterJump(epub.jumpToPercent(menu.gotoPercent));
      break;
    case MenuHit::Search:
      if (closeMenu(false)) openSearch();
      break;
    case MenuHit::Chapters:
      if (closeMenu(false)) {
        chapterSel = epub.currentToc() > 0 ? epub.currentToc() : 0;
        showChapters();
      }
      break;
    case MenuHit::AddMark: {
      inkpop::Bookmark m;
      m.pos = epub.position();
      m.percent = epub.percent();
      if (marks.size() >= inkpop::kMaxBookmarks) marks.erase(marks.begin());
      marks.push_back(m);
      inkpop::saveBookmarks(currentBook.c_str(), marks);
      showMenu();
      break;
    }
    case MenuHit::Mark:
      if (hit.index >= 0 && hit.index < static_cast<int>(marks.size()) && closeMenu(false)) {
        showPageAfterJump(epub.jumpTo(marks[hit.index].pos));
      }
      break;
    case MenuHit::Highlight:
      if (closeMenu(false)) startHighlighting(-1);
      break;
    case MenuHit::LookUp:
      if (closeMenu(false)) {
        startHighlighting(-1);
        hlLookup = true;
        showHighlighting();
      }
      break;
    case MenuHit::Highlights:
      if (closeMenu(false)) {
        hlSel = 0;
        hlTop = 0;
        showHighlightList();
      }
      break;
    case MenuHit::Finished:
      setFinished(!menu.finished);
      menu.finished = isFinished(lastBookIndex);
      showMenu();
      break;
    case MenuHit::DeleteMark:
      if (hit.index >= 0 && hit.index < static_cast<int>(marks.size())) {
        marks.erase(marks.begin() + hit.index);
        inkpop::saveBookmarks(currentBook.c_str(), marks);
        showMenu();
      }
      break;
    default:
      applyMenuHit(hit);
      showMenu();
      break;
  }
}

// While the bookshelves are open and nothing is touched, saves the real
// covers of books that were never opened (a few at a time), then redraws.
size_t coverScan = 0;
int coversMade = 0;
std::vector<uint8_t> coverTried;
// Runs at the end of loop(), after input was handled, and does at most one
// book per pass so a button press is never swallowed or kept waiting.
void makeMissingCovers() {
#if INKPOP_LITE
  return;  // the X3 is too slow to open EPUBs in the background
#endif
  if (screen != Screen::Library || !shelvesMode() || menuOpen || shadeOpen || epub.isOpen()) return;
  if (millis() - lastActivity < 1500) return;
  const auto& books = library.books();
  if (coverTried.size() != books.size()) {
    coverTried.assign(books.size(), 0);
    coverScan = 0;
    coversMade = 0;
  }
  if (coverScan >= books.size()) return;
  for (int checked = 0; checked < 8 && coverScan < books.size(); ++checked) {
    const size_t i = coverScan++;
    const Book& b = books[i];
    if (coverTried[i] || b.format != BookFormat::Epub || inkpop::hasThumb(b.path.c_str()) ||
        inkpop::builtinCoverFor(b.path.c_str()) != nullptr) {
      continue;
    }
    coverTried[i] = 1;
    if (epub.makeThumbFor(b.path.c_str(), ui)) ++coversMade;
    break;  // one book per pass
  }
  if (coversMade >= 4 || (coversMade > 0 && coverScan >= books.size())) {
    coversMade = 0;
    drawLibrary();
    ui.present();
  }
}

void loop() {
  input.update();

  if (input.isPressed(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() >= kSleepHoldMs) {
    goToSleep();
  }
  if (input.isTouchPressed() || input.wasAnyPressed() || input.wasHomeKeyPressed()) lastActivity = millis();
  if (device.autoSleepMs() > 0 && millis() - lastActivity > device.autoSleepMs()) goToSleep();

  bool left = input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT);
  bool right = input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT);
  if (device.swapButtons) std::swap(left, right);
  // Power confirms; on buttons-only readers the OK key does the same.
  const bool power = (input.wasReleased(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() < kSleepHoldMs) ||
                     (buttonsOnly() && input.wasPressed(InputManager::BTN_CONFIRM));
  const bool home = input.wasHomeKeyTapped() || input.wasPressed(InputManager::BTN_BACK);
  float nx = 0, ny = 0;
  const bool tapped = input.wasTouchTap(nx, ny);
  const freeink::ui::Point tap = tapped ? ui.touchToCanvas(nx, ny) : freeink::ui::Point{};
  float sx = 0, sy = 0, ex = 0, ey = 0;
  const bool swiped = input.wasSwipe(sx, sy, ex, ey);
  const freeink::ui::Point swipeStart = swiped ? ui.touchToCanvas(sx, sy) : freeink::ui::Point{};
  const freeink::ui::Point swipeEnd = swiped ? ui.touchToCanvas(ex, ey) : freeink::ui::Point{};

  if (buttonsOnly() && !shadeOpen) {
    Keys keys{input.wasPressed(InputManager::BTN_UP), input.wasPressed(InputManager::BTN_DOWN),
              input.wasPressed(InputManager::BTN_LEFT), input.wasPressed(InputManager::BTN_RIGHT),
              input.wasPressed(InputManager::BTN_CONFIRM), home};
    if (device.swapButtons) {
      std::swap(keys.up, keys.down);
      std::swap(keys.left, keys.right);
    }
    if (buttonsInput(keys)) {
      delay(10);
      return;
    }
  }

  // The reader menu (bottom) takes input first while it's open.
  if (menuOpen) {
    using inkpop::MenuHit;
    float px = 0, py = 0;
    if (input.wasTouchPressedAt(px, py)) {
      const freeink::ui::Point p = ui.touchToCanvas(px, py);
      const inkpop::MenuTap hit = inkpop::readerMenuHit(ui, menu, p.x, p.y);
      if (inkpop::isMenuSlider(hit.hit)) {
        menuDrag = hit.hit;
        applyMenuHit(hit);
      }
    }
    if (menuDrag != MenuHit::None) {
      float hx = 0, hy = 0;
      if (input.isTouchHeldAt(hx, hy)) {
        inkpop::MenuTap t;
        t.hit = menuDrag;
        t.value = inkpop::menuSliderValue(ui, menuDrag, ui.touchToCanvas(hx, hy).x);
        applyMenuHit(t);
        // Follow the finger: redraw the menu (it covers its own area) as soon
        // as the panel is free, refreshing in the background.
        if (t.value != menuDrawnValue && !ui.busy()) {
          menuDrawnValue = t.value;
          inkpop::drawReaderMenu(ui, menu);
          ui.presentAsync();
        }
      } else {
        // Finger lifted: show the new value. A new Go to spot is used when
        // Done (or Go) is pressed, so the slider can be set without jumping.
        menuDrag = MenuHit::None;
        menuDrawnValue = -1;
        inkpop::drawReaderMenu(ui, menu);  // the page under the menu hasn't changed
        ui.present();
      }
      delay(10);
      return;
    }
    if (power || home || (swiped && swipeEnd.y > swipeStart.y + 40)) {
      inkpop::MenuTap done;
      done.hit = MenuHit::Done;
      handleMenuTap(done);
    } else if (tapped) {
      const inkpop::MenuTap hit = inkpop::readerMenuHit(ui, menu, tap.x, tap.y);
      handleMenuTap(hit);
    }
    delay(10);
    return;
  }

  // The light shade sits on top of the library or reader and takes input first.
  if (shadeOpen) {
    // Dragging a bar: the light follows the finger right away, the bar and
    // its number are redrawn a few times a second, and the setting is saved
    // once the finger lifts.
    static int shadeDrawnValue = -1;
    float px = 0, py = 0;
    if (input.wasTouchPressedAt(px, py)) {
      const freeink::ui::Point p = ui.touchToCanvas(px, py);
      const inkpop::ShadeTap hit = inkpop::lightShadeHit(ui, shadeShowsBook(), p.x, p.y);
      if (hit.hit == inkpop::ShadeHit::Brightness || hit.hit == inkpop::ShadeHit::Warmth) {
        dragging = hit.hit;
        dragValue = hit.value;  // a quick tap may lift before the next check
        if (dragging == inkpop::ShadeHit::Brightness) {
          light.setBrightness(dragValue, false);
        } else {
          light.setWarmth(dragValue, false);
        }
      }
    }
    if (dragging != inkpop::ShadeHit::None) {
      float hx = 0, hy = 0;
      if (input.isTouchHeldAt(hx, hy)) {
        const int v = inkpop::shadeBarPercent(ui, dragging, ui.touchToCanvas(hx, hy).x);
        if (v != dragValue) {
          dragValue = v;
          if (dragging == inkpop::ShadeHit::Brightness) {
            light.setBrightness(v, false);
          } else {
            light.setWarmth(v, false);
          }
        }
        // Redraw the bar as soon as the panel is free; the refresh runs in
        // the background so the finger keeps being followed meanwhile.
        if (dragValue != shadeDrawnValue && !ui.busy()) {
          shadeDrawnValue = dragValue;
          showShade(false, true);
        }
      } else {
        // Finger lifted (this also covers a plain tap on a bar).
        dragging = inkpop::ShadeHit::None;
        shadeDrawnValue = -1;
        light.save();
        showShade();
      }
      delay(10);
      return;
    }

    if (power || home || (swiped && swipeEnd.y < swipeStart.y - 40)) {
      closeShade();
    } else if (left) {
      light.changeBrightness(-10);
      showShade();
    } else if (right) {
      light.changeBrightness(+10);
      showShade();
    } else if (tapped) {
      const inkpop::ShadeTap hit = inkpop::lightShadeHit(ui, shadeShowsBook(), tap.x, tap.y);
      switch (hit.hit) {
        case inkpop::ShadeHit::None: break;
        case inkpop::ShadeHit::DarkMode: setDarkMode(!darkMode); showShade(); break;
        case inkpop::ShadeHit::Home:
          shadeOpen = false;
          if (screen == Screen::Reader) {
            closeBook();  // saves the page and shows the home screen
          } else {
            showHome();
          }
          break;
        case inkpop::ShadeHit::Settings:
          shadeOpen = false;
          showSettings();
          break;
        case inkpop::ShadeHit::Outside: closeShade(); break;
        case inkpop::ShadeHit::Toggle: light.toggle(); showShade(); break;
        case inkpop::ShadeHit::Brightness: light.setBrightness(hit.value); showShade(); break;
        case inkpop::ShadeHit::Warmth: light.setWarmth(hit.value); showShade(); break;
      }
    }
    delay(10);
    return;
  }
  if (swiped && screen == Screen::Reader && hlStep == 0 && !defOpen && readingEpub && inkpop::isPullUp(swipeStart.y, swipeEnd.y, ui.height())) {
    openMenu();
    delay(10);
    return;
  }
  if (swiped && screen != Screen::Notice && screen != Screen::Stats && screen != Screen::Chapters && screen != Screen::Settings && screen != Screen::Fold && screen != Screen::Achievements && screen != Screen::HighlightList && screen != Screen::Beam && screen != Screen::BookActions && screen != Screen::ConfirmDelete && screen != Screen::Origami && screen != Screen::Search && hlStep == 0 && !defOpen && inkpop::isPullDown(swipeStart.y, swipeEnd.y, ui.height())) {
    showShade();
    delay(10);
    return;
  }

  switch (screen) {
    case Screen::Library:
      if (!library.cardOk()) {
        // No card yet: any tap or OK tries again (e.g. after pushing it in).
        if (tapped || power || input.wasPressed(InputManager::BTN_CONFIRM)) {
          library.scan();
          loadBookStatus();
          showLibrary(true);
        } else if (home) {
          showHome();
        }
        break;
      }
      if (shelvesMode()) {
        // Hold a book: its menu (Remove from Reading, Delete).
        float lpx = 0, lpy = 0;
        if (input.wasTouchLongPress(lpx, lpy)) {
          const freeink::ui::Point p = ui.touchToCanvas(lpx, lpy);
          int book = -1;
          if (inFolderList()) {
            const inkpop::ShelvesView v = shelvesView();
            const inkpop::ShelfHit hit = inkpop::shelvesHit(ui, v, p.x, p.y);
            if (hit.kind == inkpop::ShelfHitKind::Book) book = shelfBookIndex[hit.shelf][hit.book];
          } else if (!selectMode) {
            const int i = inkpop::gridHit(ui, gridView(), p.x, p.y);
            if (i >= 0) book = shownBooks()[i];
          }
          if (book >= 0) {
            input.suppressTouchContact();
            showBookActions(book);
            break;
          }
        }
        if (!inFolderList() && tapped && inkpop::gridSelectHit(ui, tap.x, tap.y)) {
          selectMode = !selectMode;
          checkedBooks.assign(library.books().size(), 0);
          showLibrary();
          break;
        }
        if (!inFolderList() && selectMode) {
          if (home || (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW)) {
            selectMode = false;
            showLibrary();
          } else if (tapped && inkpop::gridDeleteHit(ui, tap.x, tap.y)) {
            pendingDelete.clear();
            for (size_t i = 0; i < checkedBooks.size(); ++i) {
              if (checkedBooks[i]) pendingDelete.push_back(static_cast<int>(i));
            }
            if (!pendingDelete.empty()) showConfirmDelete();
          } else if (tapped) {
            const int i = inkpop::gridHit(ui, gridView(), tap.x, tap.y);
            if (i >= 0) {
              const int book = shownBooks()[i];
              checkedBooks[book] = checkedBooks[book] ? 0 : 1;
              showLibrary();
            }
          } else if (swiped) {
            shelvesInput(false, false, false, false, false, tap, swipeEnd.y < swipeStart.y - 60,
                         swipeEnd.y > swipeStart.y + 60);
          }
          break;
        }
        shelvesInput(left, right, power || input.wasPressed(InputManager::BTN_CONFIRM), home, tapped, tap,
                     swiped && swipeEnd.y < swipeStart.y - 60, swiped && swipeEnd.y > swipeStart.y + 60);
        break;
      }
      if (left) {
        moveSelection(-1);
      } else if (right) {
        moveSelection(+1);
      } else if (power || input.wasPressed(InputManager::BTN_CONFIRM)) {
        openSelected();
      } else if (home) {
        if (inFolderList() || !hasFolderList()) {
          showHome();  // Home from the top of the library goes to the home screen
        } else {
          backToFolders();
        }
      } else if (swiped && swipeEnd.y < swipeStart.y - 60) {
        scrollPage(+1);  // swipe up: further down the list
      } else if (swiped && swipeEnd.y > swipeStart.y + 60) {
        scrollPage(-1);  // swipe down: back up the list
      } else if (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW) {
        backToFolders();  // tap "< Folder name"
      } else if (tapped && listHasChips() && inkpop::chipAt(ui, FilterCount, tap.x, tap.y) >= 0) {
        bookFilter = inkpop::chipAt(ui, FilterCount, tap.x, tap.y);
        bookSel = 0;
        bookTop = 0;
        showLibrary();
      } else if (tapped && tap.y >= inkpop::listTop(listHasChips()) && tap.y < ui.height() - kLibraryFooterH) {
        const int idx = listTop() + (tap.y - inkpop::listTop(listHasChips())) / kLibraryRowH;
        if (idx < listCount()) {
          listSel() = idx;
          openSelected();
        }
      }
      break;

    case Screen::Reader:
      if (defOpen) {
        // The meaning panel: Highlight / Close, a tap on the page closes it.
        if (tapped) {
          definitionAction(inkpop::definitionHit(ui, tap.x, tap.y));
        } else if (home || power || left || right) {
          closeDefinition();
        }
        break;
      }
      if (highlightInput(tapped, tap, home || power || left || right)) break;
      {
        // Hold a word: its meaning, with a button to highlight from there.
        float lx = 0, ly = 0;
        if (readingEpub && !epub.onCover() && input.wasTouchLongPress(lx, ly)) {
          const freeink::ui::Point p = ui.touchToCanvas(lx, ly);
          const int word = epub.wordAt(p.x, p.y);
          if (word >= 0) {
            input.suppressTouchContact();
            showDefinition(word);
            break;
          }
        }
      }
      if (home || power) {
        closeBook();
      } else if (right || (tapped && tap.x >= ui.width() / 2)) {
        turnPage(true);
      } else if (left || (tapped && tap.x < ui.width() / 2)) {
        turnPage(false);
      }
      break;

    case Screen::Home: {
      inkpop::HomeHit hit = inkpop::HomeHit::None;
      if (power || right) hit = hasCurrentBook() ? inkpop::HomeHit::Continue : inkpop::HomeHit::Library;
      else if (left) hit = inkpop::HomeHit::Library;
      else if (tapped) hit = inkpop::homeHit(ui, hasCurrentBook(), tap.x, tap.y);
      if (hit == inkpop::HomeHit::Continue) {
        openBook(library.books()[lastBookIndex]);
      } else if (hit == inkpop::HomeHit::Library) {
        showLibrary();
      } else if (hit == inkpop::HomeHit::Stats) {
        showStats();
      } else if (hit == inkpop::HomeHit::Settings) {
        showSettings();
      }
      break;
    }

    case Screen::Stats:
      if (tapped && inkpop::statsOrigamiHit(ui, tap.x, tap.y)) {
        origamiFocus = 0;
        showOrigami();
      } else if (tapped && inkpop::statsAchievementsHit(ui, tap.x, tap.y)) {
        achievementsPage = 0;
        showAchievements();
      } else if (buttonsOnly() && input.wasPressed(InputManager::BTN_DOWN)) {
        origamiFocus = 0;  // side key down: the origami collection
        showOrigami();
      } else if (right || power) {
        achievementsPage = 0;
        showAchievements();
      } else if (home || left || tapped) {
        showHome();
      }
      break;

    case Screen::Search: {
      bool up = false, down = false, lk = false, rk = false;
      if (buttonsOnly()) {
        up = input.wasPressed(InputManager::BTN_UP);
        down = input.wasPressed(InputManager::BTN_DOWN);
        lk = input.wasPressed(InputManager::BTN_LEFT);
        rk = input.wasPressed(InputManager::BTN_RIGHT);
        if (device.swapButtons) {
          std::swap(up, down);
          std::swap(lk, rk);
        }
      }
      const bool ok = buttonsOnly() ? input.wasPressed(InputManager::BTN_CONFIRM) : false;
      inkpop::SearchView v{searchQuery.c_str(), searchTyping, -1, &searchHits, searchFirst, -1, searchDone};
      if (searchTyping) {
        if (tapped) {
          const char k = inkpop::keyboardHit(ui, tap.x, tap.y);
          if (k != 0) {
            searchKeyPressed(k);
          } else if (inkpop::searchHit(ui, v, tap.x, tap.y) == -3) {
            leaveSearch();
          }
        } else if (home) {
          leaveSearch();
        } else if (lk || rk) {
          searchKey = inkpop::keyboardMove(searchKey, rk ? 1 : -1, 0);
          showSearch();
        } else if (up || down) {
          searchKey = inkpop::keyboardMove(searchKey, 0, down ? 1 : -1);
          showSearch();
        } else if (ok) {
          searchKeyPressed(inkpop::keyboardKey(searchKey));
        }
        break;
      }
      // The list of matches.
      const int rows = inkpop::searchRowsPerPage(ui);
      const int n = static_cast<int>(searchHits.size());
      if (tapped) {
        const int hit = inkpop::searchHit(ui, v, tap.x, tap.y);
        if (hit >= 0) {
          openSearchHit(hit);
        } else if (hit == -2) {
          searchTyping = true;
          showSearch();
        } else if (hit == -3) {
          leaveSearch();
        }
      } else if (home) {
        leaveSearch();
      } else if (swiped && swipeEnd.y < swipeStart.y - 60 && searchFirst + rows < n) {
        searchFirst += rows;
        showSearch();
      } else if (swiped && swipeEnd.y > swipeStart.y + 60 && searchFirst > 0) {
        searchFirst = searchFirst > rows ? searchFirst - rows : 0;
        showSearch();
      } else if (buttonsOnly() && (up || down || lk || rk) && n > 0) {
        searchSel = (searchSel < 0 ? 0 : searchSel) + ((down || rk) ? 1 : -1);
        if (searchSel < 0) searchSel = 0;
        if (searchSel >= n) searchSel = n - 1;
        searchFirst = searchSel / rows * rows;
        showSearch();
      } else if (ok || power) {
        if (n > 0 && searchSel >= 0) {
          openSearchHit(searchSel);
        } else {
          searchTyping = true;
          showSearch();
        }
      }
      break;
    }

    case Screen::Origami: {
      const int n = inkpop::origamiCount();
      if (home || (tapped && inkpop::origamiCollectionHit(ui, tap.x, tap.y) == -2)) {
        showStats();
      } else if (tapped) {
        const int hit = inkpop::origamiCollectionHit(ui, tap.x, tap.y);
        if (hit >= 0) {
          chooseOrigami(hit);
          showOrigami();
        }
      } else if (left || right) {
        origamiFocus = (origamiFocus + (right ? 1 : -1) + n) % n;
        showOrigami();
      } else if (power) {
        chooseOrigami(origamiFocus);
        showOrigami();
      }
      break;
    }

    case Screen::Achievements: {
      const int pages = (inkpop::kAchievementCount + inkpop::kAchievementsPerPage - 1) / inkpop::kAchievementsPerPage;
      const bool next = right || power || (swiped && swipeEnd.y < swipeStart.y - 60);
      const bool prev = left || (swiped && swipeEnd.y > swipeStart.y + 60);
      if (home || (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW)) {
        showStats();
      } else if (next && achievementsPage + 1 < pages) {
        ++achievementsPage;
        showAchievements();
      } else if (prev && achievementsPage > 0) {
        --achievementsPage;
        showAchievements();
      }
      break;
    }

    case Screen::Chapters: {
      const int n = static_cast<int>(epub.tocCount());
      const int perPage = inkpop::libraryRowsPerPage(ui);
      if (home || power || (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW)) {
        screen = Screen::Reader;
        renderBook();
        ui.present(true);
      } else if (n > 0 && (left || right)) {
        chapterSel = (chapterSel + (right ? 1 : -1) + n) % n;
        showChapters();
      } else if (swiped && n > perPage && (swipeEnd.y < swipeStart.y - 60 || swipeEnd.y > swipeStart.y + 60)) {
        const int dir = swipeEnd.y < swipeStart.y ? 1 : -1;
        int top = chapterTop + dir * perPage;
        top = top > n - perPage ? n - perPage : (top < 0 ? 0 : top);
        chapterTop = top;
        chapterSel = top;
        showChapters();
      } else if (tapped && tap.y >= kLibraryHeaderH && tap.y < ui.height() - kLibraryFooterH) {
        const int idx = chapterTop + (tap.y - kLibraryHeaderH) / kLibraryRowH;
        if (idx < n) showPageAfterJump(epub.jumpToToc(static_cast<size_t>(idx)));
      }
      break;
    }

    case Screen::Notice:
      if (left || right || power || home || tapped) showLibrary();
      break;

    case Screen::Settings: {
      if (home) {
        if (settingsFrom == Screen::Reader && currentBook.length() > 0) {
          screen = Screen::Reader;
          renderBook();
          ui.present(true);
        } else {
          showHome();
        }
      } else if (power) {
        settingsRow = (settingsRow + 1) % inkpop::kSettingsRows;  // power moves to the next row
        drawSettings();
        ui.present();
      } else if (left || right) {
        changeSetting(settingsRow, -1, right ? 1 : -1);
      } else if (tapped) {
        const inkpop::SettingsTap t = inkpop::settingsHit(ui, tap.x, tap.y);
        if (t.back) {
          if (settingsFrom == Screen::Reader && currentBook.length() > 0) {
            screen = Screen::Reader;
            renderBook();
            ui.present(true);
          } else {
            showHome();
          }
        } else if (t.row >= 0) {
          changeSetting(t.row, t.option, 0);
        }
      }
      break;
    }

    case Screen::Fold:
      if (left || right || power || home || tapped) showHome(true);
      break;

    case Screen::HighlightList: {
      const int n = static_cast<int>(highlights.size());
      const int perPage = inkpop::libraryRowsPerPage(ui);
      auto back = [&]() {
        screen = Screen::Reader;
        renderBook();
        ui.present(true);
      };
      if (home || (tapped && tap.y < kLibraryHeaderH && tap.x < inkpop::kBackButtonW)) {
        back();
      } else if (n > 0 && (left || right)) {
        hlSel = (hlSel + (right ? 1 : -1) + n) % n;
        showHighlightList();
      } else if (n > 0 && power) {
        showPageAfterJump(epub.jumpTo(highlights[n - 1 - hlSel].pos));
      } else if (swiped && n > perPage && (swipeEnd.y < swipeStart.y - 60 || swipeEnd.y > swipeStart.y + 60)) {
        const int dir = swipeEnd.y < swipeStart.y ? 1 : -1;
        int top = hlTop + dir * perPage;
        top = top > n - perPage ? n - perPage : (top < 0 ? 0 : top);
        hlTop = top;
        hlSel = top;
        showHighlightList();
      } else if (tapped && tap.y >= kLibraryHeaderH && tap.y < ui.height() - kLibraryFooterH) {
        const int idx = hlTop + (tap.y - kLibraryHeaderH) / kLibraryRowH;
        if (idx < n) {
          const int real = n - 1 - idx;  // rows are newest first
          if (tap.x > ui.width() - 80) {
            highlights.erase(highlights.begin() + real);
            inkpop::saveHighlights(currentBook.c_str(), highlights);
            showHighlightList();
          } else {
            showPageAfterJump(epub.jumpTo(highlights[real].pos));
          }
        }
      }
      break;
    }

    case Screen::Beam:
      inkpop::beam::loop();
      lastActivity = millis();  // don't fall asleep while Beam is open
      if (home || power || (tapped && inkpop::beamDoneHit(ui, tap.x, tap.y))) {
        closeBeam();
      } else if (inkpop::beam::status().version != beamDrawnVersion) {
        beamChanged();
      }
      if (inkpop::beam::status().update == 2) {
        // A new InkPop was installed from the phone: let the page get its
        // answer, show it, then start the new version.
        const unsigned long t0 = millis();
        while (millis() - t0 < 1500) {
          inkpop::beam::loop();
          delay(10);
        }
        beamDrawnAt = 0;
        beamChanged();
        saveReadingPosition();
        delay(1500);
        inkpop::beam::stop();
        ESP.restart();
      }
      break;

    case Screen::BookActions: {
      const bool started = actionBookStarted();
      const int n = started ? 3 : 2;
      int choice = -1;
      if (tapped) choice = inkpop::sheetHit(ui, n, tap.x, tap.y);
      if (home || choice == -2 || choice == n - 1) {
        showLibrary();
      } else if (choice >= 0) {
        if (started && choice == 0) {
          resetActionBook();
        } else {
          pendingDelete.assign(1, actionBook);
          showConfirmDelete();
        }
      }
      break;
    }

    case Screen::ConfirmDelete: {
      int choice = -1;
      if (tapped) choice = inkpop::sheetHit(ui, 2, tap.x, tap.y);
      if (choice == 0) {
        deletePending();
      } else if (home || choice == 1 || choice == -2) {
        pendingDelete.clear();
        showLibrary();
      }
      break;
    }

    case Screen::Pick: {
      inkpop::PickHit hit = inkpop::PickHit::None;
      if (power || right) hit = inkpop::PickHit::Read;
      else if (left) hit = inkpop::PickHit::Another;
      else if (home) hit = inkpop::PickHit::Back;
      else if (tapped) hit = inkpop::pickHit(ui, tap.x, tap.y);
      if (hit == inkpop::PickHit::Read) {
        setPrefFlag("usedPick");
        openBook(library.books()[pickIndex]);
      }
      else if (hit == inkpop::PickHit::Another) showPick(true);
      else if (hit == inkpop::PickHit::Back) showLibrary();
      break;
    }
  }

  makeMissingCovers();
  // Auto page turn: the next page after the chosen time, counted from the
  // last page turn or press (so turning or tapping yourself resets the wait).
  if (autoTurn > 0 && screen == Screen::Reader && !menuOpen && !shadeOpen && hlStep == 0 && !defOpen) {
    const unsigned long since = millis() - (lastActivity > lastAutoTurn ? lastActivity : lastAutoTurn);
    if (since >= inkpop::kAutoTurnSeconds[autoTurn] * 1000UL) {
      lastAutoTurn = millis();
      lastActivity = lastAutoTurn;  // reading this way counts as activity (no auto-sleep)
      turnPage(true);
      if (endShown) autoTurn = 0;  // reached the end of the book: stop
    }
  }
  // While reading and nothing is pressed, prepare the rest of the book a few
  // pages at a time, so later chapters open straight away.
  if (screen == Screen::Reader && readingEpub && !menuOpen && !shadeOpen && millis() - lastActivity > 600) {
    epub.backgroundWork();
  }
  delay(10);
}
