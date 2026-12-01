# InkPop

Firmware for the Xteink X4 Pro pocket e-reader, written from scratch.

> Status: **0.5, early test build.** Home screen with reading stats, status bar,
> library folders, TXT and EPUB reading with covers, chapters, bookmarks, reading
> settings, front light, dark mode and saved progress.

## Roadmap

| Version | What works |
|---|---|
| 0.1 | Boot splash, buttons and touch, sleep |
| 0.2 | Book list from the SD card, TXT books |
| **0.3** | EPUB books, front light (brightness + warm/cool) |
| **0.3.3** | Folders, scrolling, remembers your page, Continue reading, battery %, progress ring, auto-sleep |
| **0.4** | Home screen, reading settings (text size, margins, spacing, font, alignment), themed covers for the 30 built-in classics, faster book preparation |
| **0.5** | Status bar (date, time, battery), reading stats on the home screen and a stats page, chapters and Go to %, tabbed reader menu (Text / Layout / Go to / Marks) with bookmarks, dark mode, sleep screen with your book's cover or /sleep.bmp |
| 0.6 | Beam transfer |
| 1.0 | Dictionary, highlights, reading presets, sleep-screen wallpapers |
| 1.1 | Home-screen wallpaper, bookshelf, random book picker |
| 1.2 | Origami Fold streak, achievements |

## Controls (X4 Pro)

| Where | Action |
|---|---|
| Library | Opens with your SD card folders and a **Continue** row for the last book. **Left / Right**: move. **Tap** or **press Power**: open. **Swipe up/down**: scroll. **Home**: back to folders |
| Reading | **Right** or tap the right half: next page. **Left** or tap the left half: previous page |
| Home | **Tap the cover** or **Continue reading** (or press Power): back into your book. **Library**: all your books |
| Home | **Tap the stats**: reading stats page |
| Reading | **Home key** or **press Power**: back to the home screen. **Swipe up from the bottom** (EPUB): reader menu with Text, Layout, Go to (chapters, %) and Marks (bookmarks) |
| Anywhere | **Swipe down from the top**: book info, front light, Dark mode, Home. Put a picture named `sleep.bmp` on the SD card to use it as the sleep screen |
| Library or reading | **Swipe down from the top edge**: front light shade. Slide or tap the bars to set brightness and warmth; swipe up, tap below it or press Power to close |
| Anywhere | **Hold Power 1 second**: sleep. Press Power to wake, straight back into your book. Sleeps by itself after 10 minutes untouched |

Books are found in the SD card's top folder and one level of subfolders.
The first time an EPUB chapter opens, InkPop lays it out and saves the pages in
a hidden `.inkpop` folder on the card, so later page turns are quick.

## Install (X4 Pro only)

1. Download `firmware.bin` for the X4 Pro.
2. Open the web flasher at <https://crosspointreader.com/#flash-tools> in Chrome or Edge.
3. Connect the X4 Pro with a USB-C data cable, pick the X4 Pro, choose
   **Custom .bin** and select the InkPop file.
4. To go back, flash the official firmware (or any other firmware) the same way.

Only flash the build made for your exact model.

## Build

Requires [PlatformIO](https://platformio.org/).

```bash
git clone --recursive https://github.com/agamjotsingh9921-hash/inkpop
cd inkpop
pio run -e x4pro           # output: .pio/build/x4pro/firmware.bin
```

The splash images in `src/generated/` are produced by `tools/make_screens.py`
from `assets/logo-book-splash.png`.

## What's in here

- `src/`: InkPop's own code.
- `freeink-sdk/` (git submodule): the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk),
  used only for hardware drivers (screen, touch, buttons, power). MIT license;
  see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
