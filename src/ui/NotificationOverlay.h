#pragma once

#include <Arduino.h>

namespace NotificationOverlay {

enum class TapResult : uint8_t {
  NOT_HANDLED,
  DISMISSED,
  OPEN_TASK,
};

void begin();
bool showFromPayload(const uint8_t* payload, uint16_t length);
bool isVisible();
bool isUnread();
uint32_t taskId();
TapResult handleTouch(int16_t touchX, int16_t touchY);
// Returns true when an expired overlay exposed pixels that must be restored.
bool update();

}  // namespace NotificationOverlay
