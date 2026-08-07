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
  ACTION_NONE
};
