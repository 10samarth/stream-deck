#include "DeckUI.h"

#include <Adafruit_ILI9341.h>
#include <Preferences.h>

#include "../actions/ActionConfig.h"
#include "../actions/ActionIds.h"
#include "../actions/MacActions.h"
#include "../apps/DashboardApp.h"
#include "../apps/AgentApp.h"
#include "../apps/PomodoroApp.h"
#include "../apps/SettingsApp.h"
#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "../services/ContextData.h"
#include "ContextPage.h"
#include "DeckButton.h"
#include "FontScale.h"
#include "NotificationOverlay.h"

#include "../assets/icons/agent_icon.h"
#include "../assets/icons/chatgpt_icon.h"
#include "../assets/icons/chrome_icon.h"
#include "../assets/icons/custom_app_icon.h"
#include "../assets/icons/custom_url_icon.h"
#include "../assets/icons/dashboard_icon.h"
#include "../assets/icons/firefox_icon.h"
#include "../assets/icons/github_desktop_icon.h"
#include "../assets/icons/leetcode_icon.h"
#include "../assets/icons/outlook_icon.h"
#include "../assets/icons/pomodoro_icon.h"
#include "../assets/icons/settings_icon.h"
#include "../assets/icons/slack_icon.h"
#include "../assets/icons/terminal_icon.h"
#include "../assets/icons/vscode_icon.h"
#include "../assets/icons/youtube_icon.h"
#include "../assets/icons/youtube_music_icon.h"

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
constexpr char ACTION_LABELS_KEY[] = "actionLabels";

using ButtonBounds = DeckButton::Bounds;

constexpr ButtonBounds BUTTON_LAYOUT[] = {
  {5, 5, 152, 112},
  {163, 5, 152, 112},
  {5, 123, 152, 112},
  {163, 123, 152, 112}
};

constexpr uint8_t BUTTON_COUNT = sizeof(BUTTON_LAYOUT) / sizeof(BUTTON_LAYOUT[0]);
static_assert(BUTTON_COUNT == ActionConfig::BUTTONS_PER_PAGE,
              "The deck layout must have one touch region per button");
constexpr int16_t SWIPE_MIN_DISTANCE = 60;

uint8_t currentPage = 0;
bool contextOpen = false;
ContextData::Snapshot displayedContext = {};
ContextData::Snapshot contextAtTouchStart = {};
bool showActionLabels = true;
bool touchActive = false;
bool swipeHandled = false;
bool swipeEnabled = false;
bool agentVoiceTouch = false;
int16_t touchStartX = 0;
int16_t touchStartY = 0;

void drawIconCentered(
  const ButtonBounds& button,
  const uint16_t* bitmap,
  const uint8_t* mask,
  uint16_t iconWidth,
  uint16_t iconHeight
) {
  DeckButton::drawIcon(display, button, bitmap, mask, iconWidth, iconHeight, showActionLabels);
}

uint16_t contrastingTextColor(uint16_t color) {
  const uint16_t red = (color >> 11) & 0x1F;
  const uint16_t green = (color >> 5) & 0x3F;
  const uint16_t blue = color & 0x1F;
  const uint16_t brightness = red * 2 + green * 3 + blue;
  return brightness > 150 ? ILI9341_BLACK : ILI9341_WHITE;
}

void drawButton(const ButtonBounds& button, const DeckAction& action) {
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
    DeckButton::CORNER_RADIUS,
    action.color
  );
  display.drawRoundRect(
    button.x,
    button.y,
    button.width,
    button.height,
    DeckButton::CORNER_RADIUS,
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
      drawIconCentered(button, pomodoro_icon, pomodoro_icon_MASK,
                       pomodoro_icon_WIDTH, pomodoro_icon_HEIGHT);
      break;
    case ACTION_YOUTUBE_MUSIC:
      drawIconCentered(button, youtube_music_icon, youtube_music_icon_MASK,
                       youtube_music_icon_WIDTH, youtube_music_icon_HEIGHT);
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
      drawIconCentered(button, settings_icon, settings_icon_MASK,
                       settings_icon_WIDTH, settings_icon_HEIGHT);
      break;
    case ACTION_DASHBOARD:
      drawIconCentered(button, dashboard_icon, dashboard_icon_MASK,
                       dashboard_icon_WIDTH, dashboard_icon_HEIGHT);
      break;
    case ACTION_CUSTOM_APP:
      drawIconCentered(button, custom_app_icon, custom_app_icon_MASK,
                       custom_app_icon_WIDTH, custom_app_icon_HEIGHT);
      break;
    case ACTION_CUSTOM_URL:
      drawIconCentered(button, custom_url_icon, custom_url_icon_MASK,
                       custom_url_icon_WIDTH, custom_url_icon_HEIGHT);
      break;
    case ACTION_AGENT:
      drawIconCentered(button, agent_icon, agent_icon_MASK,
                       agent_icon_WIDTH, agent_icon_HEIGHT);
      break;
    case ACTION_TERMINAL:
      drawIconCentered(button, terminal_icon, terminal_icon_MASK,
                       terminal_icon_WIDTH, terminal_icon_HEIGHT);
      break;
    case ACTION_NONE:
      break;
  }
  if (showActionLabels) {
    DeckButton::drawLabel(display, button, action.label, contrastingTextColor(action.color));
  }
}

void restoreDeckBackground() {
  // Repaint only the gaps and the areas around the rounded corners.
  const auto& topLeft = BUTTON_LAYOUT[0];
  const auto& bottomRight = BUTTON_LAYOUT[BUTTON_COUNT - 1];
  const int16_t right = bottomRight.x + bottomRight.width;
  const int16_t bottom = bottomRight.y + bottomRight.height;
  const int16_t gutterX = topLeft.x + topLeft.width;
  const int16_t gutterY = topLeft.y + topLeft.height;
  constexpr int16_t radius = DeckButton::CORNER_RADIUS;

  display.startWrite();
  display.writeFillRect(0, 0, topLeft.x, DeckConfig::SCREEN_HEIGHT, SCREEN_BG);
  display.writeFillRect(right, 0, DeckConfig::SCREEN_WIDTH - right,
                        DeckConfig::SCREEN_HEIGHT, SCREEN_BG);
  display.writeFillRect(gutterX, 0, bottomRight.x - gutterX,
                        DeckConfig::SCREEN_HEIGHT, SCREEN_BG);
  display.writeFillRect(topLeft.x, 0, right - topLeft.x, topLeft.y, SCREEN_BG);
  display.writeFillRect(topLeft.x, gutterY, right - topLeft.x,
                        bottomRight.y - gutterY, SCREEN_BG);
  display.writeFillRect(topLeft.x, bottom, right - topLeft.x,
                        DeckConfig::SCREEN_HEIGHT - bottom, SCREEN_BG);
  for (const auto& button : BUTTON_LAYOUT) {
    const int16_t cornerX = button.x + button.width - radius;
    const int16_t cornerY = button.y + button.height - radius;
    display.writeFillRect(button.x, button.y, radius, radius, SCREEN_BG);
    display.writeFillRect(cornerX, button.y, radius, radius, SCREEN_BG);
    display.writeFillRect(button.x, cornerY, radius, radius, SCREEN_BG);
    display.writeFillRect(cornerX, cornerY, radius, radius, SCREEN_BG);
  }
  display.endWrite();
}

void drawContextButton(uint8_t index) {
  const auto& button = BUTTON_LAYOUT[index];
  if (displayedContext.profile == ContextData::Profile::LAUNCHER) {
    drawButton(button, ActionConfig::actionAt(0, index));
    return;
  }
  ContextPage::drawButton(display, displayedContext.profile, index, button, showActionLabels);
}

void drawPage() {
  // Buttons overwrite the previous page directly to minimize page-switch flicker.
  if (contextOpen) {
    displayedContext = ContextData::current();
  }
  for (uint8_t i = 0; i < BUTTON_COUNT; i++) {
    if (contextOpen) {
      drawContextButton(i);
    } else {
      drawButton(BUTTON_LAYOUT[i], ActionConfig::actionAt(currentPage, i));
    }
  }
}

void closeContext() {
  contextOpen = false;
  restoreDeckBackground();
  drawPage();
}

void nextPage() {
  currentPage++;
  if (currentPage >= ActionConfig::pageCount()) {
    currentPage = 0;
  }
  drawPage();
}

void previousPage() {
  if (currentPage == 0) {
    currentPage = ActionConfig::pageCount() - 1;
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
    const auto& button = BUTTON_LAYOUT[i];
    const bool inside =
      touchX >= button.x &&
      touchX < button.x + button.width &&
      touchY >= button.y &&
      touchY < button.y + button.height;

    if (inside) {
      // No redraw or pressed animation: keep normal taps fast and flicker-free.
      if (contextOpen) {
        using ContextData::Profile;
        const auto latest = ContextData::current();
        if (latest.profile != contextAtTouchStart.profile ||
            latest.generation != contextAtTouchStart.generation) {
          return;
        }
        if (latest.profile != Profile::LAUNCHER) {
          if (i > 0 && (latest.profile == Profile::FIREFOX_PLAYING ||
                        latest.profile == Profile::FIREFOX_PAUSED)) {
            constexpr uint16_t VOLUME_CONTROLS[] = {
              CONSUMER_CONTROL_MUTE,
              CONSUMER_CONTROL_VOLUME_DECREMENT,
              CONSUMER_CONTROL_VOLUME_INCREMENT,
            };
            MacActions::sendConsumerControl(VOLUME_CONTROLS[i - 1]);
          } else {
            ContextData::sendTap(contextAtTouchStart, i);
          }
          return;
        }
      }
      const DeckAction& action = ActionConfig::actionAt(contextOpen ? 0 : currentPage, i);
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

void begin() {
  Preferences preferences;
  if (preferences.begin("ui", true)) {
    showActionLabels = preferences.getBool(ACTION_LABELS_KEY, true);
  }
}

bool actionLabelsVisible() {
  return showActionLabels;
}

void setActionLabelsVisible(bool visible) {
  if (showActionLabels == visible) {
    return;
  }

  showActionLabels = visible;
  Preferences preferences;
  if (preferences.begin("ui", false)) {
    preferences.putBool(ACTION_LABELS_KEY, visible);
  }
}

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
  contextAtTouchStart = displayedContext;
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

  if (!AgentApp::isOpen() && !DashboardApp::isOpen() &&
      verticalDistance >= SWIPE_MIN_DISTANCE && verticalDistance > horizontalDistance) {
    swipeHandled = true;
    if (contextOpen && deltaY > 0) {
      closeContext();
    } else if (!contextOpen && deltaY < 0) {
      contextOpen = true;
      restoreDeckBackground();
      drawPage();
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
  } else if (contextOpen) {
    closeContext();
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
  if (contextOpen && !touchActive && !AgentApp::isOpen() && !DashboardApp::isOpen() &&
      !SettingsApp::isOpen() && !PomodoroApp::isOpen()) {
    const auto next = ContextData::current();
    using ContextData::Profile;
    const bool mediaToggle =
      (displayedContext.profile == Profile::FIREFOX_PLAYING && next.profile == Profile::FIREFOX_PAUSED) ||
      (displayedContext.profile == Profile::FIREFOX_PAUSED && next.profile == Profile::FIREFOX_PLAYING);
    if (mediaToggle) {
      displayedContext = next;
      drawContextButton(0);
    } else if (displayedContext.profile != next.profile) {
      drawPage();
    } else {
      displayedContext = next;
    }
  }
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
    restoreDeckBackground();
    drawPage();
  }
}

void configurationChanged() {
  if (currentPage >= ActionConfig::pageCount()) {
    currentPage = 0;
    swipeHandled = touchActive;
  }
  if (
    !NotificationOverlay::isVisible() &&
    !DashboardApp::isOpen() &&
    !SettingsApp::isOpen() &&
    !PomodoroApp::isOpen() &&
    !AgentApp::isOpen()
  ) {
    if (contextOpen) {
      if (displayedContext.profile != ContextData::Profile::LAUNCHER) {
        return;
      }
      if (touchActive) {
        swipeHandled = true;
      }
    }
    drawPage();
  }
}

}  // namespace DeckUI
