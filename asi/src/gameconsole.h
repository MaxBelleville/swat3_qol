#pragma once
#include "common.h"

// Registers qol_* commands in the game's own developer console (the one with
// showconsole/help/listents/...), so QoL features can be toggled and inspected
// from inside a mission. Installed at DLL load; see gameconsole.cpp.
void ConsoleInstall();

// Print a line into the game's console from outside command handling (e.g. the
// message-box hook reporting a suppressed game dialog). No-op unless a console
// object was seen recently. Always also appears in swat3d11.log via the caller.
void ConsoleNotice(const char* msg);
