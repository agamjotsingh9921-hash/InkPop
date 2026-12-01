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
Rect goRect(const Ui& ui) { return Rect{static_cast<int16_t>(ui.width() - kPad - 90), static_cast<int16_t>(top(ui) + 160), 90, kButtonH}; }
Rect markRow(const Ui& ui, int i) {
  return Rect{kPad, static_cast<int16_t>(top(ui) + 140 + i * 50), contentW(ui), 46};
}
Rect finishedRect(const Ui& ui) { return wideButton(ui, static_cast<int16_t>(top(ui) + 350)); }
Rect halfButton(const Ui& ui, int i) {
  const int16_t w = static_cast<int16_t>((contentW(ui) - 12) / 2);
  return Rect{static_cast<int16_t>(kPad + i * (w + 12)), static_cast<int16_t>(top(ui) + 80), w, kButtonH};
}
Rect highlightsRect(const Ui& ui) { return wideButton(ui, static_cast<int16_t>(top(ui) + 296)); }
Rect markDelete(const Ui& ui, int i) {
  const Rect r = markRow(ui, i);
  return Rect{static_cast<int16_t>(r.x + r.width - 46), r.y, 46, r.height};
}

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 0) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

int valueAt(const Rect& bar, int16_t x, int lo) {
  int v = lo + ((x - bar.x) * (100 - lo) + bar.width / 2) / bar.width;
  return v < lo ? lo : (v > 100 ? 100 : v);
}

void slider(Ui& ui, const Rect& bar, const char* label, const char* value, int fill) {
  const int16_t lh = ui.lineHeight(FontUi);
  const Rect labelRow{bar.x, static_cast<int16_t>(bar.y - lh - 6), bar.width, lh};
  ui.text(labelRow, label, FontUi);
  ui.text(labelRow, value, FontUi, TextAlign::Right);
  ui.canvas().fill(bar, Paint::solid(Color::White), kBarH / 2);
  const int16_t filled = static_cast<int16_t>(bar.width * fill / 100);
  ui.canvas().fill(Rect{bar.x, bar.y, filled < kBarH ? kBarH : filled, bar.height}, Paint::solid(Color::Black), kBarH / 2);
  ui.canvas().stroke(bar, Paint::solid(Color::Black), 2, kBarH / 2);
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
}

void layoutTab(Ui& ui, const MenuState& st) {
  char v[8];
  snprintf(v, sizeof(v), "%d", st.draft.margins);
  slider(ui, sliderRect(ui, 0), "Margins", v, st.draft.margins);
  snprintf(v, sizeof(v), "%d", st.draft.paragraphSpacing);
  slider(ui, sliderRect(ui, 1), "Paragraph spacing", v, st.draft.paragraphSpacing);
  button(ui, wideButton(ui, static_cast<int16_t>(top(ui) + 268)), "Reset layout", false);
}

void gotoTab(Ui& ui, const MenuState& st) {
  char v[8];
  snprintf(v, sizeof(v), "%d%%", st.gotoPercent);
  const Rect bar{kPad, static_cast<int16_t>(top(ui) + 108), contentW(ui), kBarH};
  slider(ui, bar, "Go to", v, st.gotoPercent);
  button(ui, goRect(ui), "Go", true, true);
  char chapters[40];
  snprintf(chapters, sizeof(chapters), "Chapters (%u)", static_cast<unsigned>(st.chapterCount));
  button(ui, wideButton(ui, static_cast<int16_t>(top(ui) + 228)), chapters, false);
  if (st.chapter != nullptr && st.chapter[0] != '\0') {
    char now[96];
    snprintf(now, sizeof(now), "Now reading: %s", st.chapter);
    ui.text(Rect{kPad, static_cast<int16_t>(top(ui) + 290), contentW(ui), ui.lineHeight(FontSmall)}, now, FontSmall);
  }
}

void marksTab(Ui& ui, const MenuState& st) {
  button(ui, halfButton(ui, 0), "+ Bookmark", true);
  button(ui, halfButton(ui, 1), "Highlight text", true);
  char hl[32];
  snprintf(hl, sizeof(hl), "Highlights (%d)", st.highlightCount);
  button(ui, highlightsRect(ui), hl, false);
  button(ui, finishedRect(ui), st.finished ? "Finished!  (tap to undo)" : "Mark book as finished",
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
      return tap;
    }
    case MenuTab::Layout:
      if (sliderHit(0, MenuHit::Margins, 1) || sliderHit(1, MenuHit::ParagraphSpacing, 1)) return tap;
      if (inside(wideButton(ui, static_cast<int16_t>(top(ui) + 268)), x, y)) tap.hit = MenuHit::ResetLayout;
      return tap;
    case MenuTab::GoTo:
      if (inside(goRect(ui), x, y, 6)) {
        tap.hit = MenuHit::Go;
        return tap;
      }
      if (sliderHit(0, MenuHit::GotoPercent, 0)) return tap;
      if (inside(wideButton(ui, static_cast<int16_t>(top(ui) + 228)), x, y)) tap.hit = MenuHit::Chapters;
      return tap;
    case MenuTab::Marks: {
      if (inside(halfButton(ui, 0), x, y)) {
        tap.hit = MenuHit::AddMark;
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
