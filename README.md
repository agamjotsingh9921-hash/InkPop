# InkPop

**A friendly, feature-packed reading firmware for Xteink pocket e-readers, written from scratch.**

**Website and one-click installer: <https://agamjotsingh9921-hash.github.io/inkpop-site/>**

| Home | Bookshelves | Reading | Reader menu |
|---|---|---|---|
| ![Home screen](docs/screens/home.png) | ![Bookshelves](docs/screens/shelves.png) | ![Reading](docs/screens/reading.png) | ![Reader menu](docs/screens/menu.png) |

## Devices

| Model | Status |
|---|---|
| Xteink X4 Pro (touch, front light) | Released (1.0.x) |
| Xteink X4 Classic (buttons) | In testing (1.1) |
| Xteink X3 ("InkPop Lite") | In testing (1.1) |

## Features

- **Bookshelves:** every folder on the SD card is a shelf of covers, with a cover grid,
  All / Reading / Finished / New filters, and real covers for books you haven't opened yet.
- **Home screen:** your book's cover, reading time, time left, progress, pages per minute
  and an estimated finish date.
- **EPUB and TXT reading:** chapters, Go to any point, bookmarks, highlights, English
  hyphenation, pictures, and accurate progress.
- **Reading settings:** text size, line spacing, margins, paragraph spacing, serif or sans,
  justified or left-aligned.
- **Front light and dark mode** (X4 Pro), with smooth sliders.
- **Beam:** send books from your phone over Wi-Fi, by QR code and PIN. No app needed.
- **Origami streak and 18 achievements:** a paper figure that folds into a boat, a crane
  and a dragon as you keep reading.
- **Surprise me:** picks a random book from your library.
- **Remove books:** hold a book for options, or select several and delete them.
- **30 classics included,** with covers made from public-domain illustrations of early
  editions.
- **Sleep screen** with your book's cover or your own picture (`sleep.bmp`).

## Coming in 1.2

- Dictionary
- Search inside a book
- Auto page turn
- Landscape reading
- Better TXT reading
- Home screen wallpapers (JPG / PNG, more than one)
- Updates on the reader itself: "Check for updates" in Settings, over Wi-Fi, no computer needed
- Your best streak shown as the best origami you've made
- Harder origami: more days for each figure
- An origami collection to choose from

## Install

Open the [InkPop website](https://agamjotsingh9921-hash.github.io/inkpop-site/#install)
in Chrome or Edge on a computer, connect the reader with a USB-C data cable, choose your
model and click **Install InkPop**. Your books and progress on the SD card are kept, and
you can switch back to another firmware the same way at any time.

Only flash the build made for your exact model.

## Controls (X4 Pro)

| Where | Action |
|---|---|
| Reading | Tap the right half or press **Right** for the next page, the left half or **Left** for the previous one |
| Reading | **Swipe up from the bottom**: reader menu (Text, Layout, Go to, Marks). Drag the Go to slider and let go to jump there |
| Reading | **Hold a word** to start a highlight, tap the last word, then **Save** |
| Anywhere | **Swipe down from the top**: book info, front light, dark mode, Home, Settings |
| Library | Tap a book to open it. **Hold a book** to remove it, or use **Select** inside a shelf to delete several |
| Anywhere | **Hold Power 1 second** to sleep. Press Power to wake, straight back into your book |

Books are found in the SD card's top folder and one level of subfolders. InkPop
keeps its page layouts and reading progress in a hidden `.inkpop` folder on the card.

## Build

Requires [PlatformIO](https://platformio.org/).

```bash
git clone --recursive https://github.com/agamjotsingh9921-hash/inkpop
cd inkpop
pio run -e x4pro           # X4 Pro     -> .pio/build/x4pro/firmware.bin
pio run -e x4classic       # X4 Classic -> .pio/build/x4classic/firmware.bin
pio run -e x3              # X3         -> .pio/build/x3/firmware.bin
```

The splash images in `src/generated/` are produced by `tools/make_screens.py`
from `assets/logo-book-splash.png`.

## What's in here

- `src/`: InkPop's own code.
- `freeink-sdk/` (git submodule): the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk),
  for the hardware drivers (screen, touch, buttons, power) and the book engine
  (EPUB parsing, page layout, fonts, pictures). MIT license;
  see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## License

InkPop is free and open source under the [MIT License](LICENSE). The bundled
libraries keep their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
