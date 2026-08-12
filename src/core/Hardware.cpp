#include "Hardware.h"

#include <SPI.h>

#include "../config/DeckConfig.h"

Adafruit_ILI9341 display(
  &SPI,
  DeckConfig::TFT_DC,
  DeckConfig::TFT_CS,
  -1
);

USBHIDKeyboard Keyboard;
USBHIDConsumerControl ConsumerControl;
USBCDC DeckSerial;
