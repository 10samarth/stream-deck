#pragma once

#include <Arduino.h>

namespace USVSBData {

enum class CheckState : uint8_t { RUNNING, PAUSED, IDLE, OFF, UNKNOWN };
enum class Booking : uint8_t {
  UNKNOWN, SEARCHING, PENDING, HOLD, BOOKED, EXPIRED, REVIEW
};
enum class Attention : uint8_t {
  NONE, SIGNED_OUT, RATE_LIMITED, PORTAL_BLOCKED, RECOVERING,
  CHECK_FAILED, STATUS_UNAVAILABLE
};
enum class LocationKind : uint8_t { NONE, CURRENT, NEXT };

struct Snapshot {
  bool received;
  bool stale;
  bool autoCheck;
  bool consular;
  bool hasNext;
  bool inFlight;
  bool rapid;
  bool checkSlow;
  CheckState state;
  Booking booking;
  Booking ofcBooking;
  Attention attention;
  LocationKind locationKind;
  uint32_t version;
  uint32_t ageSeconds;
  int32_t nextSeconds;
  char location[49];
};

void apply(const uint8_t* payload, uint16_t length);
Snapshot snapshot();

}  // namespace USVSBData
