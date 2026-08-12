#include "HostLink.h"

#include <Arduino.h>
#include <cstdio>
#include <cstring>

#include "../actions/ActionConfig.h"
#include "../core/Hardware.h"
#include "../ui/DeckUI.h"
#include "LiveData.h"

namespace {

constexpr size_t LINE_SIZE = 192;
constexpr uint16_t MAX_BYTES_PER_UPDATE = 192;

char lineBuffer[LINE_SIZE];
size_t lineLength = 0;

void parseLine() {
  unsigned int first;
  unsigned int second;
  unsigned int third;

  if (strcmp(lineBuffer, "CONFIG BEGIN 1") == 0) {
    ActionConfig::beginUpdate();
    return;
  }

  if (strcmp(lineBuffer, "CONFIG CANCEL") == 0) {
    ActionConfig::cancelUpdate();
    return;
  }

  if (strcmp(lineBuffer, "CONFIG COMMIT") == 0) {
    if (ActionConfig::commitUpdate()) {
      DeckSerial.println("CONFIG OK");
      DeckUI::configurationChanged();
    } else {
      DeckSerial.println("CONFIG ERROR INCOMPLETE");
    }
    return;
  }

  unsigned int fourth;
  int payloadOffset = 0;
  if (
    sscanf(
      lineBuffer,
      "BUTTON %u %u %u %u %n",
      &first,
      &second,
      &third,
      &fourth,
      &payloadOffset
    ) == 4 &&
    first < ActionConfig::SLOT_COUNT &&
    second <= ACTION_KIND_DASHBOARD &&
    third <= ACTION_CUSTOM_URL &&
    fourth <= 0xFFFFU
  ) {
    char* label = lineBuffer + payloadOffset;
    char* separator = strchr(label, '|');
    if (separator != nullptr) {
      *separator = '\0';
      const char* target = separator + 1;
      if (ActionConfig::stageAction(
            static_cast<uint8_t>(first),
            static_cast<ActionKind>(second),
            static_cast<ActionId>(third),
            static_cast<uint16_t>(fourth),
            label,
            target
          )) {
        return;
      }
    }
    DeckSerial.println("CONFIG ERROR BUTTON");
    return;
  }

  if (
    sscanf(lineBuffer, "TIME %u %u %u", &first, &second, &third) == 3 &&
    first <= 23 && second <= 59 && third <= 59
  ) {
    LiveData::setClock(first, second, third);
    return;
  }

  if (
    sscanf(lineBuffer, "DATE %u %u %u", &first, &second, &third) == 3 &&
    first >= 1 && first <= 7 &&
    second >= 1 && second <= 12 &&
    third >= 1 && third <= 31
  ) {
    LiveData::setDate(first, second, third);
    return;
  }

  if (
    sscanf(lineBuffer, "METRICS %u %u", &first, &second) == 2 &&
    first <= 1000 && second <= 1000
  ) {
    LiveData::setMetrics(first, second);
    return;
  }

  if (
    sscanf(lineBuffer, "VOLUME %u %u", &first, &second) == 2 &&
    first <= 100 && second <= 1
  ) {
    LiveData::setVolume(first, second != 0);
    return;
  }

  if (
    sscanf(lineBuffer, "BATTERY %u", &first) == 1 &&
    first <= 100
  ) {
    LiveData::setBattery(first);
    return;
  }

  int temperatureTenths;
  char temperatureUnit;
  char description[LiveData::WEATHER_DESCRIPTION_SIZE];
  if (
    sscanf(
      lineBuffer,
      "WEATHER %d %c %u %24[^\r\n]",
      &temperatureTenths,
      &temperatureUnit,
      &first,
      description
    ) == 4 &&
    temperatureTenths >= -1000 && temperatureTenths <= 1000 &&
    (temperatureUnit == 'C' || temperatureUnit == 'F') &&
    first <= 999
  ) {
    LiveData::setWeather(
      temperatureTenths,
      temperatureUnit,
      first,
      description
    );
  }
}

void consumeByte(char value) {
  if (value == '\r') {
    return;
  }

  if (value == '\n') {
    if (lineLength > 0) {
      lineBuffer[lineLength] = '\0';
      parseLine();
    }
    lineLength = 0;
    return;
  }

  if (lineLength + 1 < sizeof(lineBuffer)) {
    lineBuffer[lineLength++] = value;
  } else {
    lineLength = 0;
  }
}

}  // namespace

namespace HostLink {

void begin() {
  DeckSerial.setRxBufferSize(4096);
  DeckSerial.enableReboot(false);
  DeckSerial.begin();
}

void update() {
  uint16_t processed = 0;
  while (DeckSerial.available() > 0 && processed < MAX_BYTES_PER_UPDATE) {
    const int value = DeckSerial.read();
    if (value >= 0) {
      consumeByte(static_cast<char>(value));
      processed++;
    }
  }
}

}  // namespace HostLink
