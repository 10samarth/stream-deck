#pragma once

#include <Arduino.h>

namespace HostLink {

enum class MessageType : uint8_t {
  HELLO = 0x01,
  PING = 0x02,
  ERROR = 0x03,

  AUDIO_BEGIN = 0x10,
  AUDIO_CHUNK = 0x11,
  AUDIO_END = 0x12,
  VOICE_ACTION = 0x13,

  TASK_CANCEL = 0x20,
  QUESTION_ANSWER = 0x21,
  APPROVAL_DECISION = 0x22,
  NOTIFICATION_ACK = 0x23,

  TASK_SNAPSHOT = 0x30,
  QUESTION = 0x31,
  APPROVAL = 0x32,
  NOTIFICATION = 0x33,
  VOICE_RESULT = 0x34,
  USAGE_SNAPSHOT = 0x37,
  USVSB_STATUS = 0x38,

  TELEMETRY = 0x40,
  BUTTON_CONFIGURATION = 0x41,
  RUN_SHELL_COMMAND = 0x42,
  CONTEXT_SNAPSHOT = 0x43,
  CONTEXT_TAP = 0x44,
};

void begin();
void update();
void sendShellCommand(const char* commandId);
bool sendFrame(MessageType type, const uint8_t* payload, uint16_t length);

}  // namespace HostLink
