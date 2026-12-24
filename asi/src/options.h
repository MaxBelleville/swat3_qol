#pragma once
#include "common.h"

// Pages in the game's options menu (options.cpp): GRAPHICS / CONTROLLER / CONTROLLER BUTTONS
// pages, the custom mission list, and the "swopt ..." console commands behind them.
// Ported from upstream main's renderer options.cpp, adapted to the ASI/renderer split:
// graphics settings are renderer-owned, so the GRAPHICS page writes swat3d11.ini and they
// apply next launch (ASI-owned draw distance / field of view apply at once).
namespace menu {
void Init();
void Frame();                            // per frame
bool HandleLine(const char* s);          // a "swopt ..." line; true = handled here
void Typed(const char* s);               // swopt handled, else run as a game console command
void* Detour(uintptr_t at, const char* expect, int n, void* hook);   // see options.cpp
}
