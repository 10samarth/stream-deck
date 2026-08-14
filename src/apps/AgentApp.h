#pragma once

#include <Arduino.h>

namespace AgentApp {

void open();
void openTask(uint32_t taskId);
void close();
bool isOpen();
void redraw();
void syncStatusLight();
void nextPage();
void previousPage();
bool beginVoiceTouch(int16_t touchX, int16_t touchY);
void endVoiceTouch();
bool handleTouch(int16_t touchX, int16_t touchY);
void update();

}  // namespace AgentApp
