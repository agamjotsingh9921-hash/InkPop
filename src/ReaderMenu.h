#pragma once
// The reader menu: slides up from the bottom while reading, with four tabs.
//   Text    - text size, line spacing, Serif/Sans, Justify/Left, Portrait/Landscape
//   Layout  - margins, paragraph spacing, reset, auto page turn
//   Go to   - "Go to %" slider and the chapter list
//   Marks   - bookmarks, highlights, mark the book finished

#include <vector>

#include "Bookmarks.h"
#include "ReadingSettings.h"
#include "Ui.h"

namespace inkpop {

enum class MenuTab : uint8_t { Text, Layout, GoTo, Marks };

struct MenuState {
  MenuTab tab = MenuTab::Text;
  ReadingSettings draft;     // applied when the menu closes
  int gotoPercent = 0;       // value on the Go to slider
  const char* chapter = "";  // current chapter's name
  size_t chapterCount = 0;
  const std::vector<Bookmark>* marks = nullptr;
  bool finished = false;     // the book is marked as finished
  int highlightCount = 0;
  int autoTurn = 0;  // auto page turn: index into kAutoTurnLabels (0 = off)
  // Buttons-only readers (no touch): the item that has the focus frame.
  bool showFocus = false;
  int focus = 0;
};

constexpr int16_t kMenuH = 470;

// Auto page turn choices: off, then seconds per page.
constexpr int kAutoTurnCount = 5;
constexpr uint16_t kAutoTurnSeconds[kAutoTurnCount] = {0, 15, 30, 60, 120};

// A swipe that starts near the bottom edge and moves up opens the menu.
bool isPullUp(int16_t startY, int16_t endY, int16_t screenH);

void drawReaderMenu(Ui& ui, const MenuState& state);

enum class MenuHit : uint8_t {
  None,
  Outside,
  Done,
  Tab,  // index = tab
  TextSize,
  LineSpacing,
  Margins,
  ParagraphSpacing,
  Serif,
  Sans,
  Justify,
  Left,
  ResetLayout,
  GotoPercent,
  Go,
  Chapters,
  AddMark,
  Mark,  // index = bookmark
  DeleteMark,  // index = bookmark
  Finished,    // toggle "finished"
  Highlight,   // start selecting words to highlight
  Highlights,  // open the list of highlights
  AutoTurn,    // index = choice in kAutoTurnSeconds
  Search,      // open "Search in book"
  LookUp,      // pick a word to look up in the dictionary
  Portrait,    // read upright
  Landscape,   // read with the screen turned sideways
};

struct MenuTap {
  MenuHit hit = MenuHit::None;
  int value = 0;  // slider value
  int index = 0;  // tab or bookmark
};
MenuTap readerMenuHit(const Ui& ui, const MenuState& state, int16_t x, int16_t y);

// Buttons-only control: the items of the current tab in focus order (the
// "Done" button last), each as the tap it stands for.
struct MenuItem {
  MenuHit hit;
  int index;
  Rect rect;
};
std::vector<MenuItem> menuItems(const Ui& ui, const MenuState& state);
// The tap for pressing OK on an item (sliders: no change).
MenuTap menuItemTap(const MenuState& state, const MenuItem& item);
// The tap for moving a slider item one step left (-1) or right (+1).
MenuTap menuSliderStep(const MenuState& state, const MenuItem& item, int direction);

// True for the hits that are sliders (they can be dragged).
bool isMenuSlider(MenuHit hit);
// Slider value for a finger at `x` (dragging).
int menuSliderValue(const Ui& ui, MenuHit slider, int16_t x);

}  // namespace inkpop
