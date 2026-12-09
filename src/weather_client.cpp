#include "weather_client.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <math.h>

#include "astro_math.h"

namespace {
constexpr uint32_t kHttpTimeoutMs = 15000;
constexpr size_t kMaxRawHours = 220;
constexpr uint8_t kMaxRawDays = 9;

// Keep large scratch buffers off the loopTask stack
WeatherData nextWeatherScratch;
time_t hourlyTimesScratch[kMaxRawHours];
time_t rawSunrisesScratch[kMaxRawDays];
time_t rawSunsetsScratch[kMaxRawDays];
char weatherUrlScratch[384];
JsonDocument weatherFilterDoc;
JsonDocument weatherResponseDoc;

void resetWeatherScratch(WeatherData &w) {
  w.valid = false;
  w.fetchedAt = 0;
  w.fetchedLocalMday = -1;
  w.fetchedLocalDateKey = 0;
  w.todaySunrise = 0;
  w.refreshedAfterSunrise = false;
  w.currentTemperatureC = NAN;
  w.currentHumidityPercent = NAN;
  w.currentFeelsLikeC = NAN;
  w.nightCount = 0;
  for (uint8_t d = 0; d < kForecastDays; ++d) {
    NightForecast &n = w.nights[d];
    n.valid = false;
    n.sunset = 0;
    n.sunrise = 0;
    n.astroDusk = 0;
    n.astroDawn = 0;
    n.moonrise = 0;
    n.moonset = 0;
    n.midpointUtc = 0;
    n.lowTempC = NAN;
    n.avgTempC = NAN;
    n.minDewSpreadC = NAN;
    n.avgWindKmh = NAN;
    n.avgCloudPercent = 0;
    n.primeTargetIndex = -1;
    n.primeTargetPeakTime = 0;
    n.primeTargetAltDeg = 0;
    n.binCount = 0;
  }
}

void setOptionalFloat(JsonVariantConst value, float &destination) {
  if (value.is<float>() || value.is<int>()) {
    destination = value.as<float>();
  }
}

time_t parseDateTime(JsonVariantConst value, int32_t apiUtcOffsetSeconds) {
  if (value.is<int64_t>()) {
    return static_cast<time_t>(value.as<int64_t>());
  }
  if (value.is<long>()) {
    return static_cast<time_t>(value.as<long>());
  }
  if (value.is<const char *>()) {
    const time_t parsed = astroParseIsoUtc(value.as<const char *>());
    return parsed > 0 ? (parsed - static_cast<time_t>(apiUtcOffsetSeconds)) : 0;
  }
  return 0;
}

bool beginHttpRequest(WiFiClient &client, HTTPClient &http, const char *url) {
  http.setTimeout(kHttpTimeoutMs);
  http.setReuse(false);
  if (!http.begin(client, url)) {
    Serial.printf("HTTP request initialization failed for URL: %s\n", url);
    return false;
  }
  http.useHTTP10(true);
  return true;
}

bool beginSecureRequest(WiFiClientSecure &client, HTTPClient &http, const char *url) {
  client.setInsecure();
  http.setTimeout(kHttpTimeoutMs);
  http.setReuse(false);
  if (!http.begin(client, url)) {
    Serial.printf("HTTPS request initialization failed for URL: %s\n", url);
    return false;
  }
  http.useHTTP10(true);
  return true;
}

time_t findNextSunrise(const time_t *sunrises, uint8_t dayCount, time_t sunset) {
  time_t best = 0;
  for (uint8_t i = 0; i < dayCount; ++i) {
    if (sunrises[i] > sunset && (best == 0 || sunrises[i] < best)) {
      best = sunrises[i];
    }
  }
  if (best == 0 || best - sunset > 18 * 3600 || best - sunset < 4 * 3600) {
    return sunset + 12 * 3600;
  }
  return best;
}
}  // namespace

bool weatherClientFetch(const AppSettings &settings, WeatherData &weather) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Weather fetch skipped: Wi-Fi is not connected.");
    return false;
  }

  snprintf(weatherUrlScratch, sizeof(weatherUrlScratch),
           "http://api.open-meteo.com/v1/forecast?latitude=%.5f&longitude=%.5f"
           "&current=temperature_2m,relative_humidity_2m,apparent_temperature"
           "&hourly=temperature_2m,dew_point_2m,cloud_cover,wind_speed_10m"
           "&daily=sunrise,sunset&forecast_days=8&past_days=1&timezone=auto&timeformat=unixtime",
           settings.latitude, settings.longitude);

  Serial.printf("Open-Meteo URL: %s\n", weatherUrlScratch);
  WiFiClient client;
  HTTPClient http;
  if (!beginHttpRequest(client, http, weatherUrlScratch)) return false;
  const int status = http.GET();
  Serial.printf("Open-Meteo HTTP status: %d\n", status);
  if (status != HTTP_CODE_OK) {
    Serial.printf("Weather request failed: HTTP %d (%s)\n", status,
                  http.errorToString(status).c_str());
    http.end();
    return false;
  }

  weatherFilterDoc.clear();
  weatherFilterDoc["utc_offset_seconds"] = true;
  weatherFilterDoc["current"]["temperature_2m"] = true;
  weatherFilterDoc["current"]["relative_humidity_2m"] = true;
  weatherFilterDoc["current"]["apparent_temperature"] = true;
  weatherFilterDoc["hourly"]["time"][0] = true;
  weatherFilterDoc["hourly"]["temperature_2m"][0] = true;
  weatherFilterDoc["hourly"]["dew_point_2m"][0] = true;
  weatherFilterDoc["hourly"]["cloud_cover"][0] = true;
  weatherFilterDoc["hourly"]["wind_speed_10m"][0] = true;
  weatherFilterDoc["daily"]["sunrise"][0] = true;
  weatherFilterDoc["daily"]["sunset"][0] = true;

  weatherResponseDoc.clear();
  const DeserializationError error = deserializeJson(
      weatherResponseDoc, http.getStream(), DeserializationOption::Filter(weatherFilterDoc));
  http.end();
  weatherFilterDoc.clear();
  if (error) {
    weatherResponseDoc.clear();
    Serial.printf("Weather JSON parsing failed: %s\n", error.c_str());
    return false;
  }

  resetWeatherScratch(nextWeatherScratch);
  WeatherData &next = nextWeatherScratch;
  const int32_t apiUtcOffsetSeconds =
      weatherResponseDoc["utc_offset_seconds"].is<int32_t>()
          ? weatherResponseDoc["utc_offset_seconds"].as<int32_t>()
          : static_cast<int32_t>(lroundf(settings.utcOffsetHours * 3600.0f));
  JsonObjectConst current = weatherResponseDoc["current"].as<JsonObjectConst>();
  setOptionalFloat(current["temperature_2m"], next.currentTemperatureC);
  setOptionalFloat(current["relative_humidity_2m"], next.currentHumidityPercent);
  setOptionalFloat(current["apparent_temperature"], next.currentFeelsLikeC);

  JsonArrayConst times = weatherResponseDoc["hourly"]["time"].as<JsonArrayConst>();
  JsonArrayConst temperatures = weatherResponseDoc["hourly"]["temperature_2m"].as<JsonArrayConst>();
  JsonArrayConst dewPoints = weatherResponseDoc["hourly"]["dew_point_2m"].as<JsonArrayConst>();
  JsonArrayConst clouds = weatherResponseDoc["hourly"]["cloud_cover"].as<JsonArrayConst>();
  JsonArrayConst winds = weatherResponseDoc["hourly"]["wind_speed_10m"].as<JsonArrayConst>();

  const size_t hourlyCount = min(kMaxRawHours, times.size());
  for (size_t i = 0; i < hourlyCount; ++i) {
    hourlyTimesScratch[i] = parseDateTime(times[i], apiUtcOffsetSeconds);
  }

  JsonArrayConst sunrisesArr = weatherResponseDoc["daily"]["sunrise"].as<JsonArrayConst>();
  JsonArrayConst sunsetsArr = weatherResponseDoc["daily"]["sunset"].as<JsonArrayConst>();
  const uint8_t rawDayCount =
      min(kMaxRawDays, static_cast<uint8_t>(min(sunrisesArr.size(), sunsetsArr.size())));
  for (uint8_t d = 0; d < rawDayCount; ++d) {
    rawSunrisesScratch[d] = parseDateTime(sunrisesArr[d], apiUtcOffsetSeconds);
    rawSunsetsScratch[d] = parseDateTime(sunsetsArr[d], apiUtcOffsetSeconds);
  }

  const time_t now = time(nullptr);
  const int32_t todayKey = (now >= 1700000000) ? astroLocalDateKey(now) : 0;
  uint8_t startDay = (rawDayCount > 1) ? 1 : 0;
  if (now >= 1700000000 && todayKey > 0) {
    bool found = false;
    for (uint8_t d = 0; d < rawDayCount; ++d) {
      if (rawSunsetsScratch[d] == 0) continue;
      const int32_t sunsetDayKey = astroLocalDateKey(rawSunsetsScratch[d]);
      const time_t endOfNight = findNextSunrise(rawSunrisesScratch, rawDayCount, rawSunsetsScratch[d]);
      if (sunsetDayKey >= todayKey && endOfNight > now) {
        startDay = d;
        found = true;
        break;
      }
    }
    if (!found) {
      for (uint8_t d = 0; d < rawDayCount; ++d) {
        if (rawSunsetsScratch[d] == 0) continue;
        const time_t endOfNight = findNextSunrise(rawSunrisesScratch, rawDayCount, rawSunsetsScratch[d]);
        if (endOfNight > now) {
          startDay = d;
          break;
        }
      }
    }
  }
  if (startDay < rawDayCount && rawSunrisesScratch[startDay] > 0) {
    next.todaySunrise = rawSunrisesScratch[startDay];
  }

  for (uint8_t offset = 0; offset < kForecastDays && (startDay + offset) < rawDayCount; ++offset) {
    const time_t sunset = rawSunsetsScratch[startDay + offset];
    if (sunset == 0) continue;
    const time_t sunrise = findNextSunrise(rawSunrisesScratch, rawDayCount, sunset);

    NightForecast &night = next.nights[next.nightCount];
    night.sunset = sunset;
    night.sunrise = sunrise;
    night.midpointUtc = sunset + (sunrise - sunset) / 2;
    astroTwilightWindow(sunset, sunrise, settings.latitude, settings.longitude,
                        night.astroDusk, night.astroDawn);
    astroMoonRiseSet(night.midpointUtc, settings.latitude, settings.longitude,
                     night.moonrise, night.moonset);

    float tempSum = 0.0f;
    float windSum = 0.0f;
    uint32_t cloudSum = 0;
    uint8_t tempSamples = 0;
    uint8_t windSamples = 0;
    float lowTemp = NAN;
    float minDewSpread = NAN;

    const time_t windowStart = sunset - 3599;
    const time_t windowEnd = sunrise + 3599;

    for (size_t idx = 0; idx < hourlyCount && night.binCount < kMaxNightHours; ++idx) {
      const time_t h = hourlyTimesScratch[idx];
      if (h == 0 || h < windowStart || h > windowEnd) continue;

      const uint8_t slot = night.binCount;
      night.binTime[slot] = h;

      float tempC = NAN;
      float dewC = NAN;
      float windKmh = NAN;
      setOptionalFloat(temperatures[idx], tempC);
      setOptionalFloat(dewPoints[idx], dewC);
      setOptionalFloat(winds[idx], windKmh);

      uint8_t cloudPct = 0;
      if (clouds[idx].is<uint8_t>() || clouds[idx].is<int>()) {
        cloudPct = min(static_cast<uint8_t>(100), clouds[idx].as<uint8_t>());
      }

      const float sunAlt = astroSunAltitudeDegrees(h, settings.latitude, settings.longitude);
      const float moonAlt = astroMoonAltitudeDegrees(h, settings.latitude, settings.longitude);

      night.binTempC[slot] = tempC;
      night.binDewPointC[slot] = dewC;
      night.binWindKmh[slot] = windKmh;
      night.binCloudPercent[slot] = cloudPct;
      night.binSunAltDeg[slot] =
          static_cast<int8_t>(lroundf(fmaxf(-90.0f, fminf(90.0f, sunAlt))));
      night.binMoonAltDeg[slot] =
          static_cast<int8_t>(lroundf(fmaxf(-90.0f, fminf(90.0f, moonAlt))));
      ++night.binCount;

      cloudSum += cloudPct;
      if (isfinite(tempC)) {
        tempSum += tempC;
        ++tempSamples;
        if (!isfinite(lowTemp) || tempC < lowTemp) lowTemp = tempC;
        if (isfinite(dewC)) {
          const float spread = tempC - dewC;
          if (!isfinite(minDewSpread) || spread < minDewSpread) {
            minDewSpread = spread;
          }
        }
      }
      if (isfinite(windKmh)) {
        windSum += windKmh;
        ++windSamples;
      }
    }

    if (night.binCount > 0) {
      night.valid = true;
      night.lowTempC = lowTemp;
      night.avgTempC = tempSamples > 0 ? (tempSum / tempSamples) : NAN;
      night.minDewSpreadC = minDewSpread;
      night.avgWindKmh = windSamples > 0 ? (windSum / windSamples) : NAN;
      night.avgCloudPercent = static_cast<uint8_t>(cloudSum / night.binCount);
      ++next.nightCount;
    }
  }

  weatherResponseDoc.clear();
  next.valid = next.nightCount > 0;
  const time_t fetchNow = time(nullptr);
  next.fetchedAt = fetchNow;
  if (fetchNow >= 1700000000) {
    next.fetchedLocalMday = astroLocalMday(fetchNow);
    next.fetchedLocalDateKey = astroLocalDateKey(fetchNow);
    next.refreshedAfterSunrise = (next.todaySunrise > 0 && fetchNow >= next.todaySunrise);
  } else {
    next.fetchedLocalMday = -1;
    next.fetchedLocalDateKey = 0;
    next.refreshedAfterSunrise = false;
  }
  if (!next.valid) {
    Serial.println("Weather response did not contain usable 7-day nightly data.");
    return false;
  }

  weather = next;
  char tonightDate[16] = "--";
  astroFormatLocalTime(weather.nights[0].sunset, tonightDate, sizeof(tonightDate), "%a %b %d");
  Serial.printf("Open-Meteo parsed current temperature: %.1f C (%.1f F), %u nights loaded (Tonight: %s, mday=%d).\n",
                weather.currentTemperatureC,
                weather.currentTemperatureC * 9.0f / 5.0f + 32.0f,
                weather.nightCount,
                tonightDate,
                static_cast<int>(weather.fetchedLocalMday));
  return true;
}

bool weatherClientFetchEvents(const AppSettings &settings, DynamicEvent &event) {
  if (settings.eventsUrl[0] == '\0') return false;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Event fetch skipped: Wi-Fi is not connected.");
    return false;
  }

  WiFiClientSecure client;
  HTTPClient http;
  if (!beginSecureRequest(client, http, settings.eventsUrl)) return false;
  const int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("Event request failed with HTTP status %d.\n", status);
    http.end();
    return false;
  }

  weatherResponseDoc.clear();
  const DeserializationError error = deserializeJson(weatherResponseDoc, http.getStream());
  http.end();
  if (error) {
    weatherResponseDoc.clear();
    Serial.printf("Event JSON parsing failed: %s\n", error.c_str());
    return false;
  }

  JsonArrayConst events = weatherResponseDoc["events"].as<JsonArrayConst>();
  DynamicEvent next;
  const time_t now = time(nullptr);
  time_t soonest = 0;
  for (JsonObjectConst item : events) {
    const char *name = item["name"] | "";
    const char *date = item["date"] | "";
    const time_t timestamp = astroParseIsoUtc(date);
    if (name[0] == '\0' || timestamp <= now || (soonest != 0 && timestamp >= soonest)) continue;
    soonest = timestamp;
    strlcpy(next.name, name, sizeof(next.name));
    next.timestamp = timestamp;
    next.valid = true;
  }
  weatherResponseDoc.clear();
  if (!next.valid) {
    Serial.println("Event JSON contained no future events with name and ISO date.");
    return false;
  }
  event = next;
  return true;
}
