# InkPop

Firmware for Xteink pocket e-readers (X4 Pro, X4 Classic, X3), written from scratch.

> Status: **1.0, first full release.** Bookshelves, Home screen with reading stats and the Origami
> Fold streak, achievements, highlights, Beam Wi-Fi transfer, library filters and a
> random book picker, Settings, TXT and EPUB reading with covers, chapters,
> bookmarks, front light, dark mode and saved progress.

## Roadmap

| Version | What works |
|---|---|
| 0.1 | Boot splash, buttons and touch, sleep |
| 0.2 | Book list from the SD card, TXT books |
| **0.3** | EPUB books, front light (brightness + warm/cool) |
| **0.3.3** | Folders, scrolling, remembers your page, Continue reading, battery %, progress ring, auto-sleep |
| **0.4** | Home screen, reading settings (text size, margins, spacing, font, alignment), themed covers for the 30 built-in classics, faster book preparation |
| **0.5** | Status bar (date, time, battery), reading stats on the home screen and a stats page, chapters and Go to %, tabbed reader menu (Text / Layout / Go to / Marks) with bookmarks, dark mode, sleep screen with your book's cover or /sleep.bmp |
| **0.6** | Highlights, English hyphenation, random book picker, mark as finished with Reading / Finished / New filters, Origami Fold streak, 18 achievements, Beam Wi-Fi transfer (QR codes + PIN), clock set from your phone, Settings page |
| **0.6.1** | New covers for the 30 built-in classics, made from the original public-domain illustrations of early editions (Tenniel, Paget, Denslow, Wyeth and more), sharp on the home screen and sleep screen |
| **1.0** | Bookshelves: each folder is its own shelf of covers (your pushed books and the built-in classics stay separate), a cover grid inside each folder with filters, real covers fetched automatically for books you haven't opened yet; the text list is still in Settings |
| **1.1** | Support for the X4 Classic (all controls on its eight buttons) and the X3 ("InkPop Lite": the same app fitted into the X3's smaller memory and 528x792 screen); Dark mode in Settings |
| Next | Dictionary, auto page turn, landscape, full TXT reader, bookshelf view, search, home-screen wallpaper |

## Controls (X4 Pro)

| Where | Action |
|---|---|
| Library | Opens with **Continue**, **Pick a random book**, **Beam books from your phone**, then your SD card folders. **Left / Right**: move. **Tap** or **press Power**: open. **Swipe up/down**: scroll. **Home**: back to folders. Inside a folder, **All / Reading / Finished / New** filter the books |
| Beam | Scan the first QR code to join InkPop's Wi-Fi, the second to open the page, then type the PIN. Pick a folder and send `.epub` / `.txt` books, or a `.bmp` picture for the sleep screen. Connecting also sets InkPop's clock from your phone |
| Reading | **Hold a word** to start a highlight, tap the last word, then **Save**. Highlights are underlined and listed under Menu > Bookmarks > Highlights |
| Reading | **Right** or tap the right half: next page. **Left** or tap the left half: previous page |
| Home | **Tap the cover** or **Continue reading** (or press Power): back into your book. **Library**: all your books |
| Home | **Tap the stats**: reading stats page, then **Achievements**. The paper figure shows your reading streak: it folds into a boat at 7 days, a crane at 30 and a dragon at 100. **Settings**: sleep time, refresh, button swap, clock style and more |
| Reading | **Home key** or **press Power**: back to the home screen. **Swipe up from the bottom** (EPUB): reader menu with Text, Layout, Go to (chapters, %) and Marks (bookmarks) |
| Anywhere | **Swipe down from the top**: book info, front light, Dark mode, Home, Settings. Put a picture named `sleep.bmp` on the SD card to use it as the sleep screen |
| Library or reading | **Swipe down from the top edge**: front light shade. Slide or tap the bars to set brightness and warmth; swipe up, tap below it or press Power to close |
| Anywhere | **Hold Power 1 second**: sleep. Press Power to wake, straight back into your book. Sleeps by itself after 10 minutes untouched (change it in Settings) |

Books are found in the SD card's top folder and one level of subfolders.
The first time an EPUB chapter opens, InkPop lays it out and saves the pages in
a hidden `.inkpop` folder on the card, so later page turns are quick.

## Install

Open <https://agamjotsingh9921-hash.github.io/inkpop-site/#install> in Chrome or
Edge on a computer, connect the reader with a USB-C data cable, choose your model
and click **Install InkPop**. Settings and books on the SD card are kept.

Only flash the build made for your exact model.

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
  used only for hardware drivers (screen, touch, buttons, power). MIT license;
  see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
