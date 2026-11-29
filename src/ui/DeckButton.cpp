#include "DeckButton.h"

#include "FontScale.h"

namespace DeckButton {

void drawIcon(Adafruit_GFX& surface, const Bounds& bounds, const uint16_t* bitmap,
              const uint8_t* mask, uint16_t width, uint16_t height, bool showLabel) {
  const int16_t x = bounds.x + (bounds.width - width) / 2;
  const int16_t y = bounds.y + (showLabel ? 9 : (bounds.height - height) / 2);
  surface.drawRGBBitmap(x, y, bitmap, mask, width, height);
}

void drawLabel(Adafruit_GFX& surface, const Bounds& bounds, const char* label, uint16_t color) {
  int16_t x, y;
  uint16_t width, height;
  FontScale::setTextSize(surface, 1);
  surface.setTextColor(color);
  surface.setTextWrap(false);
  surface.getTextBounds(label, 0, 0, &x, &y, &width, &height);
  if (width > bounds.width) {
    surface.setTextSize(1);
    surface.getTextBounds(label, 0, 0, &x, &y, &width, &height);
  }
  surface.setCursor(bounds.x + (bounds.width - static_cast<int16_t>(width)) / 2,
                    bounds.y + bounds.height - 15);
  surface.print(label);
}

}  // namespace DeckButton
