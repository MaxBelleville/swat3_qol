#pragma once
#include "common.h"

// Called by the frontend when the game hands over its window
// (SetCooperativeLevel). First window wins: dispatched once to the
// ASI-registered callback if one is registered, otherwise to the
// legacy in-renderer HooksInstall (phase 1 fallback; removed in phase 2
// when hooks/qol move into the ASI).
void RendererNoteWindow(HWND hwnd);
