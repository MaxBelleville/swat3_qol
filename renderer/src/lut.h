// 3D LUT grading data for the present pass.
// Both functions return an RGBA8 buffer in D3D 3D-texture order (x = red fastest, then
// green, then blue) - the same order .cube files store their entries in - and set *nOut
// to the cube size. The caller owns the buffer and frees it with delete[]; nullptr means
// "nothing loaded" (the reason is logged).
#pragma once
#include <stdint.h>

uint8_t* LutLoadCube(const char* path, int* nOut);   // parse an IRIX .cube 3D LUT
uint8_t* LutPresetData(int preset, int* nOut);       // 1 warm, 2 cool, 3 noir, 4 film (33^3)
