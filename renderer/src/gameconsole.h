#pragma once
#include "common.h"

// Registers qol_* commands in the game's own developer console (the one with
// showconsole/help/listents/...), so QoL features can be toggled and inspected
// from inside a mission. Installed at DLL load; see gameconsole.cpp.
void ConsoleInstall();
