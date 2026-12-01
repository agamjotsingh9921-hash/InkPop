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
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

namespace {

constexpr unsigned long kSleepHoldMs = 1000;
constexpr unsigned long kAutoSleepMs = 10UL * 60UL * 1000UL;  // sleep after 10 minutes untouched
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

enum class Screen : uint8_t { Home, Library, Reader, Notice, Stats, Chapters };
Screen screen = Screen::Library;
bool shadeOpen = false;  // the light shade is drawn over the current screen
bool darkMode = false;   // white text on black, saved across sleep
// The reader menu (slides up from the bottom while reading). Look changes go
// to menu.draft and are applied when it closes, since applying re-prepares.
inkpop::ReadingSettings settings;
inkpop::MenuState menu;
bool menuOpen = false;
inkpop::MenuHit menuDrag = inkpop::MenuHit::None;
std::vector<inkpop::Bookmark> marks;  // bookmarks of the open book
int chapterSel = 0, chapterTop = 0;   // chapter list position
// Bar being dragged in the light shade (None when no finger is on a bar).
inkpop::ShadeHit dragging = inkpop::ShadeHit::None;
int dragValue = -1;
// Library position: openFolder is -1 on the folder list, else an index into
// library.folders(). Each level remembers its own selection and scroll.
int openFolder = -1;
int folderSel = 0, folderTop = 0;
int bookSel = 0, bookTop = 0;
String notice;  // message shown on the Notice screen
String currentBook;   // path of the open book ("" when none)
int lastBookIndex = -1;  // book shown as "Continue" at the top of the library
int pageTurns = 0;
unsigned long lastActivity = 0;

void showImage(const uint8_t* image) {
  memcpy(display.getFrameBuffer(), image, min<size_t>(display.getBufferSize(), sizeof(kSplashScreen)));
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
}

// Saves where the open book is, so it reopens at the same page.
void saveReadingPosition() {
  if (currentBook.length() == 0) return;
  inkpop::savePosition(currentBook.c_str(), readingEpub ? epub.position() : reader.position());
  tracker.save();
  // Title, author and progress for the home screen.
  inkpop::BookCard card;
  card.title = readingEpub ? epub.title() : (lastBookIndex >= 0 ? library.books()[lastBookIndex].title : String(""));
  card.author = readingEpub ? epub.author() : String("");
  card.percent = readingEpub ? epub.percent() : reader.percent();
  inkpop::saveBookCard(currentBook.c_str(), card);
}

// Sleep screen: your own /sleep.bmp, else the cover of the book you're
// reading, else InkPop's sleep image. A small label says it's asleep.
void drawSleepScreen() {
  ui.clear();
  bool drawn = inkpop::drawSleepPicture(ui);
  if (!drawn && lastBookIndex >= 0) drawn = inkpop::drawThumbFullScreen(ui, library.books()[lastBookIndex].path.c_str());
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

[[noreturn]] void goToSleep() {
  Serial.println("[inkpop] going to sleep");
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

// The folder list is skipped when everything is in a single folder.
bool hasFolderList() { return library.folders().size() > 1; }

int& listSel() { return inFolderList() ? folderSel : bookSel; }
int& listTop() { return inFolderList() ? folderTop : bookTop; }

// The folder list starts with a "Continue" row for the last book read.
int continueRows() { return inFolderList() && lastBookIndex >= 0 ? 1 : 0; }

int listCount() {
  if (inFolderList()) return continueRows() + static_cast<int>(library.folders().size());
  return static_cast<int>(library.folders()[openFolder].books.size());
}

void drawLibrary() {
  std::vector<inkpop::ListRow> rows;
  inkpop::ListView view{};
  char subtitle[24];
  static std::vector<String> tags;  // keeps tag strings alive while drawing
  tags.clear();

  if (!library.cardOk()) {
    view = {"Library", nullptr, false, "", "No SD card found", nullptr};
  } else if (library.folders().empty()) {
    view = {"Library", nullptr, false, "", "No books yet. Copy .epub or .txt files to the SD card", nullptr};
  } else if (inFolderList()) {
    const auto& folders = library.folders();
    tags.reserve(folders.size());
    for (const auto& f : folders) {
      tags.push_back(String(static_cast<int>(f.books.size())) + (f.books.size() == 1 ? " book" : " books"));
    }
    if (continueRows() > 0) rows.push_back({library.books()[lastBookIndex].title.c_str(), "Continue"});
    for (size_t i = 0; i < folders.size(); ++i) rows.push_back({folders[i].name.c_str(), tags[i].c_str()});
    snprintf(subtitle, sizeof(subtitle), "%u books", static_cast<unsigned>(library.books().size()));
    view = {"Library", subtitle, false, "Tap to open", nullptr, nullptr};
  } else {
    const inkpop::Folder& f = library.folders()[openFolder];
    for (const int i : f.books) {
      const Book& b = library.books()[i];
      rows.push_back({b.title.c_str(), b.format == BookFormat::Txt ? "TXT" : "EPUB"});
    }
    snprintf(subtitle, sizeof(subtitle), f.books.size() == 1 ? "%u book" : "%u books",
             static_cast<unsigned>(f.books.size()));
    view = {f.name.c_str(), subtitle, hasFolderList(), hasFolderList() ? "Home: folders   Swipe: scroll" : "Swipe: scroll",
            nullptr, nullptr};
  }
  inkpop::drawList(ui, view, rows, listSel(), listTop());
}

void showLibrary(bool full = false) {
  screen = Screen::Library;
  drawLibrary();
  ui.present(full);
}

void showNotice(const char* message) {
  screen = Screen::Notice;
  notice = message;
  ui.clear();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 - 40), static_cast<int16_t>(w - 2 * kPad), 40},
          notice.c_str(), inkpop::FontUi, TextAlign::Center);
  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() / 2 + 10), static_cast<int16_t>(w - 2 * kPad), 24},
          "Press any button to go back", inkpop::FontSmall, TextAlign::Center);
  ui.present();
}

void renderBook() {
  if (readingEpub) {
    epub.render(ui);
  } else {
    reader.render(ui);
  }
}

// Shown while a book is prepared the first time it opens: a message and a bar.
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
            "Only the first time you open a book", inkpop::FontSmall, TextAlign::Center);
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

inkpop::HomeView homeView() {
  inkpop::HomeView view{};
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
    view.streak = today != 0 && g.lastDay + 1 >= today ? g.streak : 0;
  }
  return view;
}

void drawHome() { inkpop::drawHome(ui, homeView()); }

void showStats() {
  screen = Screen::Stats;
  inkpop::GlobalStats g;
  inkpop::loadGlobalStats(&g);
  inkpop::drawStatsPage(ui, g, homeView());
  ui.present();
}

void showHome(bool full = false) {
  screen = Screen::Home;
  drawHome();
  ui.present(full);
}

void openBook(const Book& b) {
  readingEpub = b.format == BookFormat::Epub;
  inkpop::ReadingPosition saved;
  bool resume = inkpop::loadPosition(b.path.c_str(), &saved);
  inkpop::CrossInkPosition old;
  // InkPop's own position only counts if you've actually started reading here;
  // a position still on the cover or the opening page lets CrossInk's win.
  const bool barelyStarted = resume && readingEpub &&
                             (saved.a == inkpop::EpubReader::kCoverPosition || (saved.a <= 1 && saved.b < 200));
  if ((!resume || barelyStarted) && readingEpub && inkpop::importCrossInkPosition(b.path.c_str(), &old) &&
      (!resume || saved.a == inkpop::EpubReader::kCoverPosition || old.spine > saved.a)) {
    // First time in InkPop: continue where CrossInk left off (same chapter,
    // same share of the chapter; page layouts differ between the two).
    saved.a = old.spine;
    const uint32_t frac = old.pageCount > 0 ? (old.page * 65536u) / old.pageCount : 0;
    saved.b = inkpop::EpubReader::kFractionFlag | (frac > 0xFFFF ? 0xFFFF : frac);
    resume = true;
  }
  const inkpop::ReadingPosition* start = resume ? &saved : nullptr;
  const bool ok = readingEpub ? epub.open(b.path.c_str(), b.title, showBusy, start)
                              : reader.open(b.path.c_str(), b.title, start);
  if (!ok) {
    showNotice(readingEpub ? "Couldn't open this EPUB" : "Couldn't open this book");
    return;
  }
  currentBook = b.path;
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

// Opens the selected folder or book.
void openSelected() {
  const int n = listCount();
  if (n == 0 || listSel() < 0 || listSel() >= n) return;
  if (inFolderList()) {
    if (folderSel < continueRows()) {  // the "Continue" row
      openBook(library.books()[lastBookIndex]);
      return;
    }
    openFolder = folderSel - continueRows();
    bookSel = 0;
    bookTop = 0;
    showLibrary();
  } else {
    openBook(library.books()[library.folders()[openFolder].books[bookSel]]);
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
  const int perPage = inkpop::libraryRowsPerPage(ui);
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
  } else {
    drawLibrary();
  }
}

bool shadeShowsBook() { return screen == Screen::Reader && (epub.isOpen() || reader.isOpen()); }

void showShade() {
  shadeOpen = true;
  drawScreenUnderShade();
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
  ui.present();
}

void setDarkMode(bool on) {
  darkMode = on;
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
  menu.chapter = epub.chapterTitle();
  menu.chapterCount = epub.tocCount();
  marks = inkpop::loadBookmarks(currentBook.c_str());
  menu.marks = &marks;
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
    case MenuHit::ResetLayout: menu.draft.resetLayout(); break;
    default: break;
  }
}

// Shows the book page after a jump (Go to, chapter, bookmark).
void showPageAfterJump(bool ok) {
  screen = Screen::Reader;
  if (!ok) Serial.println("[inkpop] jump failed");
  saveReadingPosition();
  renderBook();
  ui.present(true);
}

// ------------------------------------------------------------- chapters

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
  inkpop::ListView view{"Chapters", nullptr, true, "Tap a chapter   Home: back", "This book has no chapter list", nullptr};
  inkpop::drawList(ui, view, rows, chapterSel, chapterTop);
  ui.present();
}

void closeShade() {
  shadeOpen = false;
  drawScreenUnderShade();
  ui.present();
}

// ----------------------------------------------------------------- reader

void turnPage(bool forward) {
  bool moved;
  if (readingEpub) {
    moved = forward ? epub.nextPage() : epub.prevPage();
  } else {
    moved = forward ? reader.nextPage() : reader.prevPage();
  }
  if (!moved) return;
  tracker.pageTurned();
  if (++pageTurns % kSaveEveryPages == 0) saveReadingPosition();
  renderBook();
  ui.present();
}

void closeBook() {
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

  const bool promoted = freeink::applyXteinkDisplayController();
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
  epub.setSettings(settings);
  library.scan();
  openFolder = library.folders().size() == 1 ? 0 : -1;  // one folder: go straight to its books
  lastActivity = millis();

  // Start on the home screen with the book you were reading.
  char last[256];
  bool wasOpen = false;
  if (inkpop::loadLastBook(last, sizeof(last), &wasOpen)) lastBookIndex = findBook(last);
  showHome(true);
}

void loop() {
  input.update();

  if (input.isPressed(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() >= kSleepHoldMs) {
    goToSleep();
  }
  if (input.isTouchPressed() || input.wasAnyPressed() || input.wasHomeKeyPressed()) lastActivity = millis();
  if (millis() - lastActivity > kAutoSleepMs) goToSleep();

  const bool left = input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT);
  const bool right = input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT);
  const bool power = input.wasReleased(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() < kSleepHoldMs;
  const bool home = input.wasHomeKeyTapped() || input.wasPressed(InputManager::BTN_BACK);
  float nx = 0, ny = 0;
  const bool tapped = input.wasTouchTap(nx, ny);
  const freeink::ui::Point tap = tapped ? ui.touchToCanvas(nx, ny) : freeink::ui::Point{};
  float sx = 0, sy = 0, ex = 0, ey = 0;
  const bool swiped = input.wasSwipe(sx, sy, ex, ey);
  const freeink::ui::Point swipeStart = swiped ? ui.touchToCanvas(sx, sy) : freeink::ui::Point{};
  const freeink::ui::Point swipeEnd = swiped ? ui.touchToCanvas(ex, ey) : freeink::ui::Point{};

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
      } else {
        menuDrag = MenuHit::None;  // finger lifted: show the new value
        showMenu();
      }
      delay(10);
      return;
    }
    if (power || home || (swiped && swipeEnd.y > swipeStart.y + 40)) {
      closeMenu();
    } else if (tapped) {
      const inkpop::MenuTap hit = inkpop::readerMenuHit(ui, menu, tap.x, tap.y);
      switch (hit.hit) {
        case MenuHit::None: break;
        case MenuHit::Done:
        case MenuHit::Outside: closeMenu(); break;
        case MenuHit::Go:
          if (closeMenu(false)) showPageAfterJump(epub.jumpToPercent(menu.gotoPercent));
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
    delay(10);
    return;
  }

  // The light shade sits on top of the library or reader and takes input first.
  if (shadeOpen) {
    // Dragging a bar: the light follows the finger right away; the e-ink bar
    // and the saved setting update once the finger lifts.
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
      } else {
        // Finger lifted (this also covers a plain tap on a bar).
        dragging = inkpop::ShadeHit::None;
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
        case inkpop::ShadeHit::Outside: closeShade(); break;
        case inkpop::ShadeHit::Toggle: light.toggle(); showShade(); break;
        case inkpop::ShadeHit::Brightness: light.setBrightness(hit.value); showShade(); break;
        case inkpop::ShadeHit::Warmth: light.setWarmth(hit.value); showShade(); break;
      }
    }
    delay(10);
    return;
  }
  if (swiped && screen == Screen::Reader && readingEpub && inkpop::isPullUp(swipeStart.y, swipeEnd.y, ui.height())) {
    openMenu();
    delay(10);
    return;
  }
  if (swiped && screen != Screen::Notice && screen != Screen::Stats && screen != Screen::Chapters && inkpop::isPullDown(swipeStart.y, swipeEnd.y, ui.height())) {
    showShade();
    delay(10);
    return;
  }

  switch (screen) {
    case Screen::Library:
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
      } else if (tapped && tap.y >= kLibraryHeaderH && tap.y < ui.height() - kLibraryFooterH) {
        const int idx = listTop() + (tap.y - kLibraryHeaderH) / kLibraryRowH;
        if (idx < listCount()) {
          listSel() = idx;
          openSelected();
        }
      }
      break;

    case Screen::Reader:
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
      }
      break;
    }

    case Screen::Stats:
      if (home || power || left || right || tapped) showHome();
      break;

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
  }

  delay(10);
}
