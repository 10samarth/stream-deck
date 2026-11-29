#pragma once

#include <Arduino.h>

namespace ContextData {

enum class Profile : uint8_t {
  LAUNCHER = 0,
  FIREFOX_PLAYING = 2,
  FIREFOX_PAUSED = 3,
  VSCODE = 4,
  CHATGPT = 5,
  CHATGPT_WEB = 6,
  FIREFOX = 7,
};

struct Snapshot {
  Profile profile;
  uint32_t generation;
};

void apply(const uint8_t* payload, uint16_t length);
Snapshot current();
bool sendTap(Snapshot snapshot, uint8_t slot);

}  // namespace ContextData
