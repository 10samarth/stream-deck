#include "LiveData.h"

#include <cstring>

namespace {

constexpr uint32_t HOST_STALE_MS = 10000;
constexpr uint32_t CLOCK_STALE_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t DATE_STALE_MS = 5UL * 60UL * 1000UL;
constexpr uint32_t METRICS_STALE_MS = 10000;
constexpr uint32_t VOLUME_STALE_MS = 10000;
constexpr uint32_t BATTERY_STALE_MS = 2UL * 60UL * 1000UL;
constexpr uint32_t WEATHER_STALE_MS = 45UL * 60UL * 1000UL;

bool clockReady = false;
uint32_t clockSecondsOfDay = 0;
uint32_t clockReceivedMs = 0;
uint32_t clockSequence = 0;

bool dateReady = false;
uint8_t currentWeekday = 1;
uint8_t currentMonth = 1;
uint8_t currentDay = 1;
uint32_t dateReceivedMs = 0;
uint32_t dateSequence = 0;

bool metricsReady = false;
uint16_t cpuLevelTenths = 0;
uint16_t ramLevelTenths = 0;
uint32_t metricsReceivedMs = 0;
uint32_t metricsSequence = 0;

bool volumeReady = false;
uint8_t volumeLevel = 0;
bool volumeIsMuted = false;
uint32_t volumeReceivedMs = 0;
uint32_t volumeSequence = 0;

bool batteryReady = false;
uint8_t batteryLevel = 0;
uint32_t batteryReceivedMs = 0;
uint32_t batterySequence = 0;

bool weatherReady = false;
int16_t temperatureLevelTenths = 0;
char currentTemperatureUnit = 'C';
uint16_t currentWeatherCode = 0;
char currentWeatherDescription[LiveData::WEATHER_DESCRIPTION_SIZE] = "";
uint32_t weatherReceivedMs = 0;
uint32_t weatherSequence = 0;

bool hostSeen = false;
uint32_t hostReceivedMs = 0;

bool isFresh(bool ready, uint32_t receivedMs, uint32_t maximumAgeMs) {
  return ready && millis() - receivedMs <= maximumAgeMs;
}

void markHostSeen() {
  hostSeen = true;
  hostReceivedMs = millis();
}

uint16_t clampTenths(uint16_t value) {
  return value > 1000 ? 1000 : value;
}

}  // namespace

namespace LiveData {

void setClock(uint8_t hour, uint8_t minute, uint8_t second) {
  if (hour > 23 || minute > 59 || second > 59) {
    return;
  }

  clockSecondsOfDay =
    static_cast<uint32_t>(hour) * 3600UL +
    static_cast<uint32_t>(minute) * 60UL +
    second;
  clockReceivedMs = millis();
  clockSequence++;
  clockReady = true;
  markHostSeen();
}

void setDate(uint8_t weekday, uint8_t month, uint8_t day) {
  if (
    weekday < 1 || weekday > 7 ||
    month < 1 || month > 12 ||
    day < 1 || day > 31
  ) {
    return;
  }

  const bool changed =
    !dateReady ||
    currentWeekday != weekday ||
    currentMonth != month ||
    currentDay != day;
  currentWeekday = weekday;
  currentMonth = month;
  currentDay = day;
  dateReceivedMs = millis();
  if (changed) {
    dateSequence++;
  }
  dateReady = true;
  markHostSeen();
}

void setMetrics(uint16_t cpuTenths, uint16_t ramTenths) {
  cpuLevelTenths = clampTenths(cpuTenths);
  ramLevelTenths = clampTenths(ramTenths);
  metricsReceivedMs = millis();
  metricsSequence++;
  metricsReady = true;
  markHostSeen();
}

void setVolume(uint8_t percent, bool muted) {
  const uint8_t nextLevel = percent > 100 ? 100 : percent;
  const bool changed =
    !volumeReady ||
    volumeLevel != nextLevel ||
    volumeIsMuted != muted;
  volumeLevel = nextLevel;
  volumeIsMuted = muted;
  volumeReceivedMs = millis();
  if (changed) {
    volumeSequence++;
  }
  volumeReady = true;
  markHostSeen();
}

void setBattery(uint8_t percent) {
  const uint8_t nextLevel = percent > 100 ? 100 : percent;
  const bool changed = !batteryReady || batteryLevel != nextLevel;
  batteryLevel = nextLevel;
  batteryReceivedMs = millis();
  if (changed) {
    batterySequence++;
  }
  batteryReady = true;
  markHostSeen();
}

void setWeather(
  int16_t temperatureTenths,
  char temperatureUnit,
  uint16_t weatherCode,
  const char* description
) {
  const char nextUnit = temperatureUnit == 'F' ? 'F' : 'C';
  const bool changed =
    !weatherReady ||
    temperatureLevelTenths != temperatureTenths ||
    currentTemperatureUnit != nextUnit ||
    currentWeatherCode != weatherCode ||
    strncmp(
      currentWeatherDescription,
      description,
      sizeof(currentWeatherDescription)
    ) != 0;
  temperatureLevelTenths = temperatureTenths;
  currentTemperatureUnit = nextUnit;
  currentWeatherCode = weatherCode;
  strncpy(
    currentWeatherDescription,
    description,
    sizeof(currentWeatherDescription) - 1
  );
  currentWeatherDescription[sizeof(currentWeatherDescription) - 1] = '\0';
  weatherReceivedMs = millis();
  if (changed) {
    weatherSequence++;
  }
  weatherReady = true;
  markHostSeen();
}

Snapshot snapshot() {
  Snapshot result = {};
  const uint32_t now = millis();

  result.hostConnected =
    hostSeen && now - hostReceivedMs <= HOST_STALE_MS;

  result.clockValid = isFresh(
    clockReady,
    clockReceivedMs,
    CLOCK_STALE_MS
  );
  result.clockVersion = clockSequence;
  if (result.clockValid) {
    const uint32_t elapsedSeconds = (now - clockReceivedMs) / 1000UL;
    const uint32_t secondsOfDay =
      (clockSecondsOfDay + elapsedSeconds) % 86400UL;
    result.hour = secondsOfDay / 3600UL;
    result.minute = (secondsOfDay / 60UL) % 60UL;
    result.second = secondsOfDay % 60UL;
  }

  result.dateValid = isFresh(
    dateReady,
    dateReceivedMs,
    DATE_STALE_MS
  );
  result.dateVersion = dateSequence;
  result.weekday = currentWeekday;
  result.month = currentMonth;
  result.day = currentDay;

  result.metricsValid = isFresh(
    metricsReady,
    metricsReceivedMs,
    METRICS_STALE_MS
  );
  result.metricsVersion = metricsSequence;
  result.cpuTenths = cpuLevelTenths;
  result.ramTenths = ramLevelTenths;

  result.volumeValid = isFresh(
    volumeReady,
    volumeReceivedMs,
    VOLUME_STALE_MS
  );
  result.volumeVersion = volumeSequence;
  result.volumePercent = volumeLevel;
  result.volumeMuted = volumeIsMuted;

  result.batteryValid = isFresh(
    batteryReady,
    batteryReceivedMs,
    BATTERY_STALE_MS
  );
  result.batteryVersion = batterySequence;
  result.batteryPercent = batteryLevel;

  result.weatherValid = isFresh(
    weatherReady,
    weatherReceivedMs,
    WEATHER_STALE_MS
  );
  result.weatherVersion = weatherSequence;
  result.temperatureTenths = temperatureLevelTenths;
  result.temperatureUnit = currentTemperatureUnit;
  result.weatherCode = currentWeatherCode;
  strncpy(
    result.weatherDescription,
    currentWeatherDescription,
    sizeof(result.weatherDescription)
  );
  result.weatherDescription[sizeof(result.weatherDescription) - 1] = '\0';

  return result;
}

}  // namespace LiveData
