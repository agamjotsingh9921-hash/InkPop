#include "ReaderMenu.h"

namespace inkpop {
namespace {

constexpr int16_t kPad = 22;
constexpr int16_t kBarH = 34;
constexpr int16_t kButtonH = 44;
constexpr int16_t kTabH = 58;
constexpr int16_t kSlop = 12;
constexpr int kVisibleMarks = 3;

int16_t top(const Ui& ui) { return static_cast<int16_t>(ui.height() - kMenuH); }
int16_t contentW(const Ui& ui) { return static_cast<int16_t>(ui.width() - 2 * kPad); }

Rect doneRect(const Ui& ui) { return Rect{static_cast<int16_t>(ui.width() - kPad - 96), static_cast<int16_t>(top(ui) + 20), 96, 38}; }
Rect tabRect(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>(ui.width() / 4);
  return Rect{static_cast<int16_t>(i * w), static_cast<int16_t>(ui.height() - kTabH), w, kTabH};
}
// Slider rows: 0 and 1 (label above, bar below).
Rect sliderRect(const Ui& ui, int row) {
  return Rect{kPad, static_cast<int16_t>(top(ui) + 108 + row * 82), contentW(ui), kBarH};
}
Rect segment(const Ui& ui, int i) {  // Serif | Sans   Justify | Left
  const int16_t half = static_cast<int16_t>((contentW(ui) - 16) / 2);
  const int16_t w = static_cast<int16_t>(half / 2);
  return Rect{static_cast<int16_t>(kPad + (i / 2) * (half + 16) + (i % 2) * w), static_cast<int16_t>(top(ui) + 268), w,
              kButtonH};
}
Rect wideButton(const Ui& ui, int16_t y) { return Rect{kPad, y, contentW(ui), kButtonH}; }
// Text tab: Portrait | Landscape.
Rect orientRect(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>(contentW(ui) / 2);
  return Rect{static_cast<int16_t>(kPad + i * w), static_cast<int16_t>(top(ui) + 336), w, kButtonH};
}
// Layout tab: the "Auto page turn" choices, five in a row.
Rect autoTurnRect(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>(contentW(ui) / kAutoTurnCount);
  return Rect{static_cast<int16_t>(kPad + i * w), static_cast<int16_t>(top(ui) + 356), w, kButtonH};
}
const char* const kAutoTurnLabels[kAutoTurnCount] = {"Off", "15s", "30s", "1 min", "2 min"};
Rect goRect(const Ui& ui) { return Rect{static_cast<int16_t>(ui.width() - kPad - 90), static_cast<int16_t>(top(ui) + 160), 90, kButtonH}; }
Rect markRow(const Ui& ui, int i) {
  return Rect{kPad, static_cast<int16_t>(top(ui) + 140 + i * 50), contentW(ui), 46};
}
Rect finishedRect(const Ui& ui) { return wideButton(ui, static_cast<int16_t>(top(ui) + 350)); }
// Marks tab: + Bookmark, Highlight, Look up.
Rect halfButton(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>((contentW(ui) - 2 * 10) / 3);
  return Rect{static_cast<int16_t>(kPad + i * (w + 10)), static_cast<int16_t>(top(ui) + 80), w, kButtonH};
}
Rect highlightsRect(const Ui& ui) { return wideButton(ui, static_cast<int16_t>(top(ui) + 296)); }
Rect markDelete(const Ui& ui, int i) {
  const Rect r = markRow(ui, i);
  return Rect{static_cast<int16_t>(r.x + r.width - 46), r.y, 46, r.height};
}

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 0) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

// Same look as the front light sliders: a slim track filled up to a round knob.
constexpr int16_t kTrackH = 14;
constexpr int16_t kKnobR = 14;

int valueAt(const Rect& bar, int16_t x, int lo) {
  // Matches where slider() draws the knob: the track's ends sit a knob-radius in.
  const int usable = bar.width - 2 * kKnobR;
  int v = lo + ((x - bar.x - kKnobR) * (100 - lo) + usable / 2) / usable;
  return v < lo ? lo : (v > 100 ? 100 : v);
}

void slider(Ui& ui, const Rect& bar, const char* label, const char* value, int fill, int lo = 1) {
  const int16_t lh = ui.lineHeight(FontUi);
  const Rect labelRow{bar.x, static_cast<int16_t>(bar.y - lh - 6), bar.width, lh};
  ui.text(labelRow, label, FontUi);
  ui.text(labelRow, value, FontUi, TextAlign::Right);
  ui.fill(bar, Color::White);
  if (fill < lo) fill = lo;
  if (fill > 100) fill = 100;
  const int16_t usable = static_cast<int16_t>(bar.width - 2 * kKnobR);
  const int16_t knobX = static_cast<int16_t>(bar.x + kKnobR + usable * (fill - lo) / (100 - lo));
  const Rect track{bar.x, static_cast<int16_t>(bar.y + (bar.height - kTrackH) / 2), bar.width, kTrackH};
  ui.canvas().fill(Rect{track.x, track.y, static_cast<int16_t>(knobX - track.x), track.height}, Paint::solid(Color::Black),
                   kTrackH / 2);
  ui.canvas().stroke(track, Paint::solid(Color::Black), 2, kTrackH / 2);
  const Rect knob{static_cast<int16_t>(knobX - kKnobR), static_cast<int16_t>(bar.y + bar.height / 2 - kKnobR),
                  static_cast<int16_t>(2 * kKnobR), static_cast<int16_t>(2 * kKnobR)};
  ui.canvas().fill(knob, Paint::solid(Color::White), kKnobR);
  ui.canvas().stroke(knob, Paint::solid(Color::Black), 3, kKnobR);
}

void button(Ui& ui, const Rect& r, const char* label, bool filled, bool round = false) {
  const uint8_t radius = round ? static_cast<uint8_t>(r.height / 2) : 0;
  if (filled) {
    ui.canvas().fill(r, Paint::solid(Color::Black), radius);
  } else {
    ui.canvas().stroke(r, Paint::solid(Color::Black), 2, radius);
  }
  const int16_t lh = ui.lineHeight(FontUi);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label, FontUi, TextAlign::Center,
          filled);
}

void textTab(Ui& ui, const MenuState& st) {
  char v[8];
  snprintf(v, sizeof(v), "%d", st.draft.textSize);
  slider(ui, sliderRect(ui, 0), "Text size", v, st.draft.textSize);
  snprintf(v, sizeof(v), "%d", st.draft.lineSpacing);
  slider(ui, sliderRect(ui, 1), "Line spacing", v, st.draft.lineSpacing);
  button(ui, segment(ui, 0), "Serif", !st.draft.sans);
  button(ui, segment(ui, 1), "Sans", st.draft.sans);
  button(ui, segment(ui, 2), "Justify", st.draft.justify);
  button(ui, segment(ui, 3), "Left", !st.draft.justify);
  button(ui, orientRect(ui, 0), "Portrait", !st.draft.landscape);
  button(ui, orientRect(ui, 1), "Landscape", st.draft.landscape);
}

void layoutTab(Ui& ui, const MenuState& st) {
  char v[8];
  snprintf(v, sizeof(v), "%d", st.draft.margins);
  slider(ui, sliderRect(ui, 0), "Margins", v, st.draft.margins);
  snprintf(v, sizeof(v), "%d", st.draft.paragraphSpacing);
  slider(ui, sliderRect(ui, 1), "Paragraph spacing", v, st.draft.paragraphSpacing);
  button(ui, wideButton(ui, static_cast<int16_t>(top(ui) + 268)), "Reset layout", false);
  ui.text(Rect{kPad, static_cast<int16_t>(top(ui) + 324), contentW(ui), ui.lineHeight(FontUi)}, "Auto page turn", FontUi);
  for (int i = 0; i < kAutoTurnCount; ++i) button(ui, autoTurnRect(ui, i), kAutoTurnLabels[i], st.autoTurn == i);
}

void gotoTab(Ui& ui, const MenuState& st) {
  char v[8];
  snprintf(v, sizeof(v), "%d%%", st.gotoPercent);
  const Rect bar{kPad, static_cast<int16_t>(top(ui) + 108), contentW(ui), kBarH};
  slider(ui, bar, "Go to", v, st.gotoPercent, 0);
  button(ui, goRect(ui), "Go", true, true);
  char chapters[40];
  snprintf(chapters, sizeof(chapters), "Chapters (%u)", static_cast<unsigned>(st.chapterCount));
  button(ui, wideButton(ui, static_cast<int16_t>(top(ui) + 228)), chapters, false);
  button(ui, wideButton(ui, static_cast<int16_t>(top(ui) + 330)), "Search in book", false);
  if (st.chapter != nullptr && st.chapter[0] != '\0') {
    char now[96];
    snprintf(now, sizeof(now), "Now reading: %s", st.chapter);
    ui.text(Rect{kPad, static_cast<int16_t>(top(ui) + 290), contentW(ui), ui.lineHeight(FontSmall)}, now, FontSmall);
  }
}

void marksTab(Ui& ui, const MenuState& st) {
  button(ui, halfButton(ui, 0), "+ Bookmark", true);
  button(ui, halfButton(ui, 1), "Highlight", true);
  button(ui, halfButton(ui, 2), "Look up", true);
  char hl[32];
  snprintf(hl, sizeof(hl), "Highlights (%d)", st.highlightCount);
  button(ui, highlightsRect(ui), hl, false);
  button(ui, finishedRect(ui), st.finished ? ui.hint("Finished!  (tap to undo)", "Finished!  (OK to undo)") : "Mark book as finished",
         st.finished, true);
  const size_t n = st.marks != nullptr ? st.marks->size() : 0;
  if (n == 0) {
    ui.text(Rect{kPad, static_cast<int16_t>(top(ui) + 160), contentW(ui), ui.lineHeight(FontSmall)},
            "No bookmarks yet", FontSmall, TextAlign::Center);
    return;
  }
  // Newest first.
  for (int i = 0; i < kVisibleMarks && i < static_cast<int>(n); ++i) {
    const Bookmark& m = (*st.marks)[n - 1 - i];
    const Rect r = markRow(ui, i);
    char label[48];
    snprintf(label, sizeof(label), "Bookmark at %d%%", m.percent);
    ui.text(Rect{static_cast<int16_t>(r.x + 8), static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontUi)) / 2),
                 static_cast<int16_t>(r.width - 60), ui.lineHeight(FontUi)},
            label, FontUi);
    ui.text(Rect{markDelete(ui, i).x, static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontUi)) / 2), 46,
                 ui.lineHeight(FontUi)},
            "x", FontUi, TextAlign::Center);
    ui.hline(r.x, static_cast<int16_t>(r.y + r.height), r.width);
  }
}

}  // namespace

bool isPullUp(int16_t startY, int16_t endY, int16_t screenH) {
  return startY > screenH - screenH / 8 && startY - endY > screenH / 8;
}

void drawReaderMenu(Ui& ui, const MenuState& st) {
  const int16_t w = ui.width();
  const int16_t t = top(ui);
  ui.fill(Rect{0, t, w, kMenuH}, Color::White);
  ui.fill(Rect{0, t, w, 3}, Color::Black);
  ui.canvas().fill(Rect{static_cast<int16_t>(w / 2 - 30), static_cast<int16_t>(t + 9), 60, 6}, Paint::solid(Color::Black), 3);

  const char* titles[4] = {"Text", "Layout", "Go to", "Bookmarks"};
  const int tab = static_cast<int>(st.tab);
  ui.text(Rect{kPad, static_cast<int16_t>(t + 26), 260, ui.lineHeight(FontUi)}, titles[tab], FontUi);
  button(ui, doneRect(ui), "Done", true, true);

  switch (st.tab) {
    case MenuTab::Text: textTab(ui, st); break;
    case MenuTab::Layout: layoutTab(ui, st); break;
    case MenuTab::GoTo: gotoTab(ui, st); break;
    case MenuTab::Marks: marksTab(ui, st); break;
  }

  // Focus frame (buttons-only readers).
  if (st.showFocus) {
    const std::vector<MenuItem> items = menuItems(ui, st);
    if (st.focus >= 0 && st.focus < static_cast<int>(items.size())) {
      const Rect r = items[st.focus].rect;
      ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 6), static_cast<int16_t>(r.y - 6),
                              static_cast<int16_t>(r.width + 12), static_cast<int16_t>(r.height + 12)},
                         Paint::solid(Color::Black), 3, 8);
    }
    ui.text(Rect{kPad, static_cast<int16_t>(top(ui) + 51), contentW(ui), ui.lineHeight(FontSmall)},
            isMenuSlider(items[st.focus < static_cast<int>(items.size()) ? st.focus : 0].hit)
                ? "Up/Down: move   Left/Right: change   Back: close"
                : "Up/Down: move   OK: choose   Left/Right: tab",
            FontSmall);
  }

  // Tab bar.
  const char* tabs[4] = {"Text", "Layout", "Go to", "Marks"};
  ui.hline(0, static_cast<int16_t>(ui.height() - kTabH), w, 2);
  for (int i = 0; i < 4; ++i) {
    const Rect r = tabRect(ui, i);
    const bool on = i == tab;
    if (on) ui.fill(Rect{static_cast<int16_t>(r.x + 6), static_cast<int16_t>(r.y + 8), static_cast<int16_t>(r.width - 12), static_cast<int16_t>(r.height - 14)}, Color::Black);
    const int16_t lh = ui.lineHeight(FontUi);
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + 8 + (r.height - 14 - lh) / 2), r.width, lh}, tabs[i], FontUi,
            TextAlign::Center, on);
  }
}

std::vector<MenuItem> menuItems(const Ui& ui, const MenuState& st) {
  std::vector<MenuItem> items;
  auto add = [&](MenuHit h, const Rect& r, int index = 0) { items.push_back(MenuItem{h, index, r}); };
  switch (st.tab) {
    case MenuTab::Text:
      add(MenuHit::TextSize, sliderRect(ui, 0));
      add(MenuHit::LineSpacing, sliderRect(ui, 1));
      add(MenuHit::Serif, segment(ui, 0));
      add(MenuHit::Sans, segment(ui, 1));
      add(MenuHit::Justify, segment(ui, 2));
      add(MenuHit::Left, segment(ui, 3));
      add(MenuHit::Portrait, orientRect(ui, 0));
      add(MenuHit::Landscape, orientRect(ui, 1));
      break;
    case MenuTab::Layout:
      add(MenuHit::Margins, sliderRect(ui, 0));
      add(MenuHit::ParagraphSpacing, sliderRect(ui, 1));
      add(MenuHit::ResetLayout, wideButton(ui, static_cast<int16_t>(top(ui) + 268)));
      for (int i = 0; i < kAutoTurnCount; ++i) add(MenuHit::AutoTurn, autoTurnRect(ui, i), i);
      break;
    case MenuTab::GoTo:
      add(MenuHit::GotoPercent, Rect{kPad, static_cast<int16_t>(top(ui) + 108), contentW(ui), kBarH});
      add(MenuHit::Go, goRect(ui));
      add(MenuHit::Chapters, wideButton(ui, static_cast<int16_t>(top(ui) + 228)));
      add(MenuHit::Search, wideButton(ui, static_cast<int16_t>(top(ui) + 330)));
      break;
    case MenuTab::Marks: {
      add(MenuHit::AddMark, halfButton(ui, 0));
      add(MenuHit::Highlight, halfButton(ui, 1));
      add(MenuHit::LookUp, halfButton(ui, 2));
      const int n = st.marks != nullptr ? static_cast<int>(st.marks->size()) : 0;
      for (int i = 0; i < kVisibleMarks && i < n; ++i) add(MenuHit::Mark, markRow(ui, i), n - 1 - i);
      add(MenuHit::Highlights, highlightsRect(ui));
      add(MenuHit::Finished, finishedRect(ui));
      break;
    }
  }
  add(MenuHit::Done, doneRect(ui));
  return items;
}

namespace {
int sliderValue(const MenuState& st, MenuHit h) {
  switch (h) {
    case MenuHit::TextSize: return st.draft.textSize;
    case MenuHit::LineSpacing: return st.draft.lineSpacing;
    case MenuHit::Margins: return st.draft.margins;
    case MenuHit::ParagraphSpacing: return st.draft.paragraphSpacing;
    case MenuHit::GotoPercent: return st.gotoPercent;
    default: return 0;
  }
}
}  // namespace

MenuTap menuItemTap(const MenuState& st, const MenuItem& item) {
  MenuTap t;
  t.hit = item.hit;
  t.index = item.index;
  t.value = sliderValue(st, item.hit);
  return t;
}

MenuTap menuSliderStep(const MenuState& st, const MenuItem& item, int direction) {
  MenuTap t = menuItemTap(st, item);
  const int lo = item.hit == MenuHit::GotoPercent ? 0 : 1;
  int v = t.value + direction * 5;
  if (direction > 0 && t.value == 1) v = 5;  // 1 -> 5 -> 10 ...
  t.value = v < lo ? lo : (v > 100 ? 100 : v);
  return t;
}

bool isMenuSlider(MenuHit hit) {
  return hit == MenuHit::TextSize || hit == MenuHit::LineSpacing || hit == MenuHit::Margins ||
         hit == MenuHit::ParagraphSpacing || hit == MenuHit::GotoPercent;
}

int menuSliderValue(const Ui& ui, MenuHit slider, int16_t x) {
  const Rect bar = sliderRect(ui, 0);  // all sliders share the same width and x
  return valueAt(bar, x, slider == MenuHit::GotoPercent ? 0 : 1);
}

MenuTap readerMenuHit(const Ui& ui, const MenuState& st, int16_t x, int16_t y) {
  MenuTap tap;
  if (y < top(ui)) {
    tap.hit = MenuHit::Outside;
    return tap;
  }
  if (inside(doneRect(ui), x, y, 8)) {
    tap.hit = MenuHit::Done;
    return tap;
  }
  for (int i = 0; i < 4; ++i) {
    if (inside(tabRect(ui, i), x, y)) {
      tap.hit = MenuHit::Tab;
      tap.index = i;
      return tap;
    }
  }
  auto sliderHit = [&](int row, MenuHit h, int lo) {
    if (!inside(sliderRect(ui, row), x, y, kSlop)) return false;
    tap.hit = h;
    tap.value = valueAt(sliderRect(ui, row), x, lo);
    return true;
  };
  switch (st.tab) {
    case MenuTab::Text: {
      if (sliderHit(0, MenuHit::TextSize, 1) || sliderHit(1, MenuHit::LineSpacing, 1)) return tap;
      const MenuHit segs[4] = {MenuHit::Serif, MenuHit::Sans, MenuHit::Justify, MenuHit::Left};
      for (int i = 0; i < 4; ++i) {
        if (inside(segment(ui, i), x, y, 6)) tap.hit = segs[i];
      }
      if (inside(orientRect(ui, 0), x, y, 6)) tap.hit = MenuHit::Portrait;
      if (inside(orientRect(ui, 1), x, y, 6)) tap.hit = MenuHit::Landscape;
      return tap;
    }
    case MenuTab::Layout:
      if (sliderHit(0, MenuHit::Margins, 1) || sliderHit(1, MenuHit::ParagraphSpacing, 1)) return tap;
      if (inside(wideButton(ui, static_cast<int16_t>(top(ui) + 268)), x, y)) tap.hit = MenuHit::ResetLayout;
      for (int i = 0; i < kAutoTurnCount; ++i) {
        if (inside(autoTurnRect(ui, i), x, y, 4)) {
          tap.hit = MenuHit::AutoTurn;
          tap.index = i;
        }
      }
      return tap;
    case MenuTab::GoTo:
      if (inside(goRect(ui), x, y, 6)) {
        tap.hit = MenuHit::Go;
        return tap;
      }
      if (sliderHit(0, MenuHit::GotoPercent, 0)) return tap;
      if (inside(wideButton(ui, static_cast<int16_t>(top(ui) + 228)), x, y)) tap.hit = MenuHit::Chapters;
      if (inside(wideButton(ui, static_cast<int16_t>(top(ui) + 330)), x, y)) tap.hit = MenuHit::Search;
      return tap;
    case MenuTab::Marks: {
      if (inside(halfButton(ui, 0), x, y)) {
        tap.hit = MenuHit::AddMark;
        return tap;
      }
      if (inside(halfButton(ui, 2), x, y)) {
        tap.hit = MenuHit::LookUp;
        return tap;
      }
      if (inside(halfButton(ui, 1), x, y)) {
        tap.hit = MenuHit::Highlight;
        return tap;
      }
      if (inside(highlightsRect(ui), x, y)) {
        tap.hit = MenuHit::Highlights;
        return tap;
      }
      if (inside(finishedRect(ui), x, y)) {
        tap.hit = MenuHit::Finished;
        return tap;
      }
      const int n = st.marks != nullptr ? static_cast<int>(st.marks->size()) : 0;
      for (int i = 0; i < kVisibleMarks && i < n; ++i) {
        if (inside(markRow(ui, i), x, y)) {
          tap.hit = inside(markDelete(ui, i), x, y) ? MenuHit::DeleteMark : MenuHit::Mark;
          tap.index = n - 1 - i;  // rows show newest first
          return tap;
        }
      }
      return tap;
    }
  }
  return tap;
}

}  // namespace inkpop
