#pragma once

#include <Arduino.h>

namespace VoiceCapture {

enum class ResultKind : uint8_t {
  NEW_TASK = 0,
  QUESTION_ANSWER = 1,
  DRAFT = 2,
  ERROR = 3,
};

void begin();
bool isAvailable();
bool isCapturing();
bool isWaitingForResult();
bool start();
void stop();
void cancel();
void update();
uint8_t inputLevel();
uint32_t generation();
bool applyResult(const uint8_t* payload, uint16_t length);
bool hasResult();
bool resultCanSend();
ResultKind resultKind();
const char* resultText();
bool resolveResult(bool send);
const char* statusText();

}  // namespace VoiceCapture
