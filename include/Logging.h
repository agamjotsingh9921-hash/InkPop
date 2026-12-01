#pragma once
// InkPop logging: printf-style messages on the USB serial port, tagged by module.
// Some FreeInk SDK drivers include this header and use these macros.
#include <Arduino.h>

#define LOG_ERR(tag, fmt, ...) Serial.printf("[%s] ERROR " fmt "\n", tag, ##__VA_ARGS__)
#define LOG_INF(tag, fmt, ...) Serial.printf("[%s] " fmt "\n", tag, ##__VA_ARGS__)
#define LOG_DBG(tag, fmt, ...) \
  do {                         \
  } while (0)
