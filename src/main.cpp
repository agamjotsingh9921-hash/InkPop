// InkPop 0.2: book list and TXT reading.
//
// Screens: splash -> library (books on the SD card) -> reader.
// X4 Pro controls:
//   Library: Left/Right move, tap a book or press Power to open.
//   Reader:  Right / tap right side = next page, Left / tap left side = previous,
//            tap the top of the screen, the Home key or press Power = back to library.
//   Anywhere: hold Power for 1 second to sleep.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <XteinkDetect.h>

#include "Library.h"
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

namespace {

constexpr unsigned long kSleepHoldMs = 1000;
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

enum class Screen : uint8_t { Library, Reader, Notice };
Screen screen = Screen::Library;
int selected = 0;
int topRow = 0;
String notice;  // message shown on the Notice screen

void showImage(const uint8_t* image) {
  memcpy(display.getFrameBuffer(), image, min<size_t>(display.getBufferSize(), sizeof(kSplashScreen)));
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
}

[[noreturn]] void goToSleep() {
  Serial.println("[inkpop] going to sleep");
  reader.close();
  showImage(kSleepScreen);
  display.deepSleep();
  input.prepareForDeepSleep();
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::deepSleepUntilPowerButton();
}

// ---------------------------------------------------------------- library

void showLibrary(bool full = false) {
  screen = Screen::Library;
  inkpop::drawLibrary(ui, library, selected, topRow);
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

void openSelected() {
  const auto& books = library.books();
  if (selected < 0 || selected >= static_cast<int>(books.size())) return;
  const Book& b = books[selected];
  if (b.format == BookFormat::Epub) {
    showNotice("EPUB books arrive in InkPop 0.3");
    return;
  }
  if (!reader.open(b.path.c_str(), b.title)) {
    showNotice("Couldn't open this book");
    return;
  }
  screen = Screen::Reader;
  reader.render(ui);
  ui.present(true);
}

void moveSelection(int delta) {
  const int n = static_cast<int>(library.books().size());
  if (n == 0) return;
  selected = (selected + delta + n) % n;
  showLibrary();
}

// ----------------------------------------------------------------- reader

void turnPage(bool forward) {
  const bool moved = forward ? reader.nextPage() : reader.prevPage();
  if (!moved) return;
  reader.render(ui);
  ui.present();
}

void closeBook() {
  reader.close();
  showLibrary(true);
}

}  // namespace

void setup() {
  // Must come first: the X4 Pro's power latch (GPIO1) keeps the board on and
  // powers the touch controller.
  BoardConfig::holdPowerRails();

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
  library.scan();
  showLibrary(true);
}

void loop() {
  input.update();

  if (input.isPressed(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() >= kSleepHoldMs) {
    goToSleep();
  }

  const bool left = input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_LEFT);
  const bool right = input.wasPressed(InputManager::BTN_DOWN) || input.wasPressed(InputManager::BTN_RIGHT);
  const bool power = input.wasReleased(InputManager::BTN_POWER) && input.getPowerButtonHeldTime() < kSleepHoldMs;
  const bool home = input.wasHomeKeyTapped() || input.wasPressed(InputManager::BTN_BACK);
  float nx = 0, ny = 0;
  const bool tapped = input.wasTouchTap(nx, ny);
  const freeink::ui::Point tap = tapped ? ui.touchToCanvas(nx, ny) : freeink::ui::Point{};

  switch (screen) {
    case Screen::Library:
      if (left) {
        moveSelection(-1);
      } else if (right) {
        moveSelection(+1);
      } else if (power || input.wasPressed(InputManager::BTN_CONFIRM)) {
        openSelected();
      } else if (tapped && tap.y >= kLibraryHeaderH && tap.y < ui.height() - kLibraryFooterH) {
        const int idx = topRow + (tap.y - kLibraryHeaderH) / kLibraryRowH;
        if (idx < static_cast<int>(library.books().size())) {
          selected = idx;
          openSelected();
        }
      }
      break;

    case Screen::Reader:
      if (home || power || (tapped && tap.y < ui.height() / 6)) {
        closeBook();
      } else if (right || (tapped && tap.x >= ui.width() / 2)) {
        turnPage(true);
      } else if (left || (tapped && tap.x < ui.width() / 2)) {
        turnPage(false);
      }
      break;

    case Screen::Notice:
      if (left || right || power || home || tapped) showLibrary();
      break;
  }

  delay(10);
}
