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
#include <XteinkDetect.h>

#include "EpubReader.h"
#include "HomeScreen.h"
#include "Library.h"
#include "Light.h"
#include "ReadingSettings.h"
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

enum class Screen : uint8_t { Home, Library, Reader, Notice };
Screen screen = Screen::Library;
bool shadeOpen = false;  // the light shade is drawn over the current screen
// The reading shade (slides up from the bottom while reading). Changes go to
// `draft` and are applied when it closes, since applying means re-preparing.
inkpop::ReadingSettings settings;
inkpop::ReadingSettings draft;
bool readingShadeOpen = false;
inkpop::ReadingHit readingDrag = inkpop::ReadingHit::None;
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
  // Title, author and progress for the home screen.
  inkpop::BookCard card;
  card.title = readingEpub ? epub.title() : (lastBookIndex >= 0 ? library.books()[lastBookIndex].title : String(""));
  card.author = readingEpub ? epub.author() : String("");
  card.percent = readingEpub ? epub.percent() : reader.percent();
  inkpop::saveBookCard(currentBook.c_str(), card);
}

[[noreturn]] void goToSleep() {
  Serial.println("[inkpop] going to sleep");
  saveReadingPosition();
  // Remember whether a book was open, so waking up goes straight back to it.
  if (currentBook.length() > 0) inkpop::saveLastBook(currentBook.c_str(), screen == Screen::Reader);
  reader.close();
  epub.close();
  light.prepareForSleep();
  showImage(kSleepScreen);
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
  char batteryText[8];
  uint16_t pct = 0;
  if (battery.readPercentageChecked(pct)) {
    snprintf(batteryText, sizeof(batteryText), "%u%%", pct);
    view.corner = batteryText;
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

void drawHome() {
  inkpop::HomeView view{};
  view.battery = batteryText();
  if (hasCurrentBook()) {
    const Book& b = library.books()[lastBookIndex];
    view.bookPath = b.path.c_str();
    if (!inkpop::loadBookCard(b.path.c_str(), &view.card)) view.card.title = b.title;
  }
  inkpop::drawHome(ui, view);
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

void showShade() {
  shadeOpen = true;
  drawScreenUnderShade();
  inkpop::drawLightShade(ui, light);
  ui.present();
}

void showReadingShade() {
  readingShadeOpen = true;
  drawScreenUnderShade();
  inkpop::drawReadingShade(ui, draft);
  ui.present();
}

void closeReadingShade() {
  readingShadeOpen = false;
  readingDrag = inkpop::ReadingHit::None;
  if (draft == settings) {
    drawScreenUnderShade();
    ui.present();
    return;
  }
  settings = draft;
  settings.save();
  epub.setSettings(settings);
  // Reopen the book with the new look, on the same sentence.
  if (screen == Screen::Reader && readingEpub && epub.isOpen()) {
    const inkpop::ReadingPosition pos = epub.position();
    const int idx = lastBookIndex;
    epub.close();
    if (idx >= 0) {
      const Book& b = library.books()[idx];
      if (epub.open(b.path.c_str(), b.title, showBusy, &pos)) {
        renderBook();
        ui.present(true);
        return;
      }
    }
    showNotice("Couldn't reopen the book");
    return;
  }
  drawScreenUnderShade();
  ui.present();
}

// Applies a tap or drag on the reading shade to the draft settings.
void applyReadingHit(inkpop::ReadingHit hit, int value) {
  using inkpop::ReadingHit;
  switch (hit) {
    case ReadingHit::TextSize: draft.textSize = static_cast<uint8_t>(value); break;
    case ReadingHit::Margins: draft.margins = static_cast<uint8_t>(value); break;
    case ReadingHit::LineSpacing: draft.lineSpacing = static_cast<uint8_t>(value); break;
    case ReadingHit::Serif: draft.sans = false; break;
    case ReadingHit::Sans: draft.sans = true; break;
    case ReadingHit::Justify: draft.justify = true; break;
    case ReadingHit::Left: draft.justify = false; break;
    default: break;
  }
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
  if (++pageTurns % kSaveEveryPages == 0) saveReadingPosition();
  renderBook();
  ui.present();
}

void closeBook() {
  saveReadingPosition();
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

  // The reading shade (bottom) takes input first while it's open.
  if (readingShadeOpen) {
    using inkpop::ReadingHit;
    float px = 0, py = 0;
    if (input.wasTouchPressedAt(px, py)) {
      const freeink::ui::Point p = ui.touchToCanvas(px, py);
      const inkpop::ReadingTap hit = inkpop::readingShadeHit(ui, p.x, p.y);
      if (hit.hit == ReadingHit::TextSize || hit.hit == ReadingHit::Margins || hit.hit == ReadingHit::LineSpacing) {
        readingDrag = hit.hit;
        applyReadingHit(hit.hit, hit.value);
      }
    }
    if (readingDrag != ReadingHit::None) {
      float hx = 0, hy = 0;
      if (input.isTouchHeldAt(hx, hy)) {
        applyReadingHit(readingDrag, inkpop::readingSliderValue(ui, ui.touchToCanvas(hx, hy).x));
      } else {
        readingDrag = ReadingHit::None;  // finger lifted: show the new value
        showReadingShade();
      }
      delay(10);
      return;
    }
    if (power || home || (swiped && swipeEnd.y > swipeStart.y + 40)) {
      closeReadingShade();
    } else if (tapped) {
      const inkpop::ReadingTap hit = inkpop::readingShadeHit(ui, tap.x, tap.y);
      if (hit.hit == ReadingHit::Done || hit.hit == ReadingHit::Outside) {
        closeReadingShade();
      } else if (hit.hit != ReadingHit::None) {
        applyReadingHit(hit.hit, hit.value);
        showReadingShade();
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
      const inkpop::ShadeTap hit = inkpop::lightShadeHit(ui, p.x, p.y);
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
      const inkpop::ShadeTap hit = inkpop::lightShadeHit(ui, tap.x, tap.y);
      switch (hit.hit) {
        case inkpop::ShadeHit::None: break;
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
    draft = settings;
    showReadingShade();
    delay(10);
    return;
  }
  if (swiped && screen != Screen::Notice && inkpop::isPullDown(swipeStart.y, swipeEnd.y, ui.height())) {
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
      }
      break;
    }

    case Screen::Notice:
      if (left || right || power || home || tapped) showLibrary();
      break;
  }

  delay(10);
}
