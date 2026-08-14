#include "DisplayPower.h"

#include <Preferences.h>

#include "../config/DeckConfig.h"

namespace {

constexpr uint8_t DEFAULT_NORMAL_BRIGHTNESS = 65;
constexpr uint8_t DEFAULT_DIM_BRIGHTNESS = 20;
constexpr uint8_t DEFAULT_DIM_AFTER_MINUTES = 5;
constexpr uint8_t DEFAULT_OFF_AFTER_MINUTES = 25;
constexpr bool DEFAULT_ALWAYS_ON = false;
constexpr uint32_t BACKLIGHT_PWM_FREQUENCY = 20000;
constexpr uint8_t BACKLIGHT_PWM_RESOLUTION = 8;

constexpr uint8_t MIN_NORMAL_BRIGHTNESS = 10;
constexpr uint8_t MAX_BRIGHTNESS = 100;
constexpr uint8_t MIN_DIM_AFTER_MINUTES = 1;
constexpr uint8_t MAX_DIM_AFTER_MINUTES = 60;
constexpr uint8_t MAX_OFF_AFTER_MINUTES = 180;

enum class PowerState : uint8_t {
  NORMAL,
  DIMMED,
  OFF
};

Preferences preferences;
bool preferencesReady = false;

uint8_t normalLevel = DEFAULT_NORMAL_BRIGHTNESS;
uint8_t dimLevel = DEFAULT_DIM_BRIGHTNESS;
uint8_t dimMinutes = DEFAULT_DIM_AFTER_MINUTES;
uint8_t offMinutes = DEFAULT_OFF_AFTER_MINUTES;
bool alwaysOnEnabled = DEFAULT_ALWAYS_ON;

uint32_t lastInteractionMs = 0;
PowerState powerState = PowerState::NORMAL;

uint8_t clampValue(uint8_t value, uint8_t minimum, uint8_t maximum) {
  if (value < minimum) {
    return minimum;
  }
  if (value > maximum) {
    return maximum;
  }
  return value;
}

void applyBrightness(uint8_t percent) {
  const uint16_t duty =
    (static_cast<uint16_t>(percent) * 255U + 50U) / 100U;
  analogWrite(DeckConfig::TFT_BL, static_cast<uint8_t>(duty));
}

void saveLevels() {
  if (!preferencesReady) {
    return;
  }
  preferences.putUChar("normal", normalLevel);
  preferences.putUChar("dim", dimLevel);
}

void saveTimeouts() {
  if (!preferencesReady) {
    return;
  }
  preferences.putUChar("dimAfter", dimMinutes);
  preferences.putUChar("offAfter", offMinutes);
  preferences.putBool("alwaysOn", alwaysOnEnabled);
}

void loadSettings() {
  preferencesReady = preferences.begin("display", false);
  if (!preferencesReady) {
    return;
  }

  normalLevel = clampValue(
    preferences.getUChar("normal", DEFAULT_NORMAL_BRIGHTNESS),
    MIN_NORMAL_BRIGHTNESS,
    MAX_BRIGHTNESS
  );
  dimLevel = clampValue(
    preferences.getUChar("dim", DEFAULT_DIM_BRIGHTNESS),
    0,
    normalLevel
  );
  dimMinutes = clampValue(
    preferences.getUChar("dimAfter", DEFAULT_DIM_AFTER_MINUTES),
    MIN_DIM_AFTER_MINUTES,
    MAX_DIM_AFTER_MINUTES
  );
  offMinutes = clampValue(
    preferences.getUChar("offAfter", DEFAULT_OFF_AFTER_MINUTES),
    static_cast<uint8_t>(dimMinutes + 1),
    MAX_OFF_AFTER_MINUTES
  );
  alwaysOnEnabled = preferences.getBool("alwaysOn", DEFAULT_ALWAYS_ON);
}

}  // namespace

namespace DisplayPower {

void begin() {
  pinMode(DeckConfig::TFT_BL, OUTPUT);
  // The ESP32 analogWrite default is 1 kHz, which can produce visible rolling
  // bands on this backlight. Use inaudible, flicker-free 20 kHz PWM instead.
  analogWriteFrequency(DeckConfig::TFT_BL, BACKLIGHT_PWM_FREQUENCY);
  analogWriteResolution(DeckConfig::TFT_BL, BACKLIGHT_PWM_RESOLUTION);
  loadSettings();

  powerState = PowerState::NORMAL;
  lastInteractionMs = millis();
  applyBrightness(normalLevel);
}

void update() {
  if (alwaysOnEnabled) {
    if (powerState != PowerState::NORMAL) {
      powerState = PowerState::NORMAL;
      applyBrightness(normalLevel);
    }
    return;
  }

  const uint32_t idleMs = millis() - lastInteractionMs;
  const uint32_t offAfterMs =
    static_cast<uint32_t>(offMinutes) * 60UL * 1000UL;
  const uint32_t dimAfterMs =
    static_cast<uint32_t>(dimMinutes) * 60UL * 1000UL;

  if (idleMs >= offAfterMs) {
    if (powerState != PowerState::OFF) {
      powerState = PowerState::OFF;
      applyBrightness(0);
    }
    return;
  }

  if (idleMs >= dimAfterMs && powerState == PowerState::NORMAL) {
    powerState = PowerState::DIMMED;
    applyBrightness(dimLevel);
  }
}

bool wakeFromTouch() {
  const bool consumed = powerState != PowerState::NORMAL;
  lastInteractionMs = millis();

  if (consumed) {
    powerState = PowerState::NORMAL;
    applyBrightness(normalLevel);
  }

  return consumed;
}

void wakeForNotification() {
  powerState = PowerState::NORMAL;
  lastInteractionMs = millis();
  applyBrightness(normalLevel);
}

uint8_t normalBrightness() {
  return normalLevel;
}

uint8_t dimBrightness() {
  return dimLevel;
}

uint8_t dimAfterMinutes() {
  return dimMinutes;
}

uint8_t offAfterMinutes() {
  return offMinutes;
}

bool alwaysOn() {
  return alwaysOnEnabled;
}

void setNormalBrightness(uint8_t percent) {
  normalLevel = clampValue(
    percent,
    MIN_NORMAL_BRIGHTNESS,
    MAX_BRIGHTNESS
  );
  if (dimLevel > normalLevel) {
    dimLevel = normalLevel;
  }

  if (powerState == PowerState::NORMAL) {
    applyBrightness(normalLevel);
  } else if (powerState == PowerState::DIMMED) {
    applyBrightness(dimLevel);
  }
  saveLevels();
}

void setDimBrightness(uint8_t percent) {
  dimLevel = clampValue(percent, 0, normalLevel);
  if (powerState == PowerState::DIMMED) {
    applyBrightness(dimLevel);
  }
  saveLevels();
}

void setDimAfterMinutes(uint8_t minutes) {
  uint8_t maximum = static_cast<uint8_t>(offMinutes - 1);
  if (maximum > MAX_DIM_AFTER_MINUTES) {
    maximum = MAX_DIM_AFTER_MINUTES;
  }
  dimMinutes = clampValue(
    minutes,
    MIN_DIM_AFTER_MINUTES,
    maximum
  );
  saveTimeouts();
}

void setOffAfterMinutes(uint8_t minutes) {
  offMinutes = clampValue(
    minutes,
    static_cast<uint8_t>(dimMinutes + 1),
    MAX_OFF_AFTER_MINUTES
  );
  saveTimeouts();
}

void setAlwaysOn(bool enabled) {
  alwaysOnEnabled = enabled;
  powerState = PowerState::NORMAL;
  lastInteractionMs = millis();
  applyBrightness(normalLevel);
  saveTimeouts();
}

void restoreDefaults() {
  normalLevel = DEFAULT_NORMAL_BRIGHTNESS;
  dimLevel = DEFAULT_DIM_BRIGHTNESS;
  dimMinutes = DEFAULT_DIM_AFTER_MINUTES;
  offMinutes = DEFAULT_OFF_AFTER_MINUTES;
  alwaysOnEnabled = DEFAULT_ALWAYS_ON;
  powerState = PowerState::NORMAL;
  lastInteractionMs = millis();

  applyBrightness(normalLevel);
  saveLevels();
  saveTimeouts();
}

}  // namespace DisplayPower
