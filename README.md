# InkPop

Firmware for the Xteink X4 Pro pocket e-reader, written from scratch.

> Status: **0.1, early test build.** It boots, shows the InkPop splash screen,
> responds to buttons and touch, and sleeps. It can't open books yet.

## Roadmap

| Version | What works |
|---|---|
| **0.1** | Boot splash, buttons and touch, sleep |
| 0.2 | Book list from the SD card, TXT books |
| 0.3 | EPUB books |
| 0.4 | Beam transfer, reading stats, progress ring |
| 1.0 | Dictionary, highlights, reading presets, sleep-screen wallpapers |
| 1.1 | Home-screen wallpaper, bookshelf, random book picker |
| 1.2 | Origami Fold streak, achievements |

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
