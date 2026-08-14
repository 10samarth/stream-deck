#pragma once

#include <Arduino.h>

enum ActionId : uint8_t {
  ACTION_FIREFOX = 0,
  ACTION_CHATGPT,
  ACTION_VSCODE,
  ACTION_GITHUB_DESKTOP,
  ACTION_LEETCODE,
  ACTION_YOUTUBE,
  // Values 6 and 7 belonged to the retired Copy and Paste actions.
  ACTION_SLACK = 8,
  ACTION_OUTLOOK,
  ACTION_CHROME,
  ACTION_POMODORO,
  ACTION_YOUTUBE_MUSIC,
  ACTION_SETTINGS,
  ACTION_NONE,
  ACTION_DASHBOARD,
  ACTION_CUSTOM_APP,
  ACTION_CUSTOM_URL,
  ACTION_AGENT
};

enum ActionKind : uint8_t {
  ACTION_KIND_NONE = 0,
  ACTION_KIND_OPEN_APP,
  ACTION_KIND_OPEN_URL,
  ACTION_KIND_POMODORO,
  ACTION_KIND_SETTINGS,
  ACTION_KIND_DASHBOARD,
  ACTION_KIND_AGENT
};

constexpr size_t ACTION_LABEL_SIZE = 16;
constexpr size_t ACTION_TARGET_SIZE = 97;

struct DeckAction {
  ActionKind kind;
  ActionId icon;
  uint16_t color;
  char label[ACTION_LABEL_SIZE];
  char target[ACTION_TARGET_SIZE];
};
