#pragma once
#include "common.h"

// Hooks for the QoL features (all optional)
struct HookCallbacks {
    bool (*freezeCursor)() = nullptr;                                  // a popup menu owns the mouse
    bool (*fakeKeyDown)(int vk) = nullptr;                            // pretend a key is held
    bool (*onMessage)(HWND, UINT, WPARAM, LPARAM, LRESULT*) = nullptr; // true = handled
    void (*mouseDelta)(int dx, int dy) = nullptr;                    // real mouse movement while frozen
};

// ---- controller / extra mouse look --------------------------------------------------------------
extern double g_lookX, g_lookY;            // extra mouse look from controller right stick, in game pixels
extern void (*g_onCursorPoll)();           // the game reads the cursor: once per turn of its main loop
extern bool g_rig;                         // test rig: never touch the real mouse, run without focus
bool HooksMouseLook();                     // the game is steering the view with the mouse (not in a menu)
void HooksMoveCursor(double dx, double dy);   // move the pointer, in game pixels
void HooksSetCursor(int x, int y);         // put the pointer here, in game pixels
bool HooksCursor(int* x, int* y);          // where it is, in game pixels
void HooksPointerSeen();                   // remember where the pointer is, for HooksPointerMoved
bool HooksPointerMoved();                  // has the (real) mouse been moved since?
void HooksMouseButton(bool down);          // left button at the pointer
void HooksKey(int vk, bool down);          // as if typed
bool HooksFocused();

void HooksInstall(HWND hwnd);              // when the game gives us its window
void HooksNoteHudRoot(const void* root);   // HUD root object (element+0x3c), captured at HUD draw
void HooksSetCallbacks(const HookCallbacks& cb);
HWND HooksWindow();
LRESULT HooksCallOriginal(HWND h, UINT m, WPARAM wp, LPARAM lp);
