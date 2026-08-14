#include "AgentData.h"

#include <cstring>

namespace {

constexpr uint8_t SCHEMA_VERSION = 1;
constexpr size_t SNAPSHOT_HEADER_SIZE = 13;
constexpr size_t APPROVAL_HEADER_SIZE = 12;
constexpr size_t QUESTION_HEADER_SIZE = 15;

AgentData::TaskSnapshot tasks[AgentData::MAX_TASKS];
AgentData::PendingInteraction interactions[AgentData::MAX_TASKS];
uint8_t activeTaskCount = 0;
uint32_t dataGeneration = 0;

uint32_t readUInt32LE(const uint8_t* bytes) {
  return
    static_cast<uint32_t>(bytes[0]) |
    (static_cast<uint32_t>(bytes[1]) << 8) |
    (static_cast<uint32_t>(bytes[2]) << 16) |
    (static_cast<uint32_t>(bytes[3]) << 24);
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
  activeTaskCount = 0;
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
  uint8_t index;
  if (existingIndex >= 0) {
    index = static_cast<uint8_t>(existingIndex);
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

  const uint8_t* text = payload + SNAPSHOT_HEADER_SIZE;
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

uint32_t generation() {
  return dataGeneration;
}

}  // namespace AgentData
