#pragma once

#include "app_state.h"

bool configManagerLoad(AppSettings &settings, uint64_t &favorites);
void configManagerSaveLocation(const AppSettings &settings);
void configManagerSaveUnits(bool useFahrenheit);
void configManagerSaveTimeFormat(bool use24Hour);
void configManagerSaveTheme(uint8_t themeId);
void configManagerSaveBortle(uint8_t bortleClass);
void configManagerSaveBacklight(uint8_t backlightPct);
void configManagerSaveAutoNight(bool autoNightMode);
bool configManagerConnectWifi();
bool configManagerStartWifiPortal(bool clearSavedCredentials);
void configManagerSaveFavorites(uint64_t favorites);
void configManagerReset();
