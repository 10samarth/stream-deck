#pragma once

#include <Arduino.h>

namespace DeckConfig {

// LCD pins
constexpr int TFT_CS = 10;
constexpr int TFT_DC = 46;
constexpr int TFT_SCLK = 12;
constexpr int TFT_MOSI = 11;
constexpr int TFT_MISO = 13;
constexpr int TFT_BL = 45;

// Touchscreen pins and I2C address
constexpr int TOUCH_SDA = 16;
constexpr int TOUCH_SCL = 15;
constexpr int TOUCH_RST = 18;
constexpr int TOUCH_INT = 17;
constexpr uint8_t TOUCH_ADDRESS = 0x38;

// Display geometry
constexpr int SCREEN_WIDTH = 320;
constexpr int SCREEN_HEIGHT = 240;
constexpr int HEADER_HEIGHT = 30;

}  // namespace DeckConfig
