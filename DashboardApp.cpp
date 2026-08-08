#include "DashboardApp.h"

#include <Adafruit_ILI9341.h>
#include <USBHIDConsumerControl.h>

#include <cmath>
#include <cstring>

#include "DeckConfig.h"
#include "Hardware.h"
#include "LiveData.h"
#include "PomodoroApp.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint16_t BG = rgb565(11, 12, 16);
constexpr uint16_t HEADER_BG = rgb565(22, 24, 30);
constexpr uint16_t SYSTEM_BG = rgb565(10, 18, 28);
constexpr uint16_t VOLUME_BG = rgb565(20, 14, 31);
constexpr uint16_t WEATHER_BG = rgb565(12, 31, 48);
constexpr uint16_t TIMER_BG = rgb565(27, 15, 19);
constexpr uint16_t PANEL_BG = rgb565(27, 30, 37);
constexpr uint16_t TEXT_PRIMARY = rgb565(244, 245, 247);
constexpr uint16_t TEXT_MUTED = rgb565(145, 151, 161);
constexpr uint16_t BORDER = rgb565(60, 67, 78);
constexpr uint16_t GRID = rgb565(32, 49, 65);
constexpr uint16_t BLUE = rgb565(70, 160, 245);
constexpr uint16_t GREEN = rgb565(70, 204, 128);
constexpr uint16_t PURPLE = rgb565(172, 112, 245);
constexpr uint16_t YELLOW = rgb565(250, 198, 72);
constexpr uint16_t ORANGE = rgb565(245, 137, 58);
constexpr uint16_t RED = rgb565(239, 80, 91);
constexpr uint16_t CLOUD = rgb565(219, 228, 237);
constexpr uint16_t RAIN = rgb565(82, 177, 247);

constexpr int16_t HEADER_HEIGHT = 31;
constexpr int16_t CONTENT_BOTTOM = 227;
constexpr int16_t CONTROL_Y = 186;
constexpr int16_t CONTROL_HEIGHT = 38;

constexpr uint32_t GAUGE_FRAME_MS = 45;
constexpr uint32_t WEATHER_FRAME_MS = 140;
constexpr uint8_t HISTORY_SIZE = 50;

enum class WidgetPage : uint8_t {
  CLOCK,
  SYSTEM,
  VOLUME,
  WEATHER,
  TIMER,
  COUNT
};

bool visible = false;
WidgetPage currentPage = WidgetPage::CLOCK;
bool lastConnectionState = false;

uint16_t cpuHistory[HISTORY_SIZE] = {};
uint16_t ramHistory[HISTORY_SIZE] = {};
uint8_t historyCount = 0;
uint32_t lastMetricsVersion = 0;
uint16_t targetCpu = 0;
uint16_t targetRam = 0;
uint16_t animatedCpu = 0;
uint16_t animatedRam = 0;
bool metricsValid = false;
bool systemNeedsStaticDraw = true;
bool systemGraphDirty = true;

uint32_t lastVolumeVersion = 0;
uint8_t targetVolume = 0;
uint8_t animatedVolume = 0;
bool volumeMuted = false;
bool volumeValid = false;
bool volumeNeedsStaticDraw = true;

uint32_t lastWeatherVersion = 0;
LiveData::Snapshot weatherState = {};
bool weatherNeedsStaticDraw = true;
uint8_t weatherFrame = 0;

bool clockNeedsStaticDraw = true;
bool lastClockValid = false;
uint8_t lastClockSecond = 255;

bool timerNeedsStaticDraw = true;
uint32_t lastTimerSeconds = UINT32_MAX;
bool lastTimerRunning = false;

uint32_t lastGaugeFrameMs = 0;
uint32_t lastWeatherFrameMs = 0;
uint32_t lastGraphPulseMs = 0;
bool graphPulseLarge = false;

const char* pageTitle(WidgetPage page) {
  switch (page) {
    case WidgetPage::CLOCK: return "CLOCK";
    case WidgetPage::SYSTEM: return "SYSTEM";
    case WidgetPage::VOLUME: return "VOLUME";
    case WidgetPage::WEATHER: return "WEATHER";
    case WidgetPage::TIMER: return "TIMER";
    case WidgetPage::COUNT: break;
  }
  return "";
}

uint16_t pageBackground(WidgetPage page) {
  switch (page) {
    case WidgetPage::CLOCK: return BG;
    case WidgetPage::SYSTEM: return SYSTEM_BG;
    case WidgetPage::VOLUME: return VOLUME_BG;
    case WidgetPage::WEATHER: return WEATHER_BG;
    case WidgetPage::TIMER: return TIMER_BG;
    case WidgetPage::COUNT: break;
  }
  return BG;
}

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

  display.setTextSize(textSize);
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

int16_t angleX(int16_t center, int16_t radius, float degrees) {
  return center + static_cast<int16_t>(
    cosf(degrees * PI / 180.0F) * radius
  );
}

int16_t angleY(int16_t center, int16_t radius, float degrees) {
  return center + static_cast<int16_t>(
    sinf(degrees * PI / 180.0F) * radius
  );
}

void drawConnection(bool connected) {
  display.fillCircle(306, 15, 6, HEADER_BG);
  display.fillCircle(306, 15, 4, connected ? GREEN : ORANGE);
  lastConnectionState = connected;
}

void drawPageDots() {
  const uint8_t pageCount = static_cast<uint8_t>(WidgetPage::COUNT);
  constexpr int16_t spacing = 12;
  const int16_t startX =
    (DeckConfig::SCREEN_WIDTH - (pageCount - 1) * spacing) / 2;

  display.fillRect(0, 226, DeckConfig::SCREEN_WIDTH, 14, BG);
  for (uint8_t i = 0; i < pageCount; i++) {
    const bool selected = i == static_cast<uint8_t>(currentPage);
    display.fillCircle(
      startX + i * spacing,
      233,
      selected ? 3 : 2,
      selected ? TEXT_PRIMARY : BORDER
    );
  }
}

void drawHeader(const LiveData::Snapshot& state) {
  display.fillRect(0, 0, DeckConfig::SCREEN_WIDTH, HEADER_HEIGHT, HEADER_BG);
  display.drawFastHLine(0, HEADER_HEIGHT - 1, DeckConfig::SCREEN_WIDTH, BORDER);
  display.fillRoundRect(5, 4, 38, 22, 5, PANEL_BG);
  display.drawRoundRect(5, 4, 38, 22, 5, BORDER);
  centerText("X", 5, 4, 38, 22, 1, TEXT_PRIMARY);
  centerText(pageTitle(currentPage), 48, 0, 224, 29, 1, TEXT_MUTED);
  drawConnection(state.hostConnected);
}

void drawPageShell(const LiveData::Snapshot& state) {
  display.fillRect(
    0,
    HEADER_HEIGHT,
    DeckConfig::SCREEN_WIDTH,
    CONTENT_BOTTOM - HEADER_HEIGHT,
    pageBackground(currentPage)
  );
  drawHeader(state);
  drawPageDots();
}

void drawControl(
  uint8_t index,
  const char* label,
  uint16_t accent,
  bool highlighted = false
) {
  constexpr int16_t width = 98;
  constexpr int16_t gap = 6;
  constexpr int16_t startX = 7;
  const int16_t x = startX + index * (width + gap);

  display.fillRoundRect(
    x,
    CONTROL_Y,
    width,
    CONTROL_HEIGHT,
    7,
    highlighted ? accent : PANEL_BG
  );
  display.drawRoundRect(
    x,
    CONTROL_Y,
    width,
    CONTROL_HEIGHT,
    7,
    highlighted ? accent : BORDER
  );
  centerText(label, x, CONTROL_Y, width, CONTROL_HEIGHT, 1, TEXT_PRIMARY);
}

void drawClockFace(const LiveData::Snapshot& state) {
  constexpr int16_t centerX = 160;
  constexpr int16_t centerY = 101;
  constexpr int16_t radius = 58;

  display.fillRect(96, 37, 128, 128, BG);
  display.fillCircle(centerX, centerY, radius + 3, PANEL_BG);
  display.drawCircle(centerX, centerY, radius + 2, BORDER);
  display.drawCircle(centerX, centerY, radius + 1, BORDER);

  for (uint8_t marker = 0; marker < 12; marker++) {
    const float angle = marker * 30.0F - 90.0F;
    const int16_t x = angleX(centerX, radius - 8, angle);
    const int16_t y = angleY(centerY, radius - 8, angle);
    display.fillCircle(x, y, marker % 3 == 0 ? 2 : 1, TEXT_MUTED);
  }

  if (!state.clockValid) {
    centerText("--:--", 105, 76, 110, 50, 3, TEXT_MUTED);
    return;
  }

  const float hourAngle =
    (state.hour % 12) * 30.0F + state.minute * 0.5F - 90.0F;
  const float minuteAngle = state.minute * 6.0F - 90.0F;
  const float secondAngle = state.second * 6.0F - 90.0F;

  display.drawLine(
    centerX,
    centerY,
    angleX(centerX, 28, hourAngle),
    angleY(centerY, 28, hourAngle),
    TEXT_PRIMARY
  );
  display.drawLine(
    centerX + 1,
    centerY,
    angleX(centerX + 1, 28, hourAngle),
    angleY(centerY, 28, hourAngle),
    TEXT_PRIMARY
  );
  display.drawLine(
    centerX,
    centerY,
    angleX(centerX, 42, minuteAngle),
    angleY(centerY, 42, minuteAngle),
    BLUE
  );
  display.drawLine(
    centerX,
    centerY,
    angleX(centerX, 47, secondAngle),
    angleY(centerY, 47, secondAngle),
    RED
  );
  display.fillCircle(centerX, centerY, 3, TEXT_PRIMARY);
}

void drawDigitalClock(const LiveData::Snapshot& state) {
  display.fillRect(0, 166, DeckConfig::SCREEN_WIDTH, 51, BG);
  if (!state.clockValid) {
    centerText("WAITING FOR MAC", 0, 170, DeckConfig::SCREEN_WIDTH, 35, 1, TEXT_MUTED);
    return;
  }

  uint8_t displayHour = state.hour % 12;
  if (displayHour == 0) {
    displayHour = 12;
  }
  char text[16];
  snprintf(
    text,
    sizeof(text),
    "%u:%02u %s",
    static_cast<unsigned int>(displayHour),
    static_cast<unsigned int>(state.minute),
    state.hour < 12 ? "AM" : "PM"
  );
  centerText(text, 0, 166, DeckConfig::SCREEN_WIDTH, 44, 3, TEXT_PRIMARY);
}

void drawClockPage(const LiveData::Snapshot& state) {
  if (clockNeedsStaticDraw) {
    drawClockFace(state);
    drawDigitalClock(state);
    clockNeedsStaticDraw = false;
  } else if (
    state.clockValid != lastClockValid ||
    state.second != lastClockSecond
  ) {
    drawClockFace(state);
    if (
      state.clockValid != lastClockValid ||
      state.second == 0
    ) {
      drawDigitalClock(state);
    }
  }
  lastClockValid = state.clockValid;
  lastClockSecond = state.second;
}

void appendMetricSample(uint16_t cpu, uint16_t ram) {
  if (historyCount < HISTORY_SIZE) {
    cpuHistory[historyCount] = cpu;
    ramHistory[historyCount] = ram;
    historyCount++;
  } else {
    for (uint8_t i = 1; i < HISTORY_SIZE; i++) {
      cpuHistory[i - 1] = cpuHistory[i];
      ramHistory[i - 1] = ramHistory[i];
    }
    cpuHistory[HISTORY_SIZE - 1] = cpu;
    ramHistory[HISTORY_SIZE - 1] = ram;
  }
  systemGraphDirty = true;
}

void drawSystemStatic() {
  display.fillRoundRect(8, 39, 148, 51, 10, PANEL_BG);
  display.fillRoundRect(164, 39, 148, 51, 10, PANEL_BG);
  display.setTextSize(1);
  display.setTextColor(TEXT_MUTED);
  display.setCursor(18, 49);
  display.print("CPU");
  display.setCursor(174, 49);
  display.print("RAM");

  display.fillRoundRect(8, 98, 304, 119, 10, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    const int16_t y = 108 + line * 23;
    display.drawFastHLine(15, y, 290, GRID);
  }
  display.fillCircle(23, 207, 3, BLUE);
  display.setTextColor(TEXT_MUTED);
  display.setCursor(31, 204);
  display.print("CPU");
  display.fillCircle(72, 207, 3, GREEN);
  display.setCursor(80, 204);
  display.print("RAM");
  systemNeedsStaticDraw = false;
  systemGraphDirty = true;
}

void drawMetricReadout(
  int16_t x,
  uint16_t tenths,
  uint16_t color,
  bool valid
) {
  display.fillRect(x + 8, 59, 132, 25, PANEL_BG);
  if (!valid) {
    centerText("--", x + 8, 56, 132, 29, 2, TEXT_MUTED);
    return;
  }

  char text[10];
  snprintf(
    text,
    sizeof(text),
    "%u.%u%%",
    static_cast<unsigned int>(tenths / 10),
    static_cast<unsigned int>(tenths % 10)
  );
  centerText(text, x + 8, 56, 132, 28, 2, TEXT_PRIMARY);
  display.fillRoundRect(x + 10, 82, 128, 4, 2, BORDER);
  const int16_t width = static_cast<int16_t>(
    static_cast<uint32_t>(128) * tenths / 1000U
  );
  if (width > 0) {
    display.fillRect(x + 10, 82, width, 4, color);
  }
}

int16_t graphY(uint16_t value) {
  return 192 - static_cast<int16_t>(
    static_cast<uint32_t>(value) * 82U / 1000U
  );
}

void drawSystemGraph() {
  display.fillRect(14, 104, 292, 91, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    display.drawFastHLine(15, 108 + line * 23, 290, GRID);
  }
  if (historyCount < 2) {
    centerText("COLLECTING HISTORY", 14, 120, 292, 58, 1, TEXT_MUTED);
    systemGraphDirty = false;
    return;
  }

  constexpr int16_t graphLeft = 15;
  constexpr int16_t graphRight = 304;
  constexpr int16_t step = 6;
  const int16_t startX = graphRight - (historyCount - 1) * step;
  for (uint8_t i = 1; i < historyCount; i++) {
    const int16_t previousX = startX + (i - 1) * step;
    const int16_t currentX = startX + i * step;
    if (currentX < graphLeft) {
      continue;
    }
    display.drawLine(
      previousX < graphLeft ? graphLeft : previousX,
      graphY(cpuHistory[i - 1]),
      currentX,
      graphY(cpuHistory[i]),
      BLUE
    );
    display.drawLine(
      previousX < graphLeft ? graphLeft : previousX,
      graphY(ramHistory[i - 1]),
      currentX,
      graphY(ramHistory[i]),
      GREEN
    );
    display.fillCircle(currentX, graphY(cpuHistory[i]), 1, BLUE);
    display.fillCircle(currentX, graphY(ramHistory[i]), 1, GREEN);
  }
  systemGraphDirty = false;
}

void drawSystemGraphPulse() {
  if (historyCount == 0) {
    return;
  }

  constexpr int16_t right = 304;
  constexpr int16_t previous = 298;
  display.fillRect(294, 104, 14, 91, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    display.drawFastHLine(294, 108 + line * 23, 12, GRID);
  }

  if (historyCount > 1) {
    if (historyCount > 2) {
      display.drawLine(
        previous - 6,
        graphY(cpuHistory[historyCount - 3]),
        previous,
        graphY(cpuHistory[historyCount - 2]),
        BLUE
      );
      display.drawLine(
        previous - 6,
        graphY(ramHistory[historyCount - 3]),
        previous,
        graphY(ramHistory[historyCount - 2]),
        GREEN
      );
    }
    display.drawLine(
      previous,
      graphY(cpuHistory[historyCount - 2]),
      right,
      graphY(cpuHistory[historyCount - 1]),
      BLUE
    );
    display.drawLine(
      previous,
      graphY(ramHistory[historyCount - 2]),
      right,
      graphY(ramHistory[historyCount - 1]),
      GREEN
    );
  }

  const uint8_t radius = graphPulseLarge ? 3 : 2;
  display.fillCircle(right, graphY(cpuHistory[historyCount - 1]), radius, BLUE);
  display.fillCircle(right, graphY(ramHistory[historyCount - 1]), radius, GREEN);
  graphPulseLarge = !graphPulseLarge;
}

uint16_t animateTenths(uint16_t current, uint16_t target) {
  if (current == target) {
    return current;
  }
  const uint16_t distance = current > target ? current - target : target - current;
  uint16_t step = distance / 4;
  if (step < 3) {
    step = 3;
  }
  if (current < target) {
    return current + step > target ? target : current + step;
  }
  return current < target + step ? target : current - step;
}

void drawSystemPage(uint32_t now) {
  if (systemNeedsStaticDraw) {
    drawSystemStatic();
    drawMetricReadout(8, animatedCpu, BLUE, metricsValid);
    drawMetricReadout(164, animatedRam, GREEN, metricsValid);
  }

  if (systemGraphDirty) {
    drawSystemGraph();
  }

  if (now - lastGraphPulseMs >= 180) {
    lastGraphPulseMs = now;
    drawSystemGraphPulse();
  }

  if (now - lastGaugeFrameMs < GAUGE_FRAME_MS) {
    return;
  }
  lastGaugeFrameMs = now;

  const uint16_t nextCpu = animateTenths(animatedCpu, targetCpu);
  const uint16_t nextRam = animateTenths(animatedRam, targetRam);
  if (nextCpu != animatedCpu || nextRam != animatedRam) {
    animatedCpu = nextCpu;
    animatedRam = nextRam;
    drawMetricReadout(8, animatedCpu, BLUE, metricsValid);
    drawMetricReadout(164, animatedRam, GREEN, metricsValid);
  }
}

void drawThickLine(
  int16_t x1,
  int16_t y1,
  int16_t x2,
  int16_t y2,
  uint16_t color
) {
  display.drawLine(x1, y1, x2, y2, color);
  display.drawLine(x1 + 1, y1, x2 + 1, y2, color);
  display.drawLine(x1, y1 + 1, x2, y2 + 1, color);
}

void drawVolumeGauge() {
  constexpr int16_t centerX = 160;
  constexpr int16_t centerY = 112;
  constexpr uint8_t segments = 40;

  display.fillRect(65, 38, 190, 137, VOLUME_BG);
  for (uint8_t segment = 0; segment < segments; segment++) {
    const float startAngle = 150.0F + segment * 240.0F / segments;
    const float endAngle = 150.0F + (segment + 1) * 240.0F / segments;
    const uint16_t threshold = static_cast<uint16_t>(
      (segment + 1) * 100U / segments
    );
    const bool active = volumeValid && animatedVolume >= threshold;
    const uint16_t color = active
      ? (volumeMuted ? ORANGE : PURPLE)
      : BORDER;
    drawThickLine(
      angleX(centerX, 67, startAngle),
      angleY(centerY, 67, startAngle),
      angleX(centerX, 67, endAngle),
      angleY(centerY, 67, endAngle),
      color
    );
  }

  char text[12];
  if (!volumeValid) {
    snprintf(text, sizeof(text), "--");
  } else if (volumeMuted) {
    snprintf(text, sizeof(text), "MUTED");
  } else {
    snprintf(
      text,
      sizeof(text),
      "%u%%",
      static_cast<unsigned int>(animatedVolume)
    );
  }
  centerText(
    text,
    88,
    81,
    144,
    58,
    volumeMuted ? 2 : 4,
    volumeMuted ? ORANGE : TEXT_PRIMARY
  );
  centerText(
    "MAC OUTPUT",
    100,
    139,
    120,
    20,
    1,
    TEXT_MUTED
  );
}

void drawVolumeStatic() {
  drawControl(0, "MUTE", ORANGE, volumeMuted);
  drawControl(1, "VOL -", PURPLE);
  drawControl(2, "VOL +", PURPLE, true);
  drawVolumeGauge();
  volumeNeedsStaticDraw = false;
}

void drawVolumePage(uint32_t now) {
  if (volumeNeedsStaticDraw) {
    drawVolumeStatic();
  }
  if (now - lastGaugeFrameMs < GAUGE_FRAME_MS) {
    return;
  }
  lastGaugeFrameMs = now;

  uint8_t next = animatedVolume;
  if (next < targetVolume) {
    const uint8_t step = (targetVolume - next) / 3 + 1;
    next = next + step > targetVolume ? targetVolume : next + step;
  } else if (next > targetVolume) {
    const uint8_t step = (next - targetVolume) / 3 + 1;
    next = next < targetVolume + step ? targetVolume : next - step;
  }
  if (next != animatedVolume) {
    animatedVolume = next;
    drawVolumeGauge();
  }
}

void drawSun(int16_t centerX, int16_t centerY, uint8_t frame) {
  display.fillCircle(centerX, centerY, 23, YELLOW);
  const float rotation = (frame % 18) * 2.5F;
  for (uint8_t ray = 0; ray < 8; ray++) {
    const float angle = ray * 45.0F + rotation;
    display.drawLine(
      angleX(centerX, 31, angle),
      angleY(centerY, 31, angle),
      angleX(centerX, 40, angle),
      angleY(centerY, 40, angle),
      YELLOW
    );
  }
}

void drawCloud(int16_t centerX, int16_t centerY) {
  display.fillCircle(centerX - 25, centerY + 4, 17, CLOUD);
  display.fillCircle(centerX, centerY - 6, 24, CLOUD);
  display.fillCircle(centerX + 27, centerY + 5, 16, CLOUD);
  display.fillRoundRect(centerX - 42, centerY, 84, 26, 12, CLOUD);
}

void drawRainDrops(int16_t centerX, int16_t centerY, uint8_t frame, bool snow) {
  for (uint8_t drop = 0; drop < 5; drop++) {
    const int16_t x = centerX - 34 + drop * 17;
    const int16_t offset = (frame * 4 + drop * 7) % 24;
    const int16_t y = centerY + 26 + offset;
    if (snow) {
      display.fillCircle(x, y, 2, TEXT_PRIMARY);
    } else {
      display.drawLine(x, y, x - 3, y + 8, RAIN);
      display.drawLine(x + 1, y, x - 2, y + 8, RAIN);
    }
  }
}

void drawWeatherIcon(const LiveData::Snapshot& state) {
  constexpr int16_t iconX = 117;
  constexpr int16_t iconY = 41;
  constexpr int16_t iconWidth = 194;
  constexpr int16_t iconHeight = 121;
  constexpr int16_t centerX = 215;
  constexpr int16_t centerY = 88;

  display.fillRect(iconX, iconY, iconWidth, iconHeight, WEATHER_BG);
  if (!state.weatherValid) {
    centerText("NO WEATHER DATA", iconX, 76, iconWidth, 50, 1, TEXT_MUTED);
    return;
  }

  const uint16_t code = state.weatherCode;
  const int16_t drift =
    static_cast<int16_t>(weatherFrame % 18) - 9;
  if (code == 0) {
    drawSun(centerX, centerY, weatherFrame);
  } else if (code <= 3) {
    if (code <= 2) {
      drawSun(centerX - 30, centerY - 22, weatherFrame);
    }
    drawCloud(centerX + drift / 3, centerY + 7);
  } else if (code == 45 || code == 48) {
    drawCloud(centerX + drift / 3, centerY - 8);
    for (uint8_t line = 0; line < 3; line++) {
      const int16_t offset = (weatherFrame * 3 + line * 19) % 35;
      display.drawFastHLine(centerX - 60 + offset, 124 + line * 11, 70, TEXT_MUTED);
    }
  } else if (
    (code >= 71 && code <= 77) ||
    code == 85 ||
    code == 86
  ) {
    drawCloud(centerX + drift / 3, centerY - 17);
    drawRainDrops(centerX, centerY - 10, weatherFrame, true);
  } else if (code >= 95) {
    drawCloud(centerX + drift / 3, centerY - 17);
    if (weatherFrame % 4 < 2) {
      display.fillTriangle(
        centerX - 5,
        centerY + 4,
        centerX + 8,
        centerY + 4,
        centerX - 1,
        centerY + 28,
        YELLOW
      );
      display.fillTriangle(
        centerX - 1,
        centerY + 20,
        centerX + 10,
        centerY + 20,
        centerX - 7,
        centerY + 45,
        YELLOW
      );
    }
  } else {
    drawCloud(centerX + drift / 3, centerY - 17);
    drawRainDrops(centerX, centerY - 10, weatherFrame, false);
  }
}

void drawWeatherInfo(const LiveData::Snapshot& state) {
  display.fillRoundRect(9, 43, 102, 116, 12, PANEL_BG);
  if (!state.weatherValid) {
    centerText("--", 9, 57, 102, 57, 4, TEXT_MUTED);
    centerText("CONFIGURE", 9, 119, 102, 20, 1, TEXT_MUTED);
    return;
  }

  const int16_t rounded = state.temperatureTenths >= 0
    ? (state.temperatureTenths + 5) / 10
    : (state.temperatureTenths - 5) / 10;
  char temperature[12];
  snprintf(
    temperature,
    sizeof(temperature),
    "%d %c",
    static_cast<int>(rounded),
    state.temperatureUnit
  );
  centerText(
    temperature,
    9,
    54,
    102,
    57,
    strlen(temperature) > 5 ? 2 : 3,
    TEXT_PRIMARY
  );
  centerText("CURRENT", 9, 115, 102, 24, 1, TEXT_MUTED);

  display.fillRect(8, 166, 304, 49, WEATHER_BG);
  centerText(
    state.weatherDescription,
    12,
    166,
    296,
    29,
    2,
    TEXT_PRIMARY
  );
  centerText("UPDATED BY MAC", 12, 195, 296, 17, 1, TEXT_MUTED);
}

void drawWeatherPage(const LiveData::Snapshot& state, uint32_t now) {
  if (weatherNeedsStaticDraw) {
    drawWeatherInfo(state);
    drawWeatherIcon(state);
    weatherNeedsStaticDraw = false;
    lastWeatherFrameMs = now;
    return;
  }
  if (now - lastWeatherFrameMs >= WEATHER_FRAME_MS) {
    lastWeatherFrameMs = now;
    weatherFrame++;
    drawWeatherIcon(state);
  }
}

void drawTimerRing() {
  constexpr int16_t centerX = 160;
  constexpr int16_t centerY = 105;
  constexpr int16_t radius = 58;
  constexpr uint8_t segments = 60;

  display.fillRect(94, 38, 132, 134, TIMER_BG);
  const uint32_t duration = PomodoroApp::phaseDurationSeconds();
  const uint32_t remaining = PomodoroApp::secondsRemaining();
  const uint32_t elapsed = duration > remaining ? duration - remaining : 0;
  const uint8_t activeSegments = duration > 0
    ? static_cast<uint8_t>(elapsed * segments / duration)
    : 0;

  for (uint8_t segment = 0; segment < segments; segment++) {
    const float angle = segment * 360.0F / segments - 90.0F;
    const uint16_t color = segment < activeSegments ? RED : BORDER;
    display.drawLine(
      angleX(centerX, radius - 4, angle),
      angleY(centerY, radius - 4, angle),
      angleX(centerX, radius + 1, angle),
      angleY(centerY, radius + 1, angle),
      color
    );
  }

  char timeText[10];
  const uint8_t minutes = static_cast<uint8_t>((remaining / 60UL) % 100UL);
  const uint8_t seconds = remaining % 60UL;
  snprintf(
    timeText,
    sizeof(timeText),
    "%02u:%02u",
    static_cast<unsigned int>(minutes),
    static_cast<unsigned int>(seconds)
  );
  centerText(timeText, 101, 77, 118, 54, 4, TEXT_PRIMARY);
  centerText(
    PomodoroApp::phaseLabel(),
    110,
    132,
    100,
    20,
    1,
    TEXT_MUTED
  );
  display.fillCircle(
    160,
    160,
    3,
    PomodoroApp::isRunning() ? GREEN : ORANGE
  );
}

void drawTimerStatic() {
  drawControl(
    0,
    PomodoroApp::isRunning() ? "PAUSE" : "START",
    GREEN,
    true
  );
  drawControl(1, "RESET", RED);
  drawControl(2, "SKIP", RED);
  drawTimerRing();
  timerNeedsStaticDraw = false;
  lastTimerSeconds = PomodoroApp::secondsRemaining();
  lastTimerRunning = PomodoroApp::isRunning();
}

void drawTimerPage() {
  if (timerNeedsStaticDraw) {
    drawTimerStatic();
    return;
  }
  if (
    lastTimerSeconds != PomodoroApp::secondsRemaining() ||
    lastTimerRunning != PomodoroApp::isRunning()
  ) {
    drawTimerRing();
    display.fillRect(5, CONTROL_Y, 102, CONTROL_HEIGHT, TIMER_BG);
    drawControl(
      0,
      PomodoroApp::isRunning() ? "PAUSE" : "START",
      GREEN,
      true
    );
    lastTimerSeconds = PomodoroApp::secondsRemaining();
    lastTimerRunning = PomodoroApp::isRunning();
  }
}

void prepareCurrentPage(const LiveData::Snapshot& state) {
  drawPageShell(state);
  clockNeedsStaticDraw = currentPage == WidgetPage::CLOCK;
  systemNeedsStaticDraw = currentPage == WidgetPage::SYSTEM;
  volumeNeedsStaticDraw = currentPage == WidgetPage::VOLUME;
  weatherNeedsStaticDraw = currentPage == WidgetPage::WEATHER;
  timerNeedsStaticDraw = currentPage == WidgetPage::TIMER;

  const uint32_t now = millis();
  switch (currentPage) {
    case WidgetPage::CLOCK:
      drawClockPage(state);
      break;
    case WidgetPage::SYSTEM:
      drawSystemPage(now);
      break;
    case WidgetPage::VOLUME:
      drawVolumePage(now);
      break;
    case WidgetPage::WEATHER:
      drawWeatherPage(state, now);
      break;
    case WidgetPage::TIMER:
      drawTimerPage();
      break;
    case WidgetPage::COUNT:
      break;
  }
}

void sendConsumerControl(uint16_t control) {
  ConsumerControl.press(control);
  delay(25);
  ConsumerControl.release();
}

void processIncomingState(const LiveData::Snapshot& state) {
  if (state.metricsVersion != lastMetricsVersion) {
    lastMetricsVersion = state.metricsVersion;
    metricsValid = state.metricsValid;
    targetCpu = state.cpuTenths;
    targetRam = state.ramTenths;
    if (state.metricsValid) {
      appendMetricSample(state.cpuTenths, state.ramTenths);
    }
  } else if (metricsValid != state.metricsValid) {
    metricsValid = state.metricsValid;
    systemNeedsStaticDraw = currentPage == WidgetPage::SYSTEM;
  }

  if (state.volumeVersion != lastVolumeVersion) {
    lastVolumeVersion = state.volumeVersion;
    targetVolume = state.volumePercent;
    volumeMuted = state.volumeMuted;
    volumeValid = state.volumeValid;
    if (currentPage == WidgetPage::VOLUME) {
      volumeNeedsStaticDraw = true;
    }
  } else if (volumeValid != state.volumeValid) {
    volumeValid = state.volumeValid;
    volumeNeedsStaticDraw = currentPage == WidgetPage::VOLUME;
  }

  if (
    state.weatherVersion != lastWeatherVersion ||
    weatherState.weatherValid != state.weatherValid
  ) {
    lastWeatherVersion = state.weatherVersion;
    weatherState = state;
    weatherNeedsStaticDraw = currentPage == WidgetPage::WEATHER;
  }
}

}  // namespace

namespace DashboardApp {

void open() {
  visible = true;
  currentPage = WidgetPage::CLOCK;
  const LiveData::Snapshot state = LiveData::snapshot();
  processIncomingState(state);
  display.fillScreen(BG);
  prepareCurrentPage(state);
}

bool isOpen() {
  return visible;
}

bool handleTouch(int16_t touchX, int16_t touchY) {
  if (!visible) {
    return false;
  }

  if (touchY < HEADER_HEIGHT + 4 && touchX < 55) {
    visible = false;
    return true;
  }

  if (touchY < CONTROL_Y - 5) {
    return false;
  }

  const uint8_t control = touchX / 107;
  if (currentPage == WidgetPage::VOLUME) {
    switch (control) {
      case 0:
        sendConsumerControl(CONSUMER_CONTROL_MUTE);
        break;
      case 1:
        sendConsumerControl(CONSUMER_CONTROL_VOLUME_DECREMENT);
        break;
      case 2:
        sendConsumerControl(CONSUMER_CONTROL_VOLUME_INCREMENT);
        break;
    }
  } else if (currentPage == WidgetPage::TIMER) {
    switch (control) {
      case 0:
        PomodoroApp::toggleRunning();
        break;
      case 1:
        PomodoroApp::resetCurrentPhase();
        break;
      case 2:
        PomodoroApp::skipPhase();
        break;
    }
  }
  return false;
}

void nextPage() {
  if (!visible) {
    return;
  }
  uint8_t page = static_cast<uint8_t>(currentPage) + 1;
  if (page >= static_cast<uint8_t>(WidgetPage::COUNT)) {
    page = 0;
  }
  currentPage = static_cast<WidgetPage>(page);
  prepareCurrentPage(LiveData::snapshot());
}

void previousPage() {
  if (!visible) {
    return;
  }
  uint8_t page = static_cast<uint8_t>(currentPage);
  page = page == 0
    ? static_cast<uint8_t>(WidgetPage::COUNT) - 1
    : page - 1;
  currentPage = static_cast<WidgetPage>(page);
  prepareCurrentPage(LiveData::snapshot());
}

void update() {
  if (!visible) {
    return;
  }

  const uint32_t now = millis();
  const LiveData::Snapshot state = LiveData::snapshot();
  processIncomingState(state);
  if (state.hostConnected != lastConnectionState) {
    drawConnection(state.hostConnected);
  }

  switch (currentPage) {
    case WidgetPage::CLOCK:
      drawClockPage(state);
      break;
    case WidgetPage::SYSTEM:
      drawSystemPage(now);
      break;
    case WidgetPage::VOLUME:
      drawVolumePage(now);
      break;
    case WidgetPage::WEATHER:
      drawWeatherPage(weatherState, now);
      break;
    case WidgetPage::TIMER:
      drawTimerPage();
      break;
    case WidgetPage::COUNT:
      break;
  }
}

}  // namespace DashboardApp
