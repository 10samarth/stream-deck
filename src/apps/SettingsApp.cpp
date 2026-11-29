#include "SettingsApp.h"

#include <Adafruit_ILI9341.h>

#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "../drivers/DisplayOrientation.h"
#include "../drivers/DisplayPower.h"
#include "../ui/DeckUI.h"
#include "../ui/FontScale.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint16_t BG = rgb565(13, 14, 16);
constexpr uint16_t TEXT_PRIMARY = rgb565(240, 240, 240);
constexpr uint16_t TEXT_MUTED = rgb565(145, 148, 153);
constexpr uint16_t BORDER = rgb565(62, 66, 72);
constexpr uint16_t BUTTON_BG = rgb565(25, 28, 32);
constexpr uint16_t ACCENT = rgb565(68, 150, 230);

constexpr int16_t CONTROL_HEIGHT = 38;
constexpr int16_t ROTATION_Y = 120;
constexpr int16_t ROTATION_NORMAL_X = 118;
constexpr int16_t ROTATION_FLIPPED_X = 219;
constexpr int16_t ROTATION_OPTION_WIDTH = 94;
constexpr int16_t ACTION_LABELS_X = 7;
constexpr int16_t ACTION_LABELS_Y = 160;
constexpr int16_t ACTION_LABELS_WIDTH = DeckConfig::SCREEN_WIDTH - 2 * ACTION_LABELS_X;
constexpr int16_t MAIN_CONTROLS_Y = 200;

bool visible = false;
bool advanced = false;

void centerText(
  const char* text,
  int16_t x,
  int16_t y,
  int16_t width,
  int16_t height,
  uint8_t textSize,
  uint16_t color
) {
  int16_t boundsX;
  int16_t boundsY;
  uint16_t textWidth;
  uint16_t textHeight;

  FontScale::setTextSize(display, textSize);
  display.setTextColor(color);
  display.setTextWrap(false);
  display.getTextBounds(
    text,
    0,
    0,
    &boundsX,
    &boundsY,
    &textWidth,
    &textHeight
  );
  display.setCursor(
    x + (width - static_cast<int16_t>(textWidth)) / 2,
    y + (height - static_cast<int16_t>(textHeight)) / 2
  );
  display.print(text);
}

void drawHeader(const char* title) {
  display.fillRect(0, 0, DeckConfig::SCREEN_WIDTH, 31, BUTTON_BG);
  display.drawFastHLine(0, 30, DeckConfig::SCREEN_WIDTH, BORDER);
  centerText(title, 0, 0, DeckConfig::SCREEN_WIDTH, 30, 2, TEXT_PRIMARY);
}

void drawControl(
  int16_t x,
  int16_t y,
  int16_t width,
  const char* label,
  bool highlighted = false
) {
  display.fillRoundRect(
    x,
    y,
    width,
    CONTROL_HEIGHT,
    5,
    highlighted ? ACCENT : BUTTON_BG
  );
  display.drawRoundRect(
    x,
    y,
    width,
    CONTROL_HEIGHT,
    5,
    highlighted ? ACCENT : BORDER
  );
  centerText(
    label,
    x,
    y,
    width,
    CONTROL_HEIGHT,
    1,
    TEXT_PRIMARY
  );
}

void drawActionLabelsControl() {
  const bool labelsVisible = DeckUI::actionLabelsVisible();
  drawControl(
    ACTION_LABELS_X,
    ACTION_LABELS_Y,
    ACTION_LABELS_WIDTH,
    labelsVisible ? "ACTION LABELS ON" : "ACTION LABELS OFF",
    labelsVisible
  );
}

void drawMainScreen() {
  display.fillScreen(BG);
  drawHeader("SETTINGS");

  char brightnessText[8];
  snprintf(
    brightnessText,
    sizeof(brightnessText),
    "%u%%",
    static_cast<unsigned int>(DisplayPower::normalBrightness())
  );
  centerText(
    brightnessText,
    0,
    31,
    DeckConfig::SCREEN_WIDTH,
    44,
    4,
    TEXT_PRIMARY
  );

  constexpr int16_t BAR_X = 30;
  constexpr int16_t BAR_Y = 76;
  constexpr int16_t BAR_WIDTH = 260;
  constexpr int16_t BAR_HEIGHT = 8;
  display.fillRect(BAR_X, BAR_Y, BAR_WIDTH, BAR_HEIGHT, BORDER);
  display.fillRect(
    BAR_X,
    BAR_Y,
    static_cast<int16_t>(
      static_cast<uint32_t>(BAR_WIDTH) *
      DisplayPower::normalBrightness() / 100U
    ),
    BAR_HEIGHT,
    ACCENT
  );

  char idleText[30];
  if (DisplayPower::alwaysOn()) {
    snprintf(idleText, sizeof(idleText), "ALWAYS-ON DISPLAY ENABLED");
  } else {
    snprintf(
      idleText,
      sizeof(idleText),
      "DIM %u%% AFTER %u MIN",
      static_cast<unsigned int>(DisplayPower::dimBrightness()),
      static_cast<unsigned int>(DisplayPower::dimAfterMinutes())
    );
  }
  centerText(idleText, 0, 85, DeckConfig::SCREEN_WIDTH, 16, 1, TEXT_MUTED);

  if (DisplayPower::alwaysOn()) {
    snprintf(idleText, sizeof(idleText), "AUTO DIM AND OFF DISABLED");
  } else {
    snprintf(
      idleText,
      sizeof(idleText),
      "SCREEN OFF AFTER %u MIN",
      static_cast<unsigned int>(DisplayPower::offAfterMinutes())
    );
  }
  centerText(idleText, 0, 102, DeckConfig::SCREEN_WIDTH, 16, 1, TEXT_MUTED);

  const bool flipped = DisplayOrientation::isFlipped();
  centerText("ROTATION", 7, ROTATION_Y, 104, CONTROL_HEIGHT, 1, TEXT_MUTED);
  drawControl(ROTATION_NORMAL_X, ROTATION_Y, ROTATION_OPTION_WIDTH, "NORMAL", !flipped);
  drawControl(ROTATION_FLIPPED_X, ROTATION_Y, ROTATION_OPTION_WIDTH, "FLIPPED", flipped);
  drawActionLabelsControl();

  drawControl(7, MAIN_CONTROLS_Y, 72, "EXIT");
  drawControl(85, MAIN_CONTROLS_Y, 72, "- 5%");
  drawControl(163, MAIN_CONTROLS_Y, 72, "+ 5%", true);
  drawControl(241, MAIN_CONTROLS_Y, 72, "ADV");
}

void drawValueRow(
  int16_t y,
  const char* label,
  const char* value
) {
  constexpr int16_t ROW_HEIGHT = 40;

  display.fillRect(0, y, DeckConfig::SCREEN_WIDTH, ROW_HEIGHT, BG);
  FontScale::setTextSize(display, 1);
  display.setTextColor(TEXT_MUTED);
  display.setTextWrap(false);
  display.setCursor(10, y + 4);
  display.print(label);
  display.setTextColor(TEXT_PRIMARY);
  FontScale::setTextSize(display, 2);
  display.setCursor(10, y + 15);
  display.print(value);

  drawControl(220, y + 1, 42, "-");
  drawControl(270, y + 1, 42, "+", true);
}

void drawAdvancedScreen() {
  display.fillScreen(BG);
  drawHeader("ADVANCED");

  char value[12];
  snprintf(
    value,
    sizeof(value),
    "%u%%",
    static_cast<unsigned int>(DisplayPower::dimBrightness())
  );
  drawValueRow(34, "DIM BRIGHTNESS", value);

  snprintf(
    value,
    sizeof(value),
    "%u MIN",
    static_cast<unsigned int>(DisplayPower::dimAfterMinutes())
  );
  drawValueRow(75, "DIM AFTER", value);

  snprintf(
    value,
    sizeof(value),
    "%u MIN",
    static_cast<unsigned int>(DisplayPower::offAfterMinutes())
  );
  drawValueRow(116, "SCREEN OFF AFTER", value);

  drawValueRow(157, "FONT SIZE", FontScale::label());

  drawControl(7, 199, 98, "BACK");
  drawControl(
    111,
    199,
    98,
    DisplayPower::alwaysOn() ? "AOD ON" : "AOD OFF",
    DisplayPower::alwaysOn()
  );
  drawControl(215, 199, 98, "DEFAULTS");
}

void adjustDimBrightness(bool increase) {
  const uint8_t current = DisplayPower::dimBrightness();
  DisplayPower::setDimBrightness(
    increase
      ? static_cast<uint8_t>(current + 5)
      : (current >= 5 ? static_cast<uint8_t>(current - 5) : 0)
  );
}

void adjustDimDelay(bool increase) {
  const uint8_t current = DisplayPower::dimAfterMinutes();
  DisplayPower::setDimAfterMinutes(
    increase
      ? static_cast<uint8_t>(current + 1)
      : (current > 1 ? static_cast<uint8_t>(current - 1) : 1)
  );
}

void adjustOffDelay(bool increase) {
  const uint8_t current = DisplayPower::offAfterMinutes();
  DisplayPower::setOffAfterMinutes(
    increase
      ? static_cast<uint8_t>(current + 5)
      : (current >= 5 ? static_cast<uint8_t>(current - 5) : 0)
  );
}

void adjustFontSize(bool increase) {
  const int8_t current = FontScale::offset();
  const int8_t next = increase
    ? (current < FontScale::MAX_OFFSET
      ? static_cast<int8_t>(current + 1)
      : current)
    : (current > FontScale::MIN_OFFSET
      ? static_cast<int8_t>(current - 1)
      : current);
  FontScale::setOffset(next);
}

}  // namespace

namespace SettingsApp {

void open() {
  visible = true;
  advanced = false;
  drawMainScreen();
}

void close() {
  visible = false;
}

bool isOpen() {
  return visible;
}

void redraw() {
  if (!visible) {
    return;
  }
  if (advanced) {
    drawAdvancedScreen();
  } else {
    drawMainScreen();
  }
}

bool handleTouch(int16_t touchX, int16_t touchY) {
  if (!visible) {
    return false;
  }

  if (!advanced) {
    if (touchY >= ROTATION_Y && touchY < ROTATION_Y + CONTROL_HEIGHT) {
      const bool normal = touchX >= ROTATION_NORMAL_X &&
        touchX < ROTATION_NORMAL_X + ROTATION_OPTION_WIDTH;
      const bool flipped = touchX >= ROTATION_FLIPPED_X &&
        touchX < ROTATION_FLIPPED_X + ROTATION_OPTION_WIDTH;
      if ((normal || flipped) && DisplayOrientation::setFlipped(flipped)) {
        drawMainScreen();
      }
      return false;
    }

    if (
      touchX >= ACTION_LABELS_X && touchX < ACTION_LABELS_X + ACTION_LABELS_WIDTH &&
      touchY >= ACTION_LABELS_Y && touchY < ACTION_LABELS_Y + CONTROL_HEIGHT
    ) {
      DeckUI::setActionLabelsVisible(!DeckUI::actionLabelsVisible());
      drawActionLabelsControl();
      return false;
    }

    if (touchY < MAIN_CONTROLS_Y) {
      return false;
    }

    const uint8_t control = touchX / 80;
    switch (control) {
      case 0:
        visible = false;
        return true;

      case 1: {
        const uint8_t current = DisplayPower::normalBrightness();
        DisplayPower::setNormalBrightness(
          current > 10 ? static_cast<uint8_t>(current - 5) : 10
        );
        drawMainScreen();
        return false;
      }

      case 2:
        DisplayPower::setNormalBrightness(
          static_cast<uint8_t>(DisplayPower::normalBrightness() + 5)
        );
        drawMainScreen();
        return false;

      case 3:
        advanced = true;
        drawAdvancedScreen();
        return false;
    }
    return false;
  }

  if (touchY >= 198) {
    if (touchX < 107) {
      advanced = false;
      drawMainScreen();
    } else if (touchX < 213) {
      DisplayPower::setAlwaysOn(!DisplayPower::alwaysOn());
      drawAdvancedScreen();
    } else {
      DisplayPower::restoreDefaults();
      FontScale::setOffset(0);
      DisplayOrientation::setFlipped(false);
      DeckUI::setActionLabelsVisible(true);
      drawAdvancedScreen();
    }
    return false;
  }

  if (touchX < 210) {
    return false;
  }

  const bool increase = touchX >= 266;
  if (touchY >= 34 && touchY < 74) {
    adjustDimBrightness(increase);
  } else if (touchY >= 75 && touchY < 115) {
    adjustDimDelay(increase);
  } else if (touchY >= 116 && touchY < 156) {
    adjustOffDelay(increase);
  } else if (touchY >= 157 && touchY < 198) {
    adjustFontSize(increase);
  } else {
    return false;
  }

  drawAdvancedScreen();
  return false;
}

}  // namespace SettingsApp
