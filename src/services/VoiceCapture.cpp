#include "VoiceCapture.h"

#include <cstring>

#include "../config/DeckConfig.h"
#include "../drivers/AudioCodec.h"
#include "HostLink.h"

namespace {

enum class CaptureState : uint8_t {
  IDLE,
  RECORDING,
  FINISHING,
  WAITING_RESULT,
  RESULT,
  ERROR,
};

constexpr uint8_t SCHEMA_VERSION = 1;
constexpr uint8_t AUDIO_ERROR_OVERRUN = 1;
constexpr size_t RESULT_HEADER_SIZE = 7;
constexpr size_t RESULT_TEXT_SIZE = 96;

CaptureState state = CaptureState::IDLE;
uint32_t startedAt = 0;
uint32_t nextSessionId = 1;
uint32_t activeSessionId = 0;
uint8_t currentInputLevel = 0;
uint32_t stateGeneration = 0;
VoiceCapture::ResultKind currentResultKind =
  VoiceCapture::ResultKind::NEW_TASK;
char currentResultText[RESULT_TEXT_SIZE];
int16_t transmitChunk[DeckConfig::AUDIO_CHUNK_SAMPLES];

void writeUInt32LE(uint8_t* destination, uint32_t value) {
  destination[0] = static_cast<uint8_t>(value & 0xFFU);
  destination[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
  destination[2] = static_cast<uint8_t>((value >> 16) & 0xFFU);
  destination[3] = static_cast<uint8_t>((value >> 24) & 0xFFU);
}

uint32_t readUInt32LE(const uint8_t* source) {
  return
    static_cast<uint32_t>(source[0]) |
    (static_cast<uint32_t>(source[1]) << 8) |
    (static_cast<uint32_t>(source[2]) << 16) |
    (static_cast<uint32_t>(source[3]) << 24);
}

void clearResult() {
  currentResultText[0] = '\0';
  currentResultKind = VoiceCapture::ResultKind::NEW_TASK;
}

void failCapture() {
  AudioCodec::discardCapture();
  currentInputLevel = 0;
  state = CaptureState::ERROR;
  stateGeneration++;
}

void updateInputLevel(const int16_t* samples, uint16_t count) {
  uint32_t peak = 0;
  for (uint16_t index = 0; index < count; index++) {
    const int32_t sample = samples[index];
    const uint32_t magnitude = static_cast<uint32_t>(
      sample < 0 ? -sample : sample
    );
    if (magnitude > peak) {
      peak = magnitude;
    }
  }
  const uint32_t scaled = peak * 100U / 8192U;
  currentInputLevel = static_cast<uint8_t>(scaled > 100U ? 100U : scaled);
}

void updateInputLevelFromPeak(uint16_t peak) {
  const uint32_t scaled = static_cast<uint32_t>(peak) * 100U / 8192U;
  currentInputLevel = static_cast<uint8_t>(scaled > 100U ? 100U : scaled);
}

}  // namespace

namespace VoiceCapture {

void begin() {
  AudioCodec::begin();
  clearResult();
  state = AudioCodec::isAvailable()
    ? CaptureState::IDLE
    : CaptureState::ERROR;
  stateGeneration++;
}

bool isAvailable() {
  return AudioCodec::isAvailable();
}

bool isCapturing() {
  return state == CaptureState::RECORDING;
}

bool isWaitingForResult() {
  return state == CaptureState::FINISHING ||
    state == CaptureState::WAITING_RESULT;
}

bool start() {
  if (
    state == CaptureState::RECORDING ||
    state == CaptureState::FINISHING ||
    state == CaptureState::WAITING_RESULT ||
    !AudioCodec::startCapture()
  ) {
    return false;
  }

  clearResult();
  activeSessionId = nextSessionId++;
  if (activeSessionId == 0) {
    activeSessionId = nextSessionId++;
  }
  uint8_t beginPayload[9] = {SCHEMA_VERSION};
  writeUInt32LE(beginPayload + 1, activeSessionId);
  beginPayload[5] = static_cast<uint8_t>(
    DeckConfig::AUDIO_SAMPLE_RATE & 0xFFU
  );
  beginPayload[6] = static_cast<uint8_t>(
    (DeckConfig::AUDIO_SAMPLE_RATE >> 8) & 0xFFU
  );
  beginPayload[7] = 16;
  beginPayload[8] = 1;
  if (!HostLink::sendFrame(
        HostLink::MessageType::AUDIO_BEGIN,
        beginPayload,
        sizeof(beginPayload)
      )) {
    failCapture();
    return false;
  }
  currentInputLevel = 0;
  startedAt = millis();
  state = CaptureState::RECORDING;
  stateGeneration++;
  return true;
}

void stop() {
  if (state != CaptureState::RECORDING) {
    return;
  }
  AudioCodec::stopCapture();
  currentInputLevel = 0;
  state = CaptureState::FINISHING;
  stateGeneration++;
}

void cancel() {
  AudioCodec::discardCapture();
  currentInputLevel = 0;
  clearResult();
  activeSessionId = 0;
  state = AudioCodec::isAvailable()
    ? CaptureState::IDLE
    : CaptureState::ERROR;
  stateGeneration++;
}

void update() {
  if (state == CaptureState::RECORDING) {
    AudioCodec::update();
    // Update feedback from every raw I2S slice instead of waiting for a
    // complete 20 ms USB chunk. A flat meter here means no non-zero PCM has
    // reached the firmware at all, below speech recognition and USB.
    updateInputLevelFromPeak(AudioCodec::latestPeak());
    if (AudioCodec::didOverrun()) {
      AudioCodec::stopCapture();
      uint16_t discardedSamples = 0;
      while (AudioCodec::readChunk(transmitChunk, discardedSamples)) {
      }
      uint8_t errorPayload[6] = {SCHEMA_VERSION};
      writeUInt32LE(errorPayload + 1, activeSessionId);
      errorPayload[5] = AUDIO_ERROR_OVERRUN;
      currentInputLevel = 0;
      if (HostLink::sendFrame(
            HostLink::MessageType::ERROR,
            errorPayload,
            sizeof(errorPayload)
          )) {
        state = CaptureState::WAITING_RESULT;
        stateGeneration++;
      } else {
        failCapture();
      }
      return;
    }
    if (millis() - startedAt >= DeckConfig::AUDIO_MAX_CAPTURE_MS) {
      stop();
    }
  }

  if (
    state != CaptureState::RECORDING &&
    state != CaptureState::FINISHING
  ) {
    return;
  }

  uint16_t sampleCount = 0;
  if (AudioCodec::readChunk(transmitChunk, sampleCount)) {
    updateInputLevel(transmitChunk, sampleCount);
    if (!HostLink::sendFrame(
          HostLink::MessageType::AUDIO_CHUNK,
          reinterpret_cast<const uint8_t*>(transmitChunk),
          sampleCount * sizeof(int16_t)
        )) {
      failCapture();
    }
    return;
  }

  if (state == CaptureState::FINISHING) {
    if (HostLink::sendFrame(HostLink::MessageType::AUDIO_END, nullptr, 0)) {
      state = CaptureState::WAITING_RESULT;
      stateGeneration++;
    } else {
      failCapture();
    }
  }
}

uint8_t inputLevel() {
  return currentInputLevel;
}

uint32_t generation() {
  return stateGeneration;
}

bool applyResult(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < RESULT_HEADER_SIZE) {
    return false;
  }
  const uint32_t sessionId = readUInt32LE(payload + 1);
  const uint8_t kind = payload[5];
  const uint8_t textLength = payload[6];
  if (
    payload[0] != SCHEMA_VERSION ||
    sessionId != activeSessionId ||
    kind > static_cast<uint8_t>(ResultKind::ERROR) ||
    textLength >= RESULT_TEXT_SIZE ||
    RESULT_HEADER_SIZE + textLength != length ||
    (state != CaptureState::WAITING_RESULT && state != CaptureState::RESULT)
  ) {
    return false;
  }
  if (textLength > 0) {
    memcpy(currentResultText, payload + RESULT_HEADER_SIZE, textLength);
  }
  currentResultText[textLength] = '\0';
  currentResultKind = static_cast<ResultKind>(kind);
  state = CaptureState::RESULT;
  stateGeneration++;
  return true;
}

bool hasResult() {
  return state == CaptureState::RESULT;
}

bool resultCanSend() {
  return hasResult() && currentResultKind != ResultKind::ERROR;
}

ResultKind resultKind() {
  return currentResultKind;
}

const char* resultText() {
  return currentResultText;
}

bool resolveResult(bool send) {
  if (!hasResult() || (send && !resultCanSend())) {
    return false;
  }
  uint8_t payload[6] = {SCHEMA_VERSION};
  writeUInt32LE(payload + 1, activeSessionId);
  payload[5] = send ? 0 : 1;
  if (!HostLink::sendFrame(
        HostLink::MessageType::VOICE_ACTION,
        payload,
        sizeof(payload)
      )) {
    return false;
  }
  clearResult();
  activeSessionId = 0;
  state = CaptureState::IDLE;
  stateGeneration++;
  return true;
}

const char* statusText() {
  switch (state) {
    case CaptureState::IDLE: return "Voice ready";
    case CaptureState::RECORDING: return "Recording - release to stop";
    case CaptureState::FINISHING: return "Sending final audio";
    case CaptureState::WAITING_RESULT: return "Transcribing on Mac";
    case CaptureState::RESULT: return "Review voice result";
    case CaptureState::ERROR: return "Voice unavailable";
  }
  return "Voice unavailable";
}

}  // namespace VoiceCapture
