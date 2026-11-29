#include "USVSBData.h"

#include <cstring>

namespace {

constexpr uint8_t VERSION = 1;
constexpr uint8_t FLAG_AUTO = 1;
constexpr uint8_t FLAG_CONSULAR = 2;
constexpr uint8_t FLAG_NEXT = 4;
constexpr uint8_t FLAG_IN_FLIGHT = 8;
constexpr uint8_t FLAG_RAPID = 16;
constexpr uint8_t FLAG_SLOW = 32;
constexpr uint32_t STALE_SECONDS = 120;

USVSBData::Snapshot current = {};
uint32_t receivedMs = 0;
uint32_t baseAgeSeconds = 0;
int32_t baseNextSeconds = 0;

int32_t readInt32(const uint8_t* bytes) {
  const uint32_t value =
    static_cast<uint32_t>(bytes[0]) |
    (static_cast<uint32_t>(bytes[1]) << 8) |
    (static_cast<uint32_t>(bytes[2]) << 16) |
    (static_cast<uint32_t>(bytes[3]) << 24);
  return static_cast<int32_t>(value);
}

}  // namespace

namespace USVSBData {

void apply(const uint8_t* payload, uint16_t length) {
  if (payload == nullptr || length < 14 || payload[0] != VERSION) {
    return;
  }
  const uint8_t labelLength = payload[13];
  if (
    labelLength > 48 || length != static_cast<uint16_t>(14 + labelLength) ||
    payload[2] > 4 || payload[3] > 6 || payload[4] > 6 ||
    payload[5] > 6 || payload[6] > 2
  ) {
    return;
  }
  for (uint8_t index = 0; index < labelLength; index++) {
    if (payload[14 + index] < 32 || payload[14 + index] > 126) {
      return;
    }
  }

  const uint8_t flags = payload[1];
  current.received = true;
  current.autoCheck = (flags & FLAG_AUTO) != 0;
  current.consular = (flags & FLAG_CONSULAR) != 0;
  current.hasNext = (flags & FLAG_NEXT) != 0;
  current.inFlight = (flags & FLAG_IN_FLIGHT) != 0;
  current.rapid = (flags & FLAG_RAPID) != 0;
  current.checkSlow = (flags & FLAG_SLOW) != 0;
  current.state = static_cast<CheckState>(payload[2]);
  current.booking = static_cast<Booking>(payload[3]);
  current.ofcBooking = static_cast<Booking>(payload[4]);
  current.attention = static_cast<Attention>(payload[5]);
  current.locationKind = static_cast<LocationKind>(payload[6]);
  baseAgeSeconds = static_cast<uint16_t>(payload[7]) |
    (static_cast<uint16_t>(payload[8]) << 8);
  baseNextSeconds = readInt32(payload + 9);
  memcpy(current.location, payload + 14, labelLength);
  current.location[labelLength] = '\0';
  current.version++;
  receivedMs = millis();
}

Snapshot snapshot() {
  Snapshot result = current;
  if (!result.received) {
    result.state = CheckState::UNKNOWN;
    result.booking = Booking::UNKNOWN;
    result.ofcBooking = Booking::UNKNOWN;
    result.attention = Attention::STATUS_UNAVAILABLE;
    return result;
  }
  const uint32_t elapsed = (millis() - receivedMs) / 1000UL;
  result.ageSeconds = baseAgeSeconds + elapsed;
  result.stale = result.ageSeconds > STALE_SECONDS;
  result.nextSeconds = baseNextSeconds - static_cast<int32_t>(elapsed);
  if (result.stale) {
    result.rapid = false;
    result.inFlight = false;
    result.checkSlow = false;
  }
  return result;
}

}  // namespace USVSBData
