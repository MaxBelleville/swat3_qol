#pragma once
#include "common.h"

// Hooks for the QoL features (all optional)
struct HookCallbacks {
    bool (*freezeCursor)() = nullptr;                                  // a popup menu owns the mouse
    bool (*fakeKeyDown)(int vk) = nullptr;                            // pretend a key is held
    bool (*onMessage)(HWND, UINT, WPARAM, LPARAM, LRESULT*) = nullptr; // true = handled
    void (*mouseDelta)(int dx, int dy) = nullptr;                    // real mouse movement while frozen
};

// ---- for the controller (and the test rig) ---------------------------------------------------
extern double g_lookX, g_lookY;            // extra mouse movement for the game's mouse look, in game pixels
extern void (*g_onCursorPoll)();           // the game reads the cursor: once per turn of its main loop
bool HooksMouseLook();                     // the game is steering the view with the mouse (not in a menu)
void HooksMoveCursor(double dx, double dy);   // menus: move the pointer, in game pixels
void HooksSetCursor(int x, int y);         // menus: put the pointer here
bool HooksCursor(int* x, int* y);          // where it is, in game pixels
void HooksPointerSeen();                   // from here on:
bool HooksPointerMoved();                  // has the mouse been moved?
void HooksMouseButton(bool down);          // menus: left button at the pointer
void HooksKey(int vk, bool down);          // as if typed
bool HooksFocused();
extern bool g_rig;                         // test rig: never touch the real mouse, run without focus

void HooksInstall(HWND hwnd);              // when the game gives us its window
void HooksSetCallbacks(const HookCallbacks& cb);
HWND HooksWindow();
LRESULT HooksCallOriginal(HWND h, UINT m, WPARAM wp, LPARAM lp);
