#pragma once

#include <Arduino.h>

namespace PomodoroApp {

void open();
bool isOpen();
// Returns true only when the touch closes the app and the deck must be redrawn.
bool handleTouch(int16_t touchX, int16_t touchY);
void update();

}  // namespace PomodoroApp
