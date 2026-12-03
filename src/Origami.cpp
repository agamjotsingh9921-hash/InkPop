#include "Origami.h"

#include <Arduino.h>

#include "generated/Origami.h"

namespace inkpop {
namespace {
inline void setPixel(Ui& ui, int16_t lx, int16_t ly, bool black) {
  if (lx < 0 || ly < 0 || lx >= ui.width() || ly >= ui.height()) return;
  const int16_t px = ly;
  const int16_t py = static_cast<int16_t>(ui.panelHeight() - 1 - lx);
  uint8_t& byte = ui.framebuffer()[py * ui.panelWidthBytes() + px / 8];
  const uint8_t mask = static_cast<uint8_t>(0x80 >> (px % 8));
  byte = black ? static_cast<uint8_t>(byte & ~mask) : static_cast<uint8_t>(byte | mask);
}
bool inkAt(const uint8_t* bits, int x, int y) {
  return (bits[y * (kOrigamiSize / 8) + x / 8] & (0x80 >> (x % 8))) != 0;
}
// Draws with a horizontal squash (0..256) to fake the paper turning over.
void drawSquashed(Ui& ui, int stage, int16_t x, int16_t y, int16_t size, int squash) {
  const uint8_t* bits = kOrigami[stage].bits;
  const int16_t w = static_cast<int16_t>(size * squash / 256);
  if (w <= 0) return;
  const int16_t x0 = static_cast<int16_t>(x + (size - w) / 2);
  for (int16_t dy = 0; dy < size; ++dy) {
    const int sy = dy * kOrigamiSize / size;
    for (int16_t dx = 0; dx < w; ++dx) {
      // When scaling down, take the darkest of the covered source pixels so thin lines survive.
      const int sx0 = dx * kOrigamiSize / w;
      const int sx1 = (dx + 1) * kOrigamiSize / w;
      const int sy1 = (dy + 1) * kOrigamiSize / size;
      bool ink = false;
      for (int sy2 = sy; sy2 < (sy1 > sy ? sy1 : sy + 1) && !ink; ++sy2) {
        for (int sx = sx0; sx < (sx1 > sx0 ? sx1 : sx0 + 1) && !ink; ++sx) ink = inkAt(bits, sx, sy2);
      }
      if (ink) setPixel(ui, static_cast<int16_t>(x0 + dx), static_cast<int16_t>(y + dy), true);
    }
  }
}
}  // namespace

int origamiStageFor(uint16_t streak) {
  int stage = 0;
  for (int i = 0; i < kOrigamiStages; ++i) {
    if (streak >= kOrigami[i].minDays) stage = i;
  }
  return stage;
}
const char* origamiName(int stage) { return kOrigami[stage].name; }
uint16_t origamiNextDays(int stage) { return stage + 1 < kOrigamiStages ? kOrigami[stage + 1].minDays : 0; }
const char* origamiNextName(int stage) { return stage + 1 < kOrigamiStages ? kOrigami[stage + 1].name : ""; }

void drawOrigami(Ui& ui, int stage, int16_t x, int16_t y, int16_t size) { drawSquashed(ui, stage, x, y, size, 256); }

void drawOrigamiProgress(Ui& ui, uint16_t streak, int16_t x, int16_t y, int16_t size) {
  const int stage = origamiStageFor(streak);
  const uint16_t nextDays = origamiNextDays(stage);
  const uint16_t fromDays = kOrigami[stage].minDays;
  // On the day a figure is finished (and at the last one) it's shown whole.
  if (streak == 0 || nextDays == 0 || streak == fromDays) {
    drawOrigami(ui, stage, x, y, size);
    return;
  }
  // In between, the next figure is being folded: its shape as faint dots,
  // filled in solid from the bottom a little more with each day of reading.
  const int next = stage + 1;
  const uint8_t* bits = kOrigami[next].bits;
  int top = kOrigamiSize, bottom = -1;  // rows the figure covers
  for (int sy = 0; sy < kOrigamiSize; ++sy) {
    for (int sx = 0; sx < kOrigamiSize; ++sx) {
      if (inkAt(bits, sx, sy)) {
        if (sy < top) top = sy;
        bottom = sy;
        break;
      }
    }
  }
  if (bottom < 0) return;
  const int done = streak - fromDays, span = nextDays - fromDays;
  const int fillFrom = bottom + 1 - (bottom + 1 - top) * done / span;  // source rows at or below are solid
  for (int16_t dy = 0; dy < size; ++dy) {
    const int sy0 = dy * kOrigamiSize / size;
    int sy1 = (dy + 1) * kOrigamiSize / size;
    if (sy1 <= sy0) sy1 = sy0 + 1;
    for (int16_t dx = 0; dx < size; ++dx) {
      const int sx0 = dx * kOrigamiSize / size;
      int sx1 = (dx + 1) * kOrigamiSize / size;
      if (sx1 <= sx0) sx1 = sx0 + 1;
      bool ink = false;
      for (int sy = sy0; sy < sy1 && !ink; ++sy) {
        for (int sx = sx0; sx < sx1 && !ink; ++sx) ink = inkAt(bits, sx, sy);
      }
      if (!ink) continue;
      const bool solid = sy0 >= fillFrom;
      if (solid || ((dx + dy) % 3 == 0 && dy % 2 == 0)) {
        setPixel(ui, static_cast<int16_t>(x + dx), static_cast<int16_t>(y + dy), true);
      }
    }
  }
}

void playFoldAnimation(Ui& ui, int fromStage, int toStage, uint16_t streak) {
  const int16_t size = 256;
  const int16_t x = static_cast<int16_t>((ui.width() - size) / 2);
  const int16_t y = 170;
  const int16_t w = ui.width();
  auto caption = [&](bool done) {
    char line[64];
    snprintf(line, sizeof(line), streak == 1 ? "%u day of reading" : "%u days of reading in a row",
             static_cast<unsigned>(streak));
    ui.text(Rect{0, 90, w, ui.lineHeight(FontUi)}, line, FontUi, TextAlign::Center);
    if (!done) return;
    ui.text(Rect{0, static_cast<int16_t>(y + size + 62), w, ui.lineHeight(FontTitle)}, "Congratulations!", FontTitle,
            TextAlign::Center);
    snprintf(line, sizeof(line), "You finished your %s", origamiName(toStage));
    ui.text(Rect{0, static_cast<int16_t>(y + size + 72 + ui.lineHeight(FontTitle)), w, ui.lineHeight(FontUi)}, line, FontUi,
            TextAlign::Center);
    if (origamiNextDays(toStage) > 0) {
      snprintf(line, sizeof(line), "Keep going: %s at %u days", origamiNextName(toStage),
               static_cast<unsigned>(origamiNextDays(toStage)));
      ui.text(Rect{0, static_cast<int16_t>(y + size + 84 + ui.lineHeight(FontTitle) + ui.lineHeight(FontUi)), w,
                   ui.lineHeight(FontSmall)},
              line, FontSmall,
              TextAlign::Center);
    }
    ui.text(Rect{0, static_cast<int16_t>(ui.height() - 50), w, ui.lineHeight(FontSmall)}, "Press any button",
            FontSmall, TextAlign::Center);
  };
  // Old figure turns edge-on, then the new one turns open.
  const int squashes[] = {256, 128, 24};
  for (const int s : squashes) {
    ui.clear();
    caption(false);
    drawSquashed(ui, fromStage, x, y, size, s);
    ui.present(s == 256);
    delay(120);
  }
  const int opens[] = {24, 128, 256};
  for (const int s : opens) {
    ui.clear();
    caption(s == 256);
    drawSquashed(ui, toStage, x, y, size, s);
    if (s == 256) {
      // Little sparkle lines around the new figure.
      const int16_t cx = static_cast<int16_t>(x + size / 2), cy = static_cast<int16_t>(y + size / 2);
      const int8_t dirs[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
      for (const auto& d : dirs) {
        for (int r = 150; r < 172; ++r) {
          for (int t = -1; t <= 1; ++t) {
            setPixel(ui, static_cast<int16_t>(cx + d[0] * r + (d[1] != 0 ? t : 0)),
                     static_cast<int16_t>(cy + d[1] * r + (d[0] != 0 ? t : 0)), true);
          }
        }
      }
    }
    ui.present(s == 256);
    delay(120);
  }
}

}  // namespace inkpop
