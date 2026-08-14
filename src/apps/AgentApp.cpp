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

constexpr uint16_t SCREEN_BG = ILI9341_BLACK;
constexpr uint16_t TEXT = rgb565(245, 247, 250);
constexpr uint16_t MUTED = rgb565(133, 139, 150);
constexpr uint16_t SURFACE = rgb565(28, 32, 38);
constexpr uint16_t GREEN = rgb565(40, 231, 95);
constexpr uint16_t BLUE = rgb565(56, 152, 255);
constexpr uint16_t YELLOW = rgb565(255, 201, 40);
constexpr uint16_t RED = rgb565(255, 76, 76);
constexpr uint16_t PURPLE = rgb565(169, 112, 255);
constexpr uint16_t NEUTRAL = rgb565(42, 46, 52);
constexpr uint8_t TASKS_PER_PAGE = 4;

enum class Surface : uint8_t {
  HOME,
  TASKS,
  TASK_DETAIL,
  LOOP,
  GOAL,
  USAGE,
};

Surface surface = Surface::HOME;
Surface drawnSurface = Surface::HOME;
bool openState = false;
int8_t selectedTask = -1;
uint32_t selectedTaskId = 0;
uint8_t taskPage = 0;
uint8_t loopIndex = 0;
uint8_t goalIndex = 0;
uint32_t drawnGeneration = 0;
uint32_t drawnVoiceGeneration = 0;
uint32_t drawnElapsedTick = 0;
uint32_t drawnAnimationTick = 0;
uint8_t drawnInputLevel = 0;

void printClipped(const char* text, uint8_t maximum) {
  if (text == nullptr) {
    return;
  }
  uint8_t count = 0;
  while (*text != '\0' && count < maximum) {
    display.write(static_cast<uint8_t>(*text++));
    count++;
  }
  if (*text != '\0' && maximum > 1) {
    display.print("...");
  }
}

void drawTop(const char* left, const char* right, uint16_t rightColor = MUTED) {
  display.fillRect(0, 0, DeckConfig::SCREEN_WIDTH, 30, SCREEN_BG);
  display.setTextWrap(false);
  display.setTextSize(1);
  display.setTextColor(MUTED);
  display.setCursor(14, 9);
  display.print(left);
  display.setTextColor(rightColor);
  int16_t boundsX;
  int16_t boundsY;
  uint16_t width;
  uint16_t height;
  display.getTextBounds(right, 0, 0, &boundsX, &boundsY, &width, &height);
  display.setCursor(DeckConfig::SCREEN_WIDTH - 14 - width, 9);
  display.print(right);
}

void drawBottomButton(
  int16_t x,
  int16_t width,
  const char* label,
  uint16_t color = SURFACE,
  uint16_t textColor = TEXT
) {
  display.fillRoundRect(x, 202, width, 28, 7, color);
  display.drawRoundRect(x, 202, width, 28, 7, NEUTRAL);
  display.setTextSize(1);
  display.setTextColor(textColor);
  display.setTextWrap(false);
  int16_t boundsX;
  int16_t boundsY;
  uint16_t textWidth;
  uint16_t textHeight;
  display.getTextBounds(label, 0, 0, &boundsX, &boundsY, &textWidth, &textHeight);
  display.setCursor(x + (width - textWidth) / 2, 212);
  display.print(label);
}

void drawMicrophone(int16_t centerX, int16_t centerY, uint16_t color) {
  display.drawRoundRect(centerX - 9, centerY - 25, 18, 32, 9, color);
  display.drawRoundRect(centerX - 19, centerY - 11, 38, 28, 14, color);
  display.drawFastVLine(centerX, centerY + 17, 9, color);
  display.drawFastHLine(centerX - 10, centerY + 26, 20, color);
}

void drawCheckIcon(int16_t centerX, int16_t centerY, uint16_t color) {
  display.drawCircle(centerX, centerY, 25, color);
  display.drawLine(centerX - 12, centerY, centerX - 3, centerY + 9, color);
  display.drawLine(centerX - 3, centerY + 9, centerX + 14, centerY - 11, color);
}

void drawFailureIcon(int16_t centerX, int16_t centerY, uint16_t color) {
  display.drawCircle(centerX, centerY, 25, color);
  display.drawLine(centerX, centerY - 13, centerX, centerY + 5, color);
  display.fillCircle(centerX, centerY + 13, 2, color);
}

void drawLoopIcon(int16_t centerX, int16_t centerY, uint16_t color) {
  display.drawCircle(centerX, centerY, 22, color);
  display.drawCircle(centerX, centerY, 18, SCREEN_BG);
  display.fillTriangle(
    centerX - 23, centerY - 7,
    centerX - 23, centerY + 5,
    centerX - 12, centerY - 1,
    color
  );
  display.fillTriangle(
    centerX + 23, centerY + 7,
    centerX + 23, centerY - 5,
    centerX + 12, centerY + 1,
    color
  );
}

void drawGoalIcon(int16_t centerX, int16_t centerY, uint16_t color) {
  display.drawCircle(centerX, centerY, 25, color);
  display.drawCircle(centerX, centerY, 15, color);
  display.fillCircle(centerX, centerY, 5, color);
}

void drawUsageWindow(
  int16_t y,
  const AgentData::UsageWindow& window
) {
  display.fillRoundRect(14, y, 292, 62, 8, SURFACE);
  display.drawRoundRect(14, y, 292, 62, 8, NEUTRAL);
  char label[16];
  if (window.windowDurationMinutes >= 10080) {
    snprintf(label, sizeof(label), "7d limit");
  } else if (window.windowDurationMinutes >= 1440) {
    snprintf(label, sizeof(label), "%ud limit", static_cast<unsigned int>(
      window.windowDurationMinutes / 1440
    ));
  } else if (window.windowDurationMinutes >= 60) {
    snprintf(label, sizeof(label), "%uh limit", static_cast<unsigned int>(
      window.windowDurationMinutes / 60
    ));
  } else if (window.windowDurationMinutes > 0) {
    snprintf(label, sizeof(label), "%um limit", static_cast<unsigned int>(
      window.windowDurationMinutes
    ));
  } else {
    snprintf(label, sizeof(label), "Usage limit");
  }
  display.setTextSize(1);
  display.setTextColor(TEXT);
  display.setTextWrap(false);
  display.setCursor(28, y + 10);
  display.print(label);
  char remaining[20];
  snprintf(
    remaining,
    sizeof(remaining),
    "%u%% left",
    static_cast<unsigned int>(window.remainingPercent)
  );
  int16_t boundsX;
  int16_t boundsY;
  uint16_t width;
  uint16_t height;
  display.getTextBounds(remaining, 0, 0, &boundsX, &boundsY, &width, &height);
  display.setTextColor(window.remainingPercent <= 10 ? RED : GREEN);
  display.setCursor(292 - width, y + 10);
  display.print(remaining);

  constexpr int16_t BAR_X = 28;
  constexpr int16_t BAR_Y_OFFSET = 27;
  constexpr int16_t BAR_WIDTH = 264;
  display.fillRoundRect(BAR_X, y + BAR_Y_OFFSET, BAR_WIDTH, 7, 3, NEUTRAL);
  const int16_t fillWidth = static_cast<int16_t>(
    static_cast<uint16_t>(BAR_WIDTH - 2) * window.remainingPercent / 100
  );
  if (fillWidth > 0) {
    display.fillRoundRect(
      BAR_X + 1,
      y + BAR_Y_OFFSET + 1,
      fillWidth,
      5,
      2,
      window.remainingPercent <= 10 ? RED : GREEN
    );
  }
  display.setTextColor(MUTED);
  display.setCursor(28, y + 45);
  display.print("Resets ");
  display.print(window.resetAt[0] == '\0' ? "unknown" : window.resetAt);
}

void drawUsage() {
  const AgentData::UsageSnapshot& usage = AgentData::usage();
  drawTop("AGENT", usage.reached ? "LIMIT" : "USAGE", usage.reached ? RED : BLUE);
  if (!usage.available || (!usage.primary.available && !usage.secondary.available)) {
    display.setTextSize(2);
    display.setTextColor(TEXT);
    display.setCursor(77, 88);
    display.print("Usage unavailable");
    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setCursor(71, 120);
    display.print("Waiting for Codex limit data");
    drawBottomButton(112, 96, "Back");
    return;
  }
  if (usage.plan[0] != '\0') {
    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setCursor(18, 37);
    display.print(usage.plan);
  }
  if (usage.primary.available) {
    drawUsageWindow(44, usage.primary);
  }
  if (usage.secondary.available) {
    drawUsageWindow(112, usage.secondary);
  }
  drawBottomButton(112, 96, "Back");
}

void drawWaveform() {
  display.fillRect(72, 112, 176, 48, SCREEN_BG);
  const uint8_t level = VoiceCapture::inputLevel();
  const uint32_t phase = millis() / 90;
  const int16_t centers[] = {82, 104, 126, 148, 170, 192, 214, 236};
  const uint8_t shapes[] = {4, 7, 10, 14, 18, 13, 8, 5};
  for (uint8_t index = 0; index < 8; index++) {
    uint8_t height = shapes[(index + phase) % 8];
    if (level > 0) {
      height = static_cast<uint8_t>(
        4 + (static_cast<uint16_t>(height) * (level + 20)) / 120
      );
    } else {
      height = 4;
    }
    display.drawFastVLine(centers[index], 136 - height, height * 2, GREEN);
  }
}

void drawTranscribingDots() {
  display.fillRect(120, 120, 80, 30, SCREEN_BG);
  const uint8_t active = (millis() / 300) % 3;
  for (uint8_t index = 0; index < 3; index++) {
    display.fillCircle(
      146 + index * 14,
      135,
      index == active ? 4 : 2,
      BLUE
    );
  }
}

const char* taskStateLabel(AgentData::TaskState state) {
  switch (state) {
    case AgentData::TaskState::QUEUED: return "Queued";
    case AgentData::TaskState::RUNNING: return "Running";
    case AgentData::TaskState::WAITING_FOR_APPROVAL: return "Approval";
    case AgentData::TaskState::WAITING_FOR_ANSWER: return "Question";
    case AgentData::TaskState::COMPLETED: return "Done";
    case AgentData::TaskState::FAILED: return "Failed";
    case AgentData::TaskState::CANCELLED: return "Cancelled";
  }
  return "Unknown";
}

void printElapsed(uint32_t seconds) {
  if (seconds >= 3600) {
    display.print(seconds / 3600);
    display.print("h ");
    display.print((seconds / 60) % 60);
    display.print("m");
  } else if (seconds >= 60) {
    display.print(seconds / 60);
    display.print("m ");
    display.print(seconds % 60);
    display.print("s");
  } else {
    display.print(seconds);
    display.print("s");
  }
}

uint32_t liveElapsedSeconds(const AgentData::TaskSnapshot& task) {
  uint32_t elapsed = task.elapsedSeconds;
  const bool active =
    task.state == AgentData::TaskState::QUEUED ||
    task.state == AgentData::TaskState::RUNNING ||
    task.state == AgentData::TaskState::WAITING_FOR_APPROVAL ||
    task.state == AgentData::TaskState::WAITING_FOR_ANSWER;
  if (active) {
    elapsed += (millis() - task.receivedAtMillis) / 1000;
  }
  return elapsed;
}

uint16_t taskStateColor(AgentData::TaskState state) {
  switch (state) {
    case AgentData::TaskState::COMPLETED: return GREEN;
    case AgentData::TaskState::FAILED: return RED;
    case AgentData::TaskState::CANCELLED: return MUTED;
    case AgentData::TaskState::WAITING_FOR_APPROVAL:
    case AgentData::TaskState::WAITING_FOR_ANSWER: return YELLOW;
    case AgentData::TaskState::QUEUED: return YELLOW;
    case AgentData::TaskState::RUNNING: return GREEN;
  }
  return MUTED;
}

const char* goalStateLabel(AgentData::GoalState state) {
  switch (state) {
    case AgentData::GoalState::READY: return "Ready";
    case AgentData::GoalState::RUNNING: return "Active";
    case AgentData::GoalState::WAITING_FOR_APPROVAL: return "Approval";
    case AgentData::GoalState::WAITING_FOR_ANSWER: return "Question";
    case AgentData::GoalState::WAITING_FOR_CONFIRMATION: return "Confirm";
    case AgentData::GoalState::COMPLETED: return "Complete";
    case AgentData::GoalState::CANCELLED: return "Cancelled";
    case AgentData::GoalState::STOPPED_BY_LIMIT: return "Stopped";
    case AgentData::GoalState::FAILED: return "Failed";
  }
  return "Unknown";
}

uint16_t goalStateColor(AgentData::GoalState state) {
  switch (state) {
    case AgentData::GoalState::COMPLETED: return GREEN;
    case AgentData::GoalState::FAILED:
    case AgentData::GoalState::STOPPED_BY_LIMIT: return RED;
    case AgentData::GoalState::WAITING_FOR_APPROVAL:
    case AgentData::GoalState::WAITING_FOR_ANSWER:
    case AgentData::GoalState::WAITING_FOR_CONFIRMATION: return YELLOW;
    case AgentData::GoalState::RUNNING: return GREEN;
    case AgentData::GoalState::READY:
    case AgentData::GoalState::CANCELLED: return MUTED;
  }
  return MUTED;
}

bool isCancellable(AgentData::TaskState state) {
  return state == AgentData::TaskState::RUNNING ||
    state == AgentData::TaskState::WAITING_FOR_APPROVAL ||
    state == AgentData::TaskState::WAITING_FOR_ANSWER;
}

const AgentData::TaskSnapshot* currentTask() {
  for (uint8_t index = 0; index < AgentData::taskCount(); index++) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task == nullptr) {
      continue;
    }
    if (
      task->state == AgentData::TaskState::QUEUED ||
      task->state == AgentData::TaskState::RUNNING ||
      task->state == AgentData::TaskState::WAITING_FOR_APPROVAL ||
      task->state == AgentData::TaskState::WAITING_FOR_ANSWER
    ) {
      return task;
    }
  }
  return nullptr;
}

void drawHome() {
  const AgentData::TaskSnapshot* task = currentTask();
  if (task == nullptr) {
    drawTop("AGENT", "READY", GREEN);
    drawMicrophone(160, 93, GREEN);
    display.setTextColor(TEXT);
    display.setTextSize(2);
    display.setTextWrap(false);
    display.setCursor(106, 145);
    display.print("Speak a task");
    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setCursor(133, 169);
    display.print("Tap to start");
  } else {
    const uint16_t stateColor = taskStateColor(task->state);
    drawTop("AGENT", taskStateLabel(task->state), stateColor);
    display.fillRoundRect(14, 42, 292, 130, 8, SURFACE);
    display.drawRoundRect(14, 42, 292, 130, 8, NEUTRAL);

    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setTextWrap(false);
    display.setCursor(28, 56);
    display.print("CURRENT CODEX TASK");

    display.setTextSize(2);
    display.setTextColor(stateColor);
    display.setCursor(28, 75);
    display.print(taskStateLabel(task->state));

    display.setTextSize(1);
    display.setTextColor(TEXT);
    display.setCursor(28, 105);
    printClipped(task->title, 34);
    display.fillRect(28, 117, 260, 14, SURFACE);
    display.setTextColor(stateColor);
    display.setCursor(28, 123);
    display.print(taskStateLabel(task->state));
    display.print(" ");
    printElapsed(liveElapsedSeconds(*task));
    display.setTextColor(MUTED);
    display.setCursor(28, 142);
    printClipped(
      task->activity[0] != '\0' ? task->activity : task->recap,
      42
    );
    display.setTextColor(BLUE);
    display.setCursor(28, 160);
    display.print("Tap for details");
  }
  drawBottomButton(4, 74, "Tasks");
  drawBottomButton(82, 74, "Usage");
  drawBottomButton(160, 74, "Loops");
  drawBottomButton(238, 78, "Goals");
}

void updateHomeTaskTiming(const AgentData::TaskSnapshot& task) {
  const uint16_t stateColor = taskStateColor(task.state);
  display.fillRect(28, 117, 260, 14, SURFACE);
  display.setTextSize(1);
  display.setTextColor(stateColor);
  display.setCursor(28, 123);
  display.print(taskStateLabel(task.state));
  display.print(" ");
  printElapsed(liveElapsedSeconds(task));
}

void drawTasks() {
  char countLabel[16];
  snprintf(countLabel, sizeof(countLabel), "%u active", AgentData::taskCount());
  drawTop("TASKS", countLabel);
  const uint8_t firstTask = taskPage * TASKS_PER_PAGE;
  for (uint8_t row = 0; row < TASKS_PER_PAGE; row++) {
    const int16_t y = 43 + row * 36;
    display.fillRect(12, y + 31, 296, 1, SURFACE);
    const uint8_t index = firstTask + row;
    if (index >= AgentData::taskCount()) {
      continue;
    }
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task == nullptr) {
      continue;
    }
    display.setTextSize(1);
    display.setTextColor(TEXT);
    display.setCursor(14, y + 7);
    printClipped(task->title, 27);
    display.setTextColor(taskStateColor(task->state));
    const char* state = taskStateLabel(task->state);
    int16_t boundsX;
    int16_t boundsY;
    uint16_t width;
    uint16_t height;
    display.getTextBounds(state, 0, 0, &boundsX, &boundsY, &width, &height);
    display.setCursor(306 - width, y + 7);
    display.print(state);
  }
  if (AgentData::taskCount() == 0) {
    display.setTextColor(MUTED);
    display.setCursor(88, 102);
    display.print("No tasks yet");
    display.setCursor(57, 121);
    display.print("Speak a task or use the Mac");
  }
  drawBottomButton(112, 96, "Back");
}

void drawVoiceResult() {
  drawTop("VOICE", "REVIEW", VoiceCapture::resultCanSend() ? GREEN : RED);
  display.setTextSize(2);
  display.setTextColor(VoiceCapture::resultCanSend() ? TEXT : RED);
  display.setCursor(14, 52);
  switch (VoiceCapture::resultKind()) {
    case VoiceCapture::ResultKind::NEW_TASK: display.print("New task"); break;
    case VoiceCapture::ResultKind::QUESTION_ANSWER: display.print("Voice reply"); break;
    case VoiceCapture::ResultKind::DRAFT: display.print("Review on Mac"); break;
    case VoiceCapture::ResultKind::ERROR: display.print("Voice error"); break;
  }
  display.setTextSize(1);
  display.setTextColor(TEXT);
  display.setTextWrap(true);
  display.setCursor(14, 88);
  display.print(VoiceCapture::resultText());
  display.setTextWrap(false);
  drawBottomButton(
    7,
    96,
    "Send",
    VoiceCapture::resultCanSend() ? GREEN : NEUTRAL,
    VoiceCapture::resultCanSend() ? ILI9341_BLACK : MUTED
  );
  drawBottomButton(112, 96, "Retry", BLUE);
  drawBottomButton(217, 96, "Cancel", RED);
}

void drawListening() {
  char elapsed[12];
  snprintf(elapsed, sizeof(elapsed), "%3u%%", VoiceCapture::inputLevel());
  drawTop("VOICE", elapsed, GREEN);
  display.setTextSize(2);
  display.setTextColor(GREEN);
  display.setCursor(106, 73);
  display.print("Listening");
  drawWaveform();
  display.setTextSize(1);
  display.setTextColor(MUTED);
  display.setCursor(132, 169);
  display.print("Speak naturally");
  drawBottomButton(112, 96, "Stop", RED);
}

void drawTranscribing() {
  drawTop("LOCAL", "en-US", BLUE);
  display.setTextSize(2);
  display.setTextColor(BLUE);
  display.setCursor(90, 78);
  display.print("Transcribing");
  drawTranscribingDots();
  display.setTextSize(1);
  display.setTextColor(MUTED);
  display.setCursor(102, 169);
  display.print("Processing on your Mac");
}

void drawApproval(const AgentData::PendingInteraction& interaction) {
  display.setTextSize(1);
  display.setTextColor(YELLOW);
  display.setCursor(14, 53);
  display.print("Approval required");
  display.setTextColor(TEXT);
  display.setTextWrap(true);
  display.setCursor(14, 75);
  display.print(interaction.prompt);
  display.setTextColor(MUTED);
  display.setCursor(14, 121);
  display.print(interaction.detail);
  display.setTextWrap(false);
  drawBottomButton(34, 118, "Reject", RED);
  drawBottomButton(168, 118, "Approve", GREEN, ILI9341_BLACK);
}

void drawQuestion(const AgentData::PendingInteraction& interaction) {
  display.setTextSize(1);
  display.setTextColor(BLUE);
  display.setCursor(14, 53);
  display.print("Codex question");
  display.setTextColor(TEXT);
  display.setTextWrap(true);
  display.setCursor(14, 75);
  display.print(interaction.prompt);
  display.setTextWrap(false);
  const uint8_t count = interaction.optionCount > 3 ? 3 : interaction.optionCount;
  const int16_t width = count == 3 ? 96 : 140;
  const int16_t gap = count == 3 ? 8 : 20;
  const int16_t start = count == 3 ? 7 : 20;
  for (uint8_t index = 0; index < count; index++) {
    const int16_t x = start + index * (width + gap);
    drawBottomButton(x, width, interaction.options[index], index == 0 ? SURFACE : BLUE);
  }
}

void drawTaskDetail() {
  const AgentData::TaskSnapshot* task = AgentData::taskAt(selectedTask);
  if (task == nullptr) {
    surface = Surface::TASKS;
    selectedTask = -1;
    selectedTaskId = 0;
    drawTasks();
    return;
  }
  char identifier[20];
  snprintf(identifier, sizeof(identifier), "TASK #%lu", static_cast<unsigned long>(task->id));
  drawTop(identifier, taskStateLabel(task->state), taskStateColor(task->state));
  const AgentData::PendingInteraction* interaction =
    AgentData::interactionForTask(task->id);
  if (interaction != nullptr && interaction->kind == AgentData::InteractionKind::APPROVAL) {
    drawApproval(*interaction);
    return;
  }
  if (interaction != nullptr && interaction->kind == AgentData::InteractionKind::QUESTION) {
    drawQuestion(*interaction);
    return;
  }
  if (task->state == AgentData::TaskState::COMPLETED) {
    drawCheckIcon(160, 82, GREEN);
  } else if (task->state == AgentData::TaskState::FAILED) {
    drawFailureIcon(160, 82, RED);
  }
  display.setTextSize(2);
  display.setTextColor(taskStateColor(task->state));
  const char* state = taskStateLabel(task->state);
  int16_t boundsX;
  int16_t boundsY;
  uint16_t width;
  uint16_t height;
  display.getTextBounds(state, 0, 0, &boundsX, &boundsY, &width, &height);
  display.setCursor((DeckConfig::SCREEN_WIDTH - width) / 2, task->state == AgentData::TaskState::COMPLETED || task->state == AgentData::TaskState::FAILED ? 116 : 80);
  display.print(state);
  display.setTextSize(1);
  display.setTextColor(TEXT);
  display.setTextWrap(true);
  display.setCursor(26, 151);
  printClipped(
    task->recap[0] != '\0' ? task->recap : task->activity,
    42
  );
  display.setTextWrap(false);
  if (isCancellable(task->state)) {
    drawBottomButton(112, 96, "Cancel", RED);
  } else {
    drawBottomButton(112, 96, "Back");
  }
}

void drawLoop() {
  const AgentData::LoopSnapshot* loop = AgentData::loopAt(loopIndex);
  if (loop == nullptr) {
    drawTop("LOOPS", "MAC CONTROL", PURPLE);
    drawLoopIcon(160, 82, PURPLE);
    display.setTextSize(2);
    display.setTextColor(TEXT);
    display.setCursor(112, 124);
    display.print("No loops");
    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setCursor(99, 151);
    display.print("Create one on the Mac");
    drawBottomButton(112, 96, "Back");
    return;
  }
  drawTop("LOOP", loop->enabled ? "ACTIVE" : "PAUSED", loop->enabled ? PURPLE : MUTED);
  drawLoopIcon(160, 66, PURPLE);
  display.setTextSize(2);
  display.setTextColor(TEXT);
  display.setCursor(14, 108);
  printClipped(loop->name, 25);
  display.setTextSize(1);
  display.setTextColor(MUTED);
  display.setCursor(14, 138);
  printClipped(loop->nextRun, 42);
  drawBottomButton(34, 118, loop->enabled ? "Pause" : "Resume", NEUTRAL);
  drawBottomButton(168, 118, "Run now", PURPLE);
}

void drawGoal() {
  const AgentData::GoalSnapshot* goal = AgentData::goalAt(goalIndex);
  if (goal == nullptr) {
    drawTop("GOALS", "MAC CONTROL", GREEN);
    drawGoalIcon(160, 82, GREEN);
    display.setTextSize(2);
    display.setTextColor(TEXT);
    display.setCursor(117, 124);
    display.print("No goals");
    display.setTextSize(1);
    display.setTextColor(MUTED);
    display.setCursor(97, 151);
    display.print("Create one on the Mac");
    drawBottomButton(112, 96, "Back");
    return;
  }
  drawTop("GOAL", goalStateLabel(goal->state), goalStateColor(goal->state));
  display.setTextSize(2);
  display.setTextColor(TEXT);
  display.setCursor(14, 66);
  printClipped(goal->name, 24);
  const uint16_t barWidth = 230;
  const uint16_t progress = goal->maximumIterations == 0
    ? 0
    : static_cast<uint16_t>(
      static_cast<uint32_t>(barWidth) * goal->iterationCount /
      goal->maximumIterations
    );
  display.drawRoundRect(45, 112, barWidth, 10, 5, SURFACE);
  if (progress > 0) {
    display.fillRoundRect(45, 112, progress, 10, 5, GREEN);
  }
  display.setTextSize(1);
  display.setTextColor(MUTED);
  display.setCursor(92, 140);
  display.print(goal->iterationCount);
  display.print(" / ");
  display.print(goal->maximumIterations);
  display.print(" iterations");
  display.setCursor(112, 161);
  printClipped(goal->detail, 28);
  drawBottomButton(112, 96, "Details");
}

void redrawContent() {
  display.fillScreen(SCREEN_BG);
  if (VoiceCapture::hasResult()) {
    drawVoiceResult();
  } else if (VoiceCapture::isCapturing()) {
    drawListening();
  } else if (VoiceCapture::isWaitingForResult()) {
    drawTranscribing();
  } else {
    switch (surface) {
      case Surface::HOME: drawHome(); break;
      case Surface::TASKS: drawTasks(); break;
      case Surface::TASK_DETAIL: drawTaskDetail(); break;
      case Surface::LOOP: drawLoop(); break;
      case Surface::GOAL: drawGoal(); break;
      case Surface::USAGE: drawUsage(); break;
    }
  }
  drawnSurface = surface;
  drawnGeneration = AgentData::generation();
  drawnVoiceGeneration = VoiceCapture::generation();
  drawnElapsedTick = millis() / 1000;
  drawnAnimationTick = millis() / 120;
  drawnInputLevel = VoiceCapture::inputLevel();
}

void sendCancel(const AgentData::TaskSnapshot& task) {
  uint8_t payload[4] = {
    static_cast<uint8_t>(task.id & 0xFFU),
    static_cast<uint8_t>((task.id >> 8) & 0xFFU),
    static_cast<uint8_t>((task.id >> 16) & 0xFFU),
    static_cast<uint8_t>((task.id >> 24) & 0xFFU),
  };
  HostLink::sendFrame(HostLink::MessageType::TASK_CANCEL, payload, sizeof(payload));
}

void writeUInt32LE(uint8_t* destination, uint32_t value) {
  destination[0] = static_cast<uint8_t>(value & 0xFFU);
  destination[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
  destination[2] = static_cast<uint8_t>((value >> 16) & 0xFFU);
  destination[3] = static_cast<uint8_t>((value >> 24) & 0xFFU);
}

void sendLoopAction(uint32_t loopId, uint8_t action) {
  uint8_t payload[6] = {1};
  writeUInt32LE(payload + 1, loopId);
  payload[5] = action;
  HostLink::sendFrame(HostLink::MessageType::LOOP_ACTION, payload, sizeof(payload));
}

void sendApprovalDecision(const AgentData::PendingInteraction& interaction, uint8_t decision) {
  uint8_t payload[10] = {1};
  writeUInt32LE(payload + 1, interaction.taskId);
  writeUInt32LE(payload + 5, interaction.requestId);
  payload[9] = decision;
  HostLink::sendFrame(HostLink::MessageType::APPROVAL_DECISION, payload, sizeof(payload));
}

void sendQuestionAnswer(const AgentData::PendingInteraction& interaction, uint8_t optionIndex) {
  uint8_t payload[14] = {1};
  writeUInt32LE(payload + 1, interaction.taskId);
  writeUInt32LE(payload + 5, interaction.requestId);
  writeUInt32LE(payload + 9, interaction.questionId);
  payload[13] = optionIndex;
  HostLink::sendFrame(HostLink::MessageType::QUESTION_ANSWER, payload, sizeof(payload));
}

}  // namespace

namespace AgentApp {

void open() {
  openState = true;
  surface = Surface::HOME;
  selectedTask = -1;
  selectedTaskId = 0;
  taskPage = 0;
  loopIndex = 0;
  goalIndex = 0;
  redrawContent();
}

void openTask(uint32_t taskId) {
  openState = true;
  surface = Surface::TASK_DETAIL;
  selectedTask = -1;
  selectedTaskId = taskId;
  for (uint8_t index = 0; index < AgentData::taskCount(); index++) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
    if (task != nullptr && task->id == taskId) {
      selectedTask = static_cast<int8_t>(index);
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
  surface = Surface::HOME;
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
  if (!openState || VoiceCapture::hasResult() || VoiceCapture::isCapturing() || VoiceCapture::isWaitingForResult()) {
    return;
  }
  if (surface == Surface::TASKS) {
    const uint8_t pageCount = (AgentData::taskCount() + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
    if (pageCount > 1) taskPage = (taskPage + 1) % pageCount;
  } else if (surface == Surface::LOOP) {
    if (AgentData::loopCount() > 0) loopIndex = (loopIndex + 1) % AgentData::loopCount();
  } else if (surface == Surface::GOAL) {
    if (AgentData::goalCount() > 0) goalIndex = (goalIndex + 1) % AgentData::goalCount();
  }
  redrawContent();
}

void previousPage() {
  if (!openState || VoiceCapture::hasResult() || VoiceCapture::isCapturing() || VoiceCapture::isWaitingForResult()) {
    return;
  }
  if (surface == Surface::TASKS) {
    const uint8_t pageCount = (AgentData::taskCount() + TASKS_PER_PAGE - 1) / TASKS_PER_PAGE;
    if (pageCount > 1) taskPage = taskPage == 0 ? pageCount - 1 : taskPage - 1;
  } else if (surface == Surface::LOOP) {
    if (AgentData::loopCount() > 0) loopIndex = loopIndex == 0 ? AgentData::loopCount() - 1 : loopIndex - 1;
  } else if (surface == Surface::GOAL) {
    if (AgentData::goalCount() > 0) goalIndex = goalIndex == 0 ? AgentData::goalCount() - 1 : goalIndex - 1;
  }
  redrawContent();
}

bool beginVoiceTouch(int16_t, int16_t) {
  // Home uses tap-to-start. The listening screen has an explicit Stop button.
  return false;
}

void endVoiceTouch() {
}

bool handleTouch(int16_t touchX, int16_t touchY) {
  if (!openState) return false;

  if (VoiceCapture::hasResult()) {
    if (touchY >= 198) {
      if (touchX < 106) VoiceCapture::resolveResult(true);
      else if (touchX < 208) VoiceCapture::start();
      else VoiceCapture::resolveResult(false);
      redrawContent();
    }
    return false;
  }
  if (VoiceCapture::isCapturing()) {
    if (touchY >= 192) {
      VoiceCapture::stop();
      redrawContent();
    }
    return false;
  }
  if (VoiceCapture::isWaitingForResult()) return false;

  if (surface == Surface::HOME) {
    if (touchY >= 195) {
      if (touchX < 80) surface = Surface::TASKS;
      else if (touchX < 158) surface = Surface::USAGE;
      else if (touchX < 236) surface = Surface::LOOP;
      else surface = Surface::GOAL;
      redrawContent();
      return false;
    }
    const AgentData::TaskSnapshot* task = currentTask();
    const bool tappedHomeAction = task != nullptr
      ? touchX >= 14 && touchX < 306 && touchY >= 42 && touchY < 172
      : touchX >= 90 && touchX < 230 && touchY >= 48 && touchY < 190;
    if (tappedHomeAction) {
      if (task != nullptr) {
        selectedTaskId = task->id;
        selectedTask = -1;
        for (uint8_t index = 0; index < AgentData::taskCount(); index++) {
          const AgentData::TaskSnapshot* candidate = AgentData::taskAt(index);
          if (candidate != nullptr && candidate->id == task->id) {
            selectedTask = static_cast<int8_t>(index);
            break;
          }
        }
        surface = Surface::TASK_DETAIL;
        redrawContent();
      } else if (VoiceCapture::start()) {
        redrawContent();
      }
    }
    return false;
  }

  if (touchY < 30 && touchX >= 260) {
    if (surface == Surface::TASK_DETAIL) {
      surface = Surface::TASKS;
      selectedTask = -1;
      selectedTaskId = 0;
    } else if (surface == Surface::HOME) {
      close();
      return true;
    } else {
      surface = Surface::HOME;
    }
    redrawContent();
    return false;
  }

  if (surface == Surface::TASKS) {
    if (touchY >= 198) {
      surface = Surface::HOME;
      redrawContent();
      return false;
    }
    for (uint8_t row = 0; row < TASKS_PER_PAGE; row++) {
      const uint8_t index = taskPage * TASKS_PER_PAGE + row;
      const int16_t y = 43 + row * 36;
      if (index < AgentData::taskCount() && touchY >= y && touchY < y + 32) {
        selectedTask = static_cast<int8_t>(index);
        const AgentData::TaskSnapshot* task = AgentData::taskAt(index);
        selectedTaskId = task == nullptr ? 0 : task->id;
        surface = Surface::TASK_DETAIL;
        redrawContent();
        return false;
      }
    }
    return false;
  }

  if (surface == Surface::TASK_DETAIL) {
    const AgentData::TaskSnapshot* task = AgentData::taskAt(selectedTask);
    const AgentData::PendingInteraction* interaction = task == nullptr
      ? nullptr
      : AgentData::interactionForTask(task->id);
    if (interaction != nullptr && interaction->kind == AgentData::InteractionKind::APPROVAL && touchY >= 198) {
      sendApprovalDecision(*interaction, touchX < 160 ? 1 : 0);
      return false;
    }
    if (interaction != nullptr && interaction->kind == AgentData::InteractionKind::QUESTION && touchY >= 198) {
      const uint8_t count = interaction->optionCount > 3 ? 3 : interaction->optionCount;
      const int16_t width = count == 3 ? 96 : 140;
      const int16_t gap = count == 3 ? 8 : 20;
      const int16_t start = count == 3 ? 7 : 20;
      for (uint8_t index = 0; index < count; index++) {
        const int16_t x = start + index * (width + gap);
        if (touchX >= x && touchX < x + width) sendQuestionAnswer(*interaction, index);
      }
      return false;
    }
    if (task != nullptr && isCancellable(task->state) && touchY >= 198) {
      sendCancel(*task);
    } else if (touchY >= 198) {
      surface = Surface::TASKS;
      selectedTask = -1;
      selectedTaskId = 0;
      redrawContent();
    }
    return false;
  }

  if (surface == Surface::LOOP) {
    const AgentData::LoopSnapshot* loop = AgentData::loopAt(loopIndex);
    if (loop == nullptr) {
      if (touchY >= 198) { surface = Surface::HOME; redrawContent(); return false; }
      return false;
    }
    if (touchY >= 198) {
      if (touchX < 160) sendLoopAction(loop->id, 0);
      else sendLoopAction(loop->id, 1);
      return false;
    }
    return false;
  }

  if (surface == Surface::GOAL && touchY >= 198) {
    surface = Surface::HOME;
    redrawContent();
    return false;
  }
  if (surface == Surface::USAGE && touchY >= 198) {
    surface = Surface::HOME;
    redrawContent();
    return false;
  }
  return false;
}

void update() {
  if (!openState) return;
  if (VoiceCapture::isCapturing()) {
    const uint32_t animationTick = millis() / 120;
    if (animationTick != drawnAnimationTick || drawnInputLevel != VoiceCapture::inputLevel()) {
      drawWaveform();
      drawnAnimationTick = animationTick;
      drawnInputLevel = VoiceCapture::inputLevel();
    }
    return;
  }
  if (VoiceCapture::isWaitingForResult()) {
    const uint32_t animationTick = millis() / 300;
    if (animationTick != drawnAnimationTick) {
      drawTranscribingDots();
      drawnAnimationTick = animationTick;
    }
    return;
  }
  if (
    drawnSurface != surface ||
    drawnGeneration != AgentData::generation() ||
    drawnVoiceGeneration != VoiceCapture::generation()
  ) {
    redrawContent();
    return;
  }
  const uint32_t elapsedTick = millis() / 1000;
  if (elapsedTick != drawnElapsedTick) {
    if (surface == Surface::HOME) {
      const AgentData::TaskSnapshot* task = currentTask();
      if (task != nullptr) {
        updateHomeTaskTiming(*task);
        drawnElapsedTick = elapsedTick;
      }
    } else if (surface == Surface::TASK_DETAIL) {
      // Task detail may gain a live elapsed display in a later UI revision;
      // keep its existing redraw behavior for now.
      drawnElapsedTick = elapsedTick;
    }
  }
}

}  // namespace AgentApp
