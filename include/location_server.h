#pragma once

#include "app_state.h"

using LocationSavedCallback = void (*)();

void locationServerBegin(AppState *state, LocationSavedCallback onSaved);
void locationServerStop();
void locationServerHandleClient();
bool locationServerRunning();
