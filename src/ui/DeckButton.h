#pragma once

#include <Adafruit_GFX.h>

namespace DeckButton {

constexpr int16_t CORNER_RADIUS = 12;

struct Bounds {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
};

void drawIcon(Adafruit_GFX& surface, const Bounds& bounds, const uint16_t* bitmap,
              const uint8_t* mask, uint16_t width, uint16_t height, bool showLabel);
void drawLabel(Adafruit_GFX& surface, const Bounds& bounds, const char* label, uint16_t color);

}  // namespace DeckButton
