#include "SearchScreen.h"

#include <cstdio>

#include "Keyboard.h"

namespace inkpop {
namespace {

constexpr int16_t kPad = 22;
constexpr int16_t kRowH = 78;

int16_t titleY() { return static_cast<int16_t>(kStatusBarH + 14); }
Rect boxRect(const Ui& ui) {
  return Rect{kPad, static_cast<int16_t>(titleY() + 52), static_cast<int16_t>(ui.width() - 2 * kPad), 50};
}
int16_t listTop(const Ui& ui) { return static_cast<int16_t>(boxRect(ui).y + boxRect(ui).height + 16); }
int16_t footerY(const Ui& ui) { return static_cast<int16_t>(ui.height() - 34); }
Rect rowRect(const Ui& ui, int slot) {
  return Rect{kPad, static_cast<int16_t>(listTop(ui) + slot * kRowH), static_cast<int16_t>(ui.width() - 2 * kPad), kRowH};
}

}  // namespace

int searchRowsPerPage(const Ui& ui) { return (footerY(ui) - 8 - listTop(ui)) / kRowH; }

void drawSearch(Ui& ui, const SearchView& v) {
  ui.clear();
  ui.drawStatusBar();
  const int16_t w = ui.width();
  ui.text(Rect{kPad, titleY(), 30, ui.lineHeight(FontTitle)}, "<", FontTitle);
  ui.text(Rect{static_cast<int16_t>(kPad + 30), titleY(), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)},
          "Search in book", FontTitle);

  // The search box, with a cursor while typing.
  const Rect box = boxRect(ui);
  ui.canvas().stroke(box, Paint::solid(Color::Black), 2, 10);
  char shown[80];
  snprintf(shown, sizeof(shown), "%s%s", v.query, v.typing ? "|" : "");
  const int16_t lh = ui.lineHeight(FontUi);
  const bool empty = v.query[0] == '\0';
  ui.text(Rect{static_cast<int16_t>(box.x + 14), static_cast<int16_t>(box.y + (box.height - lh) / 2),
               static_cast<int16_t>(box.width - 28), lh},
          empty && !v.typing ? "Tap to type a word" : shown, FontUi);

  if (v.typing) {
    drawKeyboard(ui, v.keyFocus);
    return;
  }

  const int total = v.hits != nullptr ? static_cast<int>(v.hits->size()) : 0;
  char line[64];
  if (total == 0) {
    ui.text(Rect{kPad, static_cast<int16_t>(listTop(ui) + 30), static_cast<int16_t>(w - 2 * kPad), lh},
            v.searched ? "No matches in this book" : "", FontUi, TextAlign::Center);
  }
  const int rows = searchRowsPerPage(ui);
  for (int slot = 0; slot < rows && v.first + slot < total; ++slot) {
    const EpubReader::SearchHit& h = (*v.hits)[v.first + slot];
    const Rect r = rowRect(ui, slot);
    snprintf(line, sizeof(line), "%s", h.chapter.length() > 0 ? h.chapter.c_str() : "In the book");
    char pct[8];
    snprintf(pct, sizeof(pct), "%d%%", h.percent);
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + 6), static_cast<int16_t>(r.width - 60), ui.lineHeight(FontSmall)}, line,
            FontSmall);
    ui.text(Rect{r.x, static_cast<int16_t>(r.y + 6), r.width, ui.lineHeight(FontSmall)}, pct, FontSmall,
            TextAlign::Right);
    ui.canvas().text(Rect{r.x, static_cast<int16_t>(r.y + 8 + ui.lineHeight(FontSmall)), r.width,
                          static_cast<int16_t>(2 * ui.lineHeight(FontSmall) + 4)},
                     h.snippet.c_str(), [] {
                       TextStyle s;
                       s.font = FontSmall;
                       s.maxLines = 2;
                       return s;
                     }());
    ui.hline(r.x, static_cast<int16_t>(r.y + r.height - 2), r.width);
    if (v.first + slot == v.selected) ui.canvas().stroke(r, Paint::solid(Color::Black), 3, 8);
  }

  char foot[64];
  const int pages = total > 0 ? (total + rows - 1) / rows : 1;
  snprintf(foot, sizeof(foot), total >= kSearchMax ? "First %d matches  \xC2\xB7  page %d of %d" : "%d matches  \xC2\xB7  page %d of %d",
           total, v.first / (rows > 0 ? rows : 1) + 1, pages);
  ui.text(Rect{kPad, footerY(ui), static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontSmall)},
          total > 0 ? foot : ui.hint("Tap the box to search again", "OK: search again   Back: book"), FontSmall,
          TextAlign::Center);
}

int searchHit(const Ui& ui, const SearchView& v, int16_t x, int16_t y) {
  if (y < boxRect(ui).y && x < 140) return -3;
  const Rect box = boxRect(ui);
  if (y >= box.y && y < box.y + box.height) return -2;
  if (v.typing || v.hits == nullptr) return -1;
  const int rows = searchRowsPerPage(ui);
  for (int slot = 0; slot < rows && v.first + slot < static_cast<int>(v.hits->size()); ++slot) {
    const Rect r = rowRect(ui, slot);
    if (y >= r.y && y < r.y + r.height) return v.first + slot;
  }
  return -1;
}

}  // namespace inkpop
