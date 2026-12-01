#pragma once
// The Beam screen: two QR codes (join InkPop's Wi-Fi, open the page), the
// PIN, and what's arriving.

#include "Ui.h"

namespace inkpop {

void drawBeamScreen(Ui& ui, bool started);
// Redraws only the status line at the bottom (while files arrive).
void drawBeamStatus(Ui& ui);
Rect beamStatusRect(const Ui& ui);
bool beamDoneHit(const Ui& ui, int16_t x, int16_t y);

}  // namespace inkpop
