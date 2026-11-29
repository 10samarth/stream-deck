#include "HostLink.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

#include "../actions/ActionConfig.h"
#include "../core/Hardware.h"
#include "../ui/DeckUI.h"
#include "LiveData.h"
#include "AgentData.h"
#include "ContextData.h"
#include "USVSBData.h"
#include "VoiceCapture.h"
#include "../ui/NotificationOverlay.h"

namespace {

constexpr size_t LINE_SIZE = 192;
constexpr uint16_t MAX_BYTES_PER_UPDATE = 192;
// USB can deliver a complete 64-button configuration before the loop drains it.
constexpr size_t RX_BUFFER_SIZE = 12 * 1024;
constexpr size_t TX_BUFFER_SIZE = 8192;
constexpr uint8_t FRAME_MAGIC_0 = 0xA5;
constexpr uint8_t FRAME_MAGIC_1 = 0x5A;
constexpr uint8_t FRAME_VERSION = 2;
constexpr uint8_t SHELL_COMMAND_CAPABILITY = 0x01;
constexpr uint8_t EXPANDED_PAGES_CAPABILITY = 0x02;
constexpr uint8_t CONTEXT_CAPABILITY = 0x04;
constexpr size_t FRAME_HEADER_SIZE = 8;
constexpr size_t FRAME_CHECKSUM_SIZE = 2;
constexpr uint16_t MAX_FRAME_PAYLOAD_SIZE = 1024;
constexpr size_t FRAME_BUFFER_SIZE =
  FRAME_HEADER_SIZE + MAX_FRAME_PAYLOAD_SIZE + FRAME_CHECKSUM_SIZE;

char lineBuffer[LINE_SIZE];
size_t lineLength = 0;
uint8_t frameBuffer[FRAME_BUFFER_SIZE];
size_t frameLength = 0;
size_t expectedFrameLength = 0;
uint16_t nextSequence = 0;
uint8_t txBuffer[TX_BUFFER_SIZE];
size_t txHead = 0;
size_t txTail = 0;
size_t txCount = 0;

bool enqueueBytes(const uint8_t* bytes, size_t length) {
  if (
    length > TX_BUFFER_SIZE - txCount ||
    (length > 0 && bytes == nullptr)
  ) {
    return false;
  }
  for (size_t index = 0; index < length; index++) {
    txBuffer[txTail] = bytes[index];
    txTail = (txTail + 1) % TX_BUFFER_SIZE;
  }
  txCount += length;
  return true;
}

bool enqueueLegacyLine(const char* line) {
  const size_t length = strlen(line);
  if (length + 1 > TX_BUFFER_SIZE - txCount) {
    return false;
  }
  return enqueueBytes(
      reinterpret_cast<const uint8_t*>(line),
      length
    ) && enqueueBytes(reinterpret_cast<const uint8_t*>("\n"), 1);
}

void drainTransmitBuffer() {
  if (txCount == 0) {
    return;
  }
  const int available = DeckSerial.availableForWrite();
  if (available <= 0) {
    return;
  }
  size_t length = txCount;
  if (length > static_cast<size_t>(available)) {
    length = static_cast<size_t>(available);
  }
  if (length > MAX_BYTES_PER_UPDATE) {
    length = MAX_BYTES_PER_UPDATE;
  }
  const size_t contiguous = TX_BUFFER_SIZE - txHead;
  if (length > contiguous) {
    length = contiguous;
  }
  const size_t written = DeckSerial.write(txBuffer + txHead, length);
  if (written > 0) {
    txHead = (txHead + written) % TX_BUFFER_SIZE;
    txCount -= written;
  }
}

uint16_t updateCrc16(uint16_t crc, uint8_t value) {
  crc ^= static_cast<uint16_t>(value) << 8;
  for (uint8_t bit = 0; bit < 8; bit++) {
    crc = (crc & 0x8000U) != 0
      ? static_cast<uint16_t>((crc << 1) ^ 0x1021U)
      : static_cast<uint16_t>(crc << 1);
  }
  return crc;
}

uint16_t calculateCrc16(const uint8_t* bytes, size_t length) {
  uint16_t crc = 0xFFFFU;
  for (size_t index = 0; index < length; index++) {
    crc = updateCrc16(crc, bytes[index]);
  }
  return crc;
}

void parseLine() {
  unsigned int first;
  unsigned int second;
  unsigned int third;

  if (strcmp(lineBuffer, "CONFIG BEGIN 1") == 0) {
    ActionConfig::beginUpdate(ActionConfig::DEFAULT_PAGE_COUNT);
    return;
  }

  if (strncmp(lineBuffer, "CONFIG BEGIN ", 13) == 0) {
    int end = 0;
    if (sscanf(lineBuffer, "CONFIG BEGIN 2 %u%n", &first, &end) != 1 ||
        end == 0 || lineBuffer[end] != '\0' ||
        first > ActionConfig::MAX_PAGE_COUNT ||
        !ActionConfig::beginUpdate(static_cast<uint8_t>(first))) {
      ActionConfig::cancelUpdate();
      enqueueLegacyLine("CONFIG ERROR PAGES");
    }
    return;
  }

  if (strcmp(lineBuffer, "CONFIG CANCEL") == 0) {
    ActionConfig::cancelUpdate();
    return;
  }

  if (strcmp(lineBuffer, "CONFIG COMMIT") == 0) {
    if (ActionConfig::commitUpdate()) {
      enqueueLegacyLine("CONFIG OK");
      DeckUI::configurationChanged();
    } else {
      enqueueLegacyLine("CONFIG ERROR COMMIT");
    }
    return;
  }

  if (strncmp(lineBuffer, "BUTTON ", 7) == 0) {
    unsigned int fourth;
    int payloadOffset = 0;
    if (
      sscanf(lineBuffer, "BUTTON %u %u %u %u %n",
             &first, &second, &third, &fourth, &payloadOffset) == 4 &&
      payloadOffset > 0 && first < ActionConfig::MAX_SLOT_COUNT &&
      second <= ACTION_KIND_SHELL_COMMAND && third <= ACTION_TERMINAL &&
      fourth <= 0xFFFFU
    ) {
      char* label = lineBuffer + payloadOffset;
      char* separator = strchr(label, '|');
      if (separator != nullptr) {
        *separator = '\0';
        if (ActionConfig::stageAction(
              static_cast<uint8_t>(first),
              static_cast<ActionKind>(second),
              static_cast<ActionId>(third),
              static_cast<uint16_t>(fourth),
              label,
              separator + 1
            )) {
          return;
        }
      }
    }
    ActionConfig::cancelUpdate();
    enqueueLegacyLine("CONFIG ERROR BUTTON");
    return;
  }

  if (
    sscanf(lineBuffer, "TIME %u %u %u", &first, &second, &third) == 3 &&
    first <= 23 && second <= 59 && third <= 59
  ) {
    LiveData::setClock(first, second, third);
    return;
  }

  if (
    sscanf(lineBuffer, "DATE %u %u %u", &first, &second, &third) == 3 &&
    first >= 1 && first <= 7 &&
    second >= 1 && second <= 12 &&
    third >= 1 && third <= 31
  ) {
    LiveData::setDate(first, second, third);
    return;
  }

  if (
    sscanf(lineBuffer, "METRICS %u %u", &first, &second) == 2 &&
    first <= 1000 && second <= 1000
  ) {
    LiveData::setMetrics(first, second);
    return;
  }

  if (
    sscanf(lineBuffer, "VOLUME %u %u", &first, &second) == 2 &&
    first <= 100 && second <= 1
  ) {
    LiveData::setVolume(first, second != 0);
    return;
  }

  if (
    sscanf(lineBuffer, "BATTERY %u", &first) == 1 &&
    first <= 100
  ) {
    LiveData::setBattery(first);
    return;
  }

  int temperatureTenths;
  char temperatureUnit;
  char description[LiveData::WEATHER_DESCRIPTION_SIZE];
  if (
    sscanf(
      lineBuffer,
      "WEATHER %d %c %u %24[^\r\n]",
      &temperatureTenths,
      &temperatureUnit,
      &first,
      description
    ) == 4 &&
    temperatureTenths >= -1000 && temperatureTenths <= 1000 &&
    (temperatureUnit == 'C' || temperatureUnit == 'F') &&
    first <= 999
  ) {
    LiveData::setWeather(
      temperatureTenths,
      temperatureUnit,
      first,
      description
    );
  }
}

void consumeLineByte(char value) {
  if (value == '\r') {
    return;
  }

  if (value == '\n') {
    if (lineLength > 0) {
      lineBuffer[lineLength] = '\0';
      parseLine();
    }
    lineLength = 0;
    return;
  }

  if (lineLength + 1 < sizeof(lineBuffer)) {
    lineBuffer[lineLength++] = value;
  } else {
    lineLength = 0;
  }
}

void resetFrameParser() {
  frameLength = 0;
  expectedFrameLength = 0;
}

void alignFrameBuffer() {
  if (frameLength == 0) {
    return;
  }

  size_t magicIndex = frameLength;
  for (size_t index = 0; index + 1 < frameLength; index++) {
    if (
      frameBuffer[index] == FRAME_MAGIC_0 &&
      frameBuffer[index + 1] == FRAME_MAGIC_1
    ) {
      magicIndex = index;
      break;
    }
  }

  if (magicIndex < frameLength) {
    const size_t remaining = frameLength - magicIndex;
    memmove(frameBuffer, frameBuffer + magicIndex, remaining);
    frameLength = remaining;
  } else if (frameBuffer[frameLength - 1] == FRAME_MAGIC_0) {
    frameBuffer[0] = FRAME_MAGIC_0;
    frameLength = 1;
  } else {
    frameLength = 0;
  }
  expectedFrameLength = 0;
}

void processFrame() {
  const auto type = static_cast<HostLink::MessageType>(frameBuffer[3]);
  const uint16_t sequence =
    static_cast<uint16_t>(frameBuffer[4]) |
    (static_cast<uint16_t>(frameBuffer[5]) << 8);
  const uint16_t payloadLength =
    static_cast<uint16_t>(frameBuffer[6]) |
    (static_cast<uint16_t>(frameBuffer[7]) << 8);
  const uint8_t* payload = frameBuffer + FRAME_HEADER_SIZE;

  switch (type) {
    case HostLink::MessageType::HELLO: {
      const uint8_t capabilities[] = {
        FRAME_VERSION,
        SHELL_COMMAND_CAPABILITY | EXPANDED_PAGES_CAPABILITY | CONTEXT_CAPABILITY
      };
      HostLink::sendFrame(
        HostLink::MessageType::HELLO,
        capabilities,
        sizeof(capabilities)
      );
      break;
    }
    case HostLink::MessageType::PING:
      HostLink::sendFrame(HostLink::MessageType::PING, payload, payloadLength);
      break;
    case HostLink::MessageType::TASK_SNAPSHOT:
      AgentData::applyTaskSnapshot(payload, payloadLength);
      break;
    case HostLink::MessageType::APPROVAL:
      AgentData::applyApproval(payload, payloadLength);
      break;
    case HostLink::MessageType::QUESTION:
      AgentData::applyQuestion(payload, payloadLength);
      break;
    case HostLink::MessageType::NOTIFICATION:
      NotificationOverlay::showFromPayload(payload, payloadLength);
      break;
    case HostLink::MessageType::VOICE_RESULT:
      VoiceCapture::applyResult(payload, payloadLength);
      break;
    case HostLink::MessageType::USAGE_SNAPSHOT:
      AgentData::applyUsageSnapshot(payload, payloadLength);
      break;
    case HostLink::MessageType::USVSB_STATUS:
      USVSBData::apply(payload, payloadLength);
      break;
    case HostLink::MessageType::CONTEXT_SNAPSHOT:
      ContextData::apply(payload, payloadLength);
      break;
    default:
      // Messages flowing from the deck to the Mac are not consumed here.
      break;
  }

  (void)sequence;
}

void evaluateFrameBuffer() {
  while (true) {
    if (frameLength < 2) {
      return;
    }
    if (
      frameBuffer[0] != FRAME_MAGIC_0 ||
      frameBuffer[1] != FRAME_MAGIC_1
    ) {
      alignFrameBuffer();
      continue;
    }
    if (frameLength < FRAME_HEADER_SIZE) {
      return;
    }

    const uint16_t payloadLength =
      static_cast<uint16_t>(frameBuffer[6]) |
      (static_cast<uint16_t>(frameBuffer[7]) << 8);
    if (
      frameBuffer[2] != FRAME_VERSION ||
      payloadLength > MAX_FRAME_PAYLOAD_SIZE
    ) {
      memmove(frameBuffer, frameBuffer + 1, frameLength - 1);
      frameLength--;
      alignFrameBuffer();
      continue;
    }

    expectedFrameLength =
      FRAME_HEADER_SIZE + payloadLength + FRAME_CHECKSUM_SIZE;
    if (frameLength < expectedFrameLength) {
      return;
    }

    const size_t checksumIndex = FRAME_HEADER_SIZE + payloadLength;
    const uint16_t expectedChecksum =
      static_cast<uint16_t>(frameBuffer[checksumIndex]) |
      (static_cast<uint16_t>(frameBuffer[checksumIndex + 1]) << 8);
    const uint16_t actualChecksum = calculateCrc16(
      frameBuffer + 2,
      checksumIndex - 2
    );
    if (actualChecksum != expectedChecksum) {
      memmove(frameBuffer, frameBuffer + 1, frameLength - 1);
      frameLength--;
      expectedFrameLength = 0;
      alignFrameBuffer();
      continue;
    }

    processFrame();
    const size_t remaining = frameLength - expectedFrameLength;
    if (remaining > 0) {
      memmove(
        frameBuffer,
        frameBuffer + expectedFrameLength,
        remaining
      );
    }
    frameLength = remaining;
    expectedFrameLength = 0;
  }
}

void consumeIncomingByte(uint8_t value) {
  if (frameLength == 0) {
    if (value == FRAME_MAGIC_0) {
      frameBuffer[0] = value;
      frameLength = 1;
    } else {
      consumeLineByte(static_cast<char>(value));
    }
    return;
  }

  if (frameLength == 1 && value != FRAME_MAGIC_1) {
    consumeLineByte(static_cast<char>(FRAME_MAGIC_0));
    resetFrameParser();
    consumeIncomingByte(value);
    return;
  }

  if (frameLength < sizeof(frameBuffer)) {
    frameBuffer[frameLength++] = value;
    evaluateFrameBuffer();
  } else {
    resetFrameParser();
  }
}

}  // namespace

namespace HostLink {

void begin() {
  AgentData::begin();
  DeckSerial.setRxBufferSize(RX_BUFFER_SIZE);
  // Do not let an ordinary macOS CDC open be interpreted as the TinyUSB
  // bootloader handshake. The cu.usbmodem driver toggles DTR/RTS while it
  // opens a port, which is indistinguishable from an upload request here.
  // Uploads use the explicit BOOT/reset sequence documented by the companion.
  DeckSerial.enableReboot(false);
  DeckSerial.begin();
  txHead = 0;
  txTail = 0;
  txCount = 0;
}

void update() {
  drainTransmitBuffer();
  uint16_t processed = 0;
  while (DeckSerial.available() > 0 && processed < MAX_BYTES_PER_UPDATE) {
    const int value = DeckSerial.read();
    if (value >= 0) {
      consumeIncomingByte(static_cast<uint8_t>(value));
      processed++;
    }
  }
  drainTransmitBuffer();
}

void sendShellCommand(const char* commandId) {
  if (DeckSerial) {
    sendFrame(
      MessageType::RUN_SHELL_COMMAND,
      reinterpret_cast<const uint8_t*>(commandId),
      strlen(commandId)
    );
  }
}

bool sendFrame(MessageType type, const uint8_t* payload, uint16_t length) {
  if (length > MAX_FRAME_PAYLOAD_SIZE || (length > 0 && payload == nullptr)) {
    return false;
  }

  uint8_t header[FRAME_HEADER_SIZE] = {
    FRAME_MAGIC_0,
    FRAME_MAGIC_1,
    FRAME_VERSION,
    static_cast<uint8_t>(type),
    static_cast<uint8_t>(nextSequence & 0xFFU),
    static_cast<uint8_t>((nextSequence >> 8) & 0xFFU),
    static_cast<uint8_t>(length & 0xFFU),
    static_cast<uint8_t>((length >> 8) & 0xFFU),
  };
  uint16_t checksum = calculateCrc16(header + 2, FRAME_HEADER_SIZE - 2);
  for (uint16_t index = 0; index < length; index++) {
    checksum = updateCrc16(checksum, payload[index]);
  }
  const uint8_t checksumBytes[FRAME_CHECKSUM_SIZE] = {
    static_cast<uint8_t>(checksum & 0xFFU),
    static_cast<uint8_t>((checksum >> 8) & 0xFFU),
  };

  const size_t frameSize = sizeof(header) + length + sizeof(checksumBytes);
  if (frameSize > TX_BUFFER_SIZE - txCount) {
    return false;
  }
  if (!enqueueBytes(header, sizeof(header))) {
    return false;
  }
  if (length > 0 && !enqueueBytes(payload, length)) {
    return false;
  }
  if (!enqueueBytes(checksumBytes, sizeof(checksumBytes))) {
    return false;
  }
  nextSequence++;
  return true;
}

}  // namespace HostLink
