#pragma once

#include <Arduino.h>

namespace DisplayPower {

void begin();
void update();

// Records activity and restores normal brightness. Returns true when the touch
// was used to wake a dimmed or dark display and should not trigger a UI action.
bool wakeFromTouch();
void wakeForNotification();

uint8_t normalBrightness();
uint8_t dimBrightness();
uint8_t dimAfterMinutes();
uint8_t offAfterMinutes();
bool alwaysOn();

void setNormalBrightness(uint8_t percent);
void setDimBrightness(uint8_t percent);
void setDimAfterMinutes(uint8_t minutes);
void setOffAfterMinutes(uint8_t minutes);
void setAlwaysOn(bool enabled);
void restoreDefaults();

}  // namespace DisplayPower
