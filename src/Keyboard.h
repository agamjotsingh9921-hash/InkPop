#pragma once
// On-screen keyboard (search): letters in three rows, then Cancel / space /
// Search. Touch readers tap the keys; buttons-only readers move a focus frame
// with the buttons and press OK.

#include "Ui.h"

namespace inkpop {

// What a key does. Letter keys return their letter.
constexpr char kKeyBackspace = 8;
constexpr char kKeyDone = '\n';
constexpr char kKeyCancel = 27;

int keyboardKeyCount();
char keyboardKey(int index);
// The key with the focus after moving from `index`: dx -1/+1 along a row,
// dy -1/+1 to the row above or below (closest key).
int keyboardMove(int index, int dx, int dy);
// Height of the keyboard; it sits at the bottom of the screen.
int16_t keyboardHeight();
void drawKeyboard(Ui& ui, int focus);  // focus = key index, -1 = none
char keyboardHit(const Ui& ui, int16_t x, int16_t y);  // 0 = no key

}  // namespace inkpop
