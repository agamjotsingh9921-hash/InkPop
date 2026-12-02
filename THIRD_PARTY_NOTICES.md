# Third-party notices

InkPop's firmware includes the following third-party software. Their licenses
require these notices to be kept with any copy of the firmware or its source.

## FreeInk SDK

- Source: https://github.com/Free-Ink/freeink-sdk (git submodule `freeink-sdk/`)
- License: MIT. The full license text is in `freeink-sdk/LICENSE`, and its own
  attribution notice (including the OpenX4 E-Paper Community SDK, MIT) is in
  `freeink-sdk/NOTICE`.

The SDK's EPUB engine (FreeInkBook) bundles small third-party libraries, each
with its license in `freeink-sdk/libs/book/FreeInkBook/third_party/`: Expat (MIT),
miniz (MIT), libunibreak (zlib), pngle (MIT), TJpgDec (permissive, ChaN) and
stb_truetype (MIT / public domain).

## Arduino-ESP32 and ESP-IDF (Espressif)

- Arduino-ESP32: https://github.com/espressif/arduino-esp32 (LGPL-2.1)
- ESP-IDF: https://github.com/espressif/esp-idf (Apache-2.0)
- Pulled in at build time by PlatformIO. InkPop's full source code is provided, so it
  can be rebuilt and relinked against modified versions of these libraries.

## SdFat

- Source: https://github.com/greiman/SdFat (pulled in by PlatformIO for SD card access)
- License: MIT, Copyright (c) 2011-2024 Bill Greiman.

## Hyphenation patterns

- American English patterns (`src/generated/HyphenEnUs.h`, compiled from
  hyph-en-us.pat.txt in the hyph-utf8 package), Copyright (C) 1990, 2004, 2005
  Gerard D.C. Kuiken. "Copying and distribution of this file, with or without
  modification, are permitted in any medium without royalty provided the
  copyright notice and this notice are preserved."

## Fonts

The firmware embeds bitmap versions of these fonts (generated into `src/fonts/`):

- **Inter** (menus and titles), Copyright 2016 The Inter Project Authors.
  SIL Open Font License 1.1: https://openfontlicense.org
- **Liberation Serif and Liberation Sans** (EPUB text; embedded as TrueType files from `assets/fonts/`),
  Copyright (c) 2012 Red Hat, Inc. SIL Open Font License 1.1; full text in
  `assets/fonts/LICENSE-Liberation.txt`.
- **DejaVu Serif** (TXT text), Copyright Bitstream, Inc. and DejaVu changes in
  the public domain. Bitstream Vera Fonts license: https://dejavu-fonts.github.io/License.html

## Cover illustrations

The covers of the 30 built-in classics use illustrations, paintings and
photographs from early editions of those books (1831-1912) that are in the
public domain. Each cover names its artist; the full list with the Wikimedia
Commons file for each is in `tools/cover_art.json`. The cover titles are set in
Caladea (Apache License 2.0) and Inter (SIL Open Font License 1.1).
