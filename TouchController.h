#pragma once

#include <Arduino.h>

namespace TouchController {

void begin();
bool isConnected();
bool read(int16_t& screenX, int16_t& screenY);

}  // namespace TouchController
