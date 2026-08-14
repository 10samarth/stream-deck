#include "PomodoroApp.h"

#include <Adafruit_ILI9341.h>

#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "../ui/FontScale.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

// -----------------------------------------------------------------------------
// Timer configuration
// -----------------------------------------------------------------------------

constexpr uint32_t FOCUS_SECONDS       = 25UL * 60UL;
constexpr uint32_t SHORT_BREAK_SECONDS = 5UL * 60UL;
constexpr uint32_t LONG_BREAK_SECONDS  = 15UL * 60UL;

constexpr uint32_t NOT_DRAWN = 0xFFFFFFFFUL;

// -----------------------------------------------------------------------------
// Minimal theme
// -----------------------------------------------------------------------------

constexpr uint16_t BG           = rgb565(13, 14, 16);
constexpr uint16_t TEXT_PRIMARY = rgb565(240, 240, 240);
constexpr uint16_t TEXT_MUTED   = rgb565(130, 133, 138);
constexpr uint16_t BORDER       = rgb565(55, 58, 62);
constexpr uint16_t BUTTON_BG    = rgb565(22, 24, 27);

// Single accent color.
constexpr uint16_t ACCENT       = rgb565(210, 210, 210);

// -----------------------------------------------------------------------------
// State
// -----------------------------------------------------------------------------

bool visible = false;
bool initialized = false;
bool running = false;
bool focusPhase = true;

uint8_t completedFocusSessions = 0;

uint32_t remainingSeconds = FOCUS_SECONDS;
uint32_t lastTickMs = 0;
uint32_t lastDrawnSeconds = NOT_DRAWN;

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------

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

void formatTime(
  uint32_t totalSeconds,
  char* timeText,
  size_t size
) {
  const uint16_t minutes = totalSeconds / 60;
  const uint8_t seconds = totalSeconds % 60;

  snprintf(
    timeText,
    size,
    "%02u:%02u",
    static_cast<unsigned int>(minutes),
    static_cast<unsigned int>(seconds)
  );
}

// -----------------------------------------------------------------------------
// Phase helpers
// -----------------------------------------------------------------------------

uint32_t phaseDuration() {
  if (focusPhase) {
    return FOCUS_SECONDS;
  }

  if (
    completedFocusSessions > 0 &&
    completedFocusSessions % 4 == 0
  ) {
    return LONG_BREAK_SECONDS;
  }

  return SHORT_BREAK_SECONDS;
}

const char* phaseName() {
  if (focusPhase) {
    return "FOCUS";
  }

  if (
    completedFocusSessions > 0 &&
    completedFocusSessions % 4 == 0
  ) {
    return "LONG BREAK";
  }

  return "BREAK";
}

// -----------------------------------------------------------------------------
// Header / phase
// -----------------------------------------------------------------------------

void drawPhase() {
  // Clear only phase area.
  display.fillRect(
    0,
    18,
    DeckConfig::SCREEN_WIDTH,
    28,
    BG
  );

  centerText(
    phaseName(),
    0,
    18,
    DeckConfig::SCREEN_WIDTH,
    28,
    2,
    TEXT_MUTED
  );
}

// -----------------------------------------------------------------------------
// Timer
// -----------------------------------------------------------------------------

void drawTime() {
  char timeText[10];
  formatTime(
    remainingSeconds,
    timeText,
    sizeof(timeText)
  );

  // Clear only timer area.
  display.fillRect(
    0,
    55,
    DeckConfig::SCREEN_WIDTH,
    72,
    BG
  );

  centerText(
    timeText,
    0,
    55,
    DeckConfig::SCREEN_WIDTH,
    72,
    6,
    TEXT_PRIMARY
  );

  lastDrawnSeconds = remainingSeconds;
}

// -----------------------------------------------------------------------------
// Progress bar
// -----------------------------------------------------------------------------

void drawProgress() {
  constexpr int16_t X = 40;
  constexpr int16_t Y = 137;
  constexpr int16_t WIDTH = 240;
  constexpr int16_t HEIGHT = 4;

  display.fillRect(
    X,
    Y,
    WIDTH,
    HEIGHT,
    BORDER
  );

  const uint32_t duration = phaseDuration();

  const uint32_t elapsed =
    duration > remainingSeconds
      ? duration - remainingSeconds
      : 0;

  const int16_t progressWidth =
    static_cast<int16_t>(
      (static_cast<uint64_t>(elapsed) * WIDTH) /
      duration
    );

  if (progressWidth > 0) {
    display.fillRect(
      X,
      Y,
      progressWidth,
      HEIGHT,
      ACCENT
    );
  }
}

// -----------------------------------------------------------------------------
// Session indicator
// -----------------------------------------------------------------------------

void drawSession() {
  display.fillRect(
    0,
    150,
    DeckConfig::SCREEN_WIDTH,
    24,
    BG
  );

  char text[12];

  if (focusPhase) {
    const uint8_t round =
      completedFocusSessions % 4 + 1;

    snprintf(
      text,
      sizeof(text),
      "%u / 4",
      static_cast<unsigned int>(round)
    );
  } else {
    snprintf(
      text,
      sizeof(text),
      "BREAK"
    );
  }

  centerText(
    text,
    0,
    150,
    DeckConfig::SCREEN_WIDTH,
    24,
    1,
    TEXT_MUTED
  );
}

// -----------------------------------------------------------------------------
// Controls
// -----------------------------------------------------------------------------

void drawControl(
  uint8_t index,
  const char* label,
  bool highlighted = false
) {
  constexpr int16_t Y = 190;
  constexpr int16_t WIDTH = 72;
  constexpr int16_t HEIGHT = 38;
  constexpr int16_t GAP = 6;
  constexpr int16_t START_X = 7;

  const int16_t x =
    START_X +
    index * (WIDTH + GAP);

  display.fillRoundRect(
    x,
    Y,
    WIDTH,
    HEIGHT,
    5,
    highlighted ? TEXT_PRIMARY : BUTTON_BG
  );

  display.drawRoundRect(
    x,
    Y,
    WIDTH,
    HEIGHT,
    5,
    highlighted ? TEXT_PRIMARY : BORDER
  );

  centerText(
    label,
    x,
    Y,
    WIDTH,
    HEIGHT,
    1,
    highlighted ? BG : TEXT_PRIMARY
  );
}

void drawControls() {
  // Clear control region first.
  display.fillRect(
    0,
    184,
    DeckConfig::SCREEN_WIDTH,
    56,
    BG
  );

  drawControl(
    0,
    "EXIT"
  );

  drawControl(
    1,
    running ? "PAUSE" : "START",
    true
  );

  drawControl(
    2,
    "RESET"
  );

  drawControl(
    3,
    "SKIP"
  );
}

// -----------------------------------------------------------------------------
// Full screen
// -----------------------------------------------------------------------------

void drawScreen() {
  display.fillScreen(BG);

  drawPhase();
  drawTime();
  drawProgress();
  drawSession();
  drawControls();
}

// -----------------------------------------------------------------------------
// Phase handling
// -----------------------------------------------------------------------------

void advancePhase(bool completed) {
  if (focusPhase) {
    if (completed) {
      completedFocusSessions++;
    }

    focusPhase = false;
  } else {
    focusPhase = true;
  }

  remainingSeconds = phaseDuration();
  lastDrawnSeconds = NOT_DRAWN;
}

void redrawTimerState() {
  if (!visible) {
    return;
  }

  drawPhase();
  drawTime();
  drawProgress();
  drawSession();
  drawControls();
}

}  // namespace

// =============================================================================
// Public API
// =============================================================================

namespace PomodoroApp {

void open() {
  if (!initialized) {
    initialized = true;
    remainingSeconds = FOCUS_SECONDS;
  }

  visible = true;
  drawScreen();
}

void close() {
  visible = false;
}

bool isOpen() {
  return visible;
}

void redraw() {
  if (visible) {
    drawScreen();
  }
}

bool isRunning() {
  return running;
}

uint32_t secondsRemaining() {
  return remainingSeconds;
}

uint32_t phaseDurationSeconds() {
  return phaseDuration();
}

const char* phaseLabel() {
  return phaseName();
}

void toggleRunning() {
  running = !running;
  lastTickMs = millis();
  if (visible) {
    drawControls();
  }
}

void resetCurrentPhase() {
  running = false;
  remainingSeconds = phaseDuration();
  lastTickMs = millis();
  lastDrawnSeconds = NOT_DRAWN;
  redrawTimerState();
}

void skipPhase() {
  advancePhase(false);
  lastTickMs = millis();
  redrawTimerState();
}

bool handleTouch(
  int16_t touchX,
  int16_t touchY
) {
  if (!visible || touchY < 180) {
    return false;
  }

  // Four equal horizontal touch zones.
  const uint8_t control = touchX / 80;

  switch (control) {
    case 0:
      visible = false;
      return true;

    case 1:
      toggleRunning();
      return false;

    case 2:
      resetCurrentPhase();
      return false;

    case 3:
      skipPhase();
      return false;
  }

  return false;
}

void update() {
  if (!running) {
    return;
  }

  const uint32_t now = millis();
  const uint32_t elapsedMs = now - lastTickMs;

  if (elapsedMs < 1000) {
    return;
  }

  uint32_t elapsedSeconds =
    elapsedMs / 1000;

  lastTickMs +=
    elapsedSeconds * 1000;

  bool phaseChanged = false;

  while (
    remainingSeconds > 0 &&
    elapsedSeconds >= remainingSeconds
  ) {
    elapsedSeconds -= remainingSeconds;

    advancePhase(true);

    phaseChanged = true;
  }

  if (elapsedSeconds < remainingSeconds) {
    remainingSeconds -= elapsedSeconds;
  }

  if (!visible) {
    return;
  }

  if (phaseChanged) {
    redrawTimerState();
    return;
  }

  if (remainingSeconds != lastDrawnSeconds) {
    drawTime();
    drawProgress();
  }
}

}  // namespace PomodoroApp
