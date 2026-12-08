#pragma once

#include "app_state.h"

bool weatherClientFetch(const AppSettings &settings, WeatherData &weather);
bool weatherClientFetchEvents(const AppSettings &settings, DynamicEvent &event);
