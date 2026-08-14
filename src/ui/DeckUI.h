#pragma once

#include <Arduino.h>

namespace DeckUI {

void drawInitialScreen();
void showTouchUnavailable();
void beginTouch(int16_t touchX, int16_t touchY);
void updateTouch(int16_t touchX, int16_t touchY);
void endTouch();
void update();
void configurationChanged();
void redrawCurrentSurface();

}  // namespace DeckUI
