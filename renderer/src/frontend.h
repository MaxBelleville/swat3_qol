#pragma once
#include "common.h"
HRESULT FrontCreateDirectDraw(GUID* guid, void** out);
void FrontLightmap32SetEnabled(bool on);   // suspend: unflip all pages to 565 / resume: re-flip at next stage-1 bind
