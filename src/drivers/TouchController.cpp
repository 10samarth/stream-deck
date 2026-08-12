#include "TouchController.h"

#include <Wire.h>

#include "../config/DeckConfig.h"

namespace TouchController {

void begin() {
  pinMode(DeckConfig::TOUCH_RST, OUTPUT);
  pinMode(DeckConfig::TOUCH_INT, INPUT_PULLUP);

  digitalWrite(DeckConfig::TOUCH_RST, LOW);
  delay(20);
  digitalWrite(DeckConfig::TOUCH_RST, HIGH);
  delay(200);

  Wire.begin(DeckConfig::TOUCH_SDA, DeckConfig::TOUCH_SCL);
  Wire.setClock(400000);
}

bool isConnected() {
  Wire.beginTransmission(DeckConfig::TOUCH_ADDRESS);
  return Wire.endTransmission() == 0;
}

bool read(int16_t& screenX, int16_t& screenY) {
  Wire.beginTransmission(DeckConfig::TOUCH_ADDRESS);
  Wire.write(0x02);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  const uint8_t received = Wire.requestFrom(
    DeckConfig::TOUCH_ADDRESS,
    static_cast<uint8_t>(5)
  );

  if (received < 5) {
    while (Wire.available()) {
      Wire.read();
    }
    return false;
  }

  const uint8_t touchCount = Wire.read() & 0x0F;
  const uint8_t xHigh = Wire.read();
  const uint8_t xLow = Wire.read();
  const uint8_t yHigh = Wire.read();
  const uint8_t yLow = Wire.read();

  if (touchCount == 0) {
    return false;
  }

  const uint16_t rawX = ((xHigh & 0x0F) << 8) | xLow;
  const uint16_t rawY = ((yHigh & 0x0F) << 8) | yLow;

  // Mapping for display.setRotation(3).
  screenX = 319 - rawY;
  screenY = rawX;

  return screenX >= 0 &&
         screenX < DeckConfig::SCREEN_WIDTH &&
         screenY >= 0 &&
         screenY < DeckConfig::SCREEN_HEIGHT;
}

}  // namespace TouchController
