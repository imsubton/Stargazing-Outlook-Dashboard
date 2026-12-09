#pragma once

#include <Arduino.h>

constexpr uint8_t kForecastDays = 7;
constexpr uint8_t kMaxNightHours = 18;
constexpr uint8_t kTargetCount = 40;
constexpr uint8_t kThemeCount = 4;

struct AppSettings {
  float latitude = 0.0f;
  float longitude = 0.0f;
  float utcOffsetHours = 0.0f;
  bool useFahrenheit = true;
  bool use24Hour = false;
  uint8_t themeId = 0;  // 0=Deep Space, 1=Astro Amber, 2=Emerald Scope, 3=Night Vision Red
  uint8_t bortleClass = 5;    // 1 (darkest) .. 9 (inner-city)
  uint8_t backlightPct = 80;  // 15 .. 100
  bool autoNightMode = true;  // Auto Night Vision Red between sunset and sunrise
  char eventsUrl[129] = "";
};

struct NightForecast {
  bool valid = false;
  time_t sunset = 0;
  time_t sunrise = 0;
  time_t astroDusk = 0;  // Sun crosses -18 deg descending
  time_t astroDawn = 0;  // Sun crosses -18 deg ascending
  time_t moonrise = 0;
  time_t moonset = 0;
  time_t midpointUtc = 0;
  float lowTempC = NAN;
  float avgTempC = NAN;
  float minDewSpreadC = NAN;
  float avgWindKmh = NAN;
  uint8_t avgCloudPercent = 0;
  int8_t primeTargetIndex = -1;
  time_t primeTargetPeakTime = 0;
  int8_t primeTargetAltDeg = 0;
  uint8_t binCount = 0;
  time_t binTime[kMaxNightHours] = {};
  uint8_t binCloudPercent[kMaxNightHours] = {};
  float binTempC[kMaxNightHours] = {};
  float binDewPointC[kMaxNightHours] = {};
  float binWindKmh[kMaxNightHours] = {};
  int8_t binSunAltDeg[kMaxNightHours] = {};
  int8_t binMoonAltDeg[kMaxNightHours] = {};
};

struct WeatherData {
  bool valid = false;
  time_t fetchedAt = 0;
  int8_t fetchedLocalMday = -1;       // Local tm_mday (1..31) of last successful fetch
  int32_t fetchedLocalDateKey = 0;    // Local YYYYMMDD of last successful fetch
  time_t todaySunrise = 0;            // Local morning sunrise for the active day (nights[0])
  bool refreshedAfterSunrise = false; // True once a fetch succeeded after todaySunrise
  float currentTemperatureC = NAN;
  float currentHumidityPercent = NAN;
  float currentFeelsLikeC = NAN;
  uint8_t nightCount = 0;
  NightForecast nights[kForecastDays];
};

struct DynamicEvent {
  bool valid = false;
  char name[40] = "";
  time_t timestamp = 0;
};

enum class AppScreen : uint8_t {
  Tonight,
  Targets,
  Events,
  Settings
};

struct AppState {
  AppSettings settings;
  WeatherData weather;
  DynamicEvent dynamicEvent;
  AppScreen screen = AppScreen::Tonight;
  uint64_t favoriteMask = 0;
  uint8_t targetIndex = 0;
  uint8_t eventPage = 0;
  uint8_t selectedDayIndex = 0;
  uint8_t selectedWeatherBar = 0;
  bool nightVision = false;
  bool nightVisionManualOverride = false;
  bool locationConfigured = false;
  uint32_t lastWeatherFetchMs = 0;
  uint32_t lastEventFetchMs = 0;
  uint32_t lastRenderMs = 0;
  uint32_t lastTargetRotateMs = 0;
  uint32_t lastButtonChangeMs = 0;
  bool lastButtonState = HIGH;
};
