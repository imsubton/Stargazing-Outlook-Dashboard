#include "config_manager.h"

#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>

#include "ui_screens.h"

namespace {
constexpr char kNamespace[] = "stargaze";
constexpr char kApName[] = "Stargazing-Setup";
constexpr uint32_t kPortalTimeoutSeconds = 300;

Preferences preferences;

uint8_t clampBortle(uint8_t b) {
  return b < 1 ? 1 : (b > 9 ? 9 : b);
}

uint8_t clampBacklight(uint8_t pct) {
  return pct < 15 ? 15 : (pct > 100 ? 100 : pct);
}
}  // namespace

bool configManagerLoad(AppSettings &settings, uint64_t &favorites) {
  preferences.begin(kNamespace, true);
  const bool hasLocation = preferences.isKey("lat") && preferences.isKey("lon") &&
                           preferences.isKey("utc");
  settings.latitude = preferences.getFloat("lat", settings.latitude);
  settings.longitude = preferences.getFloat("lon", settings.longitude);
  settings.utcOffsetHours = preferences.getFloat("utc", settings.utcOffsetHours);
  settings.useFahrenheit = preferences.getBool("useF", true);
  settings.use24Hour = preferences.getBool("use24h", false);
  const uint8_t savedTheme = preferences.getUChar("themeId", 0);
  settings.themeId = savedTheme < kThemeCount ? savedTheme : 0;
  settings.bortleClass = clampBortle(preferences.getUChar("bortle", 5));
  settings.backlightPct = clampBacklight(preferences.getUChar("blPct", 80));
  settings.autoNightMode = preferences.getBool("autoNV", true);
  const String events = preferences.getString("events", "");
  strlcpy(settings.eventsUrl, events.c_str(), sizeof(settings.eventsUrl));
  if (preferences.isKey("favs64")) {
    favorites = preferences.getULong64("favs64", 0ULL);
  } else {
    favorites = static_cast<uint64_t>(preferences.getUInt("favs", 0));
  }
  preferences.end();

  return hasLocation && settings.latitude >= -90.0f && settings.latitude <= 90.0f &&
         settings.longitude >= -180.0f && settings.longitude <= 180.0f &&
         settings.utcOffsetHours >= -12.0f && settings.utcOffsetHours <= 14.0f;
}

void configManagerSaveLocation(const AppSettings &settings) {
  preferences.begin(kNamespace, false);
  preferences.putFloat("lat", settings.latitude);
  preferences.putFloat("lon", settings.longitude);
  preferences.putFloat("utc", settings.utcOffsetHours);
  preferences.putBool("useF", settings.useFahrenheit);
  preferences.putBool("use24h", settings.use24Hour);
  preferences.putUChar("themeId", settings.themeId < kThemeCount ? settings.themeId : 0);
  preferences.putUChar("bortle", clampBortle(settings.bortleClass));
  preferences.putUChar("blPct", clampBacklight(settings.backlightPct));
  preferences.putBool("autoNV", settings.autoNightMode);
  preferences.putString("events", settings.eventsUrl);
  preferences.end();
}

void configManagerSaveUnits(bool useFahrenheit) {
  preferences.begin(kNamespace, false);
  preferences.putBool("useF", useFahrenheit);
  preferences.end();
}

void configManagerSaveTimeFormat(bool use24Hour) {
  preferences.begin(kNamespace, false);
  preferences.putBool("use24h", use24Hour);
  preferences.end();
}

void configManagerSaveTheme(uint8_t themeId) {
  preferences.begin(kNamespace, false);
  preferences.putUChar("themeId", themeId < kThemeCount ? themeId : 0);
  preferences.end();
}

void configManagerSaveBortle(uint8_t bortleClass) {
  preferences.begin(kNamespace, false);
  preferences.putUChar("bortle", clampBortle(bortleClass));
  preferences.end();
}

void configManagerSaveBacklight(uint8_t backlightPct) {
  preferences.begin(kNamespace, false);
  preferences.putUChar("blPct", clampBacklight(backlightPct));
  preferences.end();
}

void configManagerSaveAutoNight(bool autoNightMode) {
  preferences.begin(kNamespace, false);
  preferences.putBool("autoNV", autoNightMode);
  preferences.end();
}

bool configManagerConnectWifi() {
  WiFiManager manager;
  manager.setConfigPortalTimeout(kPortalTimeoutSeconds);
  manager.setConnectTimeout(20);

  uiShowSetupScreen();
  return manager.autoConnect(kApName);
}

bool configManagerStartWifiPortal(bool clearSavedCredentials) {
  WiFiManager manager;
  manager.setConfigPortalTimeout(kPortalTimeoutSeconds);
  manager.setConnectTimeout(20);
  if (clearSavedCredentials) {
    manager.resetSettings();
  }

  uiShowSetupScreen();
  return manager.startConfigPortal(kApName);
}

void configManagerSaveFavorites(uint64_t favorites) {
  preferences.begin(kNamespace, false);
  preferences.putULong64("favs64", favorites);
  preferences.end();
}

void configManagerReset() {
  preferences.begin(kNamespace, false);
  preferences.clear();
  preferences.end();
  WiFiManager manager;
  manager.resetSettings();
}
