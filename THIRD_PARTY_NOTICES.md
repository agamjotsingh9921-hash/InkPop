# Third-party notices

InkPop's firmware includes the following third-party software. Their licenses
require these notices to be kept with any copy of the firmware or its source.

## FreeInk SDK

- Source: https://github.com/Free-Ink/freeink-sdk (git submodule `freeink-sdk/`)
- License: MIT. The full license text is in `freeink-sdk/LICENSE`, and its own
  attribution notice (including the OpenX4 E-Paper Community SDK, MIT) is in
  `freeink-sdk/NOTICE`.

## Arduino-ESP32 and ESP-IDF (Espressif)

- Arduino-ESP32: https://github.com/espressif/arduino-esp32 (LGPL-2.1)
- ESP-IDF: https://github.com/espressif/esp-idf (Apache-2.0)
- Pulled in at build time by PlatformIO. InkPop's full source code is provided, so it
  can be rebuilt and relinked against modified versions of these libraries.
