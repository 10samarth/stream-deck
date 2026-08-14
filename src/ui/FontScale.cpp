#include "FontScale.h"

#include <Preferences.h>

namespace {

constexpr int8_t DEFAULT_OFFSET = 0;

Preferences preferences;
bool preferencesReady = false;
int8_t currentOffset = DEFAULT_OFFSET;

int8_t clampOffset(int8_t value) {
  if (value < FontScale::MIN_OFFSET) {
    return FontScale::MIN_OFFSET;
  }
  if (value > FontScale::MAX_OFFSET) {
    return FontScale::MAX_OFFSET;
  }
  return value;
}

}  // namespace

namespace FontScale {

void begin() {
  preferencesReady = preferences.begin("ui", false);
  if (!preferencesReady) {
    return;
  }

  currentOffset = clampOffset(
    preferences.getChar("fontOffset", DEFAULT_OFFSET)
  );
}

int8_t offset() {
  return currentOffset;
}

void setOffset(int8_t value) {
  currentOffset = clampOffset(value);
  if (preferencesReady) {
    preferences.putChar("fontOffset", currentOffset);
  }
}

uint8_t adjustedSize(uint8_t baseSize) {
  int16_t adjusted = static_cast<int16_t>(baseSize) + currentOffset;
  if (adjusted < 1) {
    adjusted = 1;
  }
  return static_cast<uint8_t>(adjusted);
}

void setTextSize(Adafruit_GFX& surface, uint8_t baseSize) {
  surface.setTextSize(adjustedSize(baseSize));
}

const char* label() {
  if (currentOffset < 0) {
    return "SMALL";
  }
  if (currentOffset > 0) {
    return "LARGE";
  }
  return "NORMAL";
}

}  // namespace FontScale
