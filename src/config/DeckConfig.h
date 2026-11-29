#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>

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

// On-board ES8311 codec and I2S audio path
constexpr int AUDIO_ENABLE = 1;
constexpr int AUDIO_MCLK = 4;
constexpr int AUDIO_BCLK = 5;
// The vendor ES3C28P demo labels these from the ESP32's perspective:
// DINT is the codec ADC data entering the ESP32 on GPIO6, while DOUT is the
// ESP32 I2S data output to the codec on GPIO8.
constexpr int AUDIO_DOUT = 8;
constexpr int AUDIO_LRCLK = 7;
constexpr int AUDIO_DIN = 6;
constexpr int AUDIO_I2S_PORT = I2S_NUM_1;
constexpr i2s_mclk_multiple_t AUDIO_MCLK_MULTIPLE = I2S_MCLK_MULTIPLE_384;
constexpr uint8_t AUDIO_CODEC_ADDRESS = 0x18;
constexpr uint32_t AUDIO_SAMPLE_RATE = 16000;
constexpr uint16_t AUDIO_CHUNK_SAMPLES = 320;
constexpr uint8_t AUDIO_QUEUE_CHUNKS = 8;
constexpr uint32_t AUDIO_MAX_CAPTURE_MS = 20000;

// On-board addressable status LED
constexpr int RGB_STATUS_LED = 42;

// Display geometry
constexpr int SCREEN_WIDTH = 320;
constexpr int SCREEN_HEIGHT = 240;
constexpr uint8_t DEFAULT_DISPLAY_ROTATION = 3;
constexpr uint8_t FLIPPED_DISPLAY_ROTATION = 1;

}  // namespace DeckConfig
