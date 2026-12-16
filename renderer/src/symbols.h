#pragma once
// Renderer folder inclusion point for the shared SWAT address registry
// (shared/swat_symbols.h — the single source of truth, also used by the ASI).
#include "swat_symbols.h"
#include "common.h"   // Readable

// The one exe global the renderer itself reads (frontend InMissionNow).
static inline uint8_t* SwatEnginePtr() {
    return Readable((void*)SWAT_G_ENGINE, 4) ? *(uint8_t**)SWAT_G_ENGINE : nullptr;
}
