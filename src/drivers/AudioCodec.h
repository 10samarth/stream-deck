#pragma once

#include <Arduino.h>

namespace AudioCodec {

void begin();
bool isAvailable();
bool isCapturing();
bool startCapture();
void stopCapture();
void discardCapture();
void update();
uint16_t latestPeak();
bool readChunk(int16_t* samples, uint16_t& sampleCount);
bool hasQueuedChunks();
bool didOverrun();

}  // namespace AudioCodec
