#include <SPI.h>

#include "USB.h"

#include "src/actions/ActionConfig.h"
#include "src/config/DeckConfig.h"
#include "src/core/Hardware.h"
#include "src/drivers/DisplayOrientation.h"
#include "src/drivers/DisplayPower.h"
#include "src/drivers/StatusLight.h"
#include "src/drivers/TouchController.h"
#include "src/services/HostLink.h"
#include "src/services/VoiceCapture.h"
#include "src/ui/DeckUI.h"
#include "src/ui/FontScale.h"
#include "src/ui/NotificationOverlay.h"

namespace {

bool touchAvailable = false;

}  // namespace

void setup() {
  // Register the CDC/HID interfaces before display, touch, or audio setup.
  // This keeps the control link available while peripherals initialize and
  // lets the companion report a startup fault instead of timing out silently.
  HostLink::begin();
  ConsumerControl.begin();
  Keyboard.begin();
  USB.begin();

  DisplayPower::begin();
  FontScale::begin();
  DeckUI::begin();
  StatusLight::begin();
  ActionConfig::begin();

  SPI.begin(
    DeckConfig::TFT_SCLK,
    DeckConfig::TFT_MISO,
    DeckConfig::TFT_MOSI,
    DeckConfig::TFT_CS
  );

  display.begin(40000000);
  display.invertDisplay(true);
  DisplayOrientation::begin();
  NotificationOverlay::begin();

  TouchController::begin();
  touchAvailable = TouchController::isConnected();

  DeckUI::drawInitialScreen();
  if (!touchAvailable) {
    DeckUI::showTouchUnavailable();
  }

  VoiceCapture::begin();

  // Give macOS time to recognize USB HID.
  delay(1000);
}

void loop() {
  DisplayPower::update();
  HostLink::update();
  VoiceCapture::update();
  DeckUI::update();
  StatusLight::update();

  if (!touchAvailable) {
    delay(100);
    return;
  }

  static bool touchActive = false;
  static bool wakeTouch = false;
  int16_t touchX;
  int16_t touchY;
  const bool touched = TouchController::read(touchX, touchY);

  if (touched) {
    if (!touchActive) {
      touchActive = true;
      wakeTouch = DisplayPower::wakeFromTouch();
      if (!wakeTouch) {
        DeckUI::beginTouch(touchX, touchY);
      }
    } else if (!wakeTouch) {
      DeckUI::updateTouch(touchX, touchY);
    }
  } else if (touchActive) {
    if (!wakeTouch) {
      DeckUI::endTouch();
    }
    touchActive = false;
    wakeTouch = false;
  }

  delay(1);
}
