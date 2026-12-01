#include "LibraryScreen.h"

namespace inkpop {
namespace {
constexpr int16_t kPad = 22;
}  // namespace

Rect libraryLightButton(const Ui& ui) {
  return Rect{static_cast<int16_t>(ui.width() - kPad - 96), 18, 96, 42};
}

void drawLibrary(Ui& ui, const Library& library, int selected, int& topRow) {
  ui.clear();
  const auto& books = library.books();
  const int16_t w = ui.width();

  ui.text(Rect{kPad, 24, static_cast<int16_t>(w - 2 * kPad), ui.lineHeight(FontTitle)}, "Library",
          FontTitle);
  char count[24];
  snprintf(count, sizeof(count), books.size() == 1 ? "%u book" : "%u books", static_cast<unsigned>(books.size()));
  const int16_t titleW = ui.textWidth(FontTitle, "Library");
  ui.text(Rect{static_cast<int16_t>(kPad + titleW + 14), 36, 140, ui.lineHeight(FontSmall)}, count, FontSmall);

  const Rect light = libraryLightButton(ui);
  ui.canvas().stroke(light, Paint::solid(Color::Black), 2, 21);
  ui.text(Rect{light.x, static_cast<int16_t>(light.y + (light.height - ui.lineHeight(FontUi)) / 2), light.width,
               ui.lineHeight(FontUi)},
          "Light", FontUi, TextAlign::Center);
  ui.hline(kPad, kLibraryHeaderH - 6, static_cast<int16_t>(w - 2 * kPad), 2);

  const Rect body{kPad, kLibraryHeaderH, static_cast<int16_t>(w - 2 * kPad),
                  static_cast<int16_t>(ui.height() - kLibraryHeaderH - kLibraryFooterH)};
  if (!library.cardOk()) {
    ui.text(Rect{body.x, static_cast<int16_t>(body.y + 120), body.width, 30}, "No SD card found", FontUi,
            TextAlign::Center);
  } else if (books.empty()) {
    ui.text(Rect{body.x, static_cast<int16_t>(body.y + 120), body.width, 30}, "No books yet", FontUi,
            TextAlign::Center);
    ui.text(Rect{body.x, static_cast<int16_t>(body.y + 160), body.width, 24},
            "Copy .txt or .epub files to the SD card", FontSmall, TextAlign::Center);
  } else {
    const int rows = (ui.height() - kLibraryHeaderH - kLibraryFooterH) / kLibraryRowH;
    if (selected < topRow) topRow = selected;
    if (selected >= topRow + rows) topRow = selected - rows + 1;
    for (int r = 0; r < rows && topRow + r < static_cast<int>(books.size()); ++r) {
      const int idx = topRow + r;
      const Book& b = books[idx];
      const bool sel = idx == selected;
      const Rect row{body.x, static_cast<int16_t>(body.y + r * kLibraryRowH), body.width, kLibraryRowH};
      if (sel) {
        ui.fill(Rect{row.x, static_cast<int16_t>(row.y + 4), row.width, static_cast<int16_t>(kLibraryRowH - 8)},
                Color::Black);
      }
      const char* tag = b.format == BookFormat::Txt ? "TXT" : "EPUB \xC2\xB7 soon";
      const int16_t tagW = ui.textWidth(FontSmall, tag);
      const int16_t textY = static_cast<int16_t>(row.y + (kLibraryRowH - ui.lineHeight(FontUi)) / 2);
      ui.text(Rect{static_cast<int16_t>(row.x + 12), textY, static_cast<int16_t>(row.width - tagW - 36),
                   ui.lineHeight(FontUi)},
              b.title.c_str(), FontUi, TextAlign::Left, sel);
      ui.text(Rect{static_cast<int16_t>(row.x + 12), static_cast<int16_t>(textY + 3),
                   static_cast<int16_t>(row.width - 24), ui.lineHeight(FontSmall)},
              tag, FontSmall, TextAlign::Right, sel);
      if (!sel) ui.hline(row.x, static_cast<int16_t>(row.y + kLibraryRowH - 1), row.width);
    }
  }

  ui.text(Rect{kPad, static_cast<int16_t>(ui.height() - kLibraryFooterH + 10), static_cast<int16_t>(w - 2 * kPad),
               ui.lineHeight(FontSmall)},
          "Left / Right: move     Tap or Power: open", FontSmall, TextAlign::Center);
}

}  // namespace inkpop
