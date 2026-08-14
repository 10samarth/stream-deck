#include "AudioCodec.h"

#include <Wire.h>
#include <cstring>
#include <driver/i2s_std.h>

#include "../config/DeckConfig.h"

namespace {

// Register values follow the board vendor's ES8311 echo demo for a
// 6.144 MHz MCLK (384 x 16 kHz), 16 kHz, 16-bit I2S input in codec-slave
// mode.
constexpr uint8_t REG_RESET = 0x00;
constexpr uint8_t REG_CLOCK_1 = 0x01;
constexpr uint8_t REG_CLOCK_2 = 0x02;
constexpr uint8_t REG_CLOCK_3 = 0x03;
constexpr uint8_t REG_CLOCK_4 = 0x04;
constexpr uint8_t REG_CLOCK_5 = 0x05;
constexpr uint8_t REG_CLOCK_6 = 0x06;
constexpr uint8_t REG_CLOCK_7 = 0x07;
constexpr uint8_t REG_CLOCK_8 = 0x08;
constexpr uint8_t REG_DAC_INTERFACE = 0x09;
constexpr uint8_t REG_ADC_INTERFACE = 0x0A;
constexpr uint8_t REG_SYSTEM_0B = 0x0B;
constexpr uint8_t REG_SYSTEM_0C = 0x0C;
constexpr uint8_t REG_SYSTEM_0D = 0x0D;
constexpr uint8_t REG_SYSTEM_0E = 0x0E;
constexpr uint8_t REG_SYSTEM_10 = 0x10;
constexpr uint8_t REG_SYSTEM_11 = 0x11;
constexpr uint8_t REG_SYSTEM_12 = 0x12;
constexpr uint8_t REG_SYSTEM_13 = 0x13;
constexpr uint8_t REG_SYSTEM_14 = 0x14;
constexpr uint8_t REG_ADC_15 = 0x15;
constexpr uint8_t REG_ADC_16 = 0x16;
constexpr uint8_t REG_ADC_VOLUME = 0x17;
constexpr uint8_t REG_ADC_1B = 0x1B;
constexpr uint8_t REG_ADC_1C = 0x1C;
constexpr uint8_t REG_DAC_37 = 0x37;
constexpr uint8_t REG_GPIO_44 = 0x44;
constexpr uint8_t REG_GPIO_45 = 0x45;

i2s_chan_handle_t audioTxHandle = nullptr;
i2s_chan_handle_t audioRxHandle = nullptr;
bool codecAvailable = false;
bool captureActive = false;
bool overrun = false;

int16_t partialChunk[DeckConfig::AUDIO_CHUNK_SAMPLES];
uint16_t partialSamples = 0;
// The ES8311 microphone is mono, but the standard I2S receiver delivers two
// slots. Keep both slots in the DMA read and collapse them with a stable mix;
// choosing whichever slot is louder for each sample would switch channels at
// arbitrary instants and turn normal speech into discontinuities and pops.
int16_t stereoReadBuffer[DeckConfig::AUDIO_CHUNK_SAMPLES];
int16_t queuedChunks[
  DeckConfig::AUDIO_QUEUE_CHUNKS
][DeckConfig::AUDIO_CHUNK_SAMPLES];
uint8_t queueHead = 0;
uint8_t queueTail = 0;
uint8_t queueCount = 0;
uint16_t latestPeakValue = 0;

bool writeRegister(uint8_t address, uint8_t value) {
  Wire.beginTransmission(DeckConfig::AUDIO_CODEC_ADDRESS);
  Wire.write(address);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegister(uint8_t address, uint8_t& value) {
  Wire.beginTransmission(DeckConfig::AUDIO_CODEC_ADDRESS);
  Wire.write(address);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }
  if (Wire.requestFrom(DeckConfig::AUDIO_CODEC_ADDRESS, uint8_t(1)) != 1) {
    return false;
  }
  value = Wire.read();
  return true;
}

bool updateRegister(uint8_t address, uint8_t clearMask, uint8_t setMask) {
  uint8_t value;
  return readRegister(address, value) &&
    writeRegister(address, (value & ~clearMask) | setMask);
}

bool initializeCodec() {
  bool ok = true;
  // Put the codec into a known state before touching its clock or ADC
  // registers. This is the same reset/clock/audio-format order used by the
  // vendor's Example_17_echo and Example_30_ai_chat sketches.
  ok &= writeRegister(REG_RESET, 0x1F);
  delay(20);
  ok &= writeRegister(REG_RESET, 0x00);
  ok &= writeRegister(REG_RESET, 0x80);

  // The vendor demo drives MCLK at 384 * sample rate. For 6.144 MHz ->
  // 16 kHz, the ES8311 coefficient is pre-divider 3 and multiplier 2x.
  ok &= writeRegister(REG_CLOCK_1, 0x3F);
  ok &= writeRegister(REG_CLOCK_2, 0x48);
  ok &= writeRegister(REG_CLOCK_3, 0x10);
  ok &= writeRegister(REG_CLOCK_4, 0x10);
  ok &= writeRegister(REG_CLOCK_5, 0x00);
  ok &= writeRegister(REG_CLOCK_7, 0x00);
  ok &= writeRegister(REG_CLOCK_8, 0xFF);
  ok &= writeRegister(REG_CLOCK_6, 0x03);

  // Philips I2S, 16-bit samples. The codec remains an I2S slave.
  ok &= updateRegister(REG_RESET, 0x40, 0x00);
  ok &= updateRegister(REG_DAC_INTERFACE, 0x1F, 0x0C);
  ok &= updateRegister(REG_ADC_INTERFACE, 0x1F, 0x0C);

  // Match the vendor microphone power-up sequence.
  ok &= writeRegister(REG_SYSTEM_0D, 0x01);
  ok &= writeRegister(REG_SYSTEM_0E, 0x02);
  ok &= writeRegister(REG_SYSTEM_12, 0x00);
  ok &= writeRegister(REG_SYSTEM_13, 0x10);
  ok &= writeRegister(REG_ADC_1C, 0x6A);
  ok &= writeRegister(REG_DAC_37, 0x08);
  ok &= writeRegister(REG_ADC_VOLUME, 0xC8);
  ok &= writeRegister(REG_SYSTEM_14, 0x1A);
  // Keep the serial ADC output in the normal ADC+ADC configuration.
  ok &= writeRegister(REG_GPIO_44, 0x00);
  return ok;
}

void clearQueue() {
  partialSamples = 0;
  queueHead = 0;
  queueTail = 0;
  queueCount = 0;
  overrun = false;
  latestPeakValue = 0;
}

void enqueuePartialChunk() {
  if (queueCount >= DeckConfig::AUDIO_QUEUE_CHUNKS) {
    overrun = true;
    partialSamples = 0;
    return;
  }
  memcpy(
    queuedChunks[queueTail],
    partialChunk,
    sizeof(partialChunk)
  );
  queueTail = (queueTail + 1) % DeckConfig::AUDIO_QUEUE_CHUNKS;
  queueCount++;
  partialSamples = 0;
}

}  // namespace

namespace AudioCodec {

void begin() {
  pinMode(DeckConfig::AUDIO_ENABLE, OUTPUT);
  // Active-low speaker amplifier remains disabled during microphone capture.
  digitalWrite(DeckConfig::AUDIO_ENABLE, HIGH);

  Wire.beginTransmission(DeckConfig::AUDIO_CODEC_ADDRESS);
  if (Wire.endTransmission() != 0) {
    return;
  }

  // Keep the full-duplex channel setup from the vendor echo example. Even
  // while the deck only reads the ADC, the enabled TX channel supplies the
  // shared BCLK/WS timing expected by the ES8311.
  i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(
    static_cast<i2s_port_t>(DeckConfig::AUDIO_I2S_PORT),
    I2S_ROLE_MASTER
  );
  channelConfig.auto_clear = true;
  if (i2s_new_channel(
        &channelConfig,
        &audioTxHandle,
        &audioRxHandle
      ) != ESP_OK) {
    return;
  }

  i2s_std_config_t standardConfig = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(DeckConfig::AUDIO_SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      I2S_DATA_BIT_WIDTH_16BIT,
      I2S_SLOT_MODE_STEREO
    ),
    .gpio_cfg = {
      .mclk = static_cast<gpio_num_t>(DeckConfig::AUDIO_MCLK),
      .bclk = static_cast<gpio_num_t>(DeckConfig::AUDIO_BCLK),
      .ws = static_cast<gpio_num_t>(DeckConfig::AUDIO_LRCLK),
      .dout = static_cast<gpio_num_t>(DeckConfig::AUDIO_DOUT),
      .din = static_cast<gpio_num_t>(DeckConfig::AUDIO_DIN),
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv = false,
      },
    },
  };
  standardConfig.clk_cfg.mclk_multiple = DeckConfig::AUDIO_MCLK_MULTIPLE;

  if (
    i2s_channel_init_std_mode(audioTxHandle, &standardConfig) != ESP_OK ||
    i2s_channel_init_std_mode(audioRxHandle, &standardConfig) != ESP_OK ||
    i2s_channel_enable(audioTxHandle) != ESP_OK ||
    i2s_channel_enable(audioRxHandle) != ESP_OK
  ) {
    if (audioTxHandle != nullptr) {
      i2s_channel_disable(audioTxHandle);
      i2s_del_channel(audioTxHandle);
      audioTxHandle = nullptr;
    }
    if (audioRxHandle != nullptr) {
      i2s_channel_disable(audioRxHandle);
      i2s_del_channel(audioRxHandle);
      audioRxHandle = nullptr;
    }
    return;
  }
  codecAvailable = initializeCodec();
  if (!codecAvailable) {
    i2s_channel_disable(audioTxHandle);
    i2s_channel_disable(audioRxHandle);
    i2s_del_channel(audioTxHandle);
    i2s_del_channel(audioRxHandle);
    audioTxHandle = nullptr;
    audioRxHandle = nullptr;
  }
}

bool isAvailable() {
  return codecAvailable;
}

bool isCapturing() {
  return captureActive;
}

bool startCapture() {
  if (!codecAvailable || audioRxHandle == nullptr || captureActive) {
    return false;
  }
  clearQueue();

  // Discard stale DMA samples without blocking the touch loop.
  int16_t discard[64];
  size_t bytesRead = 0;
  for (uint8_t attempt = 0; attempt < 4; attempt++) {
    if (i2s_channel_read(
          audioRxHandle,
          discard,
          sizeof(discard),
          &bytesRead,
          1
        ) != ESP_OK || bytesRead == 0) {
      break;
    }
  }
  captureActive = true;
  return true;
}

void stopCapture() {
  captureActive = false;
  if (partialSamples > 0) {
    const size_t remainingSamples =
      DeckConfig::AUDIO_CHUNK_SAMPLES - partialSamples;
    memset(
      partialChunk + partialSamples,
      0,
      remainingSamples * sizeof(int16_t)
    );
    enqueuePartialChunk();
  }
  partialSamples = 0;
}

void discardCapture() {
  captureActive = false;
  clearQueue();
}

void update() {
  if (!captureActive || overrun) {
    return;
  }
  if (queueCount >= DeckConfig::AUDIO_QUEUE_CHUNKS) {
    overrun = true;
    return;
  }

  size_t bytesRead = 0;
  const size_t remainingSamples =
    DeckConfig::AUDIO_CHUNK_SAMPLES - partialSamples;
  const size_t maximumFrames =
    sizeof(stereoReadBuffer) / (2 * sizeof(int16_t));
  const size_t framesToRead =
    remainingSamples < maximumFrames ? remainingSamples : maximumFrames;
  const size_t remainingBytes = framesToRead * 2 * sizeof(int16_t);
  // Read short DMA slices so the level meter and partial PCM buffer advance
  // even when a complete 20 ms chunk is not yet available. This also avoids
  // a long request timing out on boards whose DMA buffer is frame-packed.
  const size_t bytesToRead = remainingBytes < 128 ? remainingBytes : 128;
  const esp_err_t result = i2s_channel_read(
    audioRxHandle,
    stereoReadBuffer,
    bytesToRead,
    &bytesRead,
    1
  );
  if (result != ESP_OK && bytesRead == 0) {
    return;
  }
  if (bytesRead == 0) {
    return;
  }
  const size_t stereoSamplesRead = bytesRead / sizeof(int16_t);
  for (
    size_t index = 0;
    index + 1 < stereoSamplesRead &&
      partialSamples < DeckConfig::AUDIO_CHUNK_SAMPLES;
    index += 2
  ) {
    const int16_t left = stereoReadBuffer[index];
    const int16_t right = stereoReadBuffer[index + 1];
    const int32_t mono =
      (static_cast<int32_t>(left) + static_cast<int32_t>(right)) / 2;
    const uint32_t monoMagnitude = mono < 0 ? -mono : mono;
    if (monoMagnitude > latestPeakValue) {
      latestPeakValue = static_cast<uint16_t>(
        monoMagnitude > 65535 ? 65535 : monoMagnitude
      );
    }
    partialChunk[partialSamples++] = static_cast<int16_t>(mono);
  }
  if (partialSamples == DeckConfig::AUDIO_CHUNK_SAMPLES) {
    enqueuePartialChunk();
  }
}

uint16_t latestPeak() {
  return latestPeakValue;
}

bool readChunk(int16_t* samples, uint16_t& sampleCount) {
  if (samples == nullptr || queueCount == 0) {
    sampleCount = 0;
    return false;
  }
  memcpy(
    samples,
    queuedChunks[queueHead],
    sizeof(queuedChunks[queueHead])
  );
  queueHead = (queueHead + 1) % DeckConfig::AUDIO_QUEUE_CHUNKS;
  queueCount--;
  sampleCount = DeckConfig::AUDIO_CHUNK_SAMPLES;
  return true;
}

bool hasQueuedChunks() {
  return queueCount > 0;
}

bool didOverrun() {
  return overrun;
}

}  // namespace AudioCodec
