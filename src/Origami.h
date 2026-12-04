#pragma once
// The Origami Fold streak: a paper figure that folds into something new as
// your reading streak grows (sheet, first fold, hat at 4 days, boat at 10,
// fox at 21, crane at 45, swan at 90, dragon at 150).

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
// The figures earned so far (by the best streak), with one chosen as your
// "best" badge on the home screen.
int origamiCount();
uint16_t origamiDays(int stage);
// The collection page: every figure, earned ones solid, the rest dotted with
// the days they need; `chosen` is marked, `focus` framed (buttons), -1 none.
void drawOrigamiCollection(Ui& ui, uint16_t bestStreak, int chosen, int focus);
int origamiCollectionHit(const Ui& ui, int16_t x, int16_t y);  // figure, -2 = back, -1 = none

void playFoldAnimation(Ui& ui, int fromStage, int toStage, uint16_t streak);

}  // namespace inkpop
