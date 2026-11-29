#include "StatusLight.h"

#include <esp32-hal-rgb-led.h>

#include "../config/DeckConfig.h"

namespace {

StatusLight::TaskState taskState = StatusLight::TaskState::READY;
StatusLight::TaskState notificationState = StatusLight::TaskState::READY;
bool notificationVisible = false;
uint8_t lastRed = 0xFF;
uint8_t lastGreen = 0xFF;
uint8_t lastBlue = 0xFF;

uint8_t pulseLevel() {
  const uint8_t phase = static_cast<uint8_t>((millis() / 70) % 32);
  const uint8_t triangle = phase < 16 ? phase : 31 - phase;
  return static_cast<uint8_t>(5 + triangle);
}

void writeColor(uint8_t red, uint8_t green, uint8_t blue) {
  if (red == lastRed && green == lastGreen && blue == lastBlue) {
    return;
  }
  rgbLedWrite(DeckConfig::RGB_STATUS_LED, red, green, blue);
  lastRed = red;
  lastGreen = green;
  lastBlue = blue;
}

void colorForState(
  StatusLight::TaskState state,
  bool animated,
  uint8_t& red,
  uint8_t& green,
  uint8_t& blue
) {
  const uint8_t level = animated ? pulseLevel() : 16;
  switch (state) {
    case StatusLight::TaskState::READY:
      red = 0;
      green = 0;
      blue = 0;
      break;
    case StatusLight::TaskState::QUEUED:
      red = level;
      green = static_cast<uint8_t>(level / 2);
      blue = 0;
      break;
    case StatusLight::TaskState::RUNNING:
      red = 0;
      green = static_cast<uint8_t>(level / 2);
      blue = level;
      break;
    case StatusLight::TaskState::WAITING:
      red = level;
      green = static_cast<uint8_t>(level / 2);
      blue = 0;
      break;
    case StatusLight::TaskState::COMPLETED:
      red = 0;
      green = 18;
      blue = 4;
      break;
    case StatusLight::TaskState::FAILED:
      red = 20;
      green = 0;
      blue = 0;
      break;
    case StatusLight::TaskState::CANCELLED:
      red = 5;
      green = 5;
      blue = 5;
      break;
  }
}

void refresh() {
  const StatusLight::TaskState state = notificationVisible
    ? notificationState
    : taskState;
  uint8_t red = 0;
  uint8_t green = 0;
  uint8_t blue = 0;
  colorForState(
    state,
    !notificationVisible &&
      (state == StatusLight::TaskState::QUEUED ||
       state == StatusLight::TaskState::RUNNING ||
       state == StatusLight::TaskState::WAITING),
    red,
    green,
    blue
  );
  writeColor(red, green, blue);
}

}  // namespace

namespace StatusLight {

void begin() {
  taskState = TaskState::READY;
  notificationState = TaskState::READY;
  notificationVisible = false;
  lastRed = 0xFF;
  lastGreen = 0xFF;
  lastBlue = 0xFF;
  refresh();
}

void setTaskState(TaskState state) {
  if (taskState == state) {
    return;
  }
  taskState = state;
  refresh();
}

void showNotification(TaskState state) {
  notificationState = state;
  notificationVisible = true;
  refresh();
}

void clearNotification() {
  if (!notificationVisible) {
    return;
  }
  notificationVisible = false;
  refresh();
}

void update() {
  if (!notificationVisible) {
    refresh();
  }
}

}  // namespace StatusLight
