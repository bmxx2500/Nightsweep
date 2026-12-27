#pragma once
#include "tweaks.h"

std::vector<Tweak> MiscTweaks();  // how Windows looks and behaves, switched and put back like the Boost settings

/* Turn-off timer. Windows does the counting, so it carries on if Nightsweep is closed. */
bool ShutdownIn(int minutes);  // apps with unsaved work can still stop it
bool StopShutdown();
int ShutdownSecondsLeft();  // 0 when no timer is set

bool BatteryReport(std::stop_token st);  // makes Windows' own battery report and opens it
