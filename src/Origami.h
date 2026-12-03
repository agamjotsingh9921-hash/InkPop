#pragma once
// The Origami Fold streak: a paper figure that folds into something new as
// your reading streak grows (sheet, fold, hat, boat at 7 days, fox, crane at
// 30, swan, dragon at 100).

#include <cstdint>

#include "Ui.h"

namespace inkpop {

int origamiStageFor(uint16_t streakDays);
const char* origamiName(int stage);
// Days needed for the next stage (0 when at the last one).
uint16_t origamiNextDays(int stage);
const char* origamiNextName(int stage);

// Draws the stage's figure scaled to `size` x `size` at (x, y).
void drawOrigami(Ui& ui, int stage, int16_t x, int16_t y, int16_t size);
// The figure for a streak: finished figures whole, and on the days between,
// the next figure taking shape (a little more each day).
void drawOrigamiProgress(Ui& ui, uint16_t streak, int16_t x, int16_t y, int16_t size);

// The fold animation shown when the streak reaches a new stage: the old
// figure folds away and the new one opens up, with a caption. Presents
// several frames itself.
void playFoldAnimation(Ui& ui, int fromStage, int toStage, uint16_t streak);

}  // namespace inkpop
