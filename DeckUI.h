#pragma once

#include <Arduino.h>

namespace DeckUI {

void drawInitialScreen();
void showTouchUnavailable();
void handleTouch(int16_t touchX, int16_t touchY);
void update();

}  // namespace DeckUI
