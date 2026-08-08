#include "DeckUI.h"

#include <Adafruit_ILI9341.h>

#include "ActionIds.h"
#include "DashboardApp.h"
#include "DeckConfig.h"
#include "Hardware.h"
#include "MacActions.h"
#include "PomodoroApp.h"
#include "SettingsApp.h"

#include "firefox_icon.h"
#include "chatgpt_icon.h"
#include "vscode_icon.h"
#include "github_desktop_icon.h"
#include "leetcode_icon.h"
#include "youtube_icon.h"
#include "slack_icon.h"
#include "outlook_icon.h"
#include "chrome_icon.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint16_t SCREEN_BG = rgb565(15, 15, 17);
constexpr uint16_t BORDER_COLOR = rgb565(80, 80, 85);

constexpr uint16_t FIREFOX_BG = rgb565(43, 11, 63);
constexpr uint16_t CHATGPT_BG = rgb565(235, 235, 235);
constexpr uint16_t VSCODE_BG = rgb565(0, 122, 204);
constexpr uint16_t GITHUB_BG = rgb565(92, 66, 135);
constexpr uint16_t LEETCODE_BG = rgb565(30, 30, 30);
constexpr uint16_t YOUTUBE_BG = rgb565(255, 255, 255);
constexpr uint16_t POMODORO_BG = rgb565(232, 183, 64);
constexpr uint16_t YOUTUBE_MUSIC_BG = rgb565(255, 255, 255);
constexpr uint16_t SLACK_BG = rgb565(74, 21, 75);
constexpr uint16_t OUTLOOK_BG = rgb565(0, 120, 212);
constexpr uint16_t CHROME_BG = rgb565(245, 245, 245);
constexpr uint16_t SETTINGS_BG = rgb565(45, 75, 100);
constexpr uint16_t DASHBOARD_BG = rgb565(28, 92, 76);

struct DeckButton {
  int16_t x;
  int16_t y;
  int16_t width;
  int16_t height;
};

constexpr DeckButton BUTTON_LAYOUT[] = {
  {5, 5, 152, 112},
  {163, 5, 152, 112},
  {5, 123, 152, 112},
  {163, 123, 152, 112}
};

constexpr uint8_t BUTTON_COUNT = 4;
constexpr uint8_t PAGE_COUNT = 4;
constexpr int16_t SWIPE_MIN_DISTANCE = 60;

constexpr ActionId PAGE_ACTIONS[PAGE_COUNT][BUTTON_COUNT] = {
  {ACTION_FIREFOX, ACTION_CHATGPT, ACTION_VSCODE, ACTION_GITHUB_DESKTOP},
  {ACTION_LEETCODE, ACTION_YOUTUBE, ACTION_POMODORO, ACTION_YOUTUBE_MUSIC},
  {ACTION_SLACK, ACTION_OUTLOOK, ACTION_CHROME, ACTION_VSCODE},
  {ACTION_SETTINGS, ACTION_DASHBOARD, ACTION_NONE, ACTION_NONE}
};

uint8_t currentPage = 0;
bool touchActive = false;
bool swipeHandled = false;
bool swipeEnabled = false;
int16_t touchStartX = 0;
int16_t touchStartY = 0;

void drawIconCentered(
  const DeckButton& button,
  const uint16_t* bitmap,
  const uint8_t* mask,
  uint16_t iconWidth,
  uint16_t iconHeight
) {
  const int16_t iconX = button.x + (button.width - iconWidth) / 2;
  const int16_t iconY = button.y + (button.height - iconHeight) / 2;

  display.drawRGBBitmap(
    iconX,
    iconY,
    bitmap,
    mask,
    iconWidth,
    iconHeight
  );
}

uint16_t getActionColor(ActionId action) {
  switch (action) {
    case ACTION_FIREFOX: return FIREFOX_BG;
    case ACTION_CHATGPT: return CHATGPT_BG;
    case ACTION_VSCODE: return VSCODE_BG;
    case ACTION_GITHUB_DESKTOP: return GITHUB_BG;
    case ACTION_LEETCODE: return LEETCODE_BG;
    case ACTION_YOUTUBE: return YOUTUBE_BG;
    case ACTION_POMODORO: return POMODORO_BG;
    case ACTION_YOUTUBE_MUSIC: return YOUTUBE_MUSIC_BG;
    case ACTION_SLACK: return SLACK_BG;
    case ACTION_OUTLOOK: return OUTLOOK_BG;
    case ACTION_CHROME: return CHROME_BG;
    case ACTION_SETTINGS: return SETTINGS_BG;
    case ACTION_DASHBOARD: return DASHBOARD_BG;
    case ACTION_NONE: return SCREEN_BG;
  }

  return SCREEN_BG;
}

void drawPomodoroIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + button.height / 2 + 3;

  display.fillCircle(centerX, centerY, 29, ILI9341_BLACK);
  display.fillCircle(centerX, centerY, 23, POMODORO_BG);
  display.fillRect(centerX - 8, centerY - 38, 16, 7, ILI9341_BLACK);
  display.drawFastHLine(centerX - 4, centerY - 18, 8, ILI9341_BLACK);
  display.drawLine(centerX, centerY, centerX, centerY - 15, ILI9341_BLACK);
  display.drawLine(centerX, centerY, centerX + 11, centerY + 8, ILI9341_BLACK);
}

void drawYouTubeMusicIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 42;

  display.fillCircle(centerX, centerY, 30, ILI9341_RED);
  display.fillCircle(centerX, centerY, 20, ILI9341_WHITE);
  display.fillTriangle(
    centerX - 5,
    centerY - 10,
    centerX - 5,
    centerY + 10,
    centerX + 12,
    centerY,
    ILI9341_RED
  );

  display.setTextColor(ILI9341_BLACK);
  display.setTextSize(1);
  display.setTextWrap(false);
  display.setCursor(centerX - 15, button.y + 79);
  display.print("MUSIC");
}

void drawSettingsIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + button.height / 2;

  display.drawFastHLine(centerX - 28, centerY - 20, 56, ILI9341_WHITE);
  display.fillCircle(centerX - 10, centerY - 20, 6, ILI9341_WHITE);
  display.drawFastHLine(centerX - 28, centerY, 56, ILI9341_WHITE);
  display.fillCircle(centerX + 13, centerY, 6, ILI9341_WHITE);
  display.drawFastHLine(centerX - 28, centerY + 20, 56, ILI9341_WHITE);
  display.fillCircle(centerX - 2, centerY + 20, 6, ILI9341_WHITE);
}

void drawDashboardIcon(const DeckButton& button) {
  const int16_t left = button.x + 38;
  const int16_t bottom = button.y + 78;
  display.drawRect(left, button.y + 28, 76, 52, ILI9341_WHITE);
  display.fillRect(left + 10, bottom - 15, 10, 15, ILI9341_WHITE);
  display.fillRect(left + 30, bottom - 29, 10, 29, ILI9341_WHITE);
  display.fillRect(left + 50, bottom - 40, 10, 40, ILI9341_WHITE);
}

void drawButton(uint8_t index) {
  const DeckButton& button = BUTTON_LAYOUT[index];
  const ActionId action = PAGE_ACTIONS[currentPage][index];

  if (action == ACTION_NONE) {
    display.fillRect(
      button.x,
      button.y,
      button.width,
      button.height,
      SCREEN_BG
    );
    return;
  }

  display.fillRoundRect(
    button.x,
    button.y,
    button.width,
    button.height,
    12,
    getActionColor(action)
  );
  display.drawRoundRect(
    button.x,
    button.y,
    button.width,
    button.height,
    12,
    BORDER_COLOR
  );

  switch (action) {
    case ACTION_FIREFOX:
      drawIconCentered(button, firefox_icon, firefox_icon_MASK,
                       firefox_icon_WIDTH, firefox_icon_HEIGHT);
      break;
    case ACTION_CHATGPT:
      drawIconCentered(button, chatgpt_icon, chatgpt_icon_MASK,
                       chatgpt_icon_WIDTH, chatgpt_icon_HEIGHT);
      break;
    case ACTION_VSCODE:
      drawIconCentered(button, vscode_icon, vscode_icon_MASK,
                       vscode_icon_WIDTH, vscode_icon_HEIGHT);
      break;
    case ACTION_GITHUB_DESKTOP:
      drawIconCentered(button, github_desktop_icon, github_desktop_icon_MASK,
                       github_desktop_icon_WIDTH, github_desktop_icon_HEIGHT);
      break;
    case ACTION_LEETCODE:
      drawIconCentered(button, leetcode_icon, leetcode_icon_MASK,
                       leetcode_icon_WIDTH, leetcode_icon_HEIGHT);
      break;
    case ACTION_YOUTUBE:
      drawIconCentered(button, youtube_icon, youtube_icon_MASK,
                       youtube_icon_WIDTH, youtube_icon_HEIGHT);
      break;
    case ACTION_POMODORO:
      drawPomodoroIcon(button);
      break;
    case ACTION_YOUTUBE_MUSIC:
      drawYouTubeMusicIcon(button);
      break;
    case ACTION_SLACK:
      drawIconCentered(button, slack_icon, slack_icon_MASK,
                       slack_icon_WIDTH, slack_icon_HEIGHT);
      break;
    case ACTION_OUTLOOK:
      drawIconCentered(button, outlook_icon, outlook_icon_MASK,
                       outlook_icon_WIDTH, outlook_icon_HEIGHT);
      break;
    case ACTION_CHROME:
      drawIconCentered(button, chrome_icon, chrome_icon_MASK,
                       chrome_icon_WIDTH, chrome_icon_HEIGHT);
      break;
    case ACTION_SETTINGS:
      drawSettingsIcon(button);
      break;
    case ACTION_DASHBOARD:
      drawDashboardIcon(button);
      break;
    case ACTION_NONE:
      break;
  }
}

void drawPage() {
  // Buttons overwrite the previous page directly to minimize page-switch flicker.
  for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
    drawButton(i);
  }
}

void nextPage() {
  currentPage++;
  if (currentPage >= PAGE_COUNT) {
    currentPage = 0;
  }
  drawPage();
}

void previousPage() {
  if (currentPage == 0) {
    currentPage = PAGE_COUNT - 1;
  } else {
    currentPage--;
  }
  drawPage();
}

void handleTap(int16_t touchX, int16_t touchY) {
  if (DashboardApp::isOpen()) {
    DashboardApp::handleTouch(touchX, touchY);
    return;
  }

  if (SettingsApp::isOpen()) {
    if (SettingsApp::handleTouch(touchX, touchY)) {
      DeckUI::drawInitialScreen();
    }
    return;
  }

  if (PomodoroApp::isOpen()) {
    if (PomodoroApp::handleTouch(touchX, touchY)) {
      // A full-screen app leaves pixels in the gaps around deck buttons.
      // Clear once on exit; normal page changes still redraw without clearing.
      DeckUI::drawInitialScreen();
    }
    return;
  }

  for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
    const DeckButton& button = BUTTON_LAYOUT[i];
    const bool inside =
      touchX >= button.x &&
      touchX < button.x + button.width &&
      touchY >= button.y &&
      touchY < button.y + button.height;

    if (inside) {
      // No redraw or pressed animation: keep normal taps fast and flicker-free.
      const ActionId action = PAGE_ACTIONS[currentPage][i];
      if (action == ACTION_POMODORO) {
        PomodoroApp::open();
      } else if (action == ACTION_SETTINGS) {
        SettingsApp::open();
      } else if (action == ACTION_DASHBOARD) {
        DashboardApp::open();
      } else {
        MacActions::run(action);
      }
      return;
    }
  }
}

}  // namespace

namespace DeckUI {

void drawInitialScreen() {
  display.fillScreen(SCREEN_BG);
  drawPage();
}

void showTouchUnavailable() {
  display.fillRect(
    0,
    0,
    DeckConfig::SCREEN_WIDTH,
    DeckConfig::SCREEN_HEIGHT,
    SCREEN_BG
  );
  display.setTextSize(2);
  display.setTextColor(ILI9341_RED);
  display.setCursor(55, 105);
  display.print("Touch not found");
}

void beginTouch(int16_t touchX, int16_t touchY) {
  touchActive = true;
  swipeHandled = false;
  swipeEnabled =
    !SettingsApp::isOpen() &&
    !PomodoroApp::isOpen();
  touchStartX = touchX;
  touchStartY = touchY;
}

void updateTouch(int16_t touchX, int16_t touchY) {
  if (!touchActive) {
    beginTouch(touchX, touchY);
    return;
  }

  if (!swipeEnabled || swipeHandled) {
    return;
  }

  const int16_t deltaX = touchX - touchStartX;
  const int16_t deltaY = touchY - touchStartY;
  const int16_t horizontalDistance = deltaX < 0 ? -deltaX : deltaX;
  const int16_t verticalDistance = deltaY < 0 ? -deltaY : deltaY;

  if (
    DashboardApp::isOpen() &&
    verticalDistance >= SWIPE_MIN_DISTANCE &&
    verticalDistance > horizontalDistance
  ) {
    swipeHandled = true;
    if (deltaY > 0) {
      DashboardApp::close();
      DeckUI::drawInitialScreen();
    }
    return;
  }

  if (
    horizontalDistance < SWIPE_MIN_DISTANCE ||
    horizontalDistance <= verticalDistance
  ) {
    return;
  }

  swipeHandled = true;
  if (DashboardApp::isOpen()) {
    if (deltaX < 0) {
      DashboardApp::nextPage();
    } else {
      DashboardApp::previousPage();
    }
  } else if (deltaX < 0) {
    nextPage();
  } else {
    previousPage();
  }
}

void endTouch() {
  if (!touchActive) {
    return;
  }

  if (!swipeHandled) {
    handleTap(touchStartX, touchStartY);
  }

  touchActive = false;
}

void update() {
  PomodoroApp::update();
  DashboardApp::update();
}

}  // namespace DeckUI
