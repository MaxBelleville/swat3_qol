#pragma once
#include "common.h"

struct PadConfig {
    int on = 1, speed = 100, speedV = 70, invert = 0, deadzone = 20, swapSticks = 0, run = 1, bind[16] = {};
};

extern PadConfig g_pad;

namespace pad {
void Init();            // read settings, load XInput, hook into per-frame poll
void Save();            // g_pad to swat3d11.ini [Controller]
void Defaults();
bool Connected();       // a controller is connected
bool HidePointer();     // controller moves option-to-option: no pointer to draw
void FocusAt(int x, int y);  // choose the option here, once the page is there
bool InUse();           // controller input recently used (stick moved / button pressed)
void Poll();            // per-frame: read controller, drive look + buttons
void OtherInput();      // call when keyboard input is detected
const char* ButtonName(int b);    // 0..15
int ActionCount();
const char* ActionLabel(int a);
const char* LabelFor(const char* action);   // which button does this ("X"), or nullptr
}
