#include <SPI.h>

#include "USB.h"

#include "DeckConfig.h"
#include "DeckUI.h"
#include "DisplayPower.h"
#include "Hardware.h"
#include "TouchController.h"

namespace {

bool touchAvailable = false;

}  // namespace

void setup() {
  DisplayPower::begin();

  SPI.begin(
    DeckConfig::TFT_SCLK,
    DeckConfig::TFT_MISO,
    DeckConfig::TFT_MOSI,
    DeckConfig::TFT_CS
  );

  display.begin(40000000);
  display.invertDisplay(true);
  display.setRotation(3);

  TouchController::begin();
  touchAvailable = TouchController::isConnected();

  DeckUI::drawInitialScreen();
  if (!touchAvailable) {
    DeckUI::showTouchUnavailable();
  }

  Keyboard.begin();
  USB.begin();

  // Give macOS time to recognize USB HID.
  delay(1000);
}

void loop() {
  DisplayPower::update();
  DeckUI::update();

  if (!touchAvailable) {
    delay(100);
    return;
  }

  static bool touchLocked = false;
  int16_t touchX;
  int16_t touchY;
  const bool touched = TouchController::read(touchX, touchY);

  if (touched) {
    // Trigger only once per physical touch.
    if (!touchLocked) {
      touchLocked = true;
      if (!DisplayPower::wakeFromTouch()) {
        DeckUI::handleTouch(touchX, touchY);
      }
    }
  } else {
    touchLocked = false;
  }

  delay(1);
}
