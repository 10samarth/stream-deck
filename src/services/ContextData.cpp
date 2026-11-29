#include "ContextData.h"

#include "../actions/ActionConfig.h"
#include "HostLink.h"

namespace {

constexpr uint8_t SCHEMA_VERSION = 1;
constexpr uint8_t PREVIOUS_FIREFOX_LAYOUT = 1;
constexpr uint32_t SNAPSHOT_TIMEOUT_MS = 3500;
constexpr ContextData::Snapshot LAUNCHER = {ContextData::Profile::LAUNCHER, 0};
ContextData::Snapshot snapshot = LAUNCHER;
uint32_t receivedAt = 0;

}  // namespace

namespace ContextData {

void apply(const uint8_t* payload, uint16_t length) {
  if (length != 6 || payload[0] != SCHEMA_VERSION ||
      payload[1] == PREVIOUS_FIREFOX_LAYOUT || payload[1] > static_cast<uint8_t>(Profile::FIREFOX)) {
    return;
  }

  const uint32_t generation = static_cast<uint32_t>(payload[2]) |
    (static_cast<uint32_t>(payload[3]) << 8) |
    (static_cast<uint32_t>(payload[4]) << 16) |
    (static_cast<uint32_t>(payload[5]) << 24);
  const auto profile = static_cast<Profile>(payload[1]);
  snapshot = profile == Profile::LAUNCHER ? LAUNCHER : Snapshot{profile, generation};
  receivedAt = millis();
}

Snapshot current() {
  if (snapshot.profile != Profile::LAUNCHER &&
      millis() - receivedAt >= SNAPSHOT_TIMEOUT_MS) {
    snapshot = LAUNCHER;
  }
  return snapshot;
}

bool sendTap(Snapshot selected, uint8_t slot) {
  const Snapshot latest = current();
  if (selected.profile == Profile::LAUNCHER || selected.profile != latest.profile ||
      selected.generation != latest.generation || slot >= ActionConfig::BUTTONS_PER_PAGE) {
    return false;
  }
  const uint32_t generation = selected.generation;
  const uint8_t payload[] = {
    SCHEMA_VERSION, slot,
    static_cast<uint8_t>(generation),
    static_cast<uint8_t>(generation >> 8),
    static_cast<uint8_t>(generation >> 16),
    static_cast<uint8_t>(generation >> 24),
  };
  return HostLink::sendFrame(HostLink::MessageType::CONTEXT_TAP, payload, sizeof(payload));
}

}  // namespace ContextData
