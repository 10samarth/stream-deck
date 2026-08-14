#pragma once

#include <Adafruit_GFX.h>
#include <Arduino.h>

namespace FontScale {

// The base sizes remain the same at NORMAL. SMALL and LARGE adjust every
// firmware text size by one Adafruit-GFX unit.
constexpr int8_t MIN_OFFSET = -1;
constexpr int8_t MAX_OFFSET = 1;

void begin();

int8_t offset();
void setOffset(int8_t value);
uint8_t adjustedSize(uint8_t baseSize);
void setTextSize(Adafruit_GFX& surface, uint8_t baseSize);
const char* label();

}  // namespace FontScale
