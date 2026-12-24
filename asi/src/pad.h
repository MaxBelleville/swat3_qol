#pragma once
#include "common.h"

struct PadConfig {
    int on;
    int speed;          // horizontal look speed percent
    int speedV;         // vertical look speed percent
    int invert;         // invert vertical look
    int deadzone;       // stick deadzone percent (0-60)
    int swapSticks;     // swap left/right sticks
    int run;            // run at full stick tilt
    int bind[16];       // action index per button (0 = none)
};

extern PadConfig g_pad;

namespace pad {
void Init();            // read settings, load XInput, hook into per-frame poll
bool Connected();       // a controller is connected
bool InUse();           // controller input recently used (stick moved / button pressed)
void Poll();            // per-frame: read controller, drive look + buttons
void OtherInput();      // call when keyboard/mouse input is detected
}
