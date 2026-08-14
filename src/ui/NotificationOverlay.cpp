#include "NotificationOverlay.h"

#include <Adafruit_ILI9341.h>
#include <cstring>

#include "../core/Hardware.h"
#include "../drivers/DisplayPower.h"
#include "../drivers/StatusLight.h"
#include "../services/AgentData.h"
#include "../services/HostLink.h"
#include "../ui/FontScale.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint8_t PAYLOAD_SCHEMA_VERSION = 1;
constexpr size_t PAYLOAD_HEADER_SIZE = 8;
constexpr uint32_t DISPLAY_DURATION_MS = 8000;
constexpr int16_t CARD_X = 12;
constexpr int16_t CARD_Y = 48;
constexpr int16_t CARD_WIDTH = 296;
constexpr int16_t CARD_HEIGHT = 144;
constexpr int16_t OPEN_X = 222;
constexpr int16_t OPEN_Y = 155;
constexpr int16_t OPEN_WIDTH = 73;
constexpr int16_t OPEN_HEIGHT = 27;
constexpr uint16_t CARD_BG = rgb565(26, 28, 34);
constexpr uint16_t BORDER = rgb565(105, 115, 145);
constexpr uint16_t SECONDARY_TEXT = rgb565(179, 184, 197);
constexpr uint16_t ACCENT = rgb565(70, 125, 245);
constexpr uint16_t SUCCESS = rgb565(50, 190, 105);
constexpr uint16_t FAILURE = rgb565(224, 75, 85);
constexpr uint16_t WARNING = rgb565(238, 174, 55);

bool visible = false;
bool unread = false;
uint32_t shownAt = 0;
uint32_t notificationTaskId = 0;
AgentData::TaskState outcome = AgentData::TaskState::COMPLETED;
char title[AgentData::TITLE_SIZE];
char recap[AgentData::RECAP_SIZE];

uint32_t readUInt32LE(const uint8_t* bytes) {
  return
    static_cast<uint32_t>(bytes[0]) |
    (static_cast<uint32_t>(bytes[1]) << 8) |
    (static_cast<uint32_t>(bytes[2]) << 16) |
    (static_cast<uint32_t>(bytes[3]) << 24);
}

void copyText(
  char* destination,
  size_t destinationSize,
  const uint8_t* source,
  uint8_t sourceLength
) {
  const size_t copyLength = sourceLength < destinationSize - 1
    ? sourceLength
    : destinationSize - 1;
  if (copyLength > 0) {
    memcpy(destination, source, copyLength);
  }
  destination[copyLength] = '\0';
}

void printClipped(const char* text, uint8_t maximum) {
  if (text == nullptr || maximum == 0) {
    return;
  }
  uint8_t length = 0;
  while (length < maximum && text[length] != '\0') {
    length++;
  }
  const bool truncated = text[length] != '\0';
  if (truncated && maximum > 3) {
    length = static_cast<uint8_t>(maximum - 3);
  }
  for (uint8_t index = 0; index < length; index++) {
    display.write(static_cast<uint8_t>(text[index]));
  }
  if (truncated && maximum > 3) {
    display.print("...");
  }
}

const char* outcomeLabel() {
  switch (outcome) {
    case AgentData::TaskState::COMPLETED: return "TASK COMPLETED";
    case AgentData::TaskState::FAILED: return "TASK FAILED";
    case AgentData::TaskState::CANCELLED: return "TASK CANCELLED";
    case AgentData::TaskState::WAITING_FOR_APPROVAL:
    case AgentData::TaskState::WAITING_FOR_ANSWER:
      return "ACTION REQUIRED";
    default: return "TASK UPDATE";
  }
}

uint16_t outcomeColor() {
  if (outcome == AgentData::TaskState::COMPLETED) {
    return SUCCESS;
  }
  if (
    outcome == AgentData::TaskState::WAITING_FOR_APPROVAL ||
    outcome == AgentData::TaskState::WAITING_FOR_ANSWER
  ) {
    return WARNING;
  }
  return FAILURE;
}

void setUnreadIndicator(bool enabled) {
  if (!enabled) {
    StatusLight::clearNotification();
    return;
  }
  const StatusLight::TaskState state =
    outcome == AgentData::TaskState::COMPLETED
      ? StatusLight::TaskState::COMPLETED
      : outcome == AgentData::TaskState::FAILED
        ? StatusLight::TaskState::FAILED
        : outcome == AgentData::TaskState::CANCELLED
          ? StatusLight::TaskState::CANCELLED
          : StatusLight::TaskState::WAITING;
  StatusLight::showNotification(state);
}

void acknowledgeNotification() {
  uint8_t payload[5] = {PAYLOAD_SCHEMA_VERSION};
  payload[1] = static_cast<uint8_t>(notificationTaskId & 0xFFU);
  payload[2] = static_cast<uint8_t>((notificationTaskId >> 8) & 0xFFU);
  payload[3] = static_cast<uint8_t>((notificationTaskId >> 16) & 0xFFU);
  payload[4] = static_cast<uint8_t>((notificationTaskId >> 24) & 0xFFU);
  HostLink::sendFrame(
    HostLink::MessageType::NOTIFICATION_ACK,
    payload,
    sizeof(payload)
  );
  unread = false;
  setUnreadIndicator(false);
}

void draw() {
  DisplayPower::wakeForNotification();
  display.fillRoundRect(
    CARD_X,
    CARD_Y,
    CARD_WIDTH,
    CARD_HEIGHT,
    12,
    CARD_BG
  );
  display.drawRoundRect(
    CARD_X,
    CARD_Y,
    CARD_WIDTH,
    CARD_HEIGHT,
    12,
    BORDER
  );
  display.drawRoundRect(
    CARD_X + 1,
    CARD_Y + 1,
    CARD_WIDTH - 2,
    CARD_HEIGHT - 2,
    11,
    BORDER
  );

  display.setTextWrap(false);
  FontScale::setTextSize(display, 1);
  display.setTextColor(outcomeColor());
  display.setCursor(25, 61);
  display.print(outcomeLabel());

  FontScale::setTextSize(display, 2);
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(25, 80);
  printClipped(title, 22);

  display.setTextWrap(true);
  FontScale::setTextSize(display, 1);
  display.setTextColor(SECONDARY_TEXT);
  display.setCursor(25, 109);
  display.setTextWrap(false);
  printClipped(recap, 46);

  display.setTextWrap(false);
  display.fillRoundRect(
    OPEN_X,
    OPEN_Y,
    OPEN_WIDTH,
    OPEN_HEIGHT,
    6,
    ACCENT
  );
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(244, 165);
  display.print("Open");
  display.setCursor(25, 165);
  display.setTextColor(SECONDARY_TEXT);
  display.print("Tap elsewhere to dismiss");
}

}  // namespace

namespace NotificationOverlay {

void begin() {
  visible = false;
  unread = false;
  setUnreadIndicator(false);
}

bool showFromPayload(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < PAYLOAD_HEADER_SIZE) {
    return false;
  }

  const uint8_t titleLength = payload[6];
  const uint8_t recapLength = payload[7];
  if (
    payload[0] != PAYLOAD_SCHEMA_VERSION ||
    payload[5] > static_cast<uint8_t>(AgentData::TaskState::CANCELLED) ||
    titleLength >= sizeof(title) ||
    recapLength >= sizeof(recap) ||
    PAYLOAD_HEADER_SIZE + titleLength + recapLength != length
  ) {
    return false;
  }

  notificationTaskId = readUInt32LE(payload + 1);
  outcome = static_cast<AgentData::TaskState>(payload[5]);
  copyText(title, sizeof(title), payload + PAYLOAD_HEADER_SIZE, titleLength);
  copyText(
    recap,
    sizeof(recap),
    payload + PAYLOAD_HEADER_SIZE + titleLength,
    recapLength
  );
  visible = true;
  unread = true;
  setUnreadIndicator(true);
  shownAt = millis();
  draw();
  return true;
}

bool isVisible() {
  return visible;
}

bool isUnread() {
  return unread;
}

uint32_t taskId() {
  return notificationTaskId;
}

TapResult handleTouch(int16_t touchX, int16_t touchY) {
  if (!visible) {
    return TapResult::NOT_HANDLED;
  }

  const bool open =
    touchX >= OPEN_X && touchX < OPEN_X + OPEN_WIDTH &&
    touchY >= OPEN_Y && touchY < OPEN_Y + OPEN_HEIGHT;
  visible = false;
  acknowledgeNotification();
  return open ? TapResult::OPEN_TASK : TapResult::DISMISSED;
}

bool update() {
  if (!visible || millis() - shownAt < DISPLAY_DURATION_MS) {
    return false;
  }
  visible = false;
  return true;
}

}  // namespace NotificationOverlay
