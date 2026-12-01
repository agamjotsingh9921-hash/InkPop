# InkPop

Firmware for the Xteink X4 Pro pocket e-reader, written from scratch.

> Status: **0.2, early test build.** Shows the books on your SD card and opens
> TXT books. EPUB books arrive in 0.3.

## Roadmap

| Version | What works |
|---|---|
| 0.1 | Boot splash, buttons and touch, sleep |
| **0.2** | Book list from the SD card, TXT books |
| 0.3 | EPUB books, front light (brightness + warm/cool) |
| 0.4 | Beam transfer, reading stats, progress ring |
| 1.0 | Dictionary, highlights, reading presets, sleep-screen wallpapers |
| 1.1 | Home-screen wallpaper, bookshelf, random book picker |
| 1.2 | Origami Fold streak, achievements |

## Controls (X4 Pro)

| Where | Action |
|---|---|
| Library | **Left / Right**: move. **Tap a book** or **press Power**: open |
| Reading | **Right** or tap the right half: next page. **Left** or tap the left half: previous page |
| Reading | **Tap the top of the screen**, the **Home key** or **press Power**: back to the library |
| Anywhere | **Hold Power 1 second**: sleep. Press Power to wake |

Books are found in the SD card's top folder and one level of subfolders.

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
