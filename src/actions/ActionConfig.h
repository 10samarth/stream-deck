#pragma once

#include <Arduino.h>

#include "ActionIds.h"

namespace ActionConfig {

constexpr uint8_t BUTTONS_PER_PAGE = 4;
constexpr uint8_t DEFAULT_PAGE_COUNT = 4;
constexpr uint8_t MAX_PAGE_COUNT = 16;
constexpr uint8_t MAX_SLOT_COUNT = MAX_PAGE_COUNT * BUTTONS_PER_PAGE;

void begin();
uint8_t pageCount();
const DeckAction& actionAt(uint8_t page, uint8_t button);

bool beginUpdate(uint8_t pageCount);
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
