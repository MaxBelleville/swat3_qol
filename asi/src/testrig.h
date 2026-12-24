#pragma once
#include "common.h"

// Test rig (testrig.cpp): only when started with SWAT3D11_TEST set. Minimal ASI version of
// upstream main's renderer testrig: a script (swat3d11_test.txt) plays commands and a simulated
// controller through pad.cpp's input seam, without touching the real mouse or window focus.
// No off-screen window and no screenshots (those need renderer-side support).
namespace rig {
struct Pad { bool on; uint16_t buttons; float lx, ly, rx, ry, lt, rt; };
extern Pad g_padState;
void Init();
void Frame();
}
