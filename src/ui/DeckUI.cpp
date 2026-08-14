#include "DeckUI.h"

#include <Adafruit_ILI9341.h>

#include "../actions/ActionConfig.h"
#include "../actions/ActionIds.h"
#include "../actions/MacActions.h"
#include "../apps/DashboardApp.h"
#include "../apps/AgentApp.h"
#include "../apps/PomodoroApp.h"
#include "../apps/SettingsApp.h"
#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "FontScale.h"
#include "NotificationOverlay.h"

#include "../assets/icons/chatgpt_icon.h"
#include "../assets/icons/chrome_icon.h"
#include "../assets/icons/firefox_icon.h"
#include "../assets/icons/github_desktop_icon.h"
#include "../assets/icons/leetcode_icon.h"
#include "../assets/icons/outlook_icon.h"
#include "../assets/icons/slack_icon.h"
#include "../assets/icons/vscode_icon.h"
#include "../assets/icons/youtube_icon.h"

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

constexpr uint16_t POMODORO_BG = rgb565(232, 183, 64);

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
constexpr int16_t SWIPE_MIN_DISTANCE = 60;

uint8_t currentPage = 0;
bool touchActive = false;
bool swipeHandled = false;
bool swipeEnabled = false;
bool agentVoiceTouch = false;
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
  const int16_t iconY = button.y + 9;

  display.drawRGBBitmap(
    iconX,
    iconY,
    bitmap,
    mask,
    iconWidth,
    iconHeight
  );
}

void drawPomodoroIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 46;

  display.fillCircle(centerX, centerY, 29, ILI9341_BLACK);
  display.fillCircle(centerX, centerY, 23, POMODORO_BG);
  display.fillRect(centerX - 8, centerY - 38, 16, 7, ILI9341_BLACK);
  display.drawFastHLine(centerX - 4, centerY - 18, 8, ILI9341_BLACK);
  display.drawLine(centerX, centerY, centerX, centerY - 15, ILI9341_BLACK);
  display.drawLine(centerX, centerY, centerX + 11, centerY + 8, ILI9341_BLACK);
}

void drawYouTubeMusicIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 43;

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

}

void drawSettingsIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 45;

  display.drawFastHLine(centerX - 28, centerY - 20, 56, ILI9341_WHITE);
  display.fillCircle(centerX - 10, centerY - 20, 6, ILI9341_WHITE);
  display.drawFastHLine(centerX - 28, centerY, 56, ILI9341_WHITE);
  display.fillCircle(centerX + 13, centerY, 6, ILI9341_WHITE);
  display.drawFastHLine(centerX - 28, centerY + 20, 56, ILI9341_WHITE);
  display.fillCircle(centerX - 2, centerY + 20, 6, ILI9341_WHITE);
}

void drawDashboardIcon(const DeckButton& button) {
  const int16_t left = button.x + 38;
  const int16_t bottom = button.y + 72;
  display.drawRect(left, button.y + 22, 76, 52, ILI9341_WHITE);
  display.fillRect(left + 10, bottom - 15, 10, 15, ILI9341_WHITE);
  display.fillRect(left + 30, bottom - 29, 10, 29, ILI9341_WHITE);
  display.fillRect(left + 50, bottom - 40, 10, 40, ILI9341_WHITE);
}

void drawAgentIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 44;
  display.drawRoundRect(centerX - 30, centerY - 24, 60, 48, 10, ILI9341_WHITE);
  display.fillCircle(centerX - 11, centerY - 3, 4, ILI9341_WHITE);
  display.fillCircle(centerX + 11, centerY - 3, 4, ILI9341_WHITE);
  display.drawFastHLine(centerX - 13, centerY + 11, 27, ILI9341_WHITE);
  display.drawFastVLine(centerX, centerY - 32, 8, ILI9341_WHITE);
  display.fillCircle(centerX, centerY - 34, 3, ILI9341_WHITE);
}

void drawCustomAppIcon(const DeckButton& button) {
  const int16_t left = button.x + 49;
  const int16_t top = button.y + 20;
  display.drawRoundRect(left, top, 54, 50, 7, ILI9341_WHITE);
  display.drawFastHLine(left + 1, top + 13, 52, ILI9341_WHITE);
  display.fillCircle(left + 9, top + 7, 2, ILI9341_WHITE);
  display.fillCircle(left + 17, top + 7, 2, ILI9341_WHITE);
  display.setTextColor(ILI9341_WHITE);
  FontScale::setTextSize(display, 2);
  display.setTextWrap(false);
  display.setCursor(left + 21, top + 23);
  display.print("A");
}

void drawCustomURLIcon(const DeckButton& button) {
  const int16_t centerX = button.x + button.width / 2;
  const int16_t centerY = button.y + 45;
  display.drawCircle(centerX, centerY, 27, ILI9341_WHITE);
  display.drawFastVLine(centerX, centerY - 26, 53, ILI9341_WHITE);
  display.drawFastHLine(centerX - 26, centerY, 53, ILI9341_WHITE);
  display.drawFastHLine(centerX - 22, centerY - 13, 45, ILI9341_WHITE);
  display.drawFastHLine(centerX - 22, centerY + 13, 45, ILI9341_WHITE);
}

uint16_t contrastingTextColor(uint16_t color) {
  const uint16_t red = (color >> 11) & 0x1F;
  const uint16_t green = (color >> 5) & 0x3F;
  const uint16_t blue = color & 0x1F;
  const uint16_t brightness = red * 2 + green * 3 + blue;
  return brightness > 150 ? ILI9341_BLACK : ILI9341_WHITE;
}

void drawActionLabel(const DeckButton& button, const DeckAction& action) {
  int16_t boundsX;
  int16_t boundsY;
  uint16_t textWidth;
  uint16_t textHeight;
  FontScale::setTextSize(display, 1);
  display.setTextColor(contrastingTextColor(action.color));
  display.setTextWrap(false);
  display.getTextBounds(
    action.label,
    0,
    0,
    &boundsX,
    &boundsY,
    &textWidth,
    &textHeight
  );
  display.setCursor(
    button.x + (button.width - static_cast<int16_t>(textWidth)) / 2,
    button.y + button.height - 15
  );
  display.print(action.label);
}

void drawButton(uint8_t index) {
  const DeckButton& button = BUTTON_LAYOUT[index];
  const DeckAction& action = ActionConfig::actionAt(currentPage, index);

  if (action.kind == ACTION_KIND_NONE) {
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
    action.color
  );
  display.drawRoundRect(
    button.x,
    button.y,
    button.width,
    button.height,
    12,
    BORDER_COLOR
  );

  switch (action.icon) {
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
    case ACTION_CUSTOM_APP:
      drawCustomAppIcon(button);
      break;
    case ACTION_CUSTOM_URL:
      drawCustomURLIcon(button);
      break;
    case ACTION_AGENT:
      drawAgentIcon(button);
      break;
    case ACTION_NONE:
      break;
  }
  drawActionLabel(button, action);
}

void drawPage() {
  // Buttons overwrite the previous page directly to minimize page-switch flicker.
  for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
    drawButton(i);
  }
}

void nextPage() {
  currentPage++;
  if (currentPage >= ActionConfig::PAGE_COUNT) {
    currentPage = 0;
  }
  drawPage();
}

void previousPage() {
  if (currentPage == 0) {
    currentPage = ActionConfig::PAGE_COUNT - 1;
  } else {
    currentPage--;
  }
  drawPage();
}

void handleTap(int16_t touchX, int16_t touchY) {
  if (NotificationOverlay::isVisible()) {
    const NotificationOverlay::TapResult result =
      NotificationOverlay::handleTouch(touchX, touchY);
    if (result == NotificationOverlay::TapResult::OPEN_TASK) {
      DashboardApp::close();
      PomodoroApp::close();
      SettingsApp::close();
      AgentApp::openTask(NotificationOverlay::taskId());
    } else if (result == NotificationOverlay::TapResult::DISMISSED) {
      DeckUI::redrawCurrentSurface();
    }
    return;
  }

  if (AgentApp::isOpen()) {
    if (AgentApp::handleTouch(touchX, touchY)) {
      DeckUI::drawInitialScreen();
    }
    return;
  }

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
      const DeckAction& action = ActionConfig::actionAt(currentPage, i);
      if (action.kind == ACTION_KIND_POMODORO) {
        PomodoroApp::open();
      } else if (action.kind == ACTION_KIND_SETTINGS) {
        SettingsApp::open();
      } else if (action.kind == ACTION_KIND_DASHBOARD) {
        DashboardApp::open();
      } else if (action.kind == ACTION_KIND_AGENT) {
        AgentApp::open();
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
  FontScale::setTextSize(display, 2);
  display.setTextColor(ILI9341_RED);
  display.setCursor(55, 105);
  display.print("Touch not found");
}

void beginTouch(int16_t touchX, int16_t touchY) {
  touchActive = true;
  swipeHandled = false;
  agentVoiceTouch =
    !NotificationOverlay::isVisible() &&
    AgentApp::beginVoiceTouch(touchX, touchY);
  swipeEnabled =
    !agentVoiceTouch &&
    !NotificationOverlay::isVisible() &&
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

  if (agentVoiceTouch) {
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
    (DashboardApp::isOpen() || AgentApp::isOpen()) &&
    verticalDistance >= SWIPE_MIN_DISTANCE &&
    verticalDistance > horizontalDistance
  ) {
    swipeHandled = true;
    if (deltaY > 0) {
      if (AgentApp::isOpen()) {
        AgentApp::close();
      } else {
        DashboardApp::close();
      }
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

  if (AgentApp::isOpen()) {
    swipeHandled = true;
    if (deltaX < 0) {
      AgentApp::nextPage();
    } else {
      AgentApp::previousPage();
    }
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

  if (agentVoiceTouch) {
    AgentApp::endVoiceTouch();
    agentVoiceTouch = false;
    touchActive = false;
    return;
  }

  if (!swipeHandled) {
    handleTap(touchStartX, touchStartY);
  }

  touchActive = false;
}

void update() {
  if (NotificationOverlay::update()) {
    redrawCurrentSurface();
  }
  AgentApp::syncStatusLight();
  if (NotificationOverlay::isVisible()) {
    return;
  }
  PomodoroApp::update();
  DashboardApp::update();
  AgentApp::update();
}

void redrawCurrentSurface() {
  if (AgentApp::isOpen()) {
    AgentApp::redraw();
  } else if (DashboardApp::isOpen()) {
    DashboardApp::redraw();
  } else if (SettingsApp::isOpen()) {
    SettingsApp::redraw();
  } else if (PomodoroApp::isOpen()) {
    PomodoroApp::redraw();
  } else {
    drawPage();
  }
}

void configurationChanged() {
  if (
    !DashboardApp::isOpen() &&
    !SettingsApp::isOpen() &&
    !PomodoroApp::isOpen() &&
    !AgentApp::isOpen()
  ) {
    drawPage();
  }
}

}  // namespace DeckUI
