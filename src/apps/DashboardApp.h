#pragma once

#include <Arduino.h>

namespace DashboardApp {

void open();
void close();
bool isOpen();
void redraw();
void handleTouch(int16_t touchX, int16_t touchY);
void nextPage();
void previousPage();
void update();

}  // namespace DashboardApp
