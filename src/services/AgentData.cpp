#include "AgentData.h"

#include <cstring>

namespace {

constexpr uint8_t SCHEMA_VERSION = 1;
constexpr size_t SNAPSHOT_HEADER_SIZE = 13;
constexpr size_t APPROVAL_HEADER_SIZE = 12;
constexpr size_t QUESTION_HEADER_SIZE = 15;
constexpr uint8_t SNAPSHOT_SCHEMA_VERSION = 1;
constexpr size_t USAGE_HEADER_SIZE = 15;

AgentData::TaskSnapshot tasks[AgentData::MAX_TASKS];
AgentData::PendingInteraction interactions[AgentData::MAX_TASKS];
AgentData::LoopSnapshot loops[AgentData::MAX_LOOPS];
AgentData::GoalSnapshot goals[AgentData::MAX_GOALS];
AgentData::UsageSnapshot usageSnapshot;
uint8_t activeTaskCount = 0;
uint8_t activeLoopCount = 0;
uint8_t activeGoalCount = 0;
uint32_t dataGeneration = 0;

uint32_t readUInt32LE(const uint8_t* bytes) {
  return
    static_cast<uint32_t>(bytes[0]) |
    (static_cast<uint32_t>(bytes[1]) << 8) |
    (static_cast<uint32_t>(bytes[2]) << 16) |
    (static_cast<uint32_t>(bytes[3]) << 24);
}

uint16_t readUInt16LE(const uint8_t* bytes) {
  return static_cast<uint16_t>(bytes[0]) |
    (static_cast<uint16_t>(bytes[1]) << 8);
}

void copyBoundedText(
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

bool textEquals(
  const char* destination,
  const uint8_t* source,
  uint8_t sourceLength
) {
  return strlen(destination) == sourceLength &&
    (sourceLength == 0 || memcmp(destination, source, sourceLength) == 0);
}

bool usageEquals(
  const AgentData::UsageSnapshot& left,
  const AgentData::UsageSnapshot& right
) {
  return
    left.available == right.available &&
    left.reached == right.reached &&
    left.primary.available == right.primary.available &&
    left.primary.remainingPercent == right.primary.remainingPercent &&
    left.primary.windowDurationMinutes == right.primary.windowDurationMinutes &&
    strcmp(left.primary.resetAt, right.primary.resetAt) == 0 &&
    left.secondary.available == right.secondary.available &&
    left.secondary.remainingPercent == right.secondary.remainingPercent &&
    left.secondary.windowDurationMinutes == right.secondary.windowDurationMinutes &&
    strcmp(left.secondary.resetAt, right.secondary.resetAt) == 0 &&
    strcmp(left.plan, right.plan) == 0;
}

int8_t findTask(uint32_t id) {
  for (uint8_t index = 0; index < activeTaskCount; index++) {
    if (tasks[index].id == id) {
      return static_cast<int8_t>(index);
    }
  }
  return -1;
}

int8_t findInteraction(uint32_t taskId) {
  for (uint8_t index = 0; index < AgentData::MAX_TASKS; index++) {
    if (
      interactions[index].kind != AgentData::InteractionKind::NONE &&
      interactions[index].taskId == taskId
    ) {
      return static_cast<int8_t>(index);
    }
  }
  return -1;
}

AgentData::PendingInteraction& interactionSlot(uint32_t taskId) {
  const int8_t existing = findInteraction(taskId);
  if (existing >= 0) {
    return interactions[existing];
  }
  for (uint8_t index = 0; index < AgentData::MAX_TASKS; index++) {
    if (interactions[index].kind == AgentData::InteractionKind::NONE) {
      return interactions[index];
    }
  }
  return interactions[0];
}

void clearInteraction(uint32_t taskId) {
  const int8_t index = findInteraction(taskId);
  if (index >= 0) {
    memset(&interactions[index], 0, sizeof(interactions[index]));
  }
}

}  // namespace

namespace AgentData {

void begin() {
  memset(tasks, 0, sizeof(tasks));
  memset(interactions, 0, sizeof(interactions));
  memset(loops, 0, sizeof(loops));
  memset(goals, 0, sizeof(goals));
  memset(&usageSnapshot, 0, sizeof(usageSnapshot));
  activeTaskCount = 0;
  activeLoopCount = 0;
  activeGoalCount = 0;
  dataGeneration = 0;
}

bool applyTaskSnapshot(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < SNAPSHOT_HEADER_SIZE) {
    return false;
  }

  const uint8_t titleLength = payload[10];
  const uint8_t activityLength = payload[11];
  const uint8_t recapLength = payload[12];
  const size_t expectedLength =
    SNAPSHOT_HEADER_SIZE + titleLength + activityLength + recapLength;
  if (
    payload[0] != SCHEMA_VERSION ||
    payload[5] > static_cast<uint8_t>(TaskState::CANCELLED) ||
    titleLength >= TITLE_SIZE ||
    activityLength >= ACTIVITY_SIZE ||
    recapLength >= RECAP_SIZE ||
    expectedLength != length
  ) {
    return false;
  }

  const uint32_t id = readUInt32LE(payload + 1);
  const int8_t existingIndex = findTask(id);
  const uint8_t* text = payload + SNAPSHOT_HEADER_SIZE;

  // The Agent UI advances elapsed time locally, so a companion refresh that
  // only changes the reported base time does not need to invalidate the screen.
  if (
    existingIndex == 0 &&
    tasks[0].state == static_cast<TaskState>(payload[5]) &&
    textEquals(tasks[0].title, text, titleLength) &&
    textEquals(tasks[0].activity, text + titleLength, activityLength) &&
    textEquals(
      tasks[0].recap,
      text + titleLength + activityLength,
      recapLength
    )
  ) {
    tasks[0].elapsedSeconds = readUInt32LE(payload + 6);
    tasks[0].receivedAtMillis = millis();
    return true;
  }

  uint8_t index;
  if (existingIndex >= 0) {
    // A refreshed snapshot is the most recently observed task. Keep it at
    // the front so the Agent Home card follows the live Codex task even when
    // older local tasks are also stored on the deck.
    index = 0;
    if (existingIndex > 0) {
      const TaskSnapshot refreshed = tasks[existingIndex];
      for (uint8_t position = static_cast<uint8_t>(existingIndex);
           position > 0;
           position--) {
        tasks[position] = tasks[position - 1];
      }
      tasks[0] = refreshed;
    }
  } else {
    if (activeTaskCount < MAX_TASKS) {
      activeTaskCount++;
    }
    for (uint8_t position = activeTaskCount - 1; position > 0; position--) {
      tasks[position] = tasks[position - 1];
    }
    index = 0;
  }

  TaskSnapshot& task = tasks[index];
  memset(&task, 0, sizeof(task));
  task.id = id;
  task.state = static_cast<TaskState>(payload[5]);
  task.elapsedSeconds = readUInt32LE(payload + 6);
  task.receivedAtMillis = millis();

  copyBoundedText(task.title, sizeof(task.title), text, titleLength);
  text += titleLength;
  copyBoundedText(task.activity, sizeof(task.activity), text, activityLength);
  text += activityLength;
  copyBoundedText(task.recap, sizeof(task.recap), text, recapLength);

  if (
    task.state != TaskState::WAITING_FOR_APPROVAL &&
    task.state != TaskState::WAITING_FOR_ANSWER
  ) {
    clearInteraction(task.id);
  }
  dataGeneration++;
  return true;
}

bool applyApproval(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < APPROVAL_HEADER_SIZE) {
    return false;
  }
  const uint8_t summaryLength = payload[10];
  const uint8_t detailLength = payload[11];
  if (
    payload[0] != SCHEMA_VERSION || payload[9] > 1 ||
    summaryLength >= PROMPT_SIZE || detailLength >= DETAIL_SIZE ||
    APPROVAL_HEADER_SIZE + summaryLength + detailLength != length
  ) {
    return false;
  }

  const uint32_t taskId = readUInt32LE(payload + 1);
  PendingInteraction& interaction = interactionSlot(taskId);
  if (
    interaction.kind == InteractionKind::APPROVAL &&
    interaction.taskId == taskId &&
    interaction.requestId == readUInt32LE(payload + 5) &&
    interaction.approvalKind == payload[9] &&
    textEquals(interaction.prompt, payload + APPROVAL_HEADER_SIZE, summaryLength) &&
    textEquals(
      interaction.detail,
      payload + APPROVAL_HEADER_SIZE + summaryLength,
      detailLength
    )
  ) {
    return true;
  }
  memset(&interaction, 0, sizeof(interaction));
  interaction.kind = InteractionKind::APPROVAL;
  interaction.taskId = taskId;
  interaction.requestId = readUInt32LE(payload + 5);
  interaction.approvalKind = payload[9];
  copyBoundedText(
    interaction.prompt,
    sizeof(interaction.prompt),
    payload + APPROVAL_HEADER_SIZE,
    summaryLength
  );
  copyBoundedText(
    interaction.detail,
    sizeof(interaction.detail),
    payload + APPROVAL_HEADER_SIZE + summaryLength,
    detailLength
  );
  dataGeneration++;
  return true;
}

bool applyQuestion(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < QUESTION_HEADER_SIZE) {
    return false;
  }
  const uint8_t optionCount = payload[13];
  const uint8_t promptLength = payload[14];
  if (
    payload[0] != SCHEMA_VERSION || optionCount < 1 || optionCount > 3 ||
    promptLength >= PROMPT_SIZE ||
    QUESTION_HEADER_SIZE + promptLength > length
  ) {
    return false;
  }

  const uint32_t taskId = readUInt32LE(payload + 1);
  PendingInteraction& interaction = interactionSlot(taskId);
  memset(&interaction, 0, sizeof(interaction));
  interaction.kind = InteractionKind::QUESTION;
  interaction.taskId = taskId;
  interaction.requestId = readUInt32LE(payload + 5);
  interaction.questionId = readUInt32LE(payload + 9);
  interaction.optionCount = optionCount;
  copyBoundedText(
    interaction.prompt,
    sizeof(interaction.prompt),
    payload + QUESTION_HEADER_SIZE,
    promptLength
  );

  size_t offset = QUESTION_HEADER_SIZE + promptLength;
  for (uint8_t option = 0; option < optionCount; option++) {
    if (offset >= length) {
      clearInteraction(taskId);
      return false;
    }
    const uint8_t optionLength = payload[offset++];
    if (optionLength >= OPTION_SIZE || offset + optionLength > length) {
      clearInteraction(taskId);
      return false;
    }
    copyBoundedText(
      interaction.options[option],
      sizeof(interaction.options[option]),
      payload + offset,
      optionLength
    );
    offset += optionLength;
  }
  if (offset != length) {
    clearInteraction(taskId);
    return false;
  }
  dataGeneration++;
  return true;
}

bool applyLoopSnapshot(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < 2 || payload[0] != SNAPSHOT_SCHEMA_VERSION) {
    return false;
  }
  const uint8_t count = payload[1];
  if (count > MAX_LOOPS) {
    return false;
  }

  bool changed = activeLoopCount != count;
  size_t offset = 2;
  for (uint8_t index = 0; index < count; index++) {
    if (offset + 7 > length) {
      return false;
    }
    const uint8_t nameLength = payload[offset + 5];
    const uint8_t nextRunLength = payload[offset + 6];
    if (
      nameLength >= LOOP_NAME_SIZE ||
      nextRunLength >= LOOP_NEXT_RUN_SIZE ||
      offset + 7 + nameLength + nextRunLength > length
    ) {
      return false;
    }

    const uint32_t id = readUInt32LE(payload + offset);
    const bool enabled = payload[offset + 4] != 0;
    if (
      index >= activeLoopCount ||
      loops[index].id != id ||
      loops[index].enabled != enabled ||
      !textEquals(loops[index].name, payload + offset + 7, nameLength) ||
      !textEquals(
        loops[index].nextRun,
        payload + offset + 7 + nameLength,
        nextRunLength
      )
    ) {
      changed = true;
    }

    LoopSnapshot& loop = loops[index];
    loop.id = id;
    loop.enabled = enabled;
    copyBoundedText(
      loop.name,
      sizeof(loop.name),
      payload + offset + 7,
      nameLength
    );
    copyBoundedText(
      loop.nextRun,
      sizeof(loop.nextRun),
      payload + offset + 7 + nameLength,
      nextRunLength
    );
    offset += 7 + nameLength + nextRunLength;
  }
  if (offset != length) {
    return false;
  }
  for (uint8_t index = count; index < MAX_LOOPS; index++) {
    memset(&loops[index], 0, sizeof(loops[index]));
  }
  activeLoopCount = count;
  if (changed) {
    dataGeneration++;
  }
  return true;
}

bool applyGoalSnapshot(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < 2 || payload[0] != SNAPSHOT_SCHEMA_VERSION) {
    return false;
  }
  const uint8_t count = payload[1];
  if (count > MAX_GOALS) {
    return false;
  }

  bool changed = activeGoalCount != count;
  size_t offset = 2;
  for (uint8_t index = 0; index < count; index++) {
    if (offset + 11 > length) {
      return false;
    }
    const uint8_t nameLength = payload[offset + 9];
    const uint8_t detailLength = payload[offset + 10];
    if (
      payload[offset + 4] > static_cast<uint8_t>(GoalState::FAILED) ||
      nameLength >= GOAL_NAME_SIZE ||
      detailLength >= GOAL_DETAIL_SIZE ||
      offset + 11 + nameLength + detailLength > length
    ) {
      return false;
    }

    const uint32_t id = readUInt32LE(payload + offset);
    const GoalState state = static_cast<GoalState>(payload[offset + 4]);
    const uint16_t iterationCount = readUInt16LE(payload + 5);
    const uint16_t maximumIterations = readUInt16LE(payload + 7);
    if (
      index >= activeGoalCount ||
      goals[index].id != id ||
      goals[index].state != state ||
      goals[index].iterationCount != iterationCount ||
      goals[index].maximumIterations != maximumIterations ||
      !textEquals(goals[index].name, payload + offset + 11, nameLength) ||
      !textEquals(
        goals[index].detail,
        payload + offset + 11 + nameLength,
        detailLength
      )
    ) {
      changed = true;
    }

    GoalSnapshot& goal = goals[index];
    goal.id = id;
    goal.state = state;
    goal.iterationCount = iterationCount;
    goal.maximumIterations = maximumIterations;
    copyBoundedText(
      goal.name,
      sizeof(goal.name),
      payload + offset + 11,
      nameLength
    );
    copyBoundedText(
      goal.detail,
      sizeof(goal.detail),
      payload + offset + 11 + nameLength,
      detailLength
    );
    offset += 11 + nameLength + detailLength;
  }
  if (offset != length) {
    return false;
  }
  for (uint8_t index = count; index < MAX_GOALS; index++) {
    memset(&goals[index], 0, sizeof(goals[index]));
  }
  activeGoalCount = count;
  if (changed) {
    dataGeneration++;
  }
  return true;
}

bool applyUsageSnapshot(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < USAGE_HEADER_SIZE || payload[0] != SNAPSHOT_SCHEMA_VERSION) {
    return false;
  }
  const uint8_t flags = payload[1];
  const uint8_t primaryResetLength = payload[7];
  const uint8_t secondaryResetLength = payload[13];
  const uint8_t planLength = payload[14];
  if (
    primaryResetLength >= USAGE_RESET_SIZE ||
    secondaryResetLength >= USAGE_RESET_SIZE ||
    planLength >= USAGE_PLAN_SIZE ||
    USAGE_HEADER_SIZE + primaryResetLength + secondaryResetLength + planLength != length
  ) {
    return false;
  }

  UsageSnapshot next = {};
  next.available = (flags & 1) != 0;
  next.reached = (flags & 2) != 0;
  next.primary.available = (flags & 4) != 0;
  next.primary.remainingPercent = payload[2] > 100 ? 100 : payload[2];
  next.primary.windowDurationMinutes = readUInt32LE(payload + 3);
  next.secondary.available = (flags & 8) != 0;
  next.secondary.remainingPercent = payload[8] > 100 ? 100 : payload[8];
  next.secondary.windowDurationMinutes = readUInt32LE(payload + 9);

  const uint8_t* text = payload + USAGE_HEADER_SIZE;
  copyBoundedText(next.plan, sizeof(next.plan), text, planLength);
  text += planLength;
  copyBoundedText(
    next.primary.resetAt,
    sizeof(next.primary.resetAt),
    text,
    primaryResetLength
  );
  text += primaryResetLength;
  copyBoundedText(
    next.secondary.resetAt,
    sizeof(next.secondary.resetAt),
    text,
    secondaryResetLength
  );
  if (usageEquals(usageSnapshot, next)) {
    return true;
  }
  usageSnapshot = next;
  dataGeneration++;
  return true;
}

uint8_t taskCount() {
  return activeTaskCount;
}

const TaskSnapshot* taskAt(uint8_t index) {
  return index < activeTaskCount ? &tasks[index] : nullptr;
}

const PendingInteraction* interactionForTask(uint32_t taskId) {
  const int8_t index = findInteraction(taskId);
  return index >= 0 ? &interactions[index] : nullptr;
}

uint8_t loopCount() {
  return activeLoopCount;
}

const LoopSnapshot* loopAt(uint8_t index) {
  return index < activeLoopCount ? &loops[index] : nullptr;
}

uint8_t goalCount() {
  return activeGoalCount;
}

const GoalSnapshot* goalAt(uint8_t index) {
  return index < activeGoalCount ? &goals[index] : nullptr;
}

const UsageSnapshot& usage() {
  return usageSnapshot;
}

uint32_t generation() {
  return dataGeneration;
}

}  // namespace AgentData
