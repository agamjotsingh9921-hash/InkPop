#pragma once
// The reader menu: slides up from the bottom while reading, with four tabs.
//   Text    - text size, line spacing, Serif/Sans, Justify/Left
//   Layout  - margins, paragraph spacing, reset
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
};

constexpr int16_t kMenuH = 470;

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
};

struct MenuTap {
  MenuHit hit = MenuHit::None;
  int value = 0;  // slider value
  int index = 0;  // tab or bookmark
};
MenuTap readerMenuHit(const Ui& ui, const MenuState& state, int16_t x, int16_t y);

// True for the hits that are sliders (they can be dragged).
bool isMenuSlider(MenuHit hit);
// Slider value for a finger at `x` (dragging).
int menuSliderValue(const Ui& ui, MenuHit slider, int16_t x);

}  // namespace inkpop
