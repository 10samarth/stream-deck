#include "AgentApp.h"

#include <Adafruit_ILI9341.h>

#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "../services/AgentData.h"
#include "../services/HostLink.h"
#include "../services/VoiceCapture.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint16_t SCREEN_BG = rgb565(15, 15, 17);
constexpr uint16_t CARD_BG = rgb565(31, 33, 38);
constexpr uint16_t BORDER = rgb565(65, 68, 76);
constexpr uint16_t SECONDARY_TEXT = rgb565(170, 174, 184);
constexpr uint16_t ACCENT = rgb565(70, 125, 245);
constexpr uint16_t SUCCESS = rgb565(50, 190, 105);
constexpr uint16_t WARNING = rgb565(238, 174, 55);
constexpr uint16_t FAILURE = rgb565(224, 75, 85);
constexpr uint8_t TASKS_PER_PAGE = 3;

bool openState = false;
int8_t selectedTask = -1;
uint32_t selectedTaskId = 0;
uint8_t taskPage = 0;
uint32_t drawnGeneration = 0;
uint32_t drawnElapsedTick = 0;
bool drawnCaptureState = false;
uint32_t drawnVoiceGeneration = 0;
uint8_t drawnInputLevel = 0;

const char* stateLabel(AgentData::TaskState state) {
  switch (state) {
    case AgentData::TaskState::QUEUED: return "Queued";
    case AgentData::TaskState::RUNNING: return "Running";
    case AgentData::TaskState::WAITING_FOR_APPROVAL: return "Approval needed";
    case AgentData::TaskState::WAITING_FOR_ANSWER: return "Answer needed";
    case AgentData::TaskState::COMPLETED: return "Completed";
    case AgentData::TaskState::FAILED: return "Failed";
    case AgentData::TaskState::CANCELLED: return "Cancelled";
  }
  return "Unknown";
}

uint16_t stateColor(AgentData::TaskState state) {
  switch (state) {
    case AgentData::TaskState::COMPLETED: return SUCCESS;
    case AgentData::TaskState::FAILED:
    case AgentData::TaskState::CANCELLED: return FAILURE;
    case AgentData::TaskState::WAITING_FOR_APPROVAL:
    case AgentData::TaskState::WAITING_FOR_ANSWER: return WARNING;
    case AgentData::TaskState::QUEUED:
    case AgentData::TaskState::RUNNING: return ACCENT;
  }
  return SECONDARY_TEXT;
}

bool isCancellable(AgentData::TaskState state) {
  return
    state == AgentData::TaskState::RUNNING ||
    state == AgentData::TaskState::WAITING_FOR_APPROVAL ||
    state == AgentData::TaskState::WAITING_FOR_ANSWER;
}

void drawHeader() {
  display.fillRect(0, 0, DeckConfig::SCREEN_WIDTH, 36, SCREEN_BG);
  display.setTextWrap(false);
  display.setTextColor(ILI9341_WHITE);
  display.setTextSize(2);
  display.setCursor(10, 10);
  display.print("Agent Tasks");
  if (selectedTask < 0 && AgentData::taskCount() > TASKS_PER_PAGE) {
    const uint8_t pageCount =
      (AgentData::taskCount() + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
    display.setTextSize(1);
    display.setTextColor(SECONDARY_TEXT);
    display.setCursor(151, 15);
    display.print(taskPage + 1);
    display.print('/');
    display.print(pageCount);
  }

  display.fillRoundRect(264, 5, 51, 27, 6, CARD_BG);
  display.drawRoundRect(264, 5, 51, 27, 6, BORDER);
  display.setTextSize(1);
  display.setCursor(selectedTask >= 0 ? 278 : 278, 15);
  display.print(selectedTask >= 0 ? "Back" : "Deck");

  const uint16_t micColor = VoiceCapture::isCapturing() ? FAILURE : ACCENT;
  display.fillRoundRect(207, 5, 50, 27, 6, micColor);
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(218, 15);
  if (VoiceCapture::isCapturing()) {
    display.print("Stop");
  } else if (VoiceCapture::isWaitingForResult()) {
    display.print("Wait");
  } else if (VoiceCapture::hasResult()) {
    display.print("Voice");
  } else {
    display.setCursor(222, 15);
    display.print("Mic");
  }
}

void drawInputLevel() {
  const uint8_t level = VoiceCapture::inputLevel();
  display.fillRect(211, 27, 42, 5, CARD_BG);
  if (VoiceCapture::isCapturing() && level > 0) {
    display.fillRect(211, 27, level * 42 / 100, 5, ILI9341_WHITE);
  }
  drawnInputLevel = level;
}

void printElapsed(const AgentData::TaskSnapshot& task) {
  uint32_t seconds = task.elapsedSeconds;
  if (
    task.state == AgentData::TaskState::QUEUED ||
    task.state == AgentData::TaskState::RUNNING ||
    task.state == AgentData::TaskState::WAITING_FOR_APPROVAL ||
    task.state == AgentData::TaskState::WAITING_FOR_ANSWER
  ) {
    seconds += (millis() - task.receivedAtMillis) / 1000;
  }
  const uint32_t minutes = seconds / 60;
  const uint8_t remainingSeconds = seconds % 60;
  display.print(minutes);
  display.print(':');
  if (remainingSeconds < 10) {
    display.print('0');
  }
  display.print(remainingSeconds);
}

void drawTaskRow(uint8_t index, const AgentData::TaskSnapshot& task) {
  const int16_t y = 42 + index * 63;
  display.fillRoundRect(7, y, 306, 55, 8, CARD_BG);
  display.drawRoundRect(7, y, 306, 55, 8, BORDER);
  display.fillCircle(20, y + 17, 5, stateColor(task.state));

  display.setTextWrap(false);
  display.setTextSize(1);
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(31, y + 11);
  display.print(task.title);

  display.setTextColor(SECONDARY_TEXT);
  display.setCursor(31, y + 29);
  display.print(stateLabel(task.state));
  display.setCursor(265, y + 29);
  printElapsed(task);

  display.setCursor(31, y + 42);
  display.print(task.activity);
}

void drawTaskList() {
  display.fillRect(0, 36, DeckConfig::SCREEN_WIDTH, 204, SCREEN_BG);
  const uint8_t count = AgentData::taskCount();
  if (count == 0) {
    display.setTextColor(SECONDARY_TEXT);
    display.setTextSize(1);
    display.setCursor(61, 112);
    display.print("Start a task in the Mac companion");
    display.setCursor(88, 132);
    display.print(VoiceCapture::statusText());
    return;
  }

  const uint8_t firstTask = taskPage * TASKS_PER_PAGE;
  for (uint8_t row = 0; row < TASKS_PER_PAGE; row++) {
    const uint8_t index = firstTask + row;
    if (index >= count) {
      break;
    }
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task != nullptr) {
      drawTaskRow(row, *task);
    }
  }
}

void drawElapsedTimes() {
  display.setTextWrap(false);
  display.setTextSize(1);
  display.setTextColor(SECONDARY_TEXT);

  if (selectedTask >= 0) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(selectedTask);
    if (task == nullptr) {
      return;
    }
    display.fillRect(264, 73, 56, 14, SCREEN_BG);
    display.setCursor(270, 82);
    printElapsed(*task);
    return;
  }

  const uint8_t firstTask = taskPage * TASKS_PER_PAGE;
  for (uint8_t row = 0; row < TASKS_PER_PAGE; row++) {
    const uint8_t index = firstTask + row;
    if (index >= AgentData::taskCount()) {
      break;
    }
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task == nullptr) {
      continue;
    }
    const int16_t y = 42 + row * 63;
    display.fillRect(260, y + 22, 50, 13, CARD_BG);
    display.setCursor(265, y + 29);
    printElapsed(*task);
  }
}

void drawDetail() {
  display.fillRect(0, 36, DeckConfig::SCREEN_WIDTH, 204, SCREEN_BG);
  const AgentData::TaskSnapshot* task = AgentData::taskAt(selectedTask);
  if (task == nullptr) {
    selectedTask = -1;
    selectedTaskId = 0;
    drawHeader();
    drawTaskList();
    return;
  }

  display.setTextWrap(true);
  display.setTextSize(2);
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(10, 46);
  display.print(task->title);

  display.setTextWrap(false);
  display.setTextSize(1);
  display.setTextColor(stateColor(task->state));
  display.setCursor(10, 82);
  display.print(stateLabel(task->state));
  display.setTextColor(SECONDARY_TEXT);
  display.setCursor(270, 82);
  printElapsed(*task);

  const AgentData::PendingInteraction* interaction =
    AgentData::interactionForTask(task->id);
  if (
    interaction != nullptr &&
    interaction->kind == AgentData::InteractionKind::APPROVAL
  ) {
    display.setTextWrap(true);
    display.setTextColor(ILI9341_WHITE);
    display.setCursor(10, 104);
    display.print(interaction->prompt);
    display.setTextColor(SECONDARY_TEXT);
    display.setCursor(10, 137);
    display.print(interaction->detail);

    const char* labels[] = {"Accept", "Decline", "Cancel"};
    const uint16_t colors[] = {SUCCESS, WARNING, FAILURE};
    for (uint8_t index = 0; index < 3; index++) {
      const int16_t x = 7 + index * 102;
      display.fillRoundRect(x, 202, 96, 29, 6, colors[index]);
      display.setTextWrap(false);
      display.setTextColor(ILI9341_WHITE);
      display.setCursor(x + 27, 213);
      display.print(labels[index]);
    }
  } else if (
    interaction != nullptr &&
    interaction->kind == AgentData::InteractionKind::QUESTION
  ) {
    display.setTextWrap(true);
    display.setTextColor(ILI9341_WHITE);
    display.setCursor(10, 96);
    display.print(interaction->prompt);
    for (uint8_t index = 0; index < interaction->optionCount; index++) {
      const int16_t y = 112 + index * 40;
      display.fillRoundRect(10, y, 300, 37, 6, CARD_BG);
      display.drawRoundRect(10, y, 300, 37, 6, ACCENT);
      display.setTextWrap(true);
      display.setTextColor(ILI9341_WHITE);
      display.setCursor(17, y + 6);
      display.print(interaction->options[index]);
    }
  } else {
    display.setTextWrap(true);
    display.setTextColor(ILI9341_WHITE);
    display.setCursor(10, 104);
    display.print(task->activity);

    if (task->recap[0] != '\0') {
      display.setTextColor(SECONDARY_TEXT);
      display.setCursor(10, 137);
      display.print(task->recap);
    }
  }

  if (isCancellable(task->state) && interaction == nullptr) {
    display.setTextWrap(false);
    display.fillRoundRect(231, 202, 79, 29, 6, FAILURE);
    display.setTextColor(ILI9341_WHITE);
    display.setCursor(251, 213);
    display.print("Cancel");
  }
}

void drawVoiceResult() {
  display.fillRect(0, 36, DeckConfig::SCREEN_WIDTH, 204, SCREEN_BG);
  display.setTextWrap(false);
  display.setTextSize(2);
  display.setTextColor(
    VoiceCapture::resultKind() == VoiceCapture::ResultKind::ERROR
      ? FAILURE
      : ILI9341_WHITE
  );
  display.setCursor(10, 49);
  switch (VoiceCapture::resultKind()) {
    case VoiceCapture::ResultKind::NEW_TASK:
      display.print("Voice task");
      break;
    case VoiceCapture::ResultKind::QUESTION_ANSWER:
      display.print("Voice answer");
      break;
    case VoiceCapture::ResultKind::DRAFT:
      display.print("Review on Mac");
      break;
    case VoiceCapture::ResultKind::ERROR:
      display.print("Voice error");
      break;
  }

  display.setTextWrap(true);
  display.setTextSize(1);
  display.setTextColor(ILI9341_WHITE);
  display.setCursor(10, 78);
  display.print(VoiceCapture::resultText());

  const char* labels[] = {"Send", "Retry", "Cancel"};
  const uint16_t colors[] = {
    VoiceCapture::resultCanSend() ? SUCCESS : BORDER,
    ACCENT,
    FAILURE,
  };
  for (uint8_t index = 0; index < 3; index++) {
    const int16_t x = 7 + index * 102;
    display.fillRoundRect(x, 202, 96, 29, 6, colors[index]);
    display.setTextWrap(false);
    display.setTextColor(ILI9341_WHITE);
    display.setCursor(x + 29, 213);
    display.print(labels[index]);
  }
}

void redrawContent() {
  if (selectedTaskId != 0) {
    selectedTask = -1;
    for (uint8_t index = 0; index < AgentData::taskCount(); index++) {
      const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
      if (task != nullptr && task->id == selectedTaskId) {
        selectedTask = static_cast<int8_t>(index);
        break;
      }
    }
    if (selectedTask < 0) {
      selectedTaskId = 0;
    }
  }
  drawHeader();
  drawInputLevel();
  if (VoiceCapture::hasResult()) {
    drawVoiceResult();
  } else if (selectedTask >= 0) {
    drawDetail();
  } else {
    drawTaskList();
  }
  drawnGeneration = AgentData::generation();
  drawnElapsedTick = millis() / 1000;
  drawnCaptureState = VoiceCapture::isCapturing();
  drawnVoiceGeneration = VoiceCapture::generation();
}

void sendCancel(const AgentData::TaskSnapshot& task) {
  const uint8_t payload[] = {
    static_cast<uint8_t>(task.id & 0xFFU),
    static_cast<uint8_t>((task.id >> 8) & 0xFFU),
    static_cast<uint8_t>((task.id >> 16) & 0xFFU),
    static_cast<uint8_t>((task.id >> 24) & 0xFFU),
  };
  HostLink::sendFrame(
    HostLink::MessageType::TASK_CANCEL,
    payload,
    sizeof(payload)
  );
}

void writeUInt32LE(uint8_t* destination, uint32_t value) {
  destination[0] = static_cast<uint8_t>(value & 0xFFU);
  destination[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
  destination[2] = static_cast<uint8_t>((value >> 16) & 0xFFU);
  destination[3] = static_cast<uint8_t>((value >> 24) & 0xFFU);
}

void sendApprovalDecision(
  const AgentData::PendingInteraction& interaction,
  uint8_t decision
) {
  uint8_t payload[10] = {1};
  writeUInt32LE(payload + 1, interaction.taskId);
  writeUInt32LE(payload + 5, interaction.requestId);
  payload[9] = decision;
  HostLink::sendFrame(
    HostLink::MessageType::APPROVAL_DECISION,
    payload,
    sizeof(payload)
  );
}

void sendQuestionAnswer(
  const AgentData::PendingInteraction& interaction,
  uint8_t optionIndex
) {
  uint8_t payload[14] = {1};
  writeUInt32LE(payload + 1, interaction.taskId);
  writeUInt32LE(payload + 5, interaction.requestId);
  writeUInt32LE(payload + 9, interaction.questionId);
  payload[13] = optionIndex;
  HostLink::sendFrame(
    HostLink::MessageType::QUESTION_ANSWER,
    payload,
    sizeof(payload)
  );
}

}  // namespace

namespace AgentApp {

void open() {
  openState = true;
  selectedTask = -1;
  selectedTaskId = 0;
  taskPage = 0;
  redrawContent();
}

void openTask(uint32_t taskId) {
  openState = true;
  selectedTask = -1;
  for (uint8_t index = 0; index < AgentData::taskCount(); index++) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task != nullptr && task->id == taskId) {
      selectedTask = static_cast<int8_t>(index);
      selectedTaskId = taskId;
      taskPage = index / TASKS_PER_PAGE;
      break;
    }
  }
  redrawContent();
}

void close() {
  if (VoiceCapture::isCapturing()) {
    VoiceCapture::stop();
  }
  openState = false;
  selectedTask = -1;
  selectedTaskId = 0;
}

bool isOpen() {
  return openState;
}

void redraw() {
  if (openState) {
    redrawContent();
  }
}

void nextPage() {
  if (!openState || selectedTask >= 0 || VoiceCapture::hasResult()) {
    return;
  }
  const uint8_t pageCount =
    (AgentData::taskCount() + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
  if (pageCount <= 1) {
    return;
  }
  taskPage = (taskPage + 1) % pageCount;
  redrawContent();
}

void previousPage() {
  if (!openState || selectedTask >= 0 || VoiceCapture::hasResult()) {
    return;
  }
  const uint8_t pageCount =
    (AgentData::taskCount() + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
  if (pageCount <= 1) {
    return;
  }
  taskPage = taskPage == 0 ? pageCount - 1 : taskPage - 1;
  redrawContent();
}

bool beginVoiceTouch(int16_t touchX, int16_t touchY) {
  if (
    !openState ||
    VoiceCapture::isCapturing() || VoiceCapture::isWaitingForResult() ||
    touchX < 200 || touchX >= 264 || touchY >= 36
  ) {
    return false;
  }
  const bool started = VoiceCapture::start();
  if (started) {
    redrawContent();
  }
  return started;
}

void endVoiceTouch() {
  if (VoiceCapture::isCapturing()) {
    VoiceCapture::stop();
    redrawContent();
  }
}

bool handleTouch(int16_t touchX, int16_t touchY) {
  if (!openState) {
    return false;
  }

  if (touchX >= 264 && touchY < 36) {
    if (selectedTask >= 0) {
      selectedTask = -1;
      selectedTaskId = 0;
      redrawContent();
      return false;
    }
    close();
    return true;
  }

  if (touchX >= 200 && touchX < 264 && touchY < 36) {
    if (VoiceCapture::isCapturing()) {
      VoiceCapture::stop();
    } else {
      VoiceCapture::start();
    }
    redrawContent();
    return false;
  }

  if (VoiceCapture::hasResult()) {
    if (touchY >= 198) {
      if (touchX < 106) {
        VoiceCapture::resolveResult(true);
      } else if (touchX < 208) {
        VoiceCapture::start();
      } else {
        VoiceCapture::resolveResult(false);
      }
      redrawContent();
    }
    return false;
  }

  if (selectedTask >= 0) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(selectedTask);
    const AgentData::PendingInteraction* interaction = task == nullptr
      ? nullptr
      : AgentData::interactionForTask(task->id);
    if (
      interaction != nullptr && touchY >= 198 &&
      interaction->kind == AgentData::InteractionKind::APPROVAL
    ) {
      const uint8_t decision = touchX < 106 ? 0 : (touchX < 208 ? 1 : 2);
      sendApprovalDecision(*interaction, decision);
      return false;
    }
    if (
      interaction != nullptr &&
      interaction->kind == AgentData::InteractionKind::QUESTION
    ) {
      for (uint8_t index = 0; index < interaction->optionCount; index++) {
        const int16_t y = 112 + index * 40;
        if (touchY >= y && touchY < y + 37) {
          sendQuestionAnswer(*interaction, index);
          return false;
        }
      }
    }
    if (
      task != nullptr &&
      isCancellable(task->state) &&
      interaction == nullptr &&
      touchX >= 220 && touchY >= 190
    ) {
      sendCancel(*task);
    }
    return false;
  }

  for (uint8_t row = 0; row < TASKS_PER_PAGE; row++) {
    const uint8_t index = taskPage * TASKS_PER_PAGE + row;
    if (index >= AgentData::taskCount()) {
      break;
    }
    const int16_t rowY = 42 + row * 63;
    if (touchY >= rowY && touchY < rowY + 55) {
      selectedTask = static_cast<int8_t>(index);
      const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
      selectedTaskId = task == nullptr ? 0 : task->id;
      redrawContent();
      return false;
    }
  }
  return false;
}

void update() {
  if (
    openState && VoiceCapture::isCapturing() &&
    drawnInputLevel != VoiceCapture::inputLevel()
  ) {
    drawInputLevel();
  }
  if (!openState) {
    return;
  }

  const uint32_t elapsedTick = millis() / 1000;
  const bool contentChanged =
    drawnGeneration != AgentData::generation() ||
    drawnCaptureState != VoiceCapture::isCapturing() ||
    drawnVoiceGeneration != VoiceCapture::generation();
  if (contentChanged) {
    redrawContent();
  } else if (drawnElapsedTick != elapsedTick) {
    // Updating only the elapsed-time fields avoids repainting the full Agent
    // surface once per second, which is visibly distracting on the TFT.
    drawElapsedTimes();
    drawnElapsedTick = elapsedTick;
  }
}

}  // namespace AgentApp
