#include "MacActions.h"

#include <Arduino.h>
#include <USBHIDKeyboard.h>

#include "../core/Hardware.h"
#include "../services/HostLink.h"

namespace {

void commandShortcut(char key) {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press(key);
  delay(25);
  Keyboard.releaseAll();
}

void openMacApp(const char* appName) {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press(KEY_SPACE);
  delay(40);
  Keyboard.releaseAll();

  // Give Spotlight time to appear.
  delay(300);
  Keyboard.print(appName);

  // Give Spotlight time to find the app.
  delay(250);
  Keyboard.write(KEY_RETURN);
  Keyboard.releaseAll();
}

void openURLInFirefox(const char* url) {
  openMacApp("Firefox");

  // Give Firefox time to become the active app.
  delay(800);
  commandShortcut('l');
  delay(50);
  Keyboard.print(url);
  delay(30);
  Keyboard.write(KEY_RETURN);
  Keyboard.releaseAll();
}

}  // namespace

namespace MacActions {

void sendConsumerControl(uint16_t control) {
  ConsumerControl.press(control);
  delay(25);
  ConsumerControl.release();
}

void run(ActionId action) {
  switch (action) {
    case ACTION_FIREFOX:
      openMacApp("Firefox");
      break;

    case ACTION_CHATGPT:
      openMacApp("ChatGPT");
      break;

    case ACTION_VSCODE:
      openMacApp("Visual Studio Code");
      break;

    case ACTION_GITHUB_DESKTOP:
      openMacApp("GitHub Desktop");
      break;

    case ACTION_LEETCODE:
      openURLInFirefox("https://leetcode.com");
      break;

    case ACTION_YOUTUBE:
      openURLInFirefox("https://youtube.com");
      break;

    case ACTION_YOUTUBE_MUSIC:
      openURLInFirefox("https://music.youtube.com/");
      break;

    case ACTION_SLACK:
      openMacApp("Slack");
      break;

    case ACTION_OUTLOOK:
      openMacApp("Microsoft Outlook");
      break;

    case ACTION_CHROME:
      openMacApp("Google Chrome");
      break;

    case ACTION_POMODORO:
    case ACTION_SETTINGS:
    case ACTION_DASHBOARD:
    case ACTION_NONE:
    case ACTION_CUSTOM_APP:
    case ACTION_CUSTOM_URL:
    case ACTION_AGENT:
    case ACTION_TERMINAL:
      // This action is handled on-device by DeckUI.
      break;
  }
}

void run(const DeckAction& action) {
  switch (action.kind) {
    case ACTION_KIND_OPEN_APP:
      openMacApp(action.target);
      break;

    case ACTION_KIND_OPEN_URL:
      openURLInFirefox(action.target);
      break;

    case ACTION_KIND_SHELL_COMMAND:
      HostLink::sendShellCommand(action.target);
      break;

    case ACTION_KIND_NONE:
    case ACTION_KIND_POMODORO:
    case ACTION_KIND_SETTINGS:
    case ACTION_KIND_DASHBOARD:
    case ACTION_KIND_AGENT:
      // These actions are handled on-device by DeckUI.
      break;
  }
}

}  // namespace MacActions
