#include "LibraryScreen.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
constexpr int16_t kScrollBarW = 6;
}  // namespace

int16_t listTop(bool hasChips) { return static_cast<int16_t>(kLibraryHeaderH + (hasChips ? kChipRowH : 0)); }

int libraryRowsPerPage(const Ui& ui, bool hasChips) {
  return (ui.height() - listTop(hasChips) - kLibraryFooterH) / kLibraryRowH;
}

namespace {
Rect chipRect(const Ui& ui, int count, int i) {
  const int16_t gap = 8;
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - gap * (count - 1)) / count);
  return Rect{static_cast<int16_t>(kPad + i * (w + gap)), static_cast<int16_t>(kLibraryHeaderH + 4), w, 38};
}
}  // namespace

int chipAt(const Ui& ui, int chipCount, int16_t x, int16_t y) {
  for (int i = 0; i < chipCount; ++i) {
    const Rect r = chipRect(ui, chipCount, i);
    if (x >= r.x && x < r.x + r.width && y >= r.y - 4 && y < r.y + r.height + 4) return i;
  }
  return -1;
}

void drawList(Ui& ui, const ListView& view, const std::vector<ListRow>& rows, int selected, int& topRow) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  const int n = static_cast<int>(rows.size());
  constexpr int16_t kTitleY = kStatusBarH + 22;
  const bool hasChips = view.chips != nullptr && view.chipCount > 0;
  const int perPage = libraryRowsPerPage(ui, hasChips);

  // Header: optional back arrow, title, subtitle.
  int16_t x = kPad;
  if (view.backArrow) {
    ui.text(Rect{x, kTitleY, 30, ui.lineHeight(FontTitle)}, "<", FontTitle);
    x = static_cast<int16_t>(x + 30);
  }
  ui.text(Rect{x, kTitleY, static_cast<int16_t>(w - x - kPad), ui.lineHeight(FontTitle)}, view.title, FontTitle);
  const int16_t titleW = ui.textWidth(FontTitle, view.title);
  if (view.corner != nullptr) {
    ui.text(Rect{kPad, static_cast<int16_t>(kTitleY + 12), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)}, view.corner, FontSmall,
            TextAlign::Right);
  }
  if (view.subtitle != nullptr && x + titleW + 14 < w - kPad - 60) {
    ui.text(Rect{static_cast<int16_t>(x + titleW + 14), static_cast<int16_t>(kTitleY + 12), static_cast<int16_t>(w - kPad - (x + titleW + 14)),
                 ui.lineHeight(FontSmall)},
            view.subtitle, FontSmall);
  }
  ui.hline(kPad, kLibraryHeaderH - 6, static_cast<int16_t>(w - 2 * kPad), 2);

  if (hasChips) {
    for (int i = 0; i < view.chipCount; ++i) {
      const Rect r = chipRect(ui, view.chipCount, i);
      const bool on = i == view.chipSelected;
      if (on) {
        ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
      } else {
        ui.canvas().stroke(r, Paint::solid(Color::Black), 1, static_cast<uint8_t>(r.height / 2));
      }
      ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontSmall)) / 2), r.width,
                   ui.lineHeight(FontSmall)},
              view.chips[i], FontSmall, TextAlign::Center, on);
    }
  }
  const Rect body{kPad, listTop(hasChips), static_cast<int16_t>(w - 2 * kPad - kScrollBarW - 8),
                  static_cast<int16_t>(perPage * kLibraryRowH)};
  if (n == 0) {
    if (view.empty != nullptr) {
      ui.text(Rect{kPad, static_cast<int16_t>(body.y + 120), static_cast<int16_t>(w - 2 * kPad), 30}, view.empty,
              FontUi, TextAlign::Center);
    }
  } else {
    if (selected < topRow) topRow = selected;
    if (selected >= topRow + perPage) topRow = selected - perPage + 1;
    if (topRow > n - perPage) topRow = n - perPage > 0 ? n - perPage : 0;
    for (int r = 0; r < perPage && topRow + r < n; ++r) {
      const int idx = topRow + r;
      const ListRow& item = rows[idx];
      const bool sel = idx == selected;
      const Rect row{body.x, static_cast<int16_t>(body.y + r * kLibraryRowH), body.width, kLibraryRowH};
      if (sel) {
        ui.fill(Rect{row.x, static_cast<int16_t>(row.y + 4), row.width, static_cast<int16_t>(kLibraryRowH - 8)},
                Color::Black);
      }
      const char* tag = item.tag != nullptr ? item.tag : "";
      const int16_t tagW = ui.textWidth(FontSmall, tag);
      const int16_t textY = static_cast<int16_t>(row.y + (kLibraryRowH - ui.lineHeight(FontUi)) / 2);
      ui.text(Rect{static_cast<int16_t>(row.x + 12), textY, static_cast<int16_t>(row.width - tagW - 36),
                   ui.lineHeight(FontUi)},
              item.label, FontUi, TextAlign::Left, sel);
      ui.text(Rect{static_cast<int16_t>(row.x + 12), static_cast<int16_t>(textY + 3),
                   static_cast<int16_t>(row.width - 24), ui.lineHeight(FontSmall)},
              tag, FontSmall, TextAlign::Right, sel);
      if (!sel) ui.hline(row.x, static_cast<int16_t>(row.y + kLibraryRowH - 1), row.width);
    }

    // Scroll bar: a thin track with a thumb showing which part of the list is visible.
    if (n > perPage) {
      const Rect track{static_cast<int16_t>(w - kPad - kScrollBarW), body.y, kScrollBarW, body.height};
      ui.canvas().stroke(track, Paint::solid(Color::Black), 1, 3);
      const int16_t thumbH = static_cast<int16_t>(track.height * perPage / n);
      const int16_t thumbY = static_cast<int16_t>(track.y + (track.height - thumbH) * topRow / (n - perPage));
      ui.canvas().fill(Rect{track.x, thumbY, kScrollBarW, thumbH < 20 ? 20 : thumbH}, Paint::solid(Color::Black), 3);
    }
  }

  // Footer: hint on the left, "page 1 of 3" on the right.
  const int16_t fy = static_cast<int16_t>(ui.height() - kLibraryFooterH + 10);
  const int16_t fh = ui.lineHeight(FontSmall);
  char page[32] = "";
  if (n > perPage) {
    const int pages = (n + perPage - 1) / perPage;
    int current = (topRow + perPage - 1) / perPage + 1;  // the last page may overlap the one before
    if (current > pages) current = pages;
    snprintf(page, sizeof(page), "page %d of %d", current, pages);
  }
  const int16_t pageW = ui.textWidth(FontSmall, page);
  ui.text(Rect{kPad, fy, static_cast<int16_t>(w - 2 * kPad - pageW - 12), fh}, view.hint, FontSmall);
  ui.text(Rect{kPad, fy, static_cast<int16_t>(w - 2 * kPad), fh}, page, FontSmall, TextAlign::Right);
}

}  // namespace inkpop
