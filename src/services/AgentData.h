#pragma once

#include <Arduino.h>

namespace AgentData {

constexpr uint8_t MAX_TASKS = 9;
constexpr size_t TITLE_SIZE = 32;
constexpr size_t ACTIVITY_SIZE = 64;
constexpr size_t RECAP_SIZE = 96;
constexpr size_t PROMPT_SIZE = 80;
constexpr size_t DETAIL_SIZE = 96;
constexpr size_t OPTION_SIZE = 64;
constexpr uint8_t MAX_LOOPS = 4;
constexpr uint8_t MAX_GOALS = 4;
constexpr size_t LOOP_NAME_SIZE = 32;
constexpr size_t LOOP_NEXT_RUN_SIZE = 32;
constexpr size_t GOAL_NAME_SIZE = 32;
constexpr size_t GOAL_DETAIL_SIZE = 64;
constexpr size_t USAGE_PLAN_SIZE = 24;
constexpr size_t USAGE_RESET_SIZE = 24;

enum class TaskState : uint8_t {
  QUEUED = 0,
  RUNNING = 1,
  WAITING_FOR_APPROVAL = 2,
  WAITING_FOR_ANSWER = 3,
  COMPLETED = 4,
  FAILED = 5,
  CANCELLED = 6,
};

struct TaskSnapshot {
  uint32_t id;
  TaskState state;
  uint32_t elapsedSeconds;
  uint32_t receivedAtMillis;
  char title[TITLE_SIZE];
  char activity[ACTIVITY_SIZE];
  char recap[RECAP_SIZE];
};

enum class InteractionKind : uint8_t {
  NONE = 0,
  APPROVAL = 1,
  QUESTION = 2,
};

struct PendingInteraction {
  InteractionKind kind;
  uint32_t taskId;
  uint32_t requestId;
  uint32_t questionId;
  uint8_t approvalKind;
  uint8_t optionCount;
  char prompt[PROMPT_SIZE];
  char detail[DETAIL_SIZE];
  char options[3][OPTION_SIZE];
};

struct LoopSnapshot {
  uint32_t id;
  bool enabled;
  char name[LOOP_NAME_SIZE];
  char nextRun[LOOP_NEXT_RUN_SIZE];
};

enum class GoalState : uint8_t {
  READY = 0,
  RUNNING = 1,
  WAITING_FOR_APPROVAL = 2,
  WAITING_FOR_ANSWER = 3,
  WAITING_FOR_CONFIRMATION = 4,
  COMPLETED = 5,
  CANCELLED = 6,
  STOPPED_BY_LIMIT = 7,
  FAILED = 8,
};

struct GoalSnapshot {
  uint32_t id;
  GoalState state;
  uint16_t iterationCount;
  uint16_t maximumIterations;
  char name[GOAL_NAME_SIZE];
  char detail[GOAL_DETAIL_SIZE];
};

struct UsageWindow {
  bool available;
  uint8_t remainingPercent;
  uint32_t windowDurationMinutes;
  char resetAt[USAGE_RESET_SIZE];
};

struct UsageSnapshot {
  bool available;
  bool reached;
  UsageWindow primary;
  UsageWindow secondary;
  char plan[USAGE_PLAN_SIZE];
};

void begin();
bool applyTaskSnapshot(const uint8_t* payload, uint16_t length);
bool applyApproval(const uint8_t* payload, uint16_t length);
bool applyQuestion(const uint8_t* payload, uint16_t length);
bool applyLoopSnapshot(const uint8_t* payload, uint16_t length);
bool applyGoalSnapshot(const uint8_t* payload, uint16_t length);
bool applyUsageSnapshot(const uint8_t* payload, uint16_t length);
uint8_t taskCount();
const TaskSnapshot* taskAt(uint8_t index);
const PendingInteraction* interactionForTask(uint32_t taskId);
uint8_t loopCount();
const LoopSnapshot* loopAt(uint8_t index);
uint8_t goalCount();
const GoalSnapshot* goalAt(uint8_t index);
const UsageSnapshot& usage();
uint32_t generation();

}  // namespace AgentData
