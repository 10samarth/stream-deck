#pragma once

#include <Arduino.h>

namespace LiveData {

constexpr size_t WEATHER_DESCRIPTION_SIZE = 25;

struct Snapshot {
  bool hostConnected;

  bool clockValid;
  uint32_t clockVersion;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;

  bool metricsValid;
  uint32_t metricsVersion;
  uint16_t cpuTenths;
  uint16_t ramTenths;

  bool volumeValid;
  uint32_t volumeVersion;
  uint8_t volumePercent;
  bool volumeMuted;

  bool weatherValid;
  uint32_t weatherVersion;
  int16_t temperatureTenths;
  char temperatureUnit;
  uint16_t weatherCode;
  char weatherDescription[WEATHER_DESCRIPTION_SIZE];
};

void setClock(uint8_t hour, uint8_t minute, uint8_t second);
void setMetrics(uint16_t cpuTenths, uint16_t ramTenths);
void setVolume(uint8_t percent, bool muted);
void setWeather(
  int16_t temperatureTenths,
  char temperatureUnit,
  uint16_t weatherCode,
  const char* description
);

Snapshot snapshot();

}  // namespace LiveData
