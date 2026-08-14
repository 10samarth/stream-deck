#pragma once

#include <Arduino.h>

namespace SettingsApp {

void open();
void close();
bool isOpen();
void redraw();
// Returns true only when the touch closes the app and the deck must be redrawn.
bool handleTouch(int16_t touchX, int16_t touchY);

}  // namespace SettingsApp
