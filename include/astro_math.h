#pragma once

#include "app_state.h"

enum class TargetCategory : uint8_t {
  Broadband,
  Narrowband,
  BrightBino
};

enum class TargetSuitability : uint8_t {
  Highlight,  // Narrowband or Bright/Bino during bright Moon (>60%)
  Good,       // Well-matched to current Bortle & Moon
  Dimmed      // Faint Broadband hurt by high Bortle or Moon >60%
};

struct CelestialTarget {
  const char *name;
  const char *catalog;
  float rightAscensionHours;
  float declinationDegrees;
  bool planet;
  TargetCategory category;
  uint8_t maxBortle;  // Maximum recommended Bortle class (1=darkest .. 9=city)
};

struct UpcomingEvent {
  const char *name;
  time_t timestamp;
  uint16_t zhr;
  bool shower;
  const char *regionTag;
  bool visibleFromUser;
};

constexpr float kMinTargetAltitudeDeg = 15.0f;
constexpr float kDewRiskThresholdC = 1.7f;  // ~3.0 deg F dew point spread warning
constexpr uint8_t kMaxUpcomingEvents = 20;

const CelestialTarget &astroTarget(uint8_t index);
const char *astroCategoryLabel(TargetCategory category);
TargetSuitability astroTargetSuitability(const CelestialTarget &target, uint8_t bortleClass,
                                         float moonIllumPercent);
void astroTargetCoordinates(uint8_t index, time_t utc, float &raHours, float &decDegrees);
double astroJulianDate(time_t utc);
double astroLocalSiderealHours(time_t utc, double longitudeDegrees);
float astroAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees,
                           float raHours, float decDegrees);
float astroMaxAltitudeTonight(const WeatherData &weather, time_t now, double latitudeDegrees,
                              double longitudeDegrees, float raHours, float decDegrees);
uint8_t astroBuildVisibleTargets(const AppState &state, time_t now, uint8_t *outIndices,
                                 uint8_t capacity);
void astroUpdatePrimeTargets(AppState &state);
time_t astroNextTransit(time_t utc, double longitudeDegrees, float raHours);
float astroMoonIllumination(time_t utc);
double astroMoonPhase(time_t utc);
const char *astroMoonPhaseName(double phase);
float astroSunAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees);
float astroMoonAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees);
void astroTwilightWindow(time_t sunset, time_t sunrise, double latitudeDegrees,
                         double longitudeDegrees, time_t &astroDusk, time_t &astroDawn);
void astroMoonRiseSet(time_t centerUtc, double latitudeDegrees, double longitudeDegrees,
                      time_t &moonrise, time_t &moonset);
time_t astroParseIsoUtc(const char *text);
void astroFormatPosixTz(float utcOffsetHours, char *out, size_t outSize);
void astroApplyUtcOffset(float utcOffsetHours);
bool astroLocalTm(time_t timestamp, struct tm &out);
int32_t astroLocalDateKey(time_t timestamp);
int8_t astroLocalMday(time_t timestamp);
uint8_t astroActiveNightIndex(const WeatherData &weather, time_t now);
time_t astroTonightSunset(const WeatherData &weather, time_t now);
time_t astroTonightSunrise(const WeatherData &weather, time_t now);
uint8_t astroDaysUntil(time_t eventTime, time_t now);
uint8_t astroBuildUpcomingEvents(time_t now, const AppSettings &settings,
                                 bool locationConfigured, UpcomingEvent *rows,
                                 uint8_t capacity);
void astroFormatLocalTime(time_t timestamp, char *out, size_t outSize, const char *format);
void astroFormatClock(time_t timestamp, bool use24Hour, char *out, size_t outSize);
void astroFormatShortTime(time_t timestamp, bool use24Hour, char *out, size_t outSize);
void astroFormatHourAxis(time_t timestamp, bool use24Hour, char *out, size_t outSize);
