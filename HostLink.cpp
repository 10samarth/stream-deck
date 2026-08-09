#include "HostLink.h"

#include <Arduino.h>
#include <cstdio>

#include "Hardware.h"
#include "LiveData.h"

namespace {

constexpr size_t LINE_SIZE = 96;
constexpr uint8_t MAX_BYTES_PER_UPDATE = 96;

char lineBuffer[LINE_SIZE];
size_t lineLength = 0;

void parseLine() {
  unsigned int first;
  unsigned int second;
  unsigned int third;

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
  DeckSerial.setRxBufferSize(256);
  DeckSerial.enableReboot(false);
  DeckSerial.begin();
}

void update() {
  uint8_t processed = 0;
  while (DeckSerial.available() > 0 && processed < MAX_BYTES_PER_UPDATE) {
    const int value = DeckSerial.read();
    if (value >= 0) {
      consumeByte(static_cast<char>(value));
      processed++;
    }
  }
}

}  // namespace HostLink
