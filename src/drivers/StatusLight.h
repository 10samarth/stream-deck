#pragma once

#include <Arduino.h>

namespace StatusLight {

enum class TaskState : uint8_t {
  READY,
  QUEUED,
  RUNNING,
  WAITING,
  COMPLETED,
  FAILED,
  CANCELLED,
};

void begin();
void setTaskState(TaskState state);
void showNotification(TaskState state);
void clearNotification();
void update();

}  // namespace StatusLight
