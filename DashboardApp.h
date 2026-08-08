#pragma once

#include <Arduino.h>

namespace DashboardApp {

void open();
bool isOpen();
// Returns true only when the dashboard closes and the deck must be redrawn.
bool handleTouch(int16_t touchX, int16_t touchY);
void nextPage();
void previousPage();
void update();

}  // namespace DashboardApp
