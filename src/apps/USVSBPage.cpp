#include "USVSBPage.h"

#include <Adafruit_ILI9341.h>

#include <cstdio>
#include <cstring>

#include "../core/Hardware.h"
#include "../services/USVSBData.h"

namespace {

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t BG = rgb565(10, 13, 19);
constexpr uint16_t CARD = rgb565(16, 21, 30);
constexpr uint16_t BORDER = rgb565(44, 53, 66);
constexpr uint16_t WHITE = rgb565(241, 245, 251);
constexpr uint16_t MUTED = rgb565(145, 160, 178);
constexpr uint16_t GREEN = rgb565(54, 215, 143);
constexpr uint16_t AMBER = rgb565(250, 192, 77);
constexpr uint16_t RED = rgb565(245, 102, 111);
constexpr uint16_t BLUE = rgb565(90, 174, 252);

class FixedCanvas16 : public GFXcanvas16 {
 public:
  FixedCanvas16(uint16_t width, uint16_t height, uint16_t* pixels)
    : GFXcanvas16(width, height, false) {
    buffer = pixels;
  }
};

constexpr int16_t NEXT_VALUE_X = 20;
constexpr int16_t NEXT_VALUE_Y = 75;
constexpr int16_t NEXT_VALUE_WIDTH = 90;
constexpr int16_t NEXT_VALUE_HEIGHT = 28;
constexpr int16_t FRESHNESS_X = 263;
constexpr int16_t FRESHNESS_Y = 28;
constexpr int16_t FRESHNESS_WIDTH = 48;
constexpr int16_t FRESHNESS_HEIGHT = 8;
constexpr int16_t TIME_X = 264;
constexpr int16_t TIME_Y = 11;
constexpr int16_t TIME_WIDTH = 48;
constexpr int16_t TIME_HEIGHT = 8;

uint16_t nextPixels[NEXT_VALUE_WIDTH * NEXT_VALUE_HEIGHT];
uint16_t freshnessPixels[FRESHNESS_WIDTH * FRESHNESS_HEIGHT];
uint16_t timePixels[TIME_WIDTH * TIME_HEIGHT];
FixedCanvas16 nextCanvas(NEXT_VALUE_WIDTH, NEXT_VALUE_HEIGHT, nextPixels);
FixedCanvas16 freshnessCanvas(FRESHNESS_WIDTH, FRESHNESS_HEIGHT, freshnessPixels);
FixedCanvas16 timeCanvas(TIME_WIDTH, TIME_HEIGHT, timePixels);

uint32_t lastVersion = 0;
uint32_t lastAge = UINT32_MAX;
uint8_t lastHour = 255;
uint8_t lastMinute = 255;
bool lastClockValid = false;
bool lastStale = false;
USVSBData::Snapshot lastStatus = {};
char lastNextValue[12] = "";
char lastFreshness[16] = "";
char lastTime[10] = "";

void textAt(const char* value, int16_t x, int16_t y, uint8_t size, uint16_t color) {
  display.setTextWrap(false);
  display.setTextSize(size);
  display.setTextColor(color);
  display.setCursor(x, y);
  display.print(value);
}

void fitted(const char* value, int16_t x, int16_t y, uint8_t size,
            uint8_t maxChars, uint16_t color) {
  char label[49];
  const size_t length = strlen(value);
  size_t used = length < maxChars ? length : maxChars;
  if (used > sizeof(label) - 1) used = sizeof(label) - 1;
  memcpy(label, value, used);
  if (length > used && used >= 3) {
    label[used - 3] = '.';
    label[used - 2] = '.';
    label[used - 1] = '.';
  }
  label[used] = '\0';
  textAt(label, x, y, size, color);
}

void card(int16_t x, int16_t y, int16_t width, int16_t height) {
  display.fillRoundRect(x, y, width, height, 10, CARD);
  display.drawRoundRect(x, y, width, height, 10, BORDER);
}

const char* stageName(bool consular) { return consular ? "CONSULAR" : "OFC"; }

const char* checkName(USVSBData::CheckState state) {
  switch (state) {
    case USVSBData::CheckState::RUNNING: return "Running";
    case USVSBData::CheckState::PAUSED: return "Paused";
    case USVSBData::CheckState::IDLE: return "Idle";
    case USVSBData::CheckState::OFF: return "Off";
    case USVSBData::CheckState::UNKNOWN: return "Unknown";
  }
  return "Unknown";
}

const char* bookingName(USVSBData::Booking booking) {
  switch (booking) {
    case USVSBData::Booking::SEARCHING: return "Searching";
    case USVSBData::Booking::PENDING: return "Pending";
    case USVSBData::Booking::HOLD: return "Hold active";
    case USVSBData::Booking::BOOKED: return "Booked";
    case USVSBData::Booking::EXPIRED: return "Expired";
    case USVSBData::Booking::REVIEW: return "Review";
    case USVSBData::Booking::UNKNOWN: return "Unknown";
  }
  return "Unknown";
}

const char* bookingDescription(USVSBData::Booking booking) {
  switch (booking) {
    case USVSBData::Booking::SEARCHING: return "Looking for availability";
    case USVSBData::Booking::PENDING: return "Verification pending";
    case USVSBData::Booking::HOLD: return "Time-limited hold";
    case USVSBData::Booking::BOOKED: return "Booking confirmed";
    case USVSBData::Booking::EXPIRED: return "Hold expired";
    case USVSBData::Booking::REVIEW: return "Review required";
    case USVSBData::Booking::UNKNOWN: return "Status unknown";
  }
  return "Status unknown";
}

const char* bookingBadge(USVSBData::Booking booking) {
  switch (booking) {
    case USVSBData::Booking::SEARCHING: return "SEARCH";
    case USVSBData::Booking::PENDING: return "PENDING";
    case USVSBData::Booking::HOLD: return "HOLD";
    case USVSBData::Booking::BOOKED: return "BOOKED";
    case USVSBData::Booking::EXPIRED: return "EXPIRED";
    case USVSBData::Booking::REVIEW: return "REVIEW";
    case USVSBData::Booking::UNKNOWN: return "UNKNOWN";
  }
  return "UNKNOWN";
}

const char* healthName(const USVSBData::Snapshot& status) {
  if (!status.received) return "STATUS UNAVAILABLE";
  if (status.stale) return "STATUS STALE";
  switch (status.attention) {
    case USVSBData::Attention::SIGNED_OUT: return "SIGNED OUT";
    case USVSBData::Attention::RATE_LIMITED: return "RATE LIMITED";
    case USVSBData::Attention::PORTAL_BLOCKED: return "PORTAL BLOCKED";
    case USVSBData::Attention::RECOVERING: return "RECOVERING";
    case USVSBData::Attention::CHECK_FAILED: return "CHECK FAILED";
    case USVSBData::Attention::STATUS_UNAVAILABLE: return "STATUS UNAVAILABLE";
    case USVSBData::Attention::NONE: break;
  }
  return status.checkSlow ? "CHECK SLOW" : "APP OK";
}

void drawFreshness(const USVSBData::Snapshot& status, bool force);

void drawHeaderStatus(const USVSBData::Snapshot& status) {
  const char* health = healthName(status);
  const bool healthy = strcmp(health, "APP OK") == 0;
  const bool warning = status.stale || status.checkSlow ||
    status.attention == USVSBData::Attention::RECOVERING;
  const uint16_t indicator = healthy ? GREEN : warning ? AMBER : RED;
  display.fillCircle(14, 15, 4, indicator);
  display.fillRect(20, 28, 210, 8, BG);
  if (!healthy) {
    textAt(health, 24, 28, 1, indicator);
  }
  display.fillRect(209, 11, 48, 8, BG);
  textAt(!status.received || status.stale ? "AUTO --" :
         status.autoCheck ? "AUTO ON" : "AUTO OFF", 209, 11, 1, MUTED);
}

void drawClockValue(const LiveData::Snapshot& clock, bool force = false) {
  char time[10];
  if (clock.clockValid) {
    const uint8_t hour = clock.hour % 12 == 0 ? 12 : clock.hour % 12;
    snprintf(time, sizeof(time), "%u:%02u%s", hour, clock.minute,
             clock.hour < 12 ? "AM" : "PM");
  } else {
    snprintf(time, sizeof(time), "--:--");
  }
  if (!force && strcmp(time, lastTime) == 0) return;
  timeCanvas.fillScreen(BG);
  timeCanvas.setTextWrap(false);
  timeCanvas.setTextSize(1);
  timeCanvas.setTextColor(MUTED);
  timeCanvas.setCursor(0, 0);
  timeCanvas.print(time);
  display.drawRGBBitmap(TIME_X, TIME_Y, timeCanvas.getBuffer(),
                        TIME_WIDTH, TIME_HEIGHT);
  strcpy(lastTime, time);
}

void drawHeader(const LiveData::Snapshot& clock, const USVSBData::Snapshot& status) {
  display.fillRect(0, 0, 320, 44, BG);
  textAt("USVSB", 24, 11, 1, WHITE);
  drawHeaderStatus(status);
  drawClockValue(clock, true);
  drawFreshness(status, true);
}

void nextLabel(const USVSBData::Snapshot& status, char* label, size_t capacity) {
  const char* value = "--";
  if (status.received && !status.stale) {
    if (!status.autoCheck || status.state == USVSBData::CheckState::OFF) {
      value = "OFF";
    } else if (status.inFlight) {
      value = "NOW";
    } else if (status.rapid) {
      value = "RAPID";
    } else if (status.hasNext) {
      if (status.nextSeconds <= 0) {
        value = "DUE";
      } else if (status.nextSeconds < 100) {
        snprintf(label, capacity, "%lds", static_cast<long>(status.nextSeconds));
        return;
      } else {
        const long minutes = (status.nextSeconds + 59L) / 60L;
        snprintf(label, capacity, "%ldm", minutes);
        return;
      }
    }
  }
  snprintf(label, capacity, "%s", value);
}

void drawNextValue(const USVSBData::Snapshot& status, bool force = false) {
  char value[12];
  nextLabel(status, value, sizeof(value));
  if (!force && strcmp(value, lastNextValue) == 0) return;
  nextCanvas.fillScreen(CARD);
  nextCanvas.setTextWrap(false);
  nextCanvas.setTextSize(strlen(value) > 4 ? 2 : 3);
  nextCanvas.setTextColor(WHITE);
  nextCanvas.setCursor(0, 2);
  nextCanvas.print(value);
  display.drawRGBBitmap(NEXT_VALUE_X, NEXT_VALUE_Y, nextCanvas.getBuffer(),
                        NEXT_VALUE_WIDTH, NEXT_VALUE_HEIGHT);
  strcpy(lastNextValue, value);
}

void drawNext(const USVSBData::Snapshot& status) {
  card(9, 49, 111, 84);
  textAt("NEXT CHECK", 20, 60, 1, MUTED);
  drawNextValue(status, true);
  textAt(status.received && !status.stale ? stageName(status.consular) : "Awaiting",
         20, 109, 1, MUTED);
  if (status.received && !status.stale) {
    textAt(status.rapid ? "rapid" : status.inFlight ? "checking" :
           status.hasNext ? "scheduled" : "no schedule", 20, 121, 1, MUTED);
  }
}

void drawActive(const USVSBData::Snapshot& status) {
  const bool fresh = status.received && !status.stale;
  card(127, 49, 184, 84);
  textAt("ACTIVE CHECK", 138, 60, 1, MUTED);
  display.fillRoundRect(fresh && status.consular ? 246 : 269, 57,
                        fresh && status.consular ? 56 : 33, 14, 7,
                        fresh ? GREEN : BORDER);
  textAt(fresh ? stageName(status.consular) : "--",
         fresh && status.consular ? 250 : 279, 60, 1, BG);
  fitted(status.stale ? "Status stale" : !status.received ? "Status unavailable" :
         status.location[0] ? status.location : "Location unknown",
         138, 78, 2, 14, WHITE);
  const char* kind = !fresh ? "Location unknown" :
    status.locationKind == USVSBData::LocationKind::CURRENT
    ? "Current location" : status.locationKind == USVSBData::LocationKind::NEXT
      ? "Next location" : "Location unknown";
  textAt(kind, 138, 104, 1, MUTED);
  textAt(fresh ? checkName(status.state) : "Unknown", 138, 117, 1, MUTED);
  textAt(!fresh ? "Idle" : status.inFlight ? "Checking now" :
         status.rapid ? "Rapid mode" : "Idle", 239, 117, 1, MUTED);
}

void drawStage(const USVSBData::Snapshot& status) {
  const bool fresh = status.received && !status.stale;
  const USVSBData::Booking bookingState = fresh
    ? status.booking : USVSBData::Booking::UNKNOWN;
  card(9, 140, 302, 91);
  textAt("CURRENT STAGE", 20, 153, 1, MUTED);
  textAt(fresh ? stageName(status.consular) : "--", 108, 153, 1, WHITE);
  const char* booking = bookingName(bookingState);
  display.fillRoundRect(248, 150, 54, 14, 7, BLUE);
  fitted(bookingBadge(bookingState), 253, 153, 1, 8, BG);
  fitted(booking, 20, 177, 2, 17, WHITE);
  fitted(fresh ? bookingDescription(bookingState) : "Waiting for fresh status",
         20, 209, 1, 30, MUTED);
  display.drawFastVLine(232, 174, 45, BORDER);
  textAt(!fresh ? "--" : status.consular ? "OFC" : "NEXT", 253, 181, 1, MUTED);
  const char* milestone = !fresh ? "unknown" : status.consular
    ? status.ofcBooking == USVSBData::Booking::BOOKED ? "booked"
      : status.ofcBooking == USVSBData::Booking::HOLD ? "hold"
      : status.ofcBooking == USVSBData::Booking::PENDING ? "pending"
      : "unknown"
    : "Consular";
  fitted(milestone, 245, 210, 1, 10, WHITE);
}

void drawFreshness(const USVSBData::Snapshot& status, bool force = false) {
  char freshness[16];
  if (!status.received) {
    snprintf(freshness, sizeof(freshness), "--");
  } else if (status.ageSeconds < 2) {
    snprintf(freshness, sizeof(freshness), "now");
  } else if (status.ageSeconds < 60) {
    snprintf(freshness, sizeof(freshness), "%lus ago",
             static_cast<unsigned long>(status.ageSeconds));
  } else if (status.ageSeconds < 3600) {
    snprintf(freshness, sizeof(freshness), "%lum ago",
             static_cast<unsigned long>(status.ageSeconds / 60));
  } else if (status.ageSeconds < 86400) {
    snprintf(freshness, sizeof(freshness), "%luh ago",
             static_cast<unsigned long>(status.ageSeconds / 3600));
  } else {
    snprintf(freshness, sizeof(freshness), "%lud ago",
             static_cast<unsigned long>(status.ageSeconds / 86400));
  }
  if (!force && strcmp(freshness, lastFreshness) == 0) return;
  freshnessCanvas.fillScreen(BG);
  freshnessCanvas.setTextWrap(false);
  freshnessCanvas.setTextSize(1);
  freshnessCanvas.setTextColor(MUTED);
  freshnessCanvas.setCursor(0, 0);
  freshnessCanvas.print(freshness);
  display.drawRGBBitmap(FRESHNESS_X, FRESHNESS_Y, freshnessCanvas.getBuffer(),
                        FRESHNESS_WIDTH, FRESHNESS_HEIGHT);
  strcpy(lastFreshness, freshness);
}

}  // namespace

namespace USVSBPage {

void redraw(const LiveData::Snapshot& clock) {
  const USVSBData::Snapshot status = USVSBData::snapshot();
  display.fillScreen(BG);
  drawHeader(clock, status);
  drawNext(status);
  drawActive(status);
  drawStage(status);
  lastStatus = status;
  lastVersion = status.version;
  lastAge = status.ageSeconds;
  lastHour = clock.hour;
  lastMinute = clock.minute;
  lastClockValid = clock.clockValid;
  lastStale = status.stale;
}

void update(const LiveData::Snapshot& clock) {
  const USVSBData::Snapshot status = USVSBData::snapshot();
  if (status.version != lastVersion || status.stale != lastStale) {
    const bool freshnessChanged =
      status.received != lastStatus.received || status.stale != lastStatus.stale;
    if (
      freshnessChanged || status.autoCheck != lastStatus.autoCheck ||
      status.attention != lastStatus.attention ||
      status.checkSlow != lastStatus.checkSlow
    ) {
      drawHeaderStatus(status);
    }
    if (
      freshnessChanged || status.autoCheck != lastStatus.autoCheck ||
      status.consular != lastStatus.consular || status.state != lastStatus.state ||
      status.inFlight != lastStatus.inFlight || status.rapid != lastStatus.rapid ||
      status.hasNext != lastStatus.hasNext
    ) {
      drawNext(status);
    } else {
      drawNextValue(status);
    }
    if (
      freshnessChanged || status.consular != lastStatus.consular ||
      status.state != lastStatus.state || status.inFlight != lastStatus.inFlight ||
      status.rapid != lastStatus.rapid ||
      status.locationKind != lastStatus.locationKind ||
      strcmp(status.location, lastStatus.location) != 0
    ) {
      drawActive(status);
    }
    if (
      freshnessChanged || status.consular != lastStatus.consular ||
      status.booking != lastStatus.booking ||
      status.ofcBooking != lastStatus.ofcBooking
    ) {
      drawStage(status);
    }
    drawFreshness(status);
    if (
      clock.clockValid != lastClockValid || clock.hour != lastHour ||
      clock.minute != lastMinute
    ) {
      drawClockValue(clock);
    }
    lastStatus = status;
    lastVersion = status.version;
    lastAge = status.ageSeconds;
    lastHour = clock.hour;
    lastMinute = clock.minute;
    lastClockValid = clock.clockValid;
    lastStale = status.stale;
    return;
  }
  if (
    clock.clockValid != lastClockValid || clock.hour != lastHour ||
    clock.minute != lastMinute
  ) {
    drawClockValue(clock);
    lastClockValid = clock.clockValid;
    lastHour = clock.hour;
    lastMinute = clock.minute;
  }
  if (status.ageSeconds != lastAge) {
    drawNextValue(status);
    drawFreshness(status);
    lastAge = status.ageSeconds;
  }
}

}  // namespace USVSBPage
