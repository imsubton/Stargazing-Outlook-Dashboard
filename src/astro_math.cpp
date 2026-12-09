#include "astro_math.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSiderealRate = 1.00273790935;

// 40 premier targets spanning Northern, Equatorial, and Southern skies (35 DSOs + 5 planets)
const CelestialTarget kTargets[kTargetCount] = {
    {"Andromeda Galaxy", "M31", 0.712f, 41.269f, false, TargetCategory::Broadband, 6},
    {"Orion Nebula", "M42", 5.588f, -5.391f, false, TargetCategory::Narrowband, 8},
    {"Pleiades", "M45", 3.790f, 24.117f, false, TargetCategory::BrightBino, 8},
    {"Lagoon Nebula", "M8", 18.063f, -24.387f, false, TargetCategory::Narrowband, 7},
    {"Trifid Nebula", "M20", 18.043f, -23.030f, false, TargetCategory::Narrowband, 6},
    {"Ring Nebula", "M57", 18.893f, 33.029f, false, TargetCategory::Narrowband, 8},
    {"Dumbbell Nebula", "M27", 19.993f, 22.721f, false, TargetCategory::Narrowband, 7},
    {"Whirlpool Galaxy", "M51", 13.498f, 47.195f, false, TargetCategory::Broadband, 5},
    {"Sombrero Galaxy", "M104", 12.667f, -11.623f, false, TargetCategory::Broadband, 6},
    {"Hercules Cluster", "M13", 16.695f, 36.461f, false, TargetCategory::BrightBino, 7},
    {"Beehive Cluster", "M44", 8.672f, 19.672f, false, TargetCategory::BrightBino, 8},
    {"Double Cluster", "NGC 869/884", 2.327f, 57.130f, false, TargetCategory::BrightBino, 8},
    {"Eagle Nebula", "M16", 18.313f, -13.790f, false, TargetCategory::Narrowband, 7},
    {"Swan Nebula", "M17", 18.347f, -16.172f, false, TargetCategory::Narrowband, 7},
    {"Pinwheel Galaxy", "M101", 14.054f, 54.349f, false, TargetCategory::Broadband, 4},
    {"Bode's Galaxy", "M81", 9.926f, 69.066f, false, TargetCategory::Broadband, 6},
    {"Cigar Galaxy", "M82", 9.932f, 69.680f, false, TargetCategory::Broadband, 6},
    {"Triangulum Galaxy", "M33", 1.564f, 30.660f, false, TargetCategory::Broadband, 4},
    {"Cat's Eye Nebula", "NGC 6543", 17.976f, 66.633f, false, TargetCategory::Narrowband, 8},
    {"Crab Nebula", "M1", 5.575f, 22.015f, false, TargetCategory::Narrowband, 7},
    {"N. America Nebula", "NGC 7000", 20.980f, 44.330f, false, TargetCategory::Narrowband, 7},
    {"Veil Nebula", "NGC 6960", 20.761f, 30.710f, false, TargetCategory::Narrowband, 7},
    {"Rosette Nebula", "NGC 2237", 6.533f, 4.950f, false, TargetCategory::Narrowband, 7},
    {"Helix Nebula", "NGC 7293", 22.494f, -20.837f, false, TargetCategory::Narrowband, 6},
    {"Wild Duck Cluster", "M11", 18.851f, -6.270f, false, TargetCategory::BrightBino, 7},
    // Southern Hemisphere premier objects
    {"Omega Centauri", "NGC 5139", 13.447f, -47.479f, false, TargetCategory::BrightBino, 8},
    {"Centaurus A", "NGC 5128", 13.425f, -43.019f, false, TargetCategory::Broadband, 6},
    {"Tarantula Nebula", "LMC / NGC 2070", 5.647f, -69.100f, false, TargetCategory::Narrowband, 7},
    {"Carina Nebula", "NGC 3372", 10.753f, -59.867f, false, TargetCategory::Narrowband, 7},
    {"Jewel Box", "NGC 4755", 12.897f, -60.367f, false, TargetCategory::BrightBino, 8},
    {"47 Tucanae", "NGC 104", 0.401f, -72.081f, false, TargetCategory::BrightBino, 8},
    {"Small Magellanic", "SMC / NGC 292", 0.878f, -72.800f, false, TargetCategory::Broadband, 4},
    {"Southern Pleiades", "IC 2602", 10.716f, -64.400f, false, TargetCategory::BrightBino, 8},
    {"Coalsack Nebula", "Caldwell 99", 12.833f, -63.000f, false, TargetCategory::Broadband, 4},
    {"Wishing Well", "NGC 3532", 11.093f, -58.733f, false, TargetCategory::BrightBino, 8},
    // Naked-eye planets
    {"Mercury", "Planet", 0.0f, 0.0f, true, TargetCategory::BrightBino, 9},
    {"Venus", "Planet", 0.0f, 0.0f, true, TargetCategory::BrightBino, 9},
    {"Mars", "Planet", 0.0f, 0.0f, true, TargetCategory::BrightBino, 9},
    {"Jupiter", "Planet", 0.0f, 0.0f, true, TargetCategory::BrightBino, 9},
    {"Saturn", "Planet", 0.0f, 0.0f, true, TargetCategory::BrightBino, 9},
};

struct StaticEvent {
  const char *name;
  uint16_t year;
  uint8_t month;
  uint8_t day;
  uint16_t zhr;
  bool shower;
  const char *regionTag;
  float minLat;
  float maxLat;
  float minLon;
  float maxLon;  // if minLon > maxLon, wraps across antimeridian
};

const StaticEvent kEvents[] = {
    {"Quadrantids", 0, 1, 3, 120, true, "North", -10.0f, 90.0f, -180.0f, 180.0f},
    {"Lyrids", 0, 4, 22, 18, true, "North", -20.0f, 90.0f, -180.0f, 180.0f},
    {"Eta Aquariids", 0, 5, 6, 50, true, "South", -90.0f, 35.0f, -180.0f, 180.0f},
    {"S. Delta Aquariids", 0, 7, 30, 25, true, "South", -90.0f, 30.0f, -180.0f, 180.0f},
    {"Perseids", 0, 8, 12, 100, true, "North", -15.0f, 90.0f, -180.0f, 180.0f},
    {"Orionids", 0, 10, 21, 20, true, "Global", -90.0f, 90.0f, -180.0f, 180.0f},
    {"Leonids", 0, 11, 17, 15, true, "Global", -90.0f, 90.0f, -180.0f, 180.0f},
    {"Geminids", 0, 12, 14, 150, true, "Global", -90.0f, 90.0f, -180.0f, 180.0f},
    {"Ursids", 0, 12, 22, 10, true, "North", 0.0f, 90.0f, -180.0f, 180.0f},
    {"Annular Solar Ecl.", 2027, 2, 6, 0, false, "S.Am/Afr", -60.0f, 15.0f, -85.0f, 20.0f},
    {"Total Solar Eclipse", 2027, 8, 2, 0, false, "Eur/Afr", -10.0f, 55.0f, -20.0f, 65.0f},
    {"Penumbral Lunar Ecl.", 2027, 8, 17, 0, false, "Americas", -60.0f, 65.0f, -165.0f, -25.0f},
    {"Partial Lunar Ecl.", 2028, 1, 12, 0, false, "Amer/Eur", -55.0f, 70.0f, -140.0f, 35.0f},
    {"Annular Solar Ecl.", 2028, 1, 26, 0, false, "Americas", -35.0f, 45.0f, -95.0f, -5.0f},
    {"Total Solar Eclipse", 2028, 7, 22, 0, false, "Aus/Pac", -55.0f, 5.0f, 100.0f, -160.0f},
    {"Total Lunar Eclipse", 2028, 12, 31, 0, false, "Eur/Asia", -60.0f, 75.0f, -20.0f, 165.0f},
};
constexpr uint8_t kStaticEventCount = sizeof(kEvents) / sizeof(kEvents[0]);

double toRadians(double value) { return value * kPi / 180.0; }
double toDegrees(double value) { return value * 180.0 / kPi; }

double normalizeDegrees(double value) {
  value = fmod(value, 360.0);
  return value < 0.0 ? value + 360.0 : value;
}

double normalizeHours(double value) {
  value = fmod(value, 24.0);
  return value < 0.0 ? value + 24.0 : value;
}

int64_t daysFromCivil(int year, unsigned month, unsigned day) {
  year -= month <= 2;
  const int era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yearOfEra = static_cast<unsigned>(year - era * 400);
  const unsigned dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(dayOfEra) - 719468;
}

struct OrbitalElements {
  double n0, nRate, i0, iRate, w0, wRate, a, e0, eRate, m0, mRate;
};

constexpr OrbitalElements kEarth = {
    0.0, 0.0, 0.0, 0.0, 282.9404, 4.70935e-5, 1.0, 0.016709, -1.151e-9, 356.0470, 0.9856002585};

constexpr OrbitalElements kPlanets[5] = {
    {48.3313, 3.24587e-5, 7.0047, 5.00e-8, 29.1241, 1.01444e-5, 0.387098, 0.205635, 5.59e-10, 168.6562, 4.0923344368},
    {76.6799, 2.46590e-5, 3.3946, 2.75e-8, 54.8910, 1.38374e-5, 0.723330, 0.006773, -1.302e-9, 48.0052, 1.6021302244},
    {49.5574, 2.11081e-5, 1.8497, -1.78e-8, 286.5016, 2.92961e-5, 1.523688, 0.093405, 2.516e-9, 18.6021, 0.5240207766},
    {100.4542, 2.76854e-5, 1.3030, -1.557e-7, 273.8777, 1.64505e-5, 5.20256, 0.048498, 4.469e-9, 19.8950, 0.0830853001},
    {113.6634, 2.38980e-5, 2.4886, -1.081e-7, 339.3939, 2.97661e-5, 9.55475, 0.055546, -9.499e-9, 316.9670, 0.0334442282},
};

void heliocentricPosition(const OrbitalElements &el, double d, double &xh, double &yh, double &zh) {
  const double n = toRadians(normalizeDegrees(el.n0 + el.nRate * d));
  const double inc = toRadians(el.i0 + el.iRate * d);
  const double w = toRadians(normalizeDegrees(el.w0 + el.wRate * d));
  const double e = el.e0 + el.eRate * d;
  const double m = toRadians(normalizeDegrees(el.m0 + el.mRate * d));
  double ecc = m + e * sin(m) * (1.0 + e * cos(m));
  for (int iter = 0; iter < 3; ++iter) {
    ecc -= (ecc - e * sin(ecc) - m) / (1.0 - e * cos(ecc));
  }
  const double xv = el.a * (cos(ecc) - e);
  const double yv = el.a * sqrt(1.0 - e * e) * sin(ecc);
  const double v = atan2(yv, xv);
  const double r = sqrt(xv * xv + yv * yv);
  const double vw = v + w;
  xh = r * (cos(n) * cos(vw) - sin(n) * sin(vw) * cos(inc));
  yh = r * (sin(n) * cos(vw) + cos(n) * sin(vw) * cos(inc));
  zh = r * (sin(vw) * sin(inc));
}

void planetEquatorial(uint8_t targetIndex, double julianDate, float &raHours, float &decDegrees) {
  const double d = julianDate - 2451543.5;
  double ex, ey, ez, px, py, pz;
  heliocentricPosition(kEarth, d, ex, ey, ez);
  heliocentricPosition(kPlanets[targetIndex - (kTargetCount - 5)], d, px, py, pz);
  const double xg = px - ex;
  const double yg = py - ey;
  const double zg = pz - ez;
  const double obl = toRadians(23.4393 - 3.563e-7 * d);
  const double xe = xg;
  const double ye = yg * cos(obl) - zg * sin(obl);
  const double ze = yg * sin(obl) + zg * cos(obl);
  raHours = static_cast<float>(normalizeHours(toDegrees(atan2(ye, xe)) / 15.0));
  decDegrees = static_cast<float>(toDegrees(atan2(ze, sqrt(xe * xe + ye * ye))));
}

time_t eventTimestamp(const StaticEvent &event, int year, float utcOffsetHours) {
  // Anchor date-only events to local end-of-day (23:59:59 local) so localtime_r()
  // displays the exact calendar date and keeps the event active through its evening.
  const int64_t dayEpoch = daysFromCivil(year, event.month, event.day) * 86400LL + 86399LL;
  const int64_t offsetSec = static_cast<int64_t>(lroundf(utcOffsetHours * 3600.0f));
  return static_cast<time_t>(dayEpoch - offsetSec);
}

bool isEventVisible(const StaticEvent &event, const AppSettings &settings, bool locationConfigured) {
  if (!locationConfigured) return true;
  if (settings.latitude < event.minLat || settings.latitude > event.maxLat) {
    return false;
  }
  if (event.minLon <= event.maxLon) {
    return settings.longitude >= event.minLon && settings.longitude <= event.maxLon;
  }
  // Antimeridian wrap (e.g., 100 to -160)
  return settings.longitude >= event.minLon || settings.longitude <= event.maxLon;
}
}  // namespace

const CelestialTarget &astroTarget(uint8_t index) {
  return kTargets[index < kTargetCount ? index : 0];
}

const char *astroCategoryLabel(TargetCategory category) {
  switch (category) {
    case TargetCategory::Broadband: return "Broadband";
    case TargetCategory::Narrowband: return "Narrowband";
    case TargetCategory::BrightBino: return "Bright/Bino";
  }
  return "Broadband";
}

TargetSuitability astroTargetSuitability(const CelestialTarget &target, uint8_t bortleClass,
                                         float moonIllumPercent) {
  const bool brightMoon = (moonIllumPercent > 60.0f);
  if (target.category == TargetCategory::Broadband &&
      (bortleClass > target.maxBortle || brightMoon)) {
    return TargetSuitability::Dimmed;
  }
  if (bortleClass > target.maxBortle) {
    return TargetSuitability::Dimmed;
  }
  if (brightMoon && (target.category == TargetCategory::Narrowband ||
                     target.category == TargetCategory::BrightBino)) {
    return TargetSuitability::Highlight;
  }
  return TargetSuitability::Good;
}

void astroTargetCoordinates(uint8_t index, time_t utc, float &raHours, float &decDegrees) {
  const CelestialTarget &target = astroTarget(index);
  if (target.planet) {
    planetEquatorial(index, astroJulianDate(utc), raHours, decDegrees);
  } else {
    raHours = target.rightAscensionHours;
    decDegrees = target.declinationDegrees;
  }
}

double astroJulianDate(time_t utc) {
  return static_cast<double>(utc) / 86400.0 + 2440587.5;
}

double astroLocalSiderealHours(time_t utc, double longitudeDegrees) {
  const double jd = astroJulianDate(utc);
  const double t = (jd - 2451545.0) / 36525.0;
  const double gmst = 280.46061837 + 360.98564736629 * (jd - 2451545.0) +
                      0.000387933 * t * t - t * t * t / 38710000.0;
  return normalizeHours(normalizeDegrees(gmst + longitudeDegrees) / 15.0);
}

float astroAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees,
                           float raHours, float decDegrees) {
  const double hourAngle =
      toRadians((astroLocalSiderealHours(utc, longitudeDegrees) - raHours) * 15.0);
  const double latitude = toRadians(latitudeDegrees);
  const double declination = toRadians(decDegrees);
  const double sinAltitude = sin(latitude) * sin(declination) +
                             cos(latitude) * cos(declination) * cos(hourAngle);
  return static_cast<float>(toDegrees(asin(fmax(-1.0, fmin(1.0, sinAltitude)))));
}

float astroMaxAltitudeTonight(const WeatherData &weather, time_t now, double latitudeDegrees,
                              double longitudeDegrees, float raHours, float decDegrees) {
  // Theoretical upper culmination altitude (used as quick reject & pre-NTP fallback)
  const float culminationMax =
      static_cast<float>(90.0 - fabs(latitudeDegrees - static_cast<double>(decDegrees)));
  if (now < 1700000000) {
    return culminationMax;
  }

  time_t start = astroTonightSunset(weather, now);
  time_t end = astroTonightSunrise(weather, now);
  if (start == 0 || end <= start) {
    start = now;
    end = now + 12 * 3600;
  }

  float maxAlt = -90.0f;
  constexpr uint8_t kSamples = 12;
  for (uint8_t i = 0; i <= kSamples; ++i) {
    const time_t sample = start + static_cast<time_t>((end - start) * i / kSamples);
    const float alt =
        astroAltitudeDegrees(sample, latitudeDegrees, longitudeDegrees, raHours, decDegrees);
    if (alt > maxAlt) maxAlt = alt;
  }

  const time_t transit = astroNextTransit(start, longitudeDegrees, raHours);
  if (transit >= start && transit <= end) {
    const float transitAlt =
        astroAltitudeDegrees(transit, latitudeDegrees, longitudeDegrees, raHours, decDegrees);
    if (transitAlt > maxAlt) maxAlt = transitAlt;
  }
  return maxAlt;
}

uint8_t astroBuildVisibleTargets(const AppState &state, time_t now, uint8_t *outIndices,
                                 uint8_t capacity) {
  uint8_t count = 0;
  for (uint8_t i = 0; i < kTargetCount && count < capacity; ++i) {
    if (!state.locationConfigured) {
      outIndices[count++] = i;
      continue;
    }
    float ra = 0.0f, dec = 0.0f;
    astroTargetCoordinates(i, now, ra, dec);
    const float maxAlt = astroMaxAltitudeTonight(
        state.weather, now, state.settings.latitude, state.settings.longitude, ra, dec);
    if (maxAlt >= kMinTargetAltitudeDeg) {
      outIndices[count++] = i;
    }
  }
  return count;
}

void astroUpdatePrimeTargets(AppState &state) {
  if (!state.weather.valid || !state.locationConfigured) return;

  for (uint8_t d = 0; d < state.weather.nightCount && d < kForecastDays; ++d) {
    NightForecast &night = state.weather.nights[d];
    night.primeTargetIndex = -1;
    night.primeTargetPeakTime = 0;
    night.primeTargetAltDeg = 0;
    if (!night.valid || night.binCount == 0) continue;

    // Identify clearest dark hours (preferring True Dark -18 deg window when available)
    const bool hasTrueDark = (night.astroDusk > 0 && night.astroDawn > night.astroDusk);
    uint8_t minCloud = 101;
    for (uint8_t b = 0; b < night.binCount && b < kMaxNightHours; ++b) {
      if (hasTrueDark &&
          (night.binTime[b] < night.astroDusk || night.binTime[b] > night.astroDawn)) {
        continue;
      }
      if (night.binCloudPercent[b] < minCloud) {
        minCloud = night.binCloudPercent[b];
      }
    }
    const bool useTrueDarkFilter = (minCloud <= 100);
    if (!useTrueDarkFilter) {
      minCloud = 100;
      for (uint8_t b = 0; b < night.binCount && b < kMaxNightHours; ++b) {
        if (night.binCloudPercent[b] < minCloud) {
          minCloud = night.binCloudPercent[b];
        }
      }
    }
    const uint8_t cloudCeiling =
        min(static_cast<uint8_t>(100), static_cast<uint8_t>(minCloud + 10));

    const float moonIllum =
        astroMoonIllumination(night.midpointUtc > 0 ? night.midpointUtc : night.sunset);

    float bestScore = -1000.0f;
    int8_t bestIdx = -1;
    time_t bestTime = 0;
    float bestAltFound = 0.0f;

    for (uint8_t i = 0; i < kTargetCount; ++i) {
      const CelestialTarget &t = kTargets[i];
      float ra = 0.0f, dec = 0.0f;
      astroTargetCoordinates(i, night.midpointUtc > 0 ? night.midpointUtc : night.sunset, ra, dec);

      float maxAltClear = -90.0f;
      time_t peakHour = 0;
      for (uint8_t b = 0; b < night.binCount && b < kMaxNightHours; ++b) {
        if (useTrueDarkFilter &&
            (night.binTime[b] < night.astroDusk || night.binTime[b] > night.astroDawn)) {
          continue;
        }
        if (night.binCloudPercent[b] > cloudCeiling) continue;
        const float alt = astroAltitudeDegrees(
            night.binTime[b], state.settings.latitude, state.settings.longitude, ra, dec);
        if (alt > maxAltClear) {
          maxAltClear = alt;
          peakHour = night.binTime[b];
        }
      }
      if (maxAltClear < kMinTargetAltitudeDeg) continue;

      float score = maxAltClear;
      if ((state.favoriteMask & (1ULL << i)) != 0) {
        score += 200.0f;
      }
      const TargetSuitability suit =
          astroTargetSuitability(t, state.settings.bortleClass, moonIllum);
      if (suit == TargetSuitability::Highlight) {
        score += 15.0f;
      } else if (suit == TargetSuitability::Dimmed) {
        score -= 25.0f;
      }
      if (score > bestScore) {
        bestScore = score;
        bestIdx = static_cast<int8_t>(i);
        bestTime = peakHour;
        bestAltFound = maxAltClear;
      }
    }

    night.primeTargetIndex = bestIdx;
    night.primeTargetPeakTime = bestTime;
    night.primeTargetAltDeg = static_cast<int8_t>(lroundf(bestAltFound));
  }
}

time_t astroNextTransit(time_t utc, double longitudeDegrees, float raHours) {
  const double currentLst = astroLocalSiderealHours(utc, longitudeDegrees);
  const double deltaHours = normalizeHours(raHours - currentLst) / kSiderealRate;
  return utc + static_cast<time_t>(deltaHours * 3600.0);
}

double astroMoonPhase(time_t utc) {
  constexpr double newMoonEpoch = 2451550.1;
  constexpr double synodicMonth = 29.530588853;
  double phase = fmod(astroJulianDate(utc) - newMoonEpoch, synodicMonth) / synodicMonth;
  return phase < 0.0 ? phase + 1.0 : phase;
}

float astroMoonIllumination(time_t utc) {
  return static_cast<float>((1.0 - cos(2.0 * kPi * astroMoonPhase(utc))) * 50.0);
}

const char *astroMoonPhaseName(double phase) {
  const double illum = (1.0 - cos(2.0 * kPi * phase)) * 50.0;
  if (illum < 3.0) return "New Moon";
  if (phase < 0.22) return "Wax Cres";
  if (phase < 0.28) return "1st Qtr";
  if (phase < 0.47) return "Wax Gib";
  if (phase < 0.53) return "Full Moon";
  if (phase < 0.72) return "Wan Gib";
  if (phase < 0.78) return "3rd Qtr";
  return "Wan Cres";
}

float astroSunAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees) {
  const double d = astroJulianDate(utc) - 2451545.0;
  const double g = toRadians(normalizeDegrees(357.529 + 0.98560028 * d));
  const double q = normalizeDegrees(280.459 + 0.98564736 * d);
  const double eclLon = toRadians(normalizeDegrees(q + 1.915 * sin(g) + 0.020 * sin(2.0 * g)));
  const double eps = toRadians(23.439 - 0.00000036 * d);
  const float raHours =
      static_cast<float>(normalizeHours(toDegrees(atan2(cos(eps) * sin(eclLon), cos(eclLon))) / 15.0));
  const float decDeg = static_cast<float>(toDegrees(asin(fmax(-1.0, fmin(1.0, sin(eps) * sin(eclLon))))));
  return astroAltitudeDegrees(utc, latitudeDegrees, longitudeDegrees, raHours, decDeg);
}

void astroTwilightWindow(time_t sunset, time_t sunrise, double latitudeDegrees,
                         double longitudeDegrees, time_t &astroDusk, time_t &astroDawn) {
  astroDusk = 0;
  astroDawn = 0;
  if (sunset <= 0 || sunrise <= sunset) return;

  constexpr float kAstroTwilightDeg = -18.0f;
  constexpr time_t kStepSeconds = 600;  // 10-minute scan between sunset and sunrise
  time_t prevT = sunset;
  float prevAlt = astroSunAltitudeDegrees(prevT, latitudeDegrees, longitudeDegrees) - kAstroTwilightDeg;

  for (time_t t = sunset + kStepSeconds; t <= sunrise; t += kStepSeconds) {
    const float curAlt = astroSunAltitudeDegrees(t, latitudeDegrees, longitudeDegrees) - kAstroTwilightDeg;
    if (prevAlt >= 0.0f && curAlt < 0.0f && astroDusk == 0) {
      const float frac = prevAlt / (prevAlt - curAlt);
      time_t est = prevT + static_cast<time_t>(frac * kStepSeconds);
      const float estAlt =
          astroSunAltitudeDegrees(est, latitudeDegrees, longitudeDegrees) - kAstroTwilightDeg;
      if (estAlt >= 0.0f) {
        est += static_cast<time_t>((estAlt / (estAlt - curAlt)) * (t - est));
      } else {
        est = prevT + static_cast<time_t>((prevAlt / (prevAlt - estAlt)) * (est - prevT));
      }
      astroDusk = est;
    } else if (prevAlt <= 0.0f && curAlt > 0.0f) {
      const float frac = -prevAlt / (curAlt - prevAlt);
      time_t est = prevT + static_cast<time_t>(frac * kStepSeconds);
      const float estAlt =
          astroSunAltitudeDegrees(est, latitudeDegrees, longitudeDegrees) - kAstroTwilightDeg;
      if (estAlt <= 0.0f) {
        est += static_cast<time_t>((-estAlt / (curAlt - estAlt)) * (t - est));
      } else {
        est = prevT + static_cast<time_t>((-prevAlt / (estAlt - prevAlt)) * (est - prevT));
      }
      astroDawn = est;
    }
    prevT = t;
    prevAlt = curAlt;
  }
}

float astroMoonAltitudeDegrees(time_t utc, double latitudeDegrees, double longitudeDegrees) {
  const double d = astroJulianDate(utc) - 2451545.0;
  const double l = toRadians(normalizeDegrees(218.316 + 13.176396 * d));
  const double m = toRadians(normalizeDegrees(134.963 + 13.064993 * d));
  const double f = toRadians(normalizeDegrees(93.272 + 13.229350 * d));
  const double lam = l + toRadians(6.289 * sin(m));
  const double beta = toRadians(5.128 * sin(f));
  const double eps = toRadians(23.439 - 0.00000036 * d);
  const double sinDec = sin(beta) * cos(eps) + cos(beta) * sin(eps) * sin(lam);
  const float decDeg = static_cast<float>(toDegrees(asin(fmax(-1.0, fmin(1.0, sinDec)))));
  const double raRad = atan2(sin(lam) * cos(eps) - tan(beta) * sin(eps), cos(lam));
  const float raHours = static_cast<float>(normalizeHours(toDegrees(raRad) / 15.0));
  return astroAltitudeDegrees(utc, latitudeDegrees, longitudeDegrees, raHours, decDeg);
}

void astroMoonRiseSet(time_t centerUtc, double latitudeDegrees, double longitudeDegrees,
                      time_t &moonrise, time_t &moonset) {
  moonrise = 0;
  moonset = 0;
  if (centerUtc <= 0) return;

  constexpr float kHorizonDeg = 0.125f;
  constexpr time_t kStepSeconds = 1200;  // 20-minute scan across 24h window
  const time_t start = centerUtc - 12 * 3600;
  const time_t end = centerUtc + 12 * 3600;

  time_t prevT = start;
  float prevAlt = astroMoonAltitudeDegrees(prevT, latitudeDegrees, longitudeDegrees) - kHorizonDeg;

  for (time_t t = start + kStepSeconds; t <= end; t += kStepSeconds) {
    const float curAlt = astroMoonAltitudeDegrees(t, latitudeDegrees, longitudeDegrees) - kHorizonDeg;
    if (prevAlt <= 0.0f && curAlt > 0.0f && moonrise == 0) {
      const float frac = -prevAlt / (curAlt - prevAlt);
      time_t est = prevT + static_cast<time_t>(frac * kStepSeconds);
      // 1-step linear refinement
      const float estAlt = astroMoonAltitudeDegrees(est, latitudeDegrees, longitudeDegrees) - kHorizonDeg;
      if (estAlt <= 0.0f) {
        const float f2 = -estAlt / (curAlt - estAlt);
        est = est + static_cast<time_t>(f2 * (t - est));
      } else {
        const float f2 = -prevAlt / (estAlt - prevAlt);
        est = prevT + static_cast<time_t>(f2 * (est - prevT));
      }
      moonrise = est;
    } else if (prevAlt >= 0.0f && curAlt < 0.0f && moonset == 0) {
      const float frac = prevAlt / (prevAlt - curAlt);
      time_t est = prevT + static_cast<time_t>(frac * kStepSeconds);
      const float estAlt = astroMoonAltitudeDegrees(est, latitudeDegrees, longitudeDegrees) - kHorizonDeg;
      if (estAlt >= 0.0f) {
        const float f2 = estAlt / (estAlt - curAlt);
        est = est + static_cast<time_t>(f2 * (t - est));
      } else {
        const float f2 = prevAlt / (prevAlt - estAlt);
        est = prevT + static_cast<time_t>(f2 * (est - prevT));
      }
      moonset = est;
    }
    prevT = t;
    prevAlt = curAlt;
  }
}

time_t astroParseIsoUtc(const char *text) {
  if (text == nullptr || strlen(text) < 16) {
    return 0;
  }
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  const int matched =
      sscanf(text, "%d-%d-%dT%d:%d:%d", &year, &month, &day, &hour, &minute, &second);
  if (matched < 5) {
    return 0;
  }
  if (matched == 5) {
    second = 0;
  }
  return static_cast<time_t>(daysFromCivil(year, month, day) * 86400LL +
                             hour * 3600 + minute * 60 + second);
}

void astroFormatPosixTz(float utcOffsetHours, char *out, size_t outSize) {
  if (outSize == 0) return;
  const long offsetSeconds = lroundf(utcOffsetHours * 3600.0f);
  if (offsetSeconds == 0) {
    snprintf(out, outSize, "UTC0");
    return;
  }
  // POSIX TZ sign is inverted relative to UTC offset: UTC-5 (EST) -> "UTC+5"
  const long posixSec = -offsetSeconds;
  const char sign = (posixSec >= 0) ? '+' : '-';
  const unsigned long mag = static_cast<unsigned long>(labs(posixSec));
  const unsigned long hh = mag / 3600UL;
  const unsigned long mm = (mag % 3600UL) / 60UL;
  const unsigned long ss = mag % 60UL;
  if (ss != 0) {
    snprintf(out, outSize, "UTC%c%lu:%02lu:%02lu", sign, hh, mm, ss);
  } else if (mm != 0) {
    snprintf(out, outSize, "UTC%c%lu:%02lu", sign, hh, mm);
  } else {
    snprintf(out, outSize, "UTC%c%lu", sign, hh);
  }
}

void astroApplyUtcOffset(float utcOffsetHours) {
  char tz[32];
  astroFormatPosixTz(utcOffsetHours, tz, sizeof(tz));
  setenv("TZ", tz, 1);
  tzset();
}

bool astroLocalTm(time_t timestamp, struct tm &out) {
  if (timestamp <= 0) return false;
  return localtime_r(&timestamp, &out) != nullptr;
}

int32_t astroLocalDateKey(time_t timestamp) {
  struct tm local;
  if (!astroLocalTm(timestamp, local)) return 0;
  return static_cast<int32_t>((local.tm_year + 1900) * 10000 +
                              (local.tm_mon + 1) * 100 +
                              local.tm_mday);
}

int8_t astroLocalMday(time_t timestamp) {
  struct tm local;
  if (!astroLocalTm(timestamp, local)) return -1;
  return static_cast<int8_t>(local.tm_mday);
}

uint8_t astroActiveNightIndex(const WeatherData &weather, time_t now) {
  if (!weather.valid || weather.nightCount == 0) return 0;
  if (now < 1700000000) return 0;

  const int32_t todayKey = astroLocalDateKey(now);
  if (todayKey > 0) {
    for (uint8_t d = 0; d < weather.nightCount && d < kForecastDays; ++d) {
      const NightForecast &n = weather.nights[d];
      if (!n.valid) continue;
      const int32_t sunsetKey = astroLocalDateKey(n.sunset);
      if (sunsetKey >= todayKey && (n.sunrise == 0 || n.sunrise > now)) {
        return d;
      }
    }
  }

  for (uint8_t d = 0; d < weather.nightCount && d < kForecastDays; ++d) {
    const NightForecast &n = weather.nights[d];
    if (n.valid && (n.sunrise == 0 || n.sunrise > now)) {
      return d;
    }
  }
  return 0;
}

time_t astroTonightSunset(const WeatherData &weather, time_t now) {
  if (weather.nightCount > 0) {
    const uint8_t idx = astroActiveNightIndex(weather, now);
    if (idx < weather.nightCount && weather.nights[idx].valid) {
      return weather.nights[idx].sunset;
    }
  }
  return 0;
}

time_t astroTonightSunrise(const WeatherData &weather, time_t now) {
  if (weather.nightCount > 0) {
    const uint8_t idx = astroActiveNightIndex(weather, now);
    if (idx < weather.nightCount && weather.nights[idx].valid) {
      return weather.nights[idx].sunrise;
    }
  }
  return 0;
}

uint8_t astroDaysUntil(time_t eventTime, time_t now) {
  if (eventTime <= now) return 0;
  struct tm evLocal;
  struct tm nowLocal;
  if (astroLocalTm(eventTime, evLocal) && astroLocalTm(now, nowLocal)) {
    const int64_t evDay = daysFromCivil(evLocal.tm_year + 1900,
                                        static_cast<unsigned>(evLocal.tm_mon + 1),
                                        static_cast<unsigned>(evLocal.tm_mday));
    const int64_t curDay = daysFromCivil(nowLocal.tm_year + 1900,
                                         static_cast<unsigned>(nowLocal.tm_mon + 1),
                                         static_cast<unsigned>(nowLocal.tm_mday));
    const int64_t diff = evDay - curDay;
    if (diff <= 0) return 0;
    return diff > 255 ? 255 : static_cast<uint8_t>(diff);
  }
  const time_t days = (eventTime - now + 86399) / 86400;
  return days > 255 ? 255 : static_cast<uint8_t>(days);
}

uint8_t astroBuildUpcomingEvents(time_t now, const AppSettings &settings,
                                 bool locationConfigured, UpcomingEvent *rows,
                                 uint8_t capacity) {
  uint8_t count = 0;
  struct tm local;
  if (!astroLocalTm(now, local)) return 0;
  const int currentYear = local.tm_year + 1900;
  for (uint8_t i = 0; i < kStaticEventCount && count < capacity; ++i) {
    const StaticEvent &event = kEvents[i];
    const int eventYear = event.year != 0 ? event.year : currentYear;
    time_t timestamp = eventTimestamp(event, eventYear, settings.utcOffsetHours);
    if (timestamp <= now && event.shower) {
      timestamp = eventTimestamp(event, currentYear + 1, settings.utcOffsetHours);
    }
    if (timestamp <= now) continue;
    rows[count++] = {event.name,
                     timestamp,
                     event.zhr,
                     event.shower,
                     event.regionTag,
                     isEventVisible(event, settings, locationConfigured)};
  }
  for (uint8_t i = 0; i < count; ++i) {
    for (uint8_t j = i + 1; j < count; ++j) {
      if (rows[j].timestamp < rows[i].timestamp) {
        const UpcomingEvent temp = rows[i];
        rows[i] = rows[j];
        rows[j] = temp;
      }
    }
  }
  return count;
}

void astroFormatLocalTime(time_t timestamp, char *out, size_t outSize, const char *format) {
  if (timestamp <= 0 || outSize == 0) {
    if (outSize > 0) out[0] = '\0';
    return;
  }
  struct tm local;
  if (localtime_r(&timestamp, &local) == nullptr) {
    out[0] = '\0';
    return;
  }
  strftime(out, outSize, format, &local);
}

void astroFormatClock(time_t timestamp, bool use24Hour, char *out, size_t outSize) {
  if (timestamp < 1700000000 || outSize == 0) {
    if (outSize > 0) snprintf(out, outSize, "--:--:--");
    return;
  }
  struct tm local;
  if (localtime_r(&timestamp, &local) == nullptr) {
    snprintf(out, outSize, "--:--:--");
    return;
  }
  if (use24Hour) {
    snprintf(out, outSize, "%02d:%02d:%02d", local.tm_hour, local.tm_min, local.tm_sec);
  } else {
    int hr12 = local.tm_hour % 12;
    if (hr12 == 0) hr12 = 12;
    const char suffix = (local.tm_hour >= 12) ? 'p' : 'a';
    snprintf(out, outSize, "%d:%02d:%02d%c", hr12, local.tm_min, local.tm_sec, suffix);
  }
}

void astroFormatShortTime(time_t timestamp, bool use24Hour, char *out, size_t outSize) {
  if (timestamp <= 0 || outSize == 0) {
    if (outSize > 0) snprintf(out, outSize, "--");
    return;
  }
  struct tm local;
  if (localtime_r(&timestamp, &local) == nullptr) {
    snprintf(out, outSize, "--");
    return;
  }
  if (use24Hour) {
    snprintf(out, outSize, "%02d:%02d", local.tm_hour, local.tm_min);
  } else {
    int hr12 = local.tm_hour % 12;
    if (hr12 == 0) hr12 = 12;
    const char suffix = (local.tm_hour >= 12) ? 'p' : 'a';
    snprintf(out, outSize, "%d:%02d%c", hr12, local.tm_min, suffix);
  }
}

void astroFormatHourAxis(time_t timestamp, bool use24Hour, char *out, size_t outSize) {
  if (timestamp <= 0 || outSize == 0) {
    if (outSize > 0) out[0] = '\0';
    return;
  }
  struct tm local;
  if (localtime_r(&timestamp, &local) == nullptr) {
    out[0] = '\0';
    return;
  }
  if (use24Hour) {
    snprintf(out, outSize, "%02d", local.tm_hour);
  } else {
    int hr12 = local.tm_hour % 12;
    if (hr12 == 0) hr12 = 12;
    const char suffix = (local.tm_hour >= 12) ? 'p' : 'a';
    snprintf(out, outSize, "%d%c", hr12, suffix);
  }
}
