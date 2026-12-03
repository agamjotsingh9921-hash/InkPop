#include "ShelfScreen.h"

#include "Covers.h"
#include "LibraryScreen.h"

namespace inkpop {
namespace {

constexpr int16_t kPad = 16;
constexpr int16_t kPillY = kLibraryHeaderH + 4;
constexpr int16_t kPillH = 42;
constexpr int16_t kShelvesY = kPillY + kPillH + 12;
constexpr int16_t kShelfH = 262;
constexpr int16_t kLabelH = 30;
constexpr int16_t kCoverW = 96;
constexpr int16_t kCoverH = 160;
constexpr int16_t kAllW = 48;       // the slim "All" tile at the end of a shelf
constexpr int16_t kTitleLines = 2;  // book title under each cover

constexpr int16_t kGridCellW = 112;
constexpr int16_t kGridCellH = 196;
constexpr int16_t kGridCoverW = 84;
constexpr int16_t kGridCoverH = 140;

int pillCount(const ShelvesView& v) { return v.hasContinue ? 3 : 2; }

Rect pillRect(const Ui& ui, const ShelvesView& v, int i) {
  const int n = pillCount(v);
  const int16_t gap = 10;
  const int16_t w = static_cast<int16_t>((ui.width() - 2 * kPad - gap * (n - 1)) / n);
  return Rect{static_cast<int16_t>(kPad + i * (w + gap)), kPillY, w, kPillH};
}

ShelfHitKind pillKind(const ShelvesView& v, int i) {
  if (!v.hasContinue) ++i;
  return i == 0 ? ShelfHitKind::Continue : (i == 1 ? ShelfHitKind::Pick : ShelfHitKind::Beam);
}

int16_t shelfY(const ShelvesView& v, int shelf) {
  return static_cast<int16_t>(kShelvesY + (shelf - v.firstShelf) * kShelfH);
}

Rect tileRect(const ShelvesView& v, int shelf, int slot) {
  const int16_t gap = static_cast<int16_t>((v.screenW - 2 * kPad - kShelfCovers * kCoverW - kAllW) / kShelfCovers);
  return Rect{static_cast<int16_t>(kPad + slot * (kCoverW + gap)), static_cast<int16_t>(shelfY(v, shelf) + kLabelH),
              slot == kShelfCovers ? kAllW : kCoverW, kCoverH};
}

// Draws a title in up to `maxLines` lines inside `area`, word-wrapped, ending
// with "..." when it doesn't fit.
void titleLines(Ui& ui, const char* title, Rect area, int maxLines, TextAlign align) {
  String rest = title;
  const int16_t lh = ui.lineHeight(FontSmall);
  for (int line = 0; line < maxLines && rest.length() > 0; ++line) {
    // Take as many words as fit.
    int cut = static_cast<int>(rest.length());
    while (cut > 0 && ui.textWidth(FontSmall, rest.substring(0, cut).c_str()) > area.width) {
      const int space = rest.substring(0, cut).lastIndexOf(' ');
      cut = space > 0 ? space : cut - 1;
    }
    if (cut <= 0) cut = 1;
    String part = rest.substring(0, cut);
    rest = rest.substring(cut);
    rest.trim();
    if (line == maxLines - 1 && rest.length() > 0) {
      // Last line and text left over: shorten it and end with "...".
      while (part.length() > 1 && ui.textWidth(FontSmall, (part + "...").c_str()) > area.width) {
        part = part.substring(0, part.length() - 1);
      }
      part.trim();
      part += "...";
    }
    ui.text(Rect{area.x, static_cast<int16_t>(area.y + line * lh), area.width, lh}, part.c_str(), FontSmall, align);
  }
}

Rect gridCover(const GridView& v, int i) {
  const int k = i - v.first;
  const int16_t x = static_cast<int16_t>(kPad + (k % 4) * kGridCellW + (kGridCellW - kGridCoverW) / 2);
  const int16_t y = static_cast<int16_t>(listTop(true) + 6 + (k / 4) * kGridCellH);
  return Rect{x, y, kGridCoverW, kGridCoverH};
}

bool inside(const Rect& r, int16_t x, int16_t y, int16_t slop = 4) {
  return x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}

void pill(Ui& ui, const Rect& r, const char* label, bool filled) {
  if (filled) {
    ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
  } else {
    ui.canvas().stroke(r, Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2));
  }
  const int16_t lh = ui.lineHeight(FontSmall);
  ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - lh) / 2), r.width, lh}, label, FontSmall, TextAlign::Center,
          filled);
}

// A small black tab on the cover's bottom-right corner: "42%" or "Done".
void cornerTag(Ui& ui, const Rect& cover, const ShelfBook& b) {
  if (b.percent < 0 && !b.done) return;
  char text[8];
  if (b.done) {
    snprintf(text, sizeof(text), "Done");
  } else {
    snprintf(text, sizeof(text), "%d%%", b.percent);
  }
  const int16_t w = static_cast<int16_t>(ui.textWidth(FontSmall, text) + 10);
  const int16_t h = static_cast<int16_t>(ui.lineHeight(FontSmall) + 4);
  const Rect tag{static_cast<int16_t>(cover.x + cover.width - w), static_cast<int16_t>(cover.y + cover.height - h), w, h};
  ui.fill(tag, Color::Black);
  ui.text(Rect{tag.x, static_cast<int16_t>(tag.y + 2), tag.width, ui.lineHeight(FontSmall)}, text, FontSmall,
          TextAlign::Center, true);
}

void selectionFrame(Ui& ui, const Rect& r) {
  ui.canvas().stroke(Rect{static_cast<int16_t>(r.x - 5), static_cast<int16_t>(r.y - 5), static_cast<int16_t>(r.width + 10),
                          static_cast<int16_t>(r.height + 10)},
                     Paint::solid(Color::Black), 3, 6);
}

void header(Ui& ui, const char* title, const char* subtitle, bool backArrow) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  constexpr int16_t kTitleY = kStatusBarH + 22;
  int16_t x = 22;
  if (backArrow) {
    ui.text(Rect{x, kTitleY, 30, ui.lineHeight(FontTitle)}, "<", FontTitle);
    x = static_cast<int16_t>(x + 30);
  }
  ui.text(Rect{x, kTitleY, static_cast<int16_t>(w - x - 22), ui.lineHeight(FontTitle)}, title, FontTitle);
  const int16_t titleW = ui.textWidth(FontTitle, title);
  if (subtitle != nullptr && x + titleW + 14 < w - 80) {
    ui.text(Rect{static_cast<int16_t>(x + titleW + 14), static_cast<int16_t>(kTitleY + 12),
                 static_cast<int16_t>(w - 22 - (x + titleW + 14)), ui.lineHeight(FontSmall)},
            subtitle, FontSmall);
  }
  ui.hline(22, kLibraryHeaderH - 6, static_cast<int16_t>(w - 44), 2);
}

void footer(Ui& ui, const char* hint, const char* page) {
  const int16_t fy = static_cast<int16_t>(ui.height() - kLibraryFooterH + 10);
  const int16_t fh = ui.lineHeight(FontSmall);
  const int16_t pageW = ui.textWidth(FontSmall, page);
  ui.text(Rect{22, fy, static_cast<int16_t>(ui.width() - 44 - pageW - 12), fh}, hint, FontSmall);
  ui.text(Rect{22, fy, static_cast<int16_t>(ui.width() - 44), fh}, page, FontSmall, TextAlign::Right);
}

}  // namespace

std::vector<ShelfHit> shelfTargets(const ShelvesView& v) {
  std::vector<ShelfHit> out;
  for (int i = 0; i < pillCount(v); ++i) out.push_back(ShelfHit{pillKind(v, i), -1, -1});
  const int last = v.firstShelf + kShelvesPerPage;
  for (int s = v.firstShelf; s < last && s < static_cast<int>(v.shelves.size()); ++s) {
    for (int b = 0; b < static_cast<int>(v.shelves[s].books.size()); ++b) out.push_back(ShelfHit{ShelfHitKind::Book, s, b});
    out.push_back(ShelfHit{ShelfHitKind::All, s, -1});
  }
  return out;
}

void drawShelves(Ui& ui, const ShelvesView& v) {
  header(ui, "Library", v.subtitle, false);
  const std::vector<ShelfHit> targets = shelfTargets(v);
  const ShelfHit* sel = v.selected >= 0 && v.selected < static_cast<int>(targets.size()) ? &targets[v.selected] : nullptr;

  static const char* const kPillLabels[3] = {"Continue", "Surprise me", "Beam books"};
  for (int i = 0; i < pillCount(v); ++i) {
    const ShelfHitKind k = pillKind(v, i);
    const bool on = sel != nullptr && sel->kind == k;
    pill(ui, pillRect(ui, v, i), kPillLabels[static_cast<int>(k) - 1], k == ShelfHitKind::Continue || on);
    if (on && k == ShelfHitKind::Continue) selectionFrame(ui, pillRect(ui, v, i));
  }

  if (v.shelves.empty() && v.emptyHint != nullptr) {
    ui.text(Rect{kPad, static_cast<int16_t>(kShelvesY + 120), static_cast<int16_t>(ui.width() - 2 * kPad),
                 ui.lineHeight(FontUi)},
            v.emptyHint, FontUi, TextAlign::Center);
  }

  const int last = v.firstShelf + kShelvesPerPage;
  for (int s = v.firstShelf; s < last && s < static_cast<int>(v.shelves.size()); ++s) {
    const Shelf& shelf = v.shelves[s];
    const int16_t y = shelfY(v, s);
    // Label: the folder's name and how many books it holds.
    ui.text(Rect{kPad, static_cast<int16_t>(y + 2), static_cast<int16_t>(ui.width() - 2 * kPad - 90), ui.lineHeight(FontUi)},
            shelf.name, FontUi);
    char count[24];
    snprintf(count, sizeof(count), shelf.total == 1 ? "1 book" : "%d books", shelf.total);
    ui.text(Rect{kPad, static_cast<int16_t>(y + 6), static_cast<int16_t>(ui.width() - 2 * kPad), ui.lineHeight(FontSmall)},
            count, FontSmall, TextAlign::Right);

    for (int b = 0; b < static_cast<int>(shelf.books.size()) && b < kShelfCovers; ++b) {
      const Rect r = tileRect(v, s, b);
      const ShelfBook& book = shelf.books[b];
      drawCoverSmall(ui, book.path, book.title, book.author, r);
      ui.canvas().stroke(r, Paint::solid(Color::Black), 1);
      cornerTag(ui, r, book);
      // The title under the shelf board.
      titleLines(ui, book.title,
                 Rect{static_cast<int16_t>(r.x - 2), static_cast<int16_t>(r.y + r.height + 14), static_cast<int16_t>(r.width + 4),
                      static_cast<int16_t>(ui.lineHeight(FontSmall) * kTitleLines)},
                 kTitleLines, TextAlign::Center);
      if (sel != nullptr && sel->kind == ShelfHitKind::Book && sel->shelf == s && sel->book == b) selectionFrame(ui, r);
    }
    // The "All" tile at the end of the shelf.
    const Rect all = tileRect(v, s, kShelfCovers);
    ui.canvas().stroke(all, Paint::solid(Color::Black), 2, 8);
    const int16_t sh = ui.lineHeight(FontSmall);
    char n[16];
    snprintf(n, sizeof(n), "%d", shelf.total);
    ui.text(Rect{all.x, static_cast<int16_t>(all.y + all.height / 2 - sh * 3 / 2), all.width, sh}, "All", FontSmall,
            TextAlign::Center);
    ui.text(Rect{all.x, static_cast<int16_t>(all.y + all.height / 2 - sh / 2), all.width, sh}, n, FontSmall,
            TextAlign::Center);
    ui.text(Rect{all.x, static_cast<int16_t>(all.y + all.height / 2 + sh / 2), all.width, sh}, ">", FontSmall,
            TextAlign::Center);
    if (sel != nullptr && sel->kind == ShelfHitKind::All && sel->shelf == s) selectionFrame(ui, all);

    // The shelf board: a solid edge with a dotted shadow under it.
    const int16_t boardY = static_cast<int16_t>(y + kLabelH + kCoverH + 2);
    ui.fill(Rect{static_cast<int16_t>(kPad - 6), boardY, static_cast<int16_t>(ui.width() - 2 * kPad + 12), 5}, Color::Black);
    for (int16_t yy = static_cast<int16_t>(boardY + 5); yy < boardY + 11; ++yy) {
      for (int16_t xx = static_cast<int16_t>(kPad - 2 + (yy % 2)); xx < ui.width() - kPad + 2; xx += 2) {
        ui.fill(Rect{xx, yy, 1, 1}, Color::Black);
      }
    }
  }

  char page[24] = "";
  const int shelves = static_cast<int>(v.shelves.size());
  if (shelves > kShelvesPerPage) {
    const int pages = (shelves + kShelvesPerPage - 1) / kShelvesPerPage;
    snprintf(page, sizeof(page), "page %d of %d", v.firstShelf / kShelvesPerPage + 1, pages);
  }
  footer(ui, shelves > kShelvesPerPage ? ui.hint("Tap a book   Swipe: more shelves", "OK: open   Side keys: more shelves")
                                       : ui.hint("Tap a book   All: the whole shelf", "Left/Right: move   OK: open"),
         page);
}

ShelfHit shelvesHit(const Ui& ui, const ShelvesView& v, int16_t x, int16_t y) {
  for (int i = 0; i < pillCount(v); ++i) {
    if (inside(pillRect(ui, v, i), x, y)) return ShelfHit{pillKind(v, i), -1, -1};
  }
  const int last = v.firstShelf + kShelvesPerPage;
  for (int s = v.firstShelf; s < last && s < static_cast<int>(v.shelves.size()); ++s) {
    for (int b = 0; b < static_cast<int>(v.shelves[s].books.size()) && b < kShelfCovers; ++b) {
      if (inside(tileRect(v, s, b), x, y)) return ShelfHit{ShelfHitKind::Book, s, b};
    }
    if (inside(tileRect(v, s, kShelfCovers), x, y)) return ShelfHit{ShelfHitKind::All, s, -1};
    // Tapping the shelf's name opens it too.
    const int16_t sy = shelfY(v, s);
    if (y >= sy && y < sy + kLabelH) return ShelfHit{ShelfHitKind::All, s, -1};
  }
  return ShelfHit{};
}

Rect selectRect(const Ui& ui) {
  return Rect{static_cast<int16_t>(ui.width() - 22 - 96), static_cast<int16_t>(kStatusBarH + 20), 96, 36};
}
Rect deleteRect(const Ui& ui) {
  return Rect{static_cast<int16_t>(ui.width() / 2 - 110), static_cast<int16_t>(ui.height() - kLibraryFooterH - 4), 220,
              static_cast<int16_t>(kLibraryFooterH - 4)};
}

bool gridSelectHit(const Ui& ui, int16_t x, int16_t y) { return inside(selectRect(ui), x, y, 8); }
bool gridDeleteHit(const Ui& ui, int16_t x, int16_t y) { return inside(deleteRect(ui), x, y, 6); }

// A round tick box on a cover's top-left corner (select mode).
void tickBox(Ui& ui, const Rect& cover, bool on) {
  const Rect c{static_cast<int16_t>(cover.x + 4), static_cast<int16_t>(cover.y + 4), 28, 28};
  ui.canvas().fill(c, Paint::solid(on ? Color::Black : Color::White), 14);
  ui.canvas().stroke(c, Paint::solid(on ? Color::White : Color::Black), 2, 14);
  if (on) {
    // A check mark drawn as small steps.
    for (int i = 0; i < 5; ++i) ui.fill(Rect{static_cast<int16_t>(c.x + 7 + i), static_cast<int16_t>(c.y + 13 + i), 3, 3}, Color::White);
    for (int i = 0; i < 9; ++i) ui.fill(Rect{static_cast<int16_t>(c.x + 11 + i), static_cast<int16_t>(c.y + 17 - i), 3, 3}, Color::White);
  }
}

void drawGrid(Ui& ui, const GridView& v) {
  header(ui, v.title, v.subtitle, true);
  {
    const Rect r = selectRect(ui);
    ui.fill(Rect{static_cast<int16_t>(r.x - 10), r.y, static_cast<int16_t>(r.width + 10), r.height}, Color::White);
    if (v.selectMode) {
      ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
    } else {
      ui.canvas().stroke(r, Paint::solid(Color::Black), 2, static_cast<uint8_t>(r.height / 2));
    }
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontSmall)) / 2), r.width, ui.lineHeight(FontSmall)},
            v.selectMode ? "Done" : "Select", FontSmall, TextAlign::Center, v.selectMode);
  }
  // Filter buttons.
  const int16_t gap = 8;
  const int16_t cw = static_cast<int16_t>((ui.width() - 44 - gap * (v.chipCount - 1)) / v.chipCount);
  for (int i = 0; i < v.chipCount; ++i) {
    const Rect r{static_cast<int16_t>(22 + i * (cw + gap)), static_cast<int16_t>(kLibraryHeaderH + 4), cw, 38};
    const bool on = i == v.chipSelected;
    if (on) {
      ui.canvas().fill(r, Paint::solid(Color::Black), static_cast<uint8_t>(r.height / 2));
    } else {
      ui.canvas().stroke(r, Paint::solid(Color::Black), 1, static_cast<uint8_t>(r.height / 2));
    }
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + (r.height - ui.lineHeight(FontSmall)) / 2), r.width,
                 ui.lineHeight(FontSmall)},
            v.chips[i], FontSmall, TextAlign::Center, on);
    if (i == v.chipFocus) selectionFrame(ui, r);
  }

  const int n = static_cast<int>(v.books.size());
  if (n == 0 && v.empty != nullptr) {
    ui.text(Rect{kPad, static_cast<int16_t>(listTop(true) + 120), static_cast<int16_t>(ui.width() - 2 * kPad),
                 ui.lineHeight(FontUi)},
            v.empty, FontUi, TextAlign::Center);
  }
  for (int i = v.first; i < n && i < v.first + kGridPerPage; ++i) {
    const ShelfBook& b = v.books[i];
    const Rect r = gridCover(v, i);
    drawCoverSmall(ui, b.path, b.title, b.author, r);
    ui.canvas().stroke(r, Paint::solid(Color::Black), 1);
    cornerTag(ui, r, b);  // "42%" or "Done" on the cover
    titleLines(ui, b.title,
               Rect{static_cast<int16_t>(r.x - 10), static_cast<int16_t>(r.y + r.height + 6), static_cast<int16_t>(r.width + 20),
                    static_cast<int16_t>(ui.lineHeight(FontSmall) * 2)},
               2, TextAlign::Center);
    if (i == v.selected) selectionFrame(ui, r);
    if (v.selectMode) tickBox(ui, r, i < static_cast<int>(v.checked.size()) && v.checked[i] != 0);
  }

  char page[24] = "";
  if (n > kGridPerPage) {
    snprintf(page, sizeof(page), "page %d of %d", v.first / kGridPerPage + 1, (n + kGridPerPage - 1) / kGridPerPage);
  }
  if (v.selectMode) {
    if (v.checkedCount > 0) {
      const Rect d = deleteRect(ui);
      ui.canvas().fill(d, Paint::solid(Color::Black), static_cast<uint8_t>(d.height / 2));
      char label[24];
      snprintf(label, sizeof(label), "Delete (%d)", v.checkedCount);
      ui.text(Rect{d.x, static_cast<int16_t>(d.y + (d.height - ui.lineHeight(FontUi)) / 2), d.width, ui.lineHeight(FontUi)},
              label, FontUi, TextAlign::Center, true);
    } else {
      footer(ui, ui.hint("Tap books to select them", "OK: tick a book"), page);
    }
  } else {
    footer(ui, ui.hint("Hold a book for options   Swipe: more", "Buttons: move   OK: open   Back: shelves"), page);
  }
}

int gridHit(const Ui& ui, const GridView& v, int16_t x, int16_t y) {
  (void)ui;
  const int n = static_cast<int>(v.books.size());
  for (int i = v.first; i < n && i < v.first + kGridPerPage; ++i) {
    const Rect r = gridCover(v, i);
    if (x >= r.x - 10 && x < r.x + r.width + 10 && y >= r.y - 4 && y < r.y + r.height + 48) return i;
  }
  return -1;
}

}  // namespace inkpop
