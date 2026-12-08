#pragma once

#include "app_state.h"

enum class UiAction : uint8_t {
  None,
  SaveFavorites,
  ToggleUnits,
  ToggleTimeFormat,
  CycleBortle,
  CycleBrightness,
  ToggleAutoNight,
  CycleTheme,
  RefreshWeather,
  ChangeWifi,
  FetchEvents
};

void uiInit();
void uiShowSetupScreen();
bool uiPollTouch(uint16_t &x, uint16_t &y);
void uiRender(const AppState &state);
void uiUpdateClock(const AppState &state);
UiAction uiHandleTouch(AppState &state, uint16_t x, uint16_t y);
