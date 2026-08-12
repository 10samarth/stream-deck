#pragma once

#include <Arduino.h>

#include "ActionIds.h"

namespace ActionConfig {

constexpr uint8_t PAGE_COUNT = 4;
constexpr uint8_t BUTTONS_PER_PAGE = 4;
constexpr uint8_t SLOT_COUNT = PAGE_COUNT * BUTTONS_PER_PAGE;

void begin();
const DeckAction& actionAt(uint8_t page, uint8_t button);

void beginUpdate();
bool stageAction(
  uint8_t slot,
  ActionKind kind,
  ActionId icon,
  uint16_t color,
  const char* label,
  const char* target
);
bool commitUpdate();
void cancelUpdate();
void restoreDefaults();

}  // namespace ActionConfig
