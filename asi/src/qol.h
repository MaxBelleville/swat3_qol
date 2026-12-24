// Quality-of-life features built into the renderer: SWAT 4-style command menu with team
// selection, nametags above officers, quick restrain. Shared pieces live in qol.cpp.
#pragma once
#include "common.h"
#include "qolapi.h"

void QolInstall();                       // once, when the game hands us its window
extern const QolRendererApi* g_qolApi;   // renderer API table (set by plugin.cpp; nullptr = no renderer)
void QolPresentFrame();                  // per-frame entry, registered with the renderer by plugin.cpp
void QolBeginSceneFrame();               // per-3D-scene entry (renderer BeginScene callback, API v5)

// ---- settings ([Controls], [Nametags], [QuickRestrain]) -------------------------------------
struct QolConfig {
    int menuKey = 2, cycleKey = 5, elementKey = 0, redKey = 0, blueKey = 0;
    int openAtTeam = 1, contextReports = 1, dynamicStack = 1, menuSize = 70;
    int tagsOn = 1, tagsMaxDist = 1500, tagsTextSize = 0;
    int tagsStates = 1;      // [Nametags] States: append condition suffix ([DOWN]/[COMPLYING]/...)
    int tagsNonOfficers = 0; // [Nametags] NonOfficers: also tag suspects/hostages/civilians
    int qcOn = 1, qcReach = 80;
    int teamYield = 0;   // officers step aside when the player walks toward them
    int teamYieldDoorways = 1; // [TeamYield] Doorways: also clear officers out of doorways
    int teamYieldNative = 1;   // [TeamYield] Native: step aside via native move-to-position orders
};
extern QolConfig g_qol;

// ---- shared helpers ------------------------------------------------------------------------
int ParseKey(const char* s);                        // "RMOUSE", "F", "F5", "TAB", "70" ... ; 0 = none
const char* KeyName(int code, char* buf, int n);    // for prompts and the log
// Which key a window message is about: >0 key went down, <0 key came up (negated code), 0 = none.
// repeat is set for a held keyboard key's auto-repeat.
int KeyOfMessage(UINT m, WPARAM wp, LPARAM lp, bool* repeat);
void SpeechMute(int ms);                            // silence the game's speech for a moment (0 = stop)
void ConsoleExecCmd(const char* line);              // run a command through the game's console execute
bool HudSeenRecently();                             // in a mission, HUD drawn in the last half second
void QolFlashlightFrame();                          // per-frame: feed the live flashlight light to the backend
void QolTeamYieldFrame();                           // per-frame: officers step aside from the player's path
bool QolYieldCoverOverride(void* self, const void* actor);   // from ManualCoverThink idle branch: drive a pending yield as cover
extern int g_manualThinkCalls;                              // probe counters (enhanced_manual_cover.cpp)
extern int g_manualThinkIdle;
uint8_t* QolEngine();                               // the game's engine object (or nullptr)
uint8_t* QolRenderer();                             // the game's 3D view (camera, projection)
bool InMissionSession();                            // single-player/host or client session active

// Text drawn over the picture, at output resolution. Sprites are cached by text/colour/size.
// align: 0 = centre the text on x, bottom at y; 1 = centre on x and y
void OverlayText(const char* text, COLORREF color, int heightPx, int x, int y, int align);
void OverlayImage(const uint32_t* premulArgb, int w, int h, int x, int y);   // drawn this frame only
void OverlayImageTo(const uint32_t* premulArgb, int tw, int th, int dx, int dy, int dw, int dh, bool upload = true);   // source texture stretched to the dest rect
// Map game (virtual) pixels to output pixels
void VirtToOut(double vx, double vy, int* ox, int* oy);

// ---- command menu (ctxmenu.cpp) -----------------------------------------------------------
namespace ctx {
void Init();
void OnHudElement(void* elem);           // every HUD element the game draws
bool IsMenuElement(void* elem);
void FrameEnd(bool hudDrawn);            // at present
bool OnMessage(HWND h, UINT m, WPARAM wp, LPARAM lp);   // true = swallow
void OnMouseDelta(int dx, int dy);       // real mouse movement while the menu has the mouse
bool Active();                           // menu open (owns the mouse)
bool InGame();
void MenuKey();                          // open / close, as the menu key does
void CycleTeam();                        // switch team
void Nav(int d);                         // the highlighted line up (-1) / down (1)
void Accept();                           // choose the highlighted line
void Cancel();                           // close / back
// Native-screen bridge: when a native .con command menu is on screen, the same game-menu
// state drives it; mouse is left to the native screen, keys stay on the existing logic.
bool NativeActive();
void NativeOpen();
void NativeClose();
void NativeChoose(int row);
int NativeSelected();
int NativeCount();
const char* NativeLabel(int row);
bool NativeAvail(int row);
void NativeMove(int d);
}

// ---- nametags (nametags.cpp) --------------------------------------------------------------
namespace tags {
struct CharView {                        // one character in the mission
    uint8_t* c;                          // the game's character object
    char name[33];
    uint8_t kind, role, state; bool active;
    float eye;                           // eye height above the feet
    float head[3], chest[3];             // camera space (x right, y up, z forward)
    float dist;                          // camera to chest
};
struct Projection { float kx, cx, ky, cy; };
const Vec<CharView>* Chars(Projection* proj);   // this frame's characters (scanned once per frame)
struct DoorPoint { float x, z; };
const Vec<DoorPoint>* Doors();                  // doorway centres (XZ) for the current mission
void NewFrame();
void Draw();                             // names of officers in view
struct EntityView {                      // one mission entity, for qol_entities
    char name[33];
    char cls[96];                        // class chain, most derived first
    float pos[3];
    float dist;                          // from the camera
};
const Vec<EntityView>* Entities(int radius, const char* classFilter);   // nearby entities sorted by distance (radius <= 0 = all; filter = class substring)
}

// ---- cells and portals from a loose .scn (cells.cpp, item 4) -------------------------------
namespace cells {
struct CellInfo { int solid; char name[33]; char sky[33]; int nodes, portals, occluders; float bb[6]; };
struct PortalInfo { int cell; int nextCell; int nVerts; float bb[6]; };
struct LeafBox { int cell; float bb[6]; };
bool Load(const char* path);              // parse a loose .scn; false = not a SWAT 3 scene or malformed
bool LoadFromManager(const char* member); // open a scene by name through the engine file manager (e.g. missionb.scn from Scenes.res)
bool LoadCurrent();                      // find the loaded current-mission scene image in memory and parse it
bool Loaded();
int CellCount(); const CellInfo* GetCell(int i);
int PortalCount(); const PortalInfo* GetPortal(int i);
int LeafCount(); const LeafBox* GetLeaf(int i);
void OverlaySet(bool on);                // draw the loaded portals in the live view
bool OverlayOn();
void OverlaySetAll(bool on);              // true = every portal, false = current cell's neighbourhood
int LightCount();                         // light entities parsed from the loaded scene
bool GetLight(int i, float* pos3, float* col3);   // light i: origin and colour
bool OverlayAll();
void Frame();                            // per frame: project + draw the overlay
void NoteScene(const char* name);        // mission loader opened this scene (recorded for no-arg loading)
void RequestAuto();                      // start the per-frame scan for the running mission's scene (enables overlay)
void RequestAutoSilent();                // start the per-frame scan without enabling the portal overlay
int CellAt(const float p[3]);            // BSP cell index for world pos (bounds fallback), -1 if unloaded/none
bool IsSolid(int cell);                  // true if cell index is invalid or marked solid
bool InCellBounds(int cell, const float p[3]);   // true if world pos lies inside the cell root bbox
bool PortalAdjacent(int a, int b);       // true if a == b or a portal links cell a and cell b
}

// ---- quick restrain (quickcuff.cpp) -------------------------------------------------------
namespace qc {
void Init();
void Update();                           // per frame: find who can be restrained, draw the prompt
bool Interact(bool down);                // the interact key; true = used for restraining
bool OnMessage(HWND h, UINT m, WPARAM wp, LPARAM lp);
}

// ---- native .con command menu (item 5) ------------------------------------------------------
namespace nativeui {
bool Active();                           // native .con command menu is up and modal
bool Opened();                           // a native menu session was opened (even if not top now)
void Toggle();                           // open/close (mission only)
void Open();
void Close();
void Frame();                            // per-frame: draw row labels
bool Click(int vx, int vy);              // frame-space click hit-test; true if handled
}
