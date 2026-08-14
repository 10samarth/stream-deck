#pragma once

#include <Arduino.h>

namespace PomodoroApp {

void open();
void close();
bool isOpen();
void redraw();
bool isRunning();
uint32_t secondsRemaining();
uint32_t phaseDurationSeconds();
const char* phaseLabel();
void toggleRunning();
void resetCurrentPhase();
void skipPhase();
// Returns true only when the touch closes the app and the deck must be redrawn.
bool handleTouch(int16_t touchX, int16_t touchY);
void update();

}  // namespace PomodoroApp
