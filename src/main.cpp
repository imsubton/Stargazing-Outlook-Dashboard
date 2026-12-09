#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "app_state.h"
#include "astro_math.h"
#include "config_manager.h"
#include "location_server.h"
#include "ui_screens.h"
#include "weather_client.h"

SET_LOOP_TASK_STACK_SIZE(16384);

namespace {
constexpr uint8_t kBacklightPin = 21;
constexpr uint8_t kBootButtonPin = 0;
constexpr uint32_t kWeatherRefreshMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kRolloverRetryMs = 60UL * 1000UL;
constexpr uint32_t kEventRefreshMs = 30UL * 60UL * 1000UL;
constexpr uint32_t kTargetRotationMs = 15000;
constexpr uint32_t kClockIntervalMs = 1000;
constexpr uint32_t kButtonDebounceMs = 45;
constexpr uint32_t kPortalHoldMs = 3000;

AppState app;
bool lastRawButtonState = HIGH;
bool debouncedButtonState = HIGH;
uint32_t lastRawButtonChangeMs = 0;
uint32_t buttonPressedMs = 0;
bool longPressHandled = false;
bool wasWifiConnected = false;
bool needsFullRender = true;
uint32_t lastClockUpdateMs = 0;
uint32_t lastRolloverFetchAttemptMs = 0;
time_t lastRolloverCheckedSec = 0;
uint8_t savedNormalTheme = 0;
bool firstTelemetryLogged = false;
bool autoNightInitialized = false;
bool lastAutoDarkState = false;

void logStackAndHeap(const char *stage) {
  Serial.printf("[Telemetry] %s | loopTask stack high-water mark: %u bytes free | Free heap: %u bytes\n",
                stage,
                static_cast<unsigned int>(uxTaskGetStackHighWaterMark(NULL)),
                static_cast<unsigned int>(ESP.getFreeHeap()));
}

void applyBacklight() {
  const bool redMode = app.nightVision || (app.settings.themeId == 3);
  uint8_t pct = app.settings.backlightPct;
  if (pct < 15) pct = 15;
  if (pct > 100) pct = 100;
  if (redMode) {
    pct = max(static_cast<uint8_t>(10), static_cast<uint8_t>(pct / 3));
  }
  const uint8_t duty = static_cast<uint8_t>((static_cast<uint16_t>(pct) * 255U) / 100U);
  analogWrite(kBacklightPin, duty);
}

void updateAutoNightMode(bool forceEvaluate) {
  if (!app.settings.autoNightMode || app.settings.themeId == 3) return;
  const time_t now = time(nullptr);
  if (now < 1700000000) return;

  bool isDarkNow = false;
  if (app.weather.valid && app.weather.nightCount > 0 &&
      app.weather.nights[0].sunset > 0 && app.weather.nights[0].sunrise > 0) {
    const bool beforeTodaySunrise =
        (app.weather.todaySunrise > 0 && now < app.weather.todaySunrise &&
         astroLocalDateKey(now) == astroLocalDateKey(app.weather.todaySunrise));
    const bool inTonightWindow =
        (now >= app.weather.nights[0].sunset && now <= app.weather.nights[0].sunrise);
    isDarkNow = beforeTodaySunrise || inTonightWindow;
  } else if (app.locationConfigured) {
    isDarkNow = (astroSunAltitudeDegrees(now, app.settings.latitude, app.settings.longitude) < -0.833f);
  } else {
    return;
  }

  if (!autoNightInitialized || forceEvaluate) {
    autoNightInitialized = true;
    lastAutoDarkState = isDarkNow;
    if (!app.nightVisionManualOverride && app.nightVision != isDarkNow) {
      app.nightVision = isDarkNow;
      applyBacklight();
      needsFullRender = true;
      Serial.printf("[Auto-Night] Initial state -> %s\n", isDarkNow ? "Night Vision Red" : "Day Theme");
    }
    return;
  }

  if (isDarkNow != lastAutoDarkState) {
    lastAutoDarkState = isDarkNow;
    app.nightVisionManualOverride = false;
    if (app.nightVision != isDarkNow) {
      app.nightVision = isDarkNow;
      applyBacklight();
      needsFullRender = true;
      Serial.printf("[Auto-Night] Sunset/Sunrise transition -> %s\n",
                    isDarkNow ? "Night Vision Red" : "Day Theme");
    }
  }
}

void syncClock() {
  char tz[32];
  astroFormatPosixTz(app.settings.utcOffsetHours, tz, sizeof(tz));
  configTzTime(tz, "pool.ntp.org", "time.nist.gov");
  Serial.printf("Clock timezone set to %s (UTC%+.2fh)\n", tz, app.settings.utcOffsetHours);
}

void clearNightSlot(NightForecast &n) {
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

bool advanceExpiredNights(time_t now) {
  if (!app.weather.valid || app.weather.nightCount <= 1 || now < 1700000000) {
    return false;
  }
  const uint8_t activeIdx = astroActiveNightIndex(app.weather, now);
  if (activeIdx == 0 || activeIdx >= app.weather.nightCount) {
    return false;
  }

  // Preserve the newly active day's morning sunrise before shifting nights down
  const time_t newTodaySunrise = app.weather.nights[activeIdx - 1].sunrise;
  const uint8_t remaining = app.weather.nightCount - activeIdx;
  for (uint8_t i = 0; i < remaining; ++i) {
    app.weather.nights[i] = app.weather.nights[i + activeIdx];
  }
  for (uint8_t i = remaining; i < kForecastDays; ++i) {
    clearNightSlot(app.weather.nights[i]);
  }
  app.weather.nightCount = remaining;
  if (newTodaySunrise > 0) {
    app.weather.todaySunrise = newTodaySunrise;
    app.weather.refreshedAfterSunrise = (now >= newTodaySunrise);
  }
  if (app.selectedDayIndex >= activeIdx) {
    app.selectedDayIndex -= activeIdx;
  } else {
    app.selectedDayIndex = 0;
  }
  if (app.selectedDayIndex >= app.weather.nightCount) {
    app.selectedDayIndex = 0;
  }
  app.selectedWeatherBar = 0;
  Serial.printf("[Rollover] Advanced cached forecast by %u day(s) (%u nights remaining).\n",
                activeIdx, app.weather.nightCount);
  return true;
}

void updateWeather(bool force) {
  if (!app.locationConfigured) {
    if (force) Serial.println("Weather fetch skipped: location not configured yet.");
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    if (force) Serial.println("Weather fetch skipped: Wi-Fi not connected.");
    return;
  }
  if (!force && app.lastWeatherFetchMs != 0 &&
      millis() - app.lastWeatherFetchMs < kWeatherRefreshMs) {
    return;
  }
  app.lastWeatherFetchMs = millis();
  if (weatherClientFetch(app.settings, app.weather)) {
    lastRolloverFetchAttemptMs = 0;
    astroUpdatePrimeTargets(app);
    if (app.selectedDayIndex >= app.weather.nightCount) {
      app.selectedDayIndex = 0;
      app.selectedWeatherBar = 0;
    }
    updateAutoNightMode(false);
    if (!firstTelemetryLogged) {
      logStackAndHeap("After first weather & astronomy update");
    }
    needsFullRender = true;
  }
}

void checkDayRollover() {
  const time_t now = time(nullptr);
  if (now < 1700000000 || now == lastRolloverCheckedSec) {
    return;
  }
  lastRolloverCheckedSec = now;

  if (!app.locationConfigured || !app.weather.valid) {
    return;
  }

  const int8_t currentMday = astroLocalMday(now);
  const int32_t currentDateKey = astroLocalDateKey(now);
  if (currentMday < 0 || currentDateKey <= 0) {
    return;
  }

  const bool newCalendarDay =
      (app.weather.fetchedLocalMday != currentMday) ||
      (app.weather.fetchedLocalDateKey != currentDateKey);
  const bool passedSunrise =
      (app.weather.todaySunrise > 0 && now >= app.weather.todaySunrise &&
       !app.weather.refreshedAfterSunrise);
  const bool firstNightExpired =
      (app.weather.nightCount > 0 && app.weather.nights[0].valid &&
       ((app.weather.nights[0].sunset > 0 &&
         astroLocalDateKey(app.weather.nights[0].sunset) < currentDateKey) ||
        (app.weather.nights[0].sunrise > 0 && now >= app.weather.nights[0].sunrise)));

  if (!newCalendarDay && !passedSunrise && !firstNightExpired) {
    return;
  }

  // Advance cached active day immediately so UI shows current date even before HTTP finishes
  if (advanceExpiredNights(now)) {
    astroUpdatePrimeTargets(app);
    updateAutoNightMode(false);
    needsFullRender = true;
  }

  // Trigger a fresh Open-Meteo fetch (rate-limited on transient failures)
  const uint32_t nowMs = millis();
  if (WiFi.status() == WL_CONNECTED &&
      (lastRolloverFetchAttemptMs == 0 || nowMs - lastRolloverFetchAttemptMs >= kRolloverRetryMs)) {
    lastRolloverFetchAttemptMs = nowMs;
    Serial.printf("[Rollover] Refreshing weather (dayChange=%d sunrisePassed=%d stale=%d, mday %d->%d)\n",
                  newCalendarDay ? 1 : 0, passedSunrise ? 1 : 0, firstNightExpired ? 1 : 0,
                  static_cast<int>(app.weather.fetchedLocalMday), static_cast<int>(currentMday));
    updateWeather(true);
  }
}

void updateEvents(bool force) {
  if (app.settings.eventsUrl[0] == '\0' || WiFi.status() != WL_CONNECTED ||
      time(nullptr) < 1700000000) {
    return;
  }
  if (!force && app.lastEventFetchMs != 0 &&
      millis() - app.lastEventFetchMs < kEventRefreshMs) {
    return;
  }
  DynamicEvent event;
  if (weatherClientFetchEvents(app.settings, event)) {
    app.dynamicEvent = event;
    needsFullRender = true;
  }
  app.lastEventFetchMs = millis();
}

void onLocationSaved() {
  app.locationConfigured = true;
  app.nightVisionManualOverride = false;
  autoNightInitialized = false;
  if (app.settings.themeId == 3) {
    app.nightVision = true;
  } else {
    savedNormalTheme = app.settings.themeId;
    app.nightVision = false;
  }
  applyBacklight();
  syncClock();
  app.lastWeatherFetchMs = 0;
  app.lastEventFetchMs = 0;
  lastRolloverFetchAttemptMs = 0;
  lastRolloverCheckedSec = 0;
  updateWeather(true);
  astroUpdatePrimeTargets(app);
  updateAutoNightMode(true);
  if (app.settings.eventsUrl[0] != '\0') {
    updateEvents(true);
  }
  needsFullRender = true;
}

void onWifiConnected() {
  wasWifiConnected = true;
  Serial.printf("Wi-Fi connected to '%s', IP: %s\n",
                WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  syncClock();
  locationServerBegin(&app, onLocationSaved);

  const uint32_t waitStarted = millis();
  while (WiFi.status() == WL_CONNECTED && time(nullptr) < 1700000000 &&
         millis() - waitStarted < 3000) {
    locationServerHandleClient();
    delay(50);
  }

  updateAutoNightMode(true);
  if (app.locationConfigured) {
    updateWeather(true);
  } else {
    Serial.printf("Location not set yet. Open http://stargazer.local or http://%s/\n",
                  WiFi.localIP().toString().c_str());
  }
  needsFullRender = true;
}

void openWifiPortal(bool clearSavedCredentials) {
  locationServerStop();
  wasWifiConnected = false;
  if (configManagerStartWifiPortal(clearSavedCredentials) &&
      WiFi.status() == WL_CONNECTED) {
    onWifiConnected();
  }
  needsFullRender = true;
}

void handleBootButton() {
  const bool raw = digitalRead(kBootButtonPin);
  const uint32_t now = millis();
  if (raw != lastRawButtonState) {
    lastRawButtonState = raw;
    lastRawButtonChangeMs = now;
  }
  if (now - lastRawButtonChangeMs >= kButtonDebounceMs && raw != debouncedButtonState) {
    debouncedButtonState = raw;
    if (debouncedButtonState == LOW) {
      buttonPressedMs = now;
      longPressHandled = false;
    } else {
      if (!longPressHandled) {
        if (app.nightVision || app.settings.themeId == 3) {
          app.nightVision = false;
          if (app.settings.themeId == 3) {
            app.settings.themeId = savedNormalTheme;
          }
        } else {
          savedNormalTheme = app.settings.themeId;
          app.nightVision = true;
        }
        app.nightVisionManualOverride = true;
        applyBacklight();
        needsFullRender = true;
      }
      longPressHandled = false;
    }
  }
  if (debouncedButtonState == LOW && !longPressHandled &&
      now - buttonPressedMs >= kPortalHoldMs) {
    longPressHandled = true;
    Serial.println("BOOT held 3s: opening Wi-Fi setup portal...");
    openWifiPortal(false);
  }
}

void handleUiAction(UiAction action) {
  switch (action) {
    case UiAction::SaveFavorites:
      configManagerSaveFavorites(app.favoriteMask);
      astroUpdatePrimeTargets(app);
      break;
    case UiAction::ToggleUnits:
      app.settings.useFahrenheit = !app.settings.useFahrenheit;
      configManagerSaveUnits(app.settings.useFahrenheit);
      Serial.printf("Units toggled to %s\n", app.settings.useFahrenheit ? "F/mph" : "C/kmh");
      needsFullRender = true;
      break;
    case UiAction::ToggleTimeFormat:
      app.settings.use24Hour = !app.settings.use24Hour;
      configManagerSaveTimeFormat(app.settings.use24Hour);
      Serial.printf("Time format toggled to %s\n", app.settings.use24Hour ? "24h" : "12h");
      needsFullRender = true;
      break;
    case UiAction::CycleBortle:
      app.settings.bortleClass = (app.settings.bortleClass % 9) + 1;
      configManagerSaveBortle(app.settings.bortleClass);
      astroUpdatePrimeTargets(app);
      Serial.printf("Bortle class set to %u\n", app.settings.bortleClass);
      needsFullRender = true;
      break;
    case UiAction::CycleBrightness: {
      if (app.settings.backlightPct < 50) {
        app.settings.backlightPct = 50;
      } else if (app.settings.backlightPct < 80) {
        app.settings.backlightPct = 80;
      } else if (app.settings.backlightPct < 100) {
        app.settings.backlightPct = 100;
      } else {
        app.settings.backlightPct = 20;
      }
      configManagerSaveBacklight(app.settings.backlightPct);
      applyBacklight();
      Serial.printf("Backlight set to %u%%\n", app.settings.backlightPct);
      needsFullRender = true;
      break;
    }
    case UiAction::ToggleAutoNight:
      app.settings.autoNightMode = !app.settings.autoNightMode;
      configManagerSaveAutoNight(app.settings.autoNightMode);
      app.nightVisionManualOverride = false;
      autoNightInitialized = false;
      if (app.settings.autoNightMode) {
        updateAutoNightMode(true);
      }
      Serial.printf("Auto-Night Vision %s\n", app.settings.autoNightMode ? "ON" : "OFF");
      needsFullRender = true;
      break;
    case UiAction::CycleTheme: {
      const uint8_t current = app.nightVision ? 3 : app.settings.themeId;
      app.settings.themeId = (current + 1) % kThemeCount;
      app.nightVision = (app.settings.themeId == 3);
      app.nightVisionManualOverride = true;
      if (app.settings.themeId < 3) savedNormalTheme = app.settings.themeId;
      configManagerSaveTheme(app.settings.themeId);
      applyBacklight();
      Serial.printf("Theme switched to %u\n", app.settings.themeId);
      needsFullRender = true;
      break;
    }
    case UiAction::RefreshWeather:
      Serial.println("Manual refresh requested from Settings.");
      updateWeather(true);
      if (app.settings.eventsUrl[0] != '\0') {
        updateEvents(true);
      }
      needsFullRender = true;
      break;
    case UiAction::ChangeWifi:
      Serial.println("Change Wi-Fi requested from Settings: clearing Wi-Fi credentials...");
      openWifiPortal(true);
      break;
    case UiAction::FetchEvents:
      updateEvents(true);
      break;
    case UiAction::None:
      break;
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kBootButtonPin, INPUT_PULLUP);
  uiInit();

  uint64_t favorites = 0;
  app.locationConfigured = configManagerLoad(app.settings, favorites);
  const uint64_t mask = (kTargetCount >= 64) ? ~0ULL : ((1ULL << kTargetCount) - 1ULL);
  app.favoriteMask = favorites & mask;
  if (app.settings.themeId < 3) {
    savedNormalTheme = app.settings.themeId;
  } else {
    app.nightVision = true;
  }
  applyBacklight();

  if (!app.locationConfigured) {
    app.settings.latitude = 0.0f;
    app.settings.longitude = 0.0f;
    app.settings.utcOffsetHours = 0.0f;
  }
  astroApplyUtcOffset(app.settings.utcOffsetHours);

  if (configManagerConnectWifi() && WiFi.status() == WL_CONNECTED) {
    onWifiConnected();
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.reconnect();
  }

  needsFullRender = true;
  Serial.println("Stargazing Outlook Dashboard ready.");
}

void loop() {
  handleBootButton();

  const bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  if (wifiConnected && !wasWifiConnected) {
    onWifiConnected();
  } else if (!wifiConnected) {
    if (wasWifiConnected) {
      wasWifiConnected = false;
      locationServerStop();
      needsFullRender = true;
    }
    static uint32_t lastReconnectMs = 0;
    if (millis() - lastReconnectMs >= 30000) {
      lastReconnectMs = millis();
      WiFi.reconnect();
    }
  }

  locationServerHandleClient();

  uint16_t x, y;
  if (uiPollTouch(x, y)) {
    const AppScreen prevScreen = app.screen;
    const uint8_t prevDay = app.selectedDayIndex;
    const uint8_t prevBar = app.selectedWeatherBar;
    const uint8_t prevTarget = app.targetIndex;
    const uint64_t prevFavs = app.favoriteMask;
    const uint8_t prevEventPage = app.eventPage;
    const UiAction action = uiHandleTouch(app, x, y);
    handleUiAction(action);
    if (app.screen != prevScreen || app.selectedDayIndex != prevDay ||
        app.selectedWeatherBar != prevBar || app.targetIndex != prevTarget ||
        app.favoriteMask != prevFavs || app.eventPage != prevEventPage ||
        action != UiAction::None) {
      needsFullRender = true;
    }
  }

  checkDayRollover();
  updateWeather(false);
  if (app.screen == AppScreen::Events) updateEvents(false);

  const uint32_t now = millis();
  if (app.screen == AppScreen::Targets && now - app.lastTargetRotateMs >= kTargetRotationMs) {
    app.lastTargetRotateMs = now;
    uint8_t visible[kTargetCount];
    const uint8_t visibleCount =
        astroBuildVisibleTargets(app, time(nullptr), visible, kTargetCount);
    if (visibleCount > 0) {
      uint8_t curPos = 0;
      for (uint8_t i = 0; i < visibleCount; ++i) {
        if (visible[i] == app.targetIndex) {
          curPos = i;
          break;
        }
      }
      const uint8_t prevTarget = app.targetIndex;
      for (uint8_t offset = 1; offset <= visibleCount; ++offset) {
        const uint8_t candidate = visible[(curPos + offset) % visibleCount];
        if (app.favoriteMask & (1ULL << candidate)) {
          app.targetIndex = candidate;
          break;
        }
      }
      if (app.targetIndex != prevTarget) {
        needsFullRender = true;
      }
    }
  }

  if (needsFullRender) {
    uiRender(app);
    needsFullRender = false;
    app.lastRenderMs = now;
    lastClockUpdateMs = now;
    if (app.weather.valid && !firstTelemetryLogged) {
      firstTelemetryLogged = true;
      logStackAndHeap("After first full UI render");
    }
  } else if (now - lastClockUpdateMs >= kClockIntervalMs) {
    updateAutoNightMode(false);
    if (needsFullRender) {
      uiRender(app);
      needsFullRender = false;
      app.lastRenderMs = now;
    } else {
      uiUpdateClock(app);
    }
    lastClockUpdateMs = now;
  }
  delay(10);
}
