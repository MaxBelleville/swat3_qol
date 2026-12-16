#pragma once
#include "common.h"

// Called by the frontend when the game hands over its window
// (SetCooperativeLevel). First window wins: dispatched once to the
// ASI-registered callback (SwatLastResortASI.asi installs its hooks
// there). With no ASI registered the renderer simply runs graphics-only.
// MovieFix (transcoded-movie proxy hook + time-format error-box patch).
// Renderer-owned since phase 2 so the game still starts its movies with
// no ASI present. Called once from the renderer's first init.
void RendererInstallMovieFix();

void RendererNoteWindow(HWND hwnd);
HWND RendererWindow();   // the noted game window (nullptr before SetCooperativeLevel)
