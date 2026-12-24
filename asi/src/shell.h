#pragma once
#include "common.h"

// The game's menu screens (shell.cpp): finding what can be clicked so a controller can jump
// from option to option. Ported from upstream main's renderer/src/shell.cpp (scanning half;
// the redrawn-main-menu art half lands in a later stage).
namespace shell {
struct Art { uint32_t* px; int w, h; };
struct Target {                          // something that can be clicked, in game pixels
    RECT r, show;                        // where it reacts; what to frame
    int cx, cy; void* obj; bool prompt, arrow;
    bool drop;                           // (while collecting)
    int pair, lx, rx;                    // left + right arrow in one: where to click each
};
const Vec<Target>& Targets();
const Target* At(int x, int y);
const Target* Nearest(int x, int y);
void* MissionPage();                     // the menu in a mission / "Are you sure?", or nullptr
const Target* Submenu();                 // main menu: first entry of the open submenu
const Target* First(int x, int y);       // where to start
const Target* Next(const Target& from, int dx, int dy);
const Target* BackTarget();
bool PromptOpen();
bool OnMainMenu();
void CursorPolled(int x, int y);         // where the game thinks the pointer is
int ButtonCommand(const char* start);    // the number after this command, for the control under the pointer; -1 = none
void ShowOnlySprite(const char* prefix, const char* name);   // of the top page's pictures with this prefix
void DrawFocus();                        // per frame
void Init();                             // blit callback registration + redrawn-main-menu art (if the picture file is there)
bool OnBlit(void* src, int srcW, int srcH, const RECT& dst);   // frontend screen blits (API v11): true = drew instead
}
