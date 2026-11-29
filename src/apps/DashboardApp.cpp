#include "DashboardApp.h"
#include "USVSBPage.h"

#include <Adafruit_ILI9341.h>
#include <USBHIDConsumerControl.h>

#include <cmath>
#include <cstring>

#include "../config/DeckConfig.h"
#include "../core/Hardware.h"
#include "../services/LiveData.h"
#include "../ui/FontScale.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(
    ((r & 0xF8) << 8) |
    ((g & 0xFC) << 3) |
    (b >> 3)
  );
}

constexpr uint16_t BG = rgb565(11, 12, 16);
constexpr uint16_t SYSTEM_BG = rgb565(10, 18, 28);
constexpr uint16_t VOLUME_BG = rgb565(20, 14, 31);
constexpr uint16_t WEATHER_BG = rgb565(12, 31, 48);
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
constexpr uint16_t CLOCK_LCD = rgb565(172, 184, 137);
constexpr uint16_t CLOCK_LCD_DARK = rgb565(42, 51, 37);
constexpr uint16_t CLOCK_LCD_GHOST = rgb565(164, 176, 131);
constexpr char DEGREE_SYMBOL = static_cast<char>(247);

constexpr int16_t CONTROL_Y = 187;
constexpr int16_t CONTROL_HEIGHT = 46;

constexpr int16_t SYSTEM_CARD_Y = 7;
constexpr int16_t SYSTEM_GRAPH_PANEL_Y = 73;
constexpr int16_t SYSTEM_GRAPH_TOP = 82;
constexpr int16_t SYSTEM_GRAPH_BOTTOM = 207;

constexpr uint32_t GAUGE_FRAME_MS = 45;
constexpr uint32_t WEATHER_FRAME_MS = 80;
constexpr uint8_t HISTORY_SIZE = 50;

constexpr int16_t WEATHER_CANVAS_X = 113;
constexpr int16_t WEATHER_CANVAS_Y = 0;
constexpr int16_t WEATHER_CANVAS_WIDTH = 199;
constexpr int16_t WEATHER_CANVAS_HEIGHT = 164;

class FixedCanvas16 : public GFXcanvas16 {
 public:
  FixedCanvas16(uint16_t width, uint16_t height, uint16_t* storage)
    : GFXcanvas16(width, height, false) {
    buffer = storage;
  }
};

uint16_t weatherPixels[WEATHER_CANVAS_WIDTH * WEATHER_CANVAS_HEIGHT];
FixedCanvas16 weatherCanvas(
  WEATHER_CANVAS_WIDTH,
  WEATHER_CANVAS_HEIGHT,
  weatherPixels
);

enum class WidgetPage : uint8_t {
  CLOCK,
  SYSTEM,
  VOLUME,
  WEATHER,
  USVSB,
  COUNT
};

bool visible = false;
WidgetPage currentPage = WidgetPage::CLOCK;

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
bool volumeGaugeDirty = true;

uint32_t lastWeatherVersion = 0;
LiveData::Snapshot weatherState = {};
bool weatherNeedsStaticDraw = true;
uint16_t weatherFrame = 0;

bool clockNeedsStaticDraw = true;
bool lastClockValid = false;
uint8_t lastClockHour = 255;
uint8_t lastClockMinute = 255;
uint8_t lastClockSecond = 255;
bool lastClockDateValid = false;
uint32_t lastClockDateVersion = 0;
bool lastClockBatteryValid = false;
uint32_t lastClockBatteryVersion = 0;
bool lastClockWeatherValid = false;
uint32_t lastClockWeatherVersion = 0;

uint32_t lastGaugeFrameMs = 0;
uint32_t lastWeatherFrameMs = 0;
uint32_t lastGraphPulseMs = 0;
bool graphPulseLarge = false;

uint16_t pageBackground(WidgetPage page) {
  switch (page) {
    case WidgetPage::CLOCK: return BG;
    case WidgetPage::SYSTEM: return SYSTEM_BG;
    case WidgetPage::VOLUME: return VOLUME_BG;
    case WidgetPage::WEATHER: return WEATHER_BG;
    case WidgetPage::USVSB: return BG;
    case WidgetPage::COUNT: break;
  }
  return BG;
}

void centerTextOn(
  Adafruit_GFX& surface,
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

  FontScale::setTextSize(surface, textSize);
  surface.setTextColor(color);
  surface.setTextWrap(false);
  surface.getTextBounds(
    text,
    0,
    0,
    &boundsX,
    &boundsY,
    &textWidth,
    &textHeight
  );
  surface.setCursor(
    x + (width - static_cast<int16_t>(textWidth)) / 2,
    y + (height - static_cast<int16_t>(textHeight)) / 2
  );
  surface.print(text);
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
  centerTextOn(
    display,
    text,
    x,
    y,
    width,
    height,
    textSize,
    color
  );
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

void drawPageShell() {
  display.fillRect(
    0,
    0,
    DeckConfig::SCREEN_WIDTH,
    DeckConfig::SCREEN_HEIGHT,
    pageBackground(currentPage)
  );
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

constexpr uint8_t DIGIT_SEGMENTS[] = {
  0b00111111,  // 0: A B C D E F
  0b00000110,  // 1: B C
  0b01011011,  // 2: A B D E G
  0b01001111,  // 3: A B C D G
  0b01100110,  // 4: B C F G
  0b01101101,  // 5: A C D F G
  0b01111101,  // 6: A C D E F G
  0b00000111,  // 7: A B C
  0b01111111,  // 8: A B C D E F G
  0b01101111   // 9: A B C D F G
};

constexpr const char* WEEKDAY_LABELS[] = {
  "",
  "SUN",
  "MON",
  "TUE",
  "WED",
  "THU",
  "FRI",
  "SAT"
};

constexpr const char* MONTH_LABELS[] = {
  "",
  "JAN",
  "FEB",
  "MAR",
  "APR",
  "MAY",
  "JUN",
  "JUL",
  "AUG",
  "SEP",
  "OCT",
  "NOV",
  "DEC"
};

constexpr int16_t CLOCK_TIME_Y = 64;
constexpr int16_t CLOCK_DIGIT_WIDTH = 52;
constexpr int16_t CLOCK_DIGIT_HEIGHT = 118;
constexpr int16_t CLOCK_DIGIT_THICKNESS = 10;
constexpr int16_t CLOCK_SECONDS_Y = 121;
constexpr int16_t CLOCK_SECONDS_WIDTH = 31;
constexpr int16_t CLOCK_SECONDS_HEIGHT = 60;
constexpr int16_t CLOCK_SECONDS_THICKNESS = 6;

void drawSegment(
  int16_t x,
  int16_t y,
  int16_t width,
  int16_t height,
  int16_t thickness,
  uint8_t segment,
  uint16_t color
) {
  const int16_t verticalHeight = (height - 3 * thickness) / 2;
  switch (segment) {
    case 0:
      display.fillRect(x + thickness, y, width - 2 * thickness, thickness, color);
      break;
    case 1:
      display.fillRect(x + width - thickness, y + thickness, thickness, verticalHeight, color);
      break;
    case 2:
      display.fillRect(
        x + width - thickness,
        y + 2 * thickness + verticalHeight,
        thickness,
        verticalHeight,
        color
      );
      break;
    case 3:
      display.fillRect(
        x + thickness,
        y + height - thickness,
        width - 2 * thickness,
        thickness,
        color
      );
      break;
    case 4:
      display.fillRect(x, y + 2 * thickness + verticalHeight, thickness, verticalHeight, color);
      break;
    case 5:
      display.fillRect(x, y + thickness, thickness, verticalHeight, color);
      break;
    case 6:
      display.fillRect(
        x + thickness,
        y + thickness + verticalHeight,
        width - 2 * thickness,
        thickness,
        color
      );
      break;
  }
}

void drawSevenSegmentDigit(
  int16_t x,
  int16_t y,
  int16_t width,
  int16_t height,
  int16_t thickness,
  int8_t digit
) {
  const uint8_t active = digit >= 0 && digit <= 9
    ? DIGIT_SEGMENTS[digit]
    : 0;
  for (uint8_t segment = 0; segment < 7; segment++) {
    drawSegment(
      x,
      y,
      width,
      height,
      thickness,
      segment,
      active & (1U << segment) ? CLOCK_LCD_DARK : CLOCK_LCD_GHOST
    );
  }
}

void drawCasioClockStatic() {
  display.fillScreen(CLOCK_LCD);
}

void drawClockStatus(const LiveData::Snapshot& state) {
  display.fillRect(0, 0, DeckConfig::SCREEN_WIDTH, 28, CLOCK_LCD);
  display.setTextWrap(false);
  display.setTextColor(CLOCK_LCD_DARK);
  FontScale::setTextSize(display, 2);
  if (state.dateValid) {
    char date[16];
    snprintf(
      date,
      sizeof(date),
      "%s %s %02u",
      WEEKDAY_LABELS[state.weekday],
      MONTH_LABELS[state.month],
      static_cast<unsigned int>(state.day)
    );
    display.setCursor(7, 6);
    display.print(date);
  }

  display.fillRect(0, 197, DeckConfig::SCREEN_WIDTH, 43, CLOCK_LCD);
  display.setTextWrap(false);
  display.setTextColor(CLOCK_LCD_DARK);
  char temperature[12];
  if (state.weatherValid) {
    const int16_t rounded = state.temperatureTenths >= 0
      ? (state.temperatureTenths + 5) / 10
      : (state.temperatureTenths - 5) / 10;
    snprintf(
      temperature,
      sizeof(temperature),
      "%d%c%c",
      static_cast<int>(rounded),
      DEGREE_SYMBOL,
      state.temperatureUnit
    );
  } else {
    snprintf(temperature, sizeof(temperature), "--");
  }
  FontScale::setTextSize(display, 2);
  display.setCursor(8, 213);
  display.print(temperature);

  char battery[12];
  if (state.batteryValid) {
    snprintf(
      battery,
      sizeof(battery),
      "%u%%",
      static_cast<unsigned int>(state.batteryPercent)
    );
  } else {
    snprintf(battery, sizeof(battery), "--");
  }
  int16_t boundsX;
  int16_t boundsY;
  uint16_t textWidth;
  uint16_t textHeight;
  display.getTextBounds(
    battery,
    0,
    0,
    &boundsX,
    &boundsY,
    &textWidth,
    &textHeight
  );
  display.setCursor(312 - static_cast<int16_t>(textWidth), 213);
  display.print(battery);
}

uint8_t clockDisplayHour(uint8_t hour) {
  uint8_t displayHour = hour % 12;
  if (displayHour == 0) {
    displayHour = 12;
  }
  return displayHour;
}

void drawClockColon(uint8_t second) {
  const uint16_t colonColor = second % 2 == 0
    ? CLOCK_LCD_DARK
    : CLOCK_LCD_GHOST;
  display.fillRect(115, 91, 10, 10, colonColor);
  display.fillRect(115, 145, 10, 10, colonColor);
}

void drawClockHour(uint8_t hour, bool force) {
  const uint8_t current = clockDisplayHour(hour);
  const uint8_t previous = lastClockHour <= 23
    ? clockDisplayHour(lastClockHour)
    : 0;
  const int8_t currentTens = current >= 10 ? current / 10 : -1;
  const int8_t previousTens = previous >= 10 ? previous / 10 : -1;

  if (force || currentTens != previousTens) {
    drawSevenSegmentDigit(
      2,
      CLOCK_TIME_Y,
      CLOCK_DIGIT_WIDTH,
      CLOCK_DIGIT_HEIGHT,
      CLOCK_DIGIT_THICKNESS,
      currentTens
    );
  }
  if (force || current % 10 != previous % 10) {
    drawSevenSegmentDigit(
      58,
      CLOCK_TIME_Y,
      CLOCK_DIGIT_WIDTH,
      CLOCK_DIGIT_HEIGHT,
      CLOCK_DIGIT_THICKNESS,
      current % 10
    );
  }

  const bool periodChanged =
    lastClockHour > 23 ||
    (hour < 12) != (lastClockHour < 12);
  if (force || periodChanged) {
    display.fillRect(246, 78, 30, 14, CLOCK_LCD);
    display.setTextColor(CLOCK_LCD_DARK);
    FontScale::setTextSize(display, 1);
    display.setCursor(248, 82);
    display.print(hour < 12 ? "AM" : "PM");
  }
}

void drawClockMinute(uint8_t minute, bool force) {
  if (
    force ||
    lastClockMinute > 59 ||
    minute / 10 != lastClockMinute / 10
  ) {
    drawSevenSegmentDigit(
      131,
      CLOCK_TIME_Y,
      CLOCK_DIGIT_WIDTH,
      CLOCK_DIGIT_HEIGHT,
      CLOCK_DIGIT_THICKNESS,
      minute / 10
    );
  }
  if (
    force ||
    lastClockMinute > 59 ||
    minute % 10 != lastClockMinute % 10
  ) {
    drawSevenSegmentDigit(
      187,
      CLOCK_TIME_Y,
      CLOCK_DIGIT_WIDTH,
      CLOCK_DIGIT_HEIGHT,
      CLOCK_DIGIT_THICKNESS,
      minute % 10
    );
  }
}

void drawClockSeconds(uint8_t second, bool force) {
  if (
    force ||
    lastClockSecond > 59 ||
    second / 10 != lastClockSecond / 10
  ) {
    drawSevenSegmentDigit(
      247,
      CLOCK_SECONDS_Y,
      CLOCK_SECONDS_WIDTH,
      CLOCK_SECONDS_HEIGHT,
      CLOCK_SECONDS_THICKNESS,
      second / 10
    );
  }
  if (
    force ||
    lastClockSecond > 59 ||
    second % 10 != lastClockSecond % 10
  ) {
    drawSevenSegmentDigit(
      285,
      CLOCK_SECONDS_Y,
      CLOCK_SECONDS_WIDTH,
      CLOCK_SECONDS_HEIGHT,
      CLOCK_SECONDS_THICKNESS,
      second % 10
    );
  }
}

void drawCasioTime(const LiveData::Snapshot& state) {
  display.fillRect(0, 49, DeckConfig::SCREEN_WIDTH, 148, CLOCK_LCD);
  if (!state.clockValid) {
    centerText(
      "WAITING FOR MAC",
      0,
      66,
      DeckConfig::SCREEN_WIDTH,
      116,
      2,
      CLOCK_LCD_DARK
    );
    return;
  }

  drawClockHour(state.hour, true);
  drawClockMinute(state.minute, true);
  drawClockSeconds(state.second, true);
  drawClockColon(state.second);
}

void updateCasioTime(const LiveData::Snapshot& state) {
  drawClockHour(state.hour, false);
  drawClockMinute(state.minute, false);
  drawClockSeconds(state.second, false);
  if (state.second != lastClockSecond) {
    drawClockColon(state.second);
  }
}

void drawClockPage(const LiveData::Snapshot& state) {
  const bool statusChanged =
    state.dateValid != lastClockDateValid ||
    state.dateVersion != lastClockDateVersion ||
    state.batteryValid != lastClockBatteryValid ||
    state.batteryVersion != lastClockBatteryVersion ||
    state.weatherValid != lastClockWeatherValid ||
    state.weatherVersion != lastClockWeatherVersion;

  if (clockNeedsStaticDraw) {
    drawCasioClockStatic();
    drawCasioTime(state);
    drawClockStatus(state);
    clockNeedsStaticDraw = false;
  } else {
    if (state.clockValid != lastClockValid) {
      drawCasioTime(state);
    } else if (
      state.clockValid &&
      (
        state.hour != lastClockHour ||
        state.minute != lastClockMinute ||
        state.second != lastClockSecond
      )
    ) {
      updateCasioTime(state);
    }
    if (statusChanged) {
      drawClockStatus(state);
    }
  }
  lastClockValid = state.clockValid;
  lastClockHour = state.hour;
  lastClockMinute = state.minute;
  lastClockSecond = state.second;
  lastClockDateValid = state.dateValid;
  lastClockDateVersion = state.dateVersion;
  lastClockBatteryValid = state.batteryValid;
  lastClockBatteryVersion = state.batteryVersion;
  lastClockWeatherValid = state.weatherValid;
  lastClockWeatherVersion = state.weatherVersion;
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
  display.fillRoundRect(8, SYSTEM_CARD_Y, 148, 58, 10, PANEL_BG);
  display.fillRoundRect(164, SYSTEM_CARD_Y, 148, 58, 10, PANEL_BG);
  FontScale::setTextSize(display, 1);
  display.setTextColor(TEXT_MUTED);
  display.setCursor(18, SYSTEM_CARD_Y + 10);
  display.print("CPU");
  display.setCursor(174, SYSTEM_CARD_Y + 10);
  display.print("RAM");

  display.fillRoundRect(8, SYSTEM_GRAPH_PANEL_Y, 304, 160, 10, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    const int16_t y = SYSTEM_GRAPH_TOP +
      line * (SYSTEM_GRAPH_BOTTOM - SYSTEM_GRAPH_TOP) / 4;
    display.drawFastHLine(15, y, 290, GRID);
  }
  display.fillCircle(23, 222, 3, BLUE);
  display.setTextColor(TEXT_MUTED);
  display.setCursor(31, 219);
  display.print("CPU");
  display.fillCircle(72, 222, 3, GREEN);
  display.setCursor(80, 219);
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
  display.fillRect(x + 8, SYSTEM_CARD_Y + 21, 132, 31, PANEL_BG);
  if (!valid) {
    centerText("--", x + 8, SYSTEM_CARD_Y + 20, 132, 31, 2, TEXT_MUTED);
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
  centerText(text, x + 8, SYSTEM_CARD_Y + 20, 132, 31, 2, TEXT_PRIMARY);
  display.fillRoundRect(x + 10, SYSTEM_CARD_Y + 52, 128, 5, 2, BORDER);
  const int16_t width = static_cast<int16_t>(
    static_cast<uint32_t>(128) * tenths / 1000U
  );
  if (width > 0) {
    display.fillRect(x + 10, SYSTEM_CARD_Y + 52, width, 5, color);
  }
}

int16_t graphY(uint16_t value) {
  return SYSTEM_GRAPH_BOTTOM - static_cast<int16_t>(
    static_cast<uint32_t>(value) *
    (SYSTEM_GRAPH_BOTTOM - SYSTEM_GRAPH_TOP) / 1000U
  );
}

void drawSystemGraph() {
  display.fillRect(14, SYSTEM_GRAPH_TOP - 3, 292, 132, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    const int16_t y = SYSTEM_GRAPH_TOP +
      line * (SYSTEM_GRAPH_BOTTOM - SYSTEM_GRAPH_TOP) / 4;
    display.drawFastHLine(15, y, 290, GRID);
  }
  if (historyCount < 2) {
    centerText(
      "COLLECTING HISTORY",
      14,
      SYSTEM_GRAPH_TOP,
      292,
      SYSTEM_GRAPH_BOTTOM - SYSTEM_GRAPH_TOP,
      1,
      TEXT_MUTED
    );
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
  display.fillRect(294, SYSTEM_GRAPH_TOP - 3, 14, 132, PANEL_BG);
  for (uint8_t line = 1; line < 4; line++) {
    const int16_t y = SYSTEM_GRAPH_TOP +
      line * (SYSTEM_GRAPH_BOTTOM - SYSTEM_GRAPH_TOP) / 4;
    display.drawFastHLine(294, y, 12, GRID);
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

void drawContinuousArc(
  int16_t centerX,
  int16_t centerY,
  int16_t radius,
  float startAngle,
  float endAngle,
  uint16_t color
) {
  if (endAngle <= startAngle) {
    return;
  }

  int16_t previousX = angleX(centerX, radius, startAngle);
  int16_t previousY = angleY(centerY, radius, startAngle);
  display.fillCircle(previousX, previousY, 2, color);

  constexpr float ARC_STEP_DEGREES = 1.5F;
  for (
    float angle = startAngle + ARC_STEP_DEGREES;
    angle < endAngle;
    angle += ARC_STEP_DEGREES
  ) {
    const int16_t currentX = angleX(centerX, radius, angle);
    const int16_t currentY = angleY(centerY, radius, angle);
    display.drawLine(previousX, previousY, currentX, currentY, color);
    display.fillCircle(currentX, currentY, 2, color);
    previousX = currentX;
    previousY = currentY;
  }

  const int16_t endX = angleX(centerX, radius, endAngle);
  const int16_t endY = angleY(centerY, radius, endAngle);
  display.drawLine(previousX, previousY, endX, endY, color);
  display.fillCircle(endX, endY, 2, color);
}

void drawVolumeGauge() {
  constexpr int16_t centerX = 160;
  constexpr int16_t centerY = 99;
  constexpr int16_t radius = 82;
  constexpr float startAngle = 150.0F;
  constexpr float sweepAngle = 240.0F;

  drawContinuousArc(
    centerX,
    centerY,
    radius,
    startAngle,
    startAngle + sweepAngle,
    BORDER
  );

  if (volumeValid && animatedVolume > 0) {
    const float activeEnd =
      startAngle + sweepAngle * animatedVolume / 100.0F;
    drawContinuousArc(
      centerX,
      centerY,
      radius,
      startAngle,
      activeEnd,
      volumeMuted ? ORANGE : PURPLE
    );
  }

  // Keep the text erase area inside the ring. A wider rectangle intersects
  // the lower sides of the 240-degree arc and leaves its end caps detached.
  constexpr int16_t valueX = 98;
  constexpr int16_t valueY = 62;
  constexpr int16_t valueWidth = 124;
  constexpr int16_t valueHeight = 68;
  display.fillRect(valueX, valueY, valueWidth, valueHeight, VOLUME_BG);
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
    valueX,
    valueY,
    valueWidth,
    valueHeight,
    volumeMuted ? 2 : 4,
    volumeMuted ? ORANGE : TEXT_PRIMARY
  );
}

void drawVolumeStatic() {
  display.fillRect(64, 8, 192, 164, VOLUME_BG);
  drawControl(0, "MUTE", ORANGE, volumeMuted);
  drawControl(1, "VOL -", PURPLE);
  drawControl(2, "VOL +", PURPLE, true);
  centerText("MAC OUTPUT", 100, 148, 120, 20, 1, TEXT_MUTED);
  drawVolumeGauge();
  volumeNeedsStaticDraw = false;
  volumeGaugeDirty = false;
}

void drawVolumePage(uint32_t now) {
  if (volumeNeedsStaticDraw) {
    drawVolumeStatic();
  } else if (volumeGaugeDirty) {
    drawControl(0, "MUTE", ORANGE, volumeMuted);
    drawVolumeGauge();
    volumeGaugeDirty = false;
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

void drawSun(
  Adafruit_GFX& surface,
  int16_t centerX,
  int16_t centerY,
  uint16_t frame
) {
  surface.fillCircle(centerX, centerY, 23, YELLOW);
  const float rotation = frame * 0.7F;
  const int16_t outerRadius = 38 + static_cast<int16_t>(
    lroundf((sinf(frame * 0.12F) + 1.0F) * 1.5F)
  );
  for (uint8_t ray = 0; ray < 8; ray++) {
    const float angle = ray * 45.0F + rotation;
    surface.drawLine(
      angleX(centerX, 31, angle),
      angleY(centerY, 31, angle),
      angleX(centerX, outerRadius, angle),
      angleY(centerY, outerRadius, angle),
      YELLOW
    );
  }
}

void drawCloud(Adafruit_GFX& surface, int16_t centerX, int16_t centerY) {
  surface.fillCircle(centerX - 25, centerY + 4, 17, CLOUD);
  surface.fillCircle(centerX, centerY - 6, 24, CLOUD);
  surface.fillCircle(centerX + 27, centerY + 5, 16, CLOUD);
  surface.fillRoundRect(centerX - 42, centerY, 84, 26, 12, CLOUD);
}

void drawRainDrops(
  Adafruit_GFX& surface,
  int16_t centerX,
  int16_t centerY,
  uint16_t frame,
  bool snow
) {
  for (uint8_t drop = 0; drop < 5; drop++) {
    const int16_t x = centerX - 34 + drop * 17;
    const int16_t offset = (frame * 2 + drop * 7) % 24;
    const int16_t y = centerY + 26 + offset;
    if (snow) {
      surface.fillCircle(x, y, 2, TEXT_PRIMARY);
    } else {
      surface.drawLine(x, y, x - 3, y + 8, RAIN);
      surface.drawLine(x + 1, y, x - 2, y + 8, RAIN);
    }
  }
}

void drawWeatherIcon(const LiveData::Snapshot& state) {
  constexpr int16_t centerX = 215 - WEATHER_CANVAS_X;
  constexpr int16_t centerY = 80 - WEATHER_CANVAS_Y;

  weatherCanvas.fillScreen(WEATHER_BG);
  if (!state.weatherValid) {
    centerTextOn(
      weatherCanvas,
      "NO WEATHER DATA",
      0,
      55,
      WEATHER_CANVAS_WIDTH,
      50,
      1,
      TEXT_MUTED
    );
  } else {
    const uint16_t code = state.weatherCode;
    const int16_t drift = static_cast<int16_t>(
      lroundf(sinf(weatherFrame * 0.10F) * 3.0F)
    );
    const int16_t floatY = static_cast<int16_t>(
      lroundf(sinf(weatherFrame * 0.075F) * 2.0F)
    );
    if (code == 0) {
      drawSun(weatherCanvas, centerX, centerY, weatherFrame);
    } else if (code <= 3) {
      if (code <= 2) {
        drawSun(
          weatherCanvas,
          centerX - 30,
          centerY - 12,
          weatherFrame
        );
      }
      drawCloud(weatherCanvas, centerX + drift, centerY + 7 + floatY);
    } else if (code == 45 || code == 48) {
      drawCloud(weatherCanvas, centerX + drift, centerY - 8 + floatY);
      for (uint8_t line = 0; line < 3; line++) {
        const int16_t offset = (weatherFrame + line * 19) % 35;
        weatherCanvas.drawFastHLine(
          centerX - 60 + offset,
          124 - WEATHER_CANVAS_Y + line * 11,
          70,
          TEXT_MUTED
        );
      }
    } else if (
      (code >= 71 && code <= 77) ||
      code == 85 ||
      code == 86
    ) {
      drawCloud(weatherCanvas, centerX + drift, centerY - 17 + floatY);
      drawRainDrops(
        weatherCanvas,
        centerX,
        centerY - 10,
        weatherFrame,
        true
      );
    } else if (code >= 95) {
      drawCloud(weatherCanvas, centerX + drift, centerY - 17 + floatY);
      if (weatherFrame % 12 < 5) {
        weatherCanvas.fillTriangle(
          centerX - 5,
          centerY + 4,
          centerX + 8,
          centerY + 4,
          centerX - 1,
          centerY + 28,
          YELLOW
        );
        weatherCanvas.fillTriangle(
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
      drawCloud(weatherCanvas, centerX + drift, centerY - 17 + floatY);
      drawRainDrops(
        weatherCanvas,
        centerX,
        centerY - 10,
        weatherFrame,
        false
      );
    }
  }

  display.drawRGBBitmap(
    WEATHER_CANVAS_X,
    WEATHER_CANVAS_Y,
    weatherCanvas.getBuffer(),
    WEATHER_CANVAS_WIDTH,
    WEATHER_CANVAS_HEIGHT
  );
}

void drawWeatherInfo(const LiveData::Snapshot& state) {
  display.fillRoundRect(8, 8, 102, 153, 12, PANEL_BG);
  display.fillRoundRect(8, 169, 304, 63, 10, PANEL_BG);
  if (!state.weatherValid) {
    centerText("--", 8, 31, 102, 70, 4, TEXT_MUTED);
    centerText("CONFIGURE", 8, 119, 102, 24, 1, TEXT_MUTED);
    centerText("WAITING FOR WEATHER", 12, 178, 296, 43, 1, TEXT_MUTED);
    return;
  }

  const int16_t rounded = state.temperatureTenths >= 0
    ? (state.temperatureTenths + 5) / 10
    : (state.temperatureTenths - 5) / 10;
  char temperature[12];
  snprintf(
    temperature,
    sizeof(temperature),
    "%d%c%c",
    static_cast<int>(rounded),
    DEGREE_SYMBOL,
    state.temperatureUnit
  );
  centerText(
    temperature,
    8,
    28,
    102,
    73,
    strlen(temperature) > 5 ? 2 : 3,
    TEXT_PRIMARY
  );
  centerText("CURRENT", 8, 116, 102, 28, 1, TEXT_MUTED);

  centerText(
    state.weatherDescription,
    12,
    174,
    296,
    31,
    2,
    TEXT_PRIMARY
  );
  centerText("UPDATED BY MAC", 12, 207, 296, 18, 1, TEXT_MUTED);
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

void prepareCurrentPage(const LiveData::Snapshot& state) {
  if (currentPage != WidgetPage::USVSB) {
    drawPageShell();
  }
  clockNeedsStaticDraw = currentPage == WidgetPage::CLOCK;
  systemNeedsStaticDraw = currentPage == WidgetPage::SYSTEM;
  volumeNeedsStaticDraw = currentPage == WidgetPage::VOLUME;
  weatherNeedsStaticDraw = currentPage == WidgetPage::WEATHER;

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
    case WidgetPage::USVSB:
      USVSBPage::redraw(state);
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
    const bool appearanceChanged =
      volumeMuted != state.volumeMuted ||
      volumeValid != state.volumeValid;
    targetVolume = state.volumePercent;
    volumeMuted = state.volumeMuted;
    volumeValid = state.volumeValid;
    if (appearanceChanged && currentPage == WidgetPage::VOLUME) {
      volumeGaugeDirty = true;
    }
  } else if (volumeValid != state.volumeValid) {
    volumeValid = state.volumeValid;
    volumeGaugeDirty = currentPage == WidgetPage::VOLUME;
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
  const LiveData::Snapshot state = LiveData::snapshot();
  display.fillScreen(BG);
  prepareCurrentPage(state);
}

void handleTouch(int16_t touchX, int16_t touchY) {
  if (!visible) {
    return;
  }

  if (touchY < CONTROL_Y - 5) {
    return;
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
  }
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
    case WidgetPage::USVSB:
      USVSBPage::update(state);
      break;
    case WidgetPage::COUNT:
      break;
  }
}

}  // namespace DashboardApp
