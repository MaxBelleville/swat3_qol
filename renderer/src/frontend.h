#pragma once
#include "common.h"
HRESULT FrontCreateDirectDraw(GUID* guid, void** out);
void FrontLightmap32SetEnabled(bool on);   // suspend: unflip all pages to 565 / resume: re-flip at next stage-1 bind
uint32_t FrontMenu32Flip(uint32_t bitsAddr);   // Menu32Bit: flip the surface at bitsAddr to 8888 (returns new base or 0)
uintptr_t FrontScanForSurface(const void* block, int len);   // identity tool: first live Surface* found in block (logs matches)
