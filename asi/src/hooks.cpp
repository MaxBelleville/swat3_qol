// Window and mouse translation. The game thinks it owns a screen of its chosen resolution
// (e.g. 800x600) at 0,0; the real window is the monitor (or a window) at another size. The
// game's user32 calls about the cursor and its window are redirected so it keeps seeing its own
// coordinates, and mouse messages are translated on the way in.
#include "symbols.h"
#include "hooks.h"
#include <stdio.h>
#include "gameconsole.h"
#include "qol.h"
#include "shell.h"
#include <math.h>

static HWND g_hwnd;
static WNDPROC g_oldProc;
static bool g_active = true;

typedef BOOL(WINAPI* GetCursorPosFn)(LPPOINT);
typedef BOOL(WINAPI* SetCursorPosFn)(int, int);
typedef BOOL(WINAPI* PtFn)(HWND, LPPOINT);
typedef BOOL(WINAPI* RectFn)(HWND, LPRECT);
typedef int(WINAPI* MetricsFn)(int);
typedef BOOL(WINAPI* SetWindowPosFn)(HWND, HWND, int, int, int, int, UINT);
typedef SHORT(WINAPI* KeyStateFn)(int);
typedef int(WINAPI* MessageBoxAFn)(HWND, LPCSTR, LPCSTR, UINT);
typedef int(WINAPI* MessageBoxWFn)(HWND, LPCWSTR, LPCWSTR, UINT);
static GetCursorPosFn r_GetCursorPos = GetCursorPos;
static SetCursorPosFn r_SetCursorPos = SetCursorPos;
static PtFn r_ScreenToClient = ScreenToClient, r_ClientToScreen = ClientToScreen;
static RectFn r_GetClientRect = GetClientRect, r_GetWindowRect = GetWindowRect;
static MetricsFn r_GetSystemMetrics = GetSystemMetrics;
static SetWindowPosFn r_SetWindowPos = SetWindowPos;
static KeyStateFn r_GetKeyState = GetKeyState;
static MessageBoxAFn r_MessageBoxA = MessageBoxA;
static MessageBoxWFn r_MessageBoxW = MessageBoxW;
static HookCallbacks g_cb;

double g_lookX, g_lookY;
void (*g_onCursorPoll)();
bool g_rig;
static DWORD g_lookTick;

// Renderer API helpers (phase 2: backend lives in ddraw.dll now).
static bool ApiReady() { return g_qolApi && g_qolApi->ready(); }
static void ApiMapping(double& scale, double& offX, double& offY) {
    scale = 1; offX = 0; offY = 0;
    if (g_qolApi) g_qolApi->getMapping(&scale, &offX, &offY);
    if (!scale) scale = 1;
}
static void ApiVirtualMode(int& w, int& h) { w = h = 0; if (g_qolApi) g_qolApi->getVirtualMode(&w, &h); }

static bool Mapped() { return g_hwnd && ApiReady(); }
static bool ConsoleVisible();   // defined below (game console flag check)
// A mission session exists (single-player/host at engine+0x4d4, client at +0x4d8).
// This - not HudSeenRecently, which only ticks when the QoL menu element is drawn -
// is the reliable in-mission test for mouse/console behaviour switching.
bool InMissionSession() {
    uint8_t* eng = QolEngine();
    return eng && Readable(eng, 0x4dc) && (*(uint8_t**)(eng + 0x4d4) || *(uint8_t**)(eng + 0x4d8));
}
static uint8_t* g_hudRoot;      // HUD root object (*(element+0x3c)), captured at HUD draw
void HooksNoteHudRoot(const void* root) { if (root) g_hudRoot = (uint8_t*)root; }

// ---- cursor position ---------------------------------------------------------------------------
// The game reads the cursor and puts it back in the middle every frame (mouse look). One real
// pixel is less than one game pixel when the output is larger, so the remainder is carried over
// to keep slow mouse movements from being lost.
static bool g_haveAnchor = false;
static double g_anchorX, g_anchorY;      // game coordinates of the last SetCursorPos
static POINT g_anchorReal;               // where that put the real cursor (client pixels)
static double g_carryX, g_carryY;        // fraction carried into the current anchor
static double g_fracX, g_fracY;          // fraction of the last reading
static double g_anchorScale, g_anchorOffX, g_anchorOffY;   // mapping in force when the anchor was set
// The game puts the pointer somewhere while it changes the display mode (Options from a mission and
// back). That spot is in the old mode's pixels: measuring from it in the new mode is wrong.
static bool AnchorValid() {
    if (!g_haveAnchor) return false;
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    return scale == g_anchorScale && offX == g_anchorOffX && offY == g_anchorOffY;
}
static LPARAM PointerParam();
// The pointer in window (client) pixels. The test rig has one of its own that behaves the same, so
// tests run through the same code as the real mouse without touching it.
static POINT g_rigPos = {640, 360};
static bool RealGet(POINT* p) {
    if (g_rig) { *p = g_rigPos; return true; }
    if (!r_GetCursorPos(p)) return false;
    r_ScreenToClient(g_hwnd, p);
    return true;
}
static POINT g_placed;                           // where the game or we last put the pointer
static BOOL RealSetRaw(POINT p) {
    if (g_rig) {
        int w = 0, h = 0; if (g_qolApi) g_qolApi->getOutputSize(&w, &h);
        g_rigPos.x = p.x < 0 ? 0 : w && p.x >= w ? w - 1 : p.x;
        g_rigPos.y = p.y < 0 ? 0 : h && p.y >= h ? h - 1 : p.y;
        PostMessageA(g_hwnd, WM_MOUSEMOVE, 0, PointerParam());
        return TRUE;
    }
    r_ClientToScreen(g_hwnd, &p);
    return r_SetCursorPos(p.x, p.y);
}
static BOOL RealSet(POINT p) { BOOL ok = RealSetRaw(p); RealGet(&g_placed); return ok; }
void HooksPointerSeen() { RealGet(&g_placed); }
bool HooksPointerMoved() {                         // by hand
    POINT p;
    return RealGet(&p) && (abs(p.x - g_placed.x) > 2 || abs(p.y - g_placed.y) > 2);
}

static void RealToGame(int rx, int ry, double* gx, double* gy) {
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    *gx = (rx - offX) / scale;
    *gy = (ry - offY) / scale;
}

static BOOL CursorPosImpl(LPPOINT p) {
    if (!p) return FALSE;
    if (!Mapped()) return r_GetCursorPos(p);
    if (g_onCursorPoll) g_onCursorPoll();   // controller poll: once per turn of the game's main loop
    POINT r;
    if (!RealGet(&r)) return FALSE;
    // Console open: the game's own console element owns the mouse (it polls absolute
    // client coords and warps as it likes - see its element code at SWAT_SITE_LOOK_CURSOR_CALL1). Bypass
    // the anchor transform and escape handling entirely, or selection fights the
    // mouse-look warp and the camera rotates while trying to use the console.
    // Gate: console flag (ConsoleVisible) OR the look elements' own gate - element
    // 0x17's +0x150 byte (FUN_00499b80(0x17), checked by look code at SWAT_SITE_LOOK_CHECK).
    bool consoleOpen = ConsoleVisible();
    if (!consoleOpen && g_hudRoot && Readable(g_hudRoot, 0x3c)) {
        // read-only replica of FUN_00499b80(root, 0x17): walk the element array at
        // root+0x34 (count root+0x38) for id 0x17 - never call the game function
        // with a guessed this (it is __thiscall; a wrong ECX crashes on startup)
        int count = *(int*)(g_hudRoot + 0x38);
        uint8_t** arr = *(uint8_t***)(g_hudRoot + 0x34);
        if (arr && count > 0 && count < 512 && Readable(arr, (size_t)count * 4)) {
            for (int i = 0; i < count; i++) {
                uint8_t* el = arr[i];
                if (el && Readable(el, 0x154) && *(int*)(el + 0x40) == 0x17) {
                    if (*(char*)(el + 0x150)) {
                        consoleOpen = true;
                        LogOnce("conbypass", "console mouse bypass active via element 0x17 gate");
                    }
                    break;
                }
            }
        }
    }
    if (consoleOpen) {
        // Look elements must not rotate the camera while the console owns the mouse.
        // They normally deactivate via element focus, but if one is still polling
        // (its GetCursorPos call sites are known: SWAT_SITE_LOOK_CURSOR_CALL1/SWAT_SITE_LOOK_CURSOR_CALL2/SWAT_SITE_LOOK_CURSOR_CALL3, return
        // addresses below), feed it the centre (zero delta) instead of real coords.
        uintptr_t ra = (uintptr_t)__builtin_return_address(0);
        // Mission-only: .con menu screens (options/multiplayer/custom) run on the same
        // console object, so its +0x24 flag is set there too - centre-feeding their polls
        // froze their virtual cursor at screen centre (dead buttons), while missions/main
        // menu hit-test via mouse messages and were unaffected. No camera looks in menus,
        // so there is nothing to suppress out of mission.
        if (InMissionSession() && (ra == SWAT_SITE_LOOK_CURSOR_RET1 || ra == SWAT_SITE_LOOK_CURSOR_RET2 || ra == SWAT_SITE_LOOK_CURSOR_RET3)) {
            // centre must match the game's own (FUN_0055ac00 reads the viewport rect
            // fields +0x220/+0x224/+0x228/+0x22c of *(*(SWAT_G_PENGINE)) and returns
            // (x + w/2, y + h/2) - cy=440 in this game, not vh/2=540; a mismatched
            // centre is a constant delta that saturates pitch). Compute it the same
            // way; fall back to the last warp anchor the game itself set.
            int cx = -1, cy = -1;
            uint8_t* G = Readable((void*)SWAT_G_PENGINE, 4) ? *(uint8_t**)SWAT_G_PENGINE : nullptr;
            uint8_t* obj = (G && Readable(G, 4)) ? *(uint8_t**)G : nullptr;
            if (obj && Readable(obj, 0x230)) {
                int vw2 = *(int*)(obj + 0x220), vh2 = *(int*)(obj + 0x224);
                int vx = *(int*)(obj + 0x228), vy = *(int*)(obj + 0x22c);
                if (vw2 >= 320 && vw2 <= 7680 && vh2 >= 240 && vh2 <= 4320 && vx >= -4096 && vx <= 8192 && vy >= -4096 && vy <= 8192) {
                    cx = vx + (vw2 >> 1); cy = vy + (vh2 >> 1);
                    LogOnce("concentre", "console look suppression centre %d,%d (viewport %d,%d %dx%d)", cx, cy, vx, vy, vw2, vh2);
                }
            }
            if (cx >= 0) { p->x = cx; p->y = cy; }
            else if (g_haveAnchor) {
                p->x = (LONG)floor(g_anchorX); p->y = (LONG)floor(g_anchorY);
            } else {
                int vw, vh;
                ApiVirtualMode(vw, vh);
                p->x = vw / 2; p->y = vh / 2;
            }
            g_fracX = g_fracY = 0;
            LogOnce("conlook", "console open: look-element cursor poll neutralised (centre coords)");
            return TRUE;
        }
        // console element (and anything else): absolute coords, no anchor transform
        double gx, gy;
        RealToGame(r.x, r.y, &gx, &gy);
        p->x = (LONG)floor(gx); p->y = (LONG)floor(gy);
        g_fracX = g_fracY = 0;
        return TRUE;
    }
    if (!InMissionSession()) {
        // menus (no session): absolute coords, no anchor transform - menu elements
        // hit-test/click at the real cursor position and the physical cursor stays
        // free (incl. onto a second monitor)
        double gx, gy;
        RealToGame(r.x, r.y, &gx, &gy);
        p->x = (LONG)floor(gx); p->y = (LONG)floor(gy);
        g_fracX = g_fracY = 0;
        return TRUE;
    }
    if (g_cb.freezeCursor && g_cb.freezeCursor() && AnchorValid()) {   // a popup menu owns the mouse
        int dx = r.x - g_anchorReal.x, dy = r.y - g_anchorReal.y;
        if (dx || dy) {                                // the movement scrolls the menu; the cursor goes back
            if (g_cb.mouseDelta) g_cb.mouseDelta(dx, dy);
            RealSet(g_anchorReal);
        }
        p->x = (LONG)floor(g_anchorX); p->y = (LONG)floor(g_anchorY);
        g_fracX = g_fracY = 0;
        return TRUE;
    }
    // No escape clamp: the game's confinement is its own warp-to-centre every frame
    // (view element SWAT_FN_VIEW_ELEMENT_LOOK: delta from centre, warp back) - verified in the exe.
    // Extra warp/clip on top only fought it (rubber-banding, blocked second-monitor
    // movement, broke console mouse). A fast flick off-window costs one frame of
    // large delta (pitch is clamped by the game; yaw wraps) and the game's warp
    // recovers - same as the original borderless/exclusive behaviour.
    double gx, gy;
    if (AnchorValid()) {
        double scale, offX, offY; ApiMapping(scale, offX, offY); (void)offX; (void)offY;
        gx = g_anchorX + (r.x - g_anchorReal.x) / scale + g_carryX + g_lookX;
        gy = g_anchorY + (r.y - g_anchorReal.y) / scale + g_carryY + g_lookY;
    } else RealToGame(r.x, r.y, &gx, &gy);
    double fx = floor(gx), fy = floor(gy);
    g_fracX = gx - fx; g_fracY = gy - fy;
    p->x = (LONG)fx; p->y = (LONG)fy;
    return TRUE;
}

static BOOL WINAPI h_GetCursorPos(LPPOINT p) {
    BOOL ok = CursorPosImpl(p);
    if (ok) shell::CursorPolled(p->x, p->y);
    return ok;
}

static BOOL WINAPI h_SetCursorPos(int x, int y) {
    if (!Mapped()) return r_SetCursorPos(x, y);
    // Menus (no session) and console-open: do not warp the physical cursor at all.
    // Menu elements warp it back to their clamped cursor position each poll, which
    // trapped it at the primary-monitor edge in borderless mode; the mouse-look
    // warp-to-centre is also pointless while the console owns the mouse.
    if (!InMissionSession() || ConsoleVisible()) return TRUE;
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    POINT r = {(LONG)floor(offX + (x + 0.5) * scale), (LONG)floor(offY + (y + 0.5) * scale)};
    g_carryX = g_fracX; g_carryY = g_fracY;
    g_anchorX = x; g_anchorY = y;
    g_anchorReal = r;
    g_haveAnchor = true;
    g_anchorScale = scale; g_anchorOffX = offX; g_anchorOffY = offY;
    g_lookX = g_lookY = 0;                 // used up
    g_lookTick = GetTickCount();
    if (g_cb.freezeCursor && g_cb.freezeCursor()) return TRUE;      // leave the real cursor where the menu is
    return RealSet(r);
}

static BOOL WINAPI h_ScreenToClient(HWND h, LPPOINT p) { return Mapped() && h == g_hwnd ? TRUE : r_ScreenToClient(h, p); }
static BOOL WINAPI h_ClientToScreen(HWND h, LPPOINT p) { return Mapped() && h == g_hwnd ? TRUE : r_ClientToScreen(h, p); }
static BOOL WINAPI h_GetClientRect(HWND h, LPRECT r) {
    if (Mapped() && h == g_hwnd && r) { int w, hh; ApiVirtualMode(w, hh); SetRect(r, 0, 0, w, hh); return TRUE; }
    return r_GetClientRect(h, r);
}
static BOOL WINAPI h_GetWindowRect(HWND h, LPRECT r) {
    if (Mapped() && h == g_hwnd && r) { int w, hh; ApiVirtualMode(w, hh); SetRect(r, 0, 0, w, hh); return TRUE; }
    return r_GetWindowRect(h, r);
}
static int WINAPI h_GetSystemMetrics(int i) {
    if (Mapped() && (i == SM_CXSCREEN || i == SM_CYSCREEN || i == SM_CXFULLSCREEN || i == SM_CYFULLSCREEN)) {
        int w, h; ApiVirtualMode(w, h);
        return i == SM_CXSCREEN || i == SM_CXFULLSCREEN ? w : h;
    }
    return r_GetSystemMetrics(i);
}
static BOOL WINAPI h_SetWindowPos(HWND h, HWND after, int x, int y, int cx, int cy, UINT flags) {
    // the game sizes its window to the display mode; the renderer decides the window's size
    if (h == g_hwnd && ApiReady()) {
        if (flags & SWP_SHOWWINDOW) ShowWindow(h, SW_SHOW);
        return TRUE;
    }
    return r_SetWindowPos(h, after, x, y, cx, cy, flags);
}
static SHORT WINAPI h_GetKeyState(int vk) {
    if (g_cb.fakeKeyDown && g_cb.fakeKeyDown(vk)) return (SHORT)0x8000;
    return r_GetKeyState(vk);
}

// ---- window messages ---------------------------------------------------------------------------
// No ClipCursor anywhere: the game never clips (its confinement is the warp-to-centre in
// its view element), and clipping on activation blocked the mouse from ever reaching a
// second monitor or another app while the game was merely focused (menus included).

static LPARAM MapMouse(LPARAM lp) {
    double gx, gy;
    RealToGame((short)LOWORD(lp), (short)HIWORD(lp), &gx, &gy);
    int w, h; ApiVirtualMode(w, h);
    int x = (int)floor(gx), y = (int)floor(gy);
    if (x < 0) x = 0; if (y < 0) y = 0; if (x >= w) x = w - 1; if (y >= h) y = h - 1;
    return MAKELPARAM(x, y);
}

// ---- native QoL prompt screens (item 5): click synthesis -------------------------------
// A console-popped prompt draws and hover-tests but never becomes input-active (clicks,
// ESC and TAB+ENTER dead in mission and menu; stock screens open via the menu driver).
// QoL therefore hit-tests clicks itself while our prompt is the stack top and executes
// the button's command. Stack: manager at eng+0x73c (array +0x34, count +0x38). Ours:
// EPrompt vtable SWAT_VT_EPROMPT, name at +0x68. Elements: array at prompt+0x34 (count +0x38);
// per element frame origin +0x28/+0x2c and design rect +0x60..+0x6c (l,t,r,b).
static uint8_t* QolTopPrompt() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x740)) return nullptr;
    uint8_t* mgr = *(uint8_t**)(eng + 0x73c);
    if (!mgr || !Readable(mgr, 0x3c)) return nullptr;
    int cnt = *(int*)(mgr + 0x38);
    uint8_t** arr = *(uint8_t***)(mgr + 0x34);
    if (cnt < 1 || cnt > 64 || !arr || !Readable(arr, 4)) return nullptr;
    uint8_t* top = arr[cnt - 1];
    return (top && Readable(top, 0x80)) ? top : nullptr;
}
static bool QolPromptOursTop() {
    uint8_t* top = QolTopPrompt();
    if (!top || *(void**)top != (void*)SWAT_VT_EPROMPT) return false;   // EPrompt vtable
    const char* nm = *(const char**)(top + 0x68);
    if (!nm || !Readable(nm, 8)) return false;
    return !strncmp(nm, "qolpanel", 8) || !strncmp(nm, "qoltest", 7);
}
// Element names: text elements carry the name at +4 (keymap display cave relies on it).
// Fall back to a short slot scan for other element classes; only our "qol..." names match.
static const char* QolElemName(uint8_t* el) {
    for (int off = 4; off <= 0x18; off += 4) {
        const char* s = *(const char**)(el + off);
        if (!s || !Readable(s, 2)) continue;
        if (!strncmp(s, "qol", 3)) return s;
    }
    return nullptr;
}
static void QolPromptClick(int vx, int vy) {
    uint8_t* top = QolTopPrompt();
    if (!top) return;
    uint8_t** earr = *(uint8_t***)(top + 0x34);
    int ecnt = *(int*)(top + 0x38);
    if (!earr || ecnt < 0 || ecnt > 128 || !Readable(earr, 4)) return;
    for (int j = 0; j < ecnt; j++) {
        uint8_t* el = earr[j];
        if (!el || !Readable(el, 0x70)) continue;
        int l = *(int*)(el + 0x60), t = *(int*)(el + 0x64), r = *(int*)(el + 0x68), b = *(int*)(el + 0x6c);
        if (r <= l || b <= t) continue;
        int fx = *(int*)(el + 0x28), fy = *(int*)(el + 0x2c);
        if (vx < fx || vy < fy || vx >= fx + (r - l) || vy >= fy + (b - t)) continue;
        const char* nm = QolElemName(el);
        if (!nm) continue;
        if (!strncmp(nm, "qolcmd_", 7)) {
            Log("qolprompt: click -> %s (vx=%d vy=%d)", nm + 7, vx, vy);
            ConsoleExecCmd(nm + 7);
            return;
        }
        if (!strncmp(nm, "qolclose", 8)) {
            Log("qolprompt: close");
            ConsoleExecCmd("popprompts 1");
            return;
        }
    }
}

// The game's console scrolls with PgUp/PgDn; the visibility flag is the same
// [console+0x24] field its own toggle (SWAT_FN_CONSOLE_TOGGLE) tests.
static bool ConsoleVisible() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4c0)) return false;
    uint8_t* sub = *(uint8_t**)(eng + 0x4bc);
    return sub && Readable(sub, 0x28) && *(void**)(sub + 0x24);
}

// ---- console line editing: cursor movement + clipboard -----------------------------------------
// The game's handler (FUN_00421750) is append-only: char buffer at console+0x48 (leading
// '>' prompt), length at +0x82c (cap 1000), Backspace truncates, no cursor position exists.
// QoL keeps a shadow of the editable text with cursor/selection, syncs it from the game
// buffer on each edit key (normal typing is forwarded to the game and adopted on sync),
// applies edits, and rewrites buffer+length with a '|' marker inserted at the QoL cursor
// (the game caret is just its end-of-line draw, so the marker is what the user sees moving;
// it is stripped again on sync/Enter/close). While editing
// is active (after any edit key), printable WM_CHARs and Backspace are applied to the
// shadow instead of forwarded, so mid-line edits land in the right place.
static uint8_t* ConObj() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4c0)) return nullptr;
    uint8_t* sub = *(uint8_t**)(eng + 0x4bc);
    return (sub && Readable(sub, 0x82c + 4)) ? sub : nullptr;
}
static char g_conShadow[1000];
static int g_conLen = 0, g_conCur = 0, g_conAnchor = -1, g_conPrompt = 1;
static bool g_conActive = false;
static bool g_conMarker = false;   // a '|' caret marker is currently inserted in the game buffer at g_conCur
static void ConSync(uint8_t* con) {
    int len = *(int32_t*)(con + 0x82c);
    g_conPrompt = (con[0x48] == '>') ? 1 : 0;
    int avail = len - g_conPrompt;
    if (avail < 0) avail = 0;
    if (avail > 999) avail = 999;
    char tmp[1000];
    memcpy(tmp, con + 0x48 + g_conPrompt, avail);
    if (g_conMarker) {   // strip our caret marker before comparing/adopting
        if (g_conCur < avail) { memmove(tmp + g_conCur, tmp + g_conCur + 1, avail - g_conCur - 1); avail--; }
        g_conMarker = false;
    }
    if (avail != g_conLen || memcmp(tmp, g_conShadow, avail)) {
        memcpy(g_conShadow, tmp, avail);
        g_conLen = avail; g_conCur = avail; g_conAnchor = -1;
    }
    if (g_conCur > g_conLen) g_conCur = g_conLen;
    if (g_conCur < 0) g_conCur = 0;
}
static bool g_conCaretHidden = false;
static void ConSetGameCaretHidden(bool hide) {   // game's draw appends "|" (literal at SWAT_STR_CONSOLE_CARET) at line end; blank it while our marker shows
    if (hide == g_conCaretHidden) return;
    uint8_t* lit = (uint8_t*)SWAT_STR_CONSOLE_CARET;
    if (!Readable(lit, 1)) return;
    DWORD old;
    if (!VirtualProtect(lit, 1, PAGE_READWRITE, &old)) return;
    *lit = hide ? 0 : '|';
    VirtualProtect(lit, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), lit, 1);
    g_conCaretHidden = hide;
}
static void ConRewrite(uint8_t* con) {
    bool marker = g_conActive && (g_conPrompt + g_conLen < 1000);
    int total = g_conPrompt + g_conLen + (marker ? 1 : 0);
    if (total > 1000) total = 1000;
    if (g_conPrompt) con[0x48] = '>';
    uint8_t* dst = con + 0x48 + g_conPrompt;
    if (marker) {
        memcpy(dst, g_conShadow, g_conCur);
        dst[g_conCur] = '|';
        memcpy(dst + g_conCur + 1, g_conShadow + g_conCur, g_conLen - g_conCur);
    } else {
        memcpy(dst, g_conShadow, g_conLen);
    }
    dst[g_conLen + (marker ? 1 : 0)] = 0;
    *(int32_t*)(con + 0x82c) = total;
    g_conMarker = marker;
    ConSetGameCaretHidden(marker);
}
static void ConEraseSel() {
    if (g_conAnchor < 0) return;
    int a = g_conAnchor < g_conCur ? g_conAnchor : g_conCur;
    int b = g_conAnchor < g_conCur ? g_conCur : g_conAnchor;
    memmove(g_conShadow + a, g_conShadow + b, g_conLen - b);
    g_conLen -= (b - a);
    g_conCur = a; g_conAnchor = -1;
}
static void ConInsert(uint8_t* con, const char* s, int n) {
    ConSync(con);
    ConEraseSel();
    int room = 999 - g_conLen;
    if (room <= 0) return;
    if (n > room) n = room;
    memmove(g_conShadow + g_conCur + n, g_conShadow + g_conCur, g_conLen - g_conCur);
    memcpy(g_conShadow + g_conCur, s, n);
    g_conLen += n; g_conCur += n;
    ConRewrite(con);
}
static bool ConPaste(HWND h, uint8_t* con) {
    if (!OpenClipboard(h)) return false;
    char buf[1024];
    int n = 0;
    HANDLE hd = GetClipboardData(CF_TEXT);
    if (hd) {
        const char* s = (const char*)GlobalLock(hd);
        if (s) { while (s[n] && n < 1023) { unsigned char c = (unsigned char)s[n]; buf[n++] = c < 0x20 ? ' ' : (char)c; } GlobalUnlock(hd); }
    } else {
        HANDLE w = GetClipboardData(CF_UNICODETEXT);
        if (w) {
            const wchar_t* s = (const wchar_t*)GlobalLock(w);
            if (s) { int m = WideCharToMultiByte(CP_ACP, 0, s, -1, buf, 1023, nullptr, nullptr); if (m > 0) n = m - 1; GlobalUnlock(w); }
        }
    }
    CloseClipboard();
    if (!n) return false;
    for (int i = 0; i < n; i++) if ((unsigned char)buf[i] < 0x20) buf[i] = ' ';
    ConInsert(con, buf, n);
    return true;
}
static bool ConCopy(HWND h, uint8_t* con, bool cut) {
    ConSync(con);
    int a = g_conAnchor >= 0 ? (g_conAnchor < g_conCur ? g_conAnchor : g_conCur) : 0;
    int b = g_conAnchor >= 0 ? (g_conAnchor < g_conCur ? g_conCur : g_conAnchor) : g_conLen;
    if (b <= a) return true;
    if (!OpenClipboard(h)) return false;
    EmptyClipboard();
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (size_t)(b - a + 1));
    if (!mem) { CloseClipboard(); return false; }
    char* d = (char*)GlobalLock(mem);
    memcpy(d, g_conShadow + a, b - a);
    d[b - a] = 0;
    GlobalUnlock(mem);
    SetClipboardData(CF_TEXT, mem);   // clipboard owns mem on success
    CloseClipboard();
    if (cut) { ConEraseSel(); ConRewrite(con); }
    return true;
}

static int g_chordSwallow[256];   // keyVk -> proxy Vk synthesized on keydown (+256 if a callback consumed the press); -1 = none
static bool g_chordSwallowInit = false;

// ---- modifier chords ---------------------------------------------------------------------
// Engine binds are single-code only: codes[actionIdx] in the keymap object at engine+0x534
// (+0x2c, 65 entries). The cfg loader skips codes >= 256 and the in-game capture accepts
// only < 256 (storing the modifier VK itself when a modifier is pressed first, since it
// completes on the first keydown). So QoL owns encoded binds - swat.cfg lines
// code = modIndex*256+keyVk REPLACING the action's plain line (the engine ignores them at
// load and physical keys never produce them):
//   * for each chord action, QoL patches codes[idx] to a spare proxy key code (a real VK
//     no bind uses) and calls the engine apply FUN_004401e0 (rebuilds config buckets);
//   * HookProc synthesizes the proxy keydown/up on chord press - engine dispatch fires
//     the action - while plain keyVk presses pass through untouched (exclusive chord).
// Persistence: the engine rewrites swat.cfg from codes[] on save (FUN_004420e0, hooked in
// gamefix.cpp), which would write back the plain/proxy code; QoLAfterCfgSave rewrites the
// encoded lines after every engine save. Capture: the per-frame poll diffs codes[]
// against a QoL snapshot - a change to a modifier code plus a fresh modifier+key
// candidate becomes a chord; a change to a plain key uncords the chord.
static int g_capMod = 0, g_capKey = 0; static DWORD g_capTick = 0;
static int g_capPendingMod = 0; static DWORD g_capPendingTick;   // modifier held during capture: chord if a key follows, plain bind if released first
static const char* CapModName(int mod) { return mod == VK_SHIFT ? "Shift" : mod == VK_CONTROL ? "Ctrl" : mod == VK_MENU ? "Alt" : ""; }
static void CapKeyName(int vk, char* out, int n) {
    if (vk >= 'A' && vk <= 'Z' || vk >= '0' && vk <= '9') _snprintf(out, n, "%c", vk);
    else if (vk >= VK_F1 && vk <= VK_F12) _snprintf(out, n, "F%d", vk - VK_F1 + 1);
    else if (vk == VK_SPACE) _snprintf(out, n, "SPACE");
    else if (vk == VK_TAB) _snprintf(out, n, "TAB");
    else if (vk == VK_DELETE) _snprintf(out, n, "DELETE");
    else if (vk == VK_HOME) _snprintf(out, n, "HOME");
    else if (vk == VK_END) _snprintf(out, n, "END");
    else if (vk == VK_PRIOR) _snprintf(out, n, "PGUP");
    else if (vk == VK_NEXT) _snprintf(out, n, "PGDN");
    else if (vk == VK_LEFT) _snprintf(out, n, "LEFT");
    else if (vk == VK_RIGHT) _snprintf(out, n, "RIGHT");
    else if (vk == VK_UP) _snprintf(out, n, "UP");
    else if (vk == VK_DOWN) _snprintf(out, n, "DOWN");
    else _snprintf(out, n, "%d", vk);
}

static uint8_t* ChordKeymapObj() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x534 + 0x130)) return nullptr;
    return eng + 0x534;
}
static uint8_t* ChordActionTable() {   // 65 descriptor ptrs; action name at descriptor +8
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x73c)) return nullptr;
    uint8_t* obj = *(uint8_t**)(eng + 0x738);
    if (!obj || !Readable(obj, 0x24)) return nullptr;
    uint8_t* tab = *(uint8_t**)(obj + 0x20);
    return tab && Readable(tab, 65 * 4) ? tab : nullptr;
}
static const char* ChordActionName(int idx) {
    uint8_t* tab = ChordActionTable();
    if (!tab || idx < 0 || idx >= 65) return "";
    uint8_t* desc = *(uint8_t**)(tab + idx * 4);
    if (!desc || !Readable(desc, 12)) return "";
    const char* name = *(const char**)(desc + 8);
    return name && Readable(name, 2) ? name : (const char*)SWAT_STR_EMPTY;   // game's empty-string literal
}
static const char* ChordActionLabel(int idx) {   // display label (localized name) for messages
    uint8_t* tab = ChordActionTable();
    if (!tab || idx < 0 || idx >= 65) return "";
    uint8_t* desc = *(uint8_t**)(tab + idx * 4);
    if (!desc || !Readable(desc, 16)) return "";
    const char* label = *(const char**)(desc + 12);
    return label && Readable(label, 2) ? label : ChordActionName(idx);
}
static int ChordActionIndex(const char* name) {
    for (int i = 0; i < 65; i++) if (!_stricmp(ChordActionName(i), name)) return i;
    return -1;
}
// The stock default key for an action: the mapkey registration "btn +<action>" looked up in
// the script table (exactly what reset-to-defaults does). The keymap screen keeps restoring
// this code for the action it is handling, so a write of this value is an artifact, not input.
// Cached: the lookup walks the engine bucket table, which must not be called mid-churn.
static int ChordDefaultCode(int idx) {
    static int cache[65];
    static bool init;
    if (!init) { init = true; for (int i = 0; i < 65; i++) cache[i] = -2; }
    if (idx < 0 || idx >= 65) return -1;
    if (cache[idx] != -2) return cache[idx];
    const char* an = ChordActionName(idx);
    if (!an[0]) return cache[idx] = -1;
    uint8_t* eng = QolEngine();
    uint8_t* cfgObj = eng && Readable(eng, 0x4c0) ? *(uint8_t**)(eng + 0x4bc) : nullptr;
    if (!cfgObj || !Readable(cfgObj, 0xc34)) return -1;
    char s[48];
    _snprintf(s, sizeof(s), "btn +%s", an);
    typedef int(__thiscall * LookupFn)(void*, const char*, int);   // thiscall: config object in ECX
    cache[idx] = ((LookupFn)SWAT_FN_CFG_LOOKUP_BUTTON)(cfgObj, s, 1);
    return cache[idx];
}
// The config object holds two 256-entry bucket arrays of script strings at +0x834 (release)
// and +0xa34 (press). The engine walks them comparing every entry as a C string, so one entry
// holding a non-pointer value (seen: 0x100) crashes the walk. Such an entry can never be a
// legitimate string: log it (the index identifies the writer) and null it - null is the
// engine's own "empty" representation.
static void ChordRepairBuckets() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4c0)) return;
    uint8_t* cfgObj = *(uint8_t**)(eng + 0x4bc);
    if (!cfgObj || !Readable(cfgObj, 0x834 + 512 * 4)) return;
    char** b = (char**)(cfgObj + 0x834);
    for (int i = 0; i < 512; i++) {
        char* p = b[i];
        if (p && !Readable(p, 1)) { Log("chords: repaired bucket[%d] = %p (not a string)", i, p); b[i] = nullptr; }
    }
}

static void ChordApplyBinds() {   // FUN_004401e0 __thiscall(keymapObj): rebuild config buckets from codes[]
    uint8_t* km = ChordKeymapObj();
    static const uint8_t expect[4] = {0x6a, 0xff, 0x68, 0xd0};   // push -1; push handler (SEH prologue)
    if (!km || !Readable((void*)SWAT_FN_KEYMAP_APPLY, 4) || memcmp((void*)SWAT_FN_KEYMAP_APPLY, expect, 4)) return;
    int* codes = (int*)(km + 0x2c);   // the rebuild indexes bucket arrays by code: keep them VK-sized
    for (int i = 0; i < 65; i++)
        if (codes[i] < 0 || codes[i] > 255) { Log("chords: clamping invalid code %d (%s) before bucket rebuild", codes[i], ChordActionName(i)); codes[i] = codes[i] & 0xff; }
    ChordRepairBuckets();
    typedef void(__thiscall * ApplyFn)(void*);
    (*(ApplyFn)SWAT_FN_KEYMAP_APPLY)(km);
}
static int ChordForAction(const char* action) {
    for (int i = 0; i < g_cfg.chordCount; i++) if (!_stricmp(g_cfg.chords[i].action, action)) return i;
    return -1;
}
static int ChordEncCode(const Config::Chord& ch) {
    return (ch.modVk == VK_SHIFT ? 256 : ch.modVk == VK_CONTROL ? 512 : 768) + ch.keyVk;
}
static int ChordAllocProxy() {
    // spare real VKs first (engine key-name/dispatch tables cover them), then 240..255
    static const int pool[] = {VK_PAUSE, VK_INSERT, VK_SCROLL, VK_NUMLOCK, VK_CAPITAL,
                               0x92, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159,
                               166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183,
                               240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255};
    uint8_t* km = ChordKeymapObj();
    int* codes = km ? (int*)(km + 0x2c) : nullptr;
    for (size_t pi = 0; pi < sizeof(pool) / sizeof(pool[0]); pi++) {
        int p = pool[pi];
        bool used = p == VK_F11 || p == VK_OEM_3;
        if (g_qol.menuKey == p || g_qol.cycleKey == p || g_qol.elementKey == p || g_qol.redKey == p || g_qol.blueKey == p) used = true;
        for (int i = 0; i < g_cfg.chordCount; i++) if (g_cfg.chords[i].proxyVk == p) used = true;
        if (codes) for (int i = 0; i < 65; i++) if (codes[i] == p) used = true;
        if (!used) return p;
    }
    return 0;
}

static int g_snapCodes[65];
static int g_plainOwned[65];   // action -> modifier we bound as a plain key (the screen keeps restoring the default)
static void* g_lostMsgElem;   // capture-message element last set to a victim action label ("X is no longer mapped.")
static bool g_snapInit = false;
static DWORD g_pendModTick[65];   // codes[idx] changed to a modifier VK: awaiting a possible chord key
static DWORD g_pendZeroTick[65];  // codes[idx] dropped to 0: defer snapshot update (possible capture victim)

static bool ChordRewriteCfg() {
    // swat.cfg is QoL's chord storage: one encoded line per chord action (replacing any
    // plain/proxy/old-encoded line for it), stale encoded lines for non-chords dropped,
    // everything else (settings, plain binds) preserved verbatim. Only writes if changed.
    char path[MAX_PATH]; _snprintf(path, sizeof(path), "%sswat.cfg", g_dir); path[MAX_PATH - 1] = 0;
    static char buf[32768], out[32768];
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    size_t o = 0;
    bool inserted[16] = {};
    char* p = buf;
    while (*p) {
        char* eol = strchr(p, '\n');
        size_t ln = eol ? (size_t)(eol - p + 1) : strlen(p);
        if (o + ln + 96 >= sizeof(out)) { Log("chords: swat.cfg unexpectedly large - rewrite skipped"); return false; }
        char tmp[256];
        size_t tl = ln < sizeof(tmp) - 1 ? ln : sizeof(tmp) - 1;
        memcpy(tmp, p, tl); tmp[tl] = 0;
        int code = 0; char act[32] = "";
        bool numeric = false;
        char* eq = strchr(tmp, '=');
        if (eq) {
            *eq = 0;
            char* v = eq + 1;
            v[strcspn(v, " \t\r\n")] = 0;
            bool digits = tmp[0] != 0;
            for (char* q = tmp; *q; q++) if (*q < '0' || *q > '9') digits = false;
            if (digits && v[0]) { code = atoi(tmp); strncpy(act, v, 31); numeric = true; }
        }
        int ci = numeric ? ChordForAction(act) : -1;
        if (ci >= 0) {
            if (!inserted[ci]) { o += (size_t)_snprintf(out + o, sizeof(out) - o, "%d=%s\r\n", ChordEncCode(g_cfg.chords[ci]), g_cfg.chords[ci].action); inserted[ci] = true; }
        } else if (numeric && code >= 256) {
            // stale encoded line for an action that is no longer a chord: drop it
        } else {
            memcpy(out + o, p, ln); o += ln;
        }
        p += ln;
    }
    for (int i = 0; i < g_cfg.chordCount; i++)
        if (!inserted[i] && !g_cfg.chords[i].command[0]) o += (size_t)_snprintf(out + o, sizeof(out) - o, "%d=%s\r\n", ChordEncCode(g_cfg.chords[i]), g_cfg.chords[i].action);
    out[o] = 0;
    if (o == n && !memcmp(out, buf, n)) return true;
    char bak[MAX_PATH]; _snprintf(bak, sizeof(bak), "%sswat.cfg.bak", g_dir); bak[MAX_PATH - 1] = 0;
    if (GetFileAttributesA(bak) == INVALID_FILE_ATTRIBUTES) CopyFileA(path, bak, TRUE);
    FILE* wf = fopen(path, "wb");
    if (!wf) { Log("chords: could not rewrite swat.cfg encoded binds"); return false; }
    fwrite(out, 1, o, wf);
    fclose(wf);
    Log("chords: rewrote swat.cfg encoded binds");
    return true;
}

// Patch the game's key-name entry (desc+12) for the proxy code to the combo string.
// Bisect-proven: when the displayed text differs from the game's key name for the bound
// code, the keymap button draws with a grey/green "modified" tint (display-passthrough
// test: orig "PAUSE" = normal fill; substituted "Shift+E" = tinted). Making the game's
// own name for the proxy BE the combo removes the mismatch at the source - the screen
// then shows Shift+E with normal fill, and the display cave's substitution is a no-op.
static void ChordPatchKeyName(Config::Chord& ch) {
    if (!ch.proxyVk) return;
    char kn[16];
    CapKeyName(ch.keyVk, kn, sizeof(kn));
    _snprintf(ch.combo, sizeof(ch.combo), "%s+%s", CapModName(ch.modVk), kn);
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x738)) return;
    uint8_t* obj = *(uint8_t**)(eng + 0x734);
    if (!obj || !Readable(obj, 0x24)) return;
    uint8_t* tab = *(uint8_t**)(obj + 0x20);
    if (!tab || !Readable(tab, (size_t)(ch.proxyVk + 1) * 4)) return;
    uint8_t* desc = *(uint8_t**)(tab + ch.proxyVk * 4);
    if (!desc || !Readable(desc, 16)) return;
    *(const char**)(desc + 12) = ch.combo;   // long display name
    *(const char**)(desc + 8) = ch.combo;    // short name (tint check compares against this)
    Log("chords: key name for proxy %d patched to '%s'", ch.proxyVk, ch.combo);
}

static DWORD g_lastChordSetTick;

static void ChordSetAction(const char* action, int mod, int key) {
    g_lastChordSetTick = GetTickCount();
    int ci = ChordForAction(action);
    if (ci < 0) {
        if (g_cfg.chordCount >= 16) { Log("chords: no room for chord %s+%d=%s (table full)", CapModName(mod), key, action); return; }
        ci = g_cfg.chordCount++;
        Config::Chord& ch0 = g_cfg.chords[ci];
        ch0.modVk = mod; ch0.keyVk = key; ch0.proxyVk = 0;
        strncpy(ch0.action, action, 31); ch0.action[31] = 0;
    }
    Config::Chord& ch = g_cfg.chords[ci];
    ch.modVk = mod; ch.keyVk = key;
    ch.command[0] = 0;   // action chords never carry a bucket command (stale slot data after a compacted clear)
    if (!ch.proxyVk) ch.proxyVk = ChordAllocProxy();
    ChordPatchKeyName(ch);
    int idx = ChordActionIndex(action);
    uint8_t* km = ChordKeymapObj();
    if (idx >= 0 && km && ch.proxyVk) {
        g_plainOwned[idx] = 0;
        int* codes = (int*)(km + 0x2c);
        codes[idx] = ch.proxyVk;
        if (g_snapInit) g_snapCodes[idx] = ch.proxyVk;
        ChordApplyBinds();
    }
    ChordRewriteCfg();
    Log("chords: %s+%d = %s (cfg-encoded %d, engine proxy key %d)", CapModName(mod), key, action, ChordEncCode(ch), ch.proxyVk);
}

static void ChordClearAction(const char* action, const char* why) {
    int ci = ChordForAction(action);
    if (ci < 0) return;
    Log("chords: %s is no longer a chord (%s); plain bind stands", action, why);
    for (int i = ci + 1; i < g_cfg.chordCount; i++) g_cfg.chords[i - 1] = g_cfg.chords[i];
    g_cfg.chordCount--;
    memset(&g_cfg.chords[g_cfg.chordCount], 0, sizeof(Config::Chord));   // vacated tail: no stale mod/command for reuse
    ChordRewriteCfg();
}

static bool ChordEngineReady() { return ChordKeymapObj() && ChordActionTable(); }

// The Keyboard Mapping screen's capture state: the KeyMapPrompt (vtable SWAT_VT_KEYMAP_PROMPT) is the top
// prompt and +0x7c holds the action element id being rebound (-1 = not capturing). While armed,
// the engine's key handler (vtable+0x40 = FUN_00543c30) forwards the next key to the set-bind
// FUN_0043fe30, which stores ONE code and conflict-clears other actions (victims) with a
// "no longer mapped" message. QoL instead takes over chord captures here: compute the chord
// from the held modifiers, store it, and swallow the key so the engine never sees it.
static uint8_t* KeyCapturePrompt() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x740)) return nullptr;
    uint8_t* mgr = *(uint8_t**)(eng + 0x73c);
    if (!mgr || !Readable(mgr, 0x40)) return nullptr;
    int n = *(int*)(mgr + 0x38);
    uint8_t** a = *(uint8_t***)(mgr + 0x34);
    if (n < 1 || n > 64 || !a || !Readable(a, 4)) return nullptr;
    uint8_t* top = a[n - 1];
    if (!top || !Readable(top, 0x84)) return nullptr;
    if (*(void**)top != (void*)SWAT_VT_KEYMAP_PROMPT) return nullptr;   // KeyMapPrompt vtable
    return *(int*)(top + 0x7c) != -1 ? top : nullptr;
}

// Bucket-command chords: no codes[] entry; the proxy key's config bucket holds the literal
// script command (executed by the script engine on dispatch, like pcontrol "btn +reload").
// FUN_00422a20 __thiscall(configObj, code, bucket, str) sets bucket string; bucket0 = release.
static void ChordSetBucketCmd(Config::Chord& ch) {
    if (!ch.proxyVk || !ch.command[0]) return;
    static const uint8_t expect[4] = {0x8b, 0x44, 0x24, 0x0c};   // mov eax,[esp+0xc] (prologue)
    // 0xe9 = the bucket guard's entry jmp (PatchBucketGuard, gamefix.cpp) - expected
    // once installed; the guard cave replicates the prologue and forwards here.
    if (!Readable((void*)SWAT_FN_CFG_SET_BUCKET, 4)) return;
    if (memcmp((void*)SWAT_FN_CFG_SET_BUCKET, expect, 4) && *(const uint8_t*)SWAT_FN_CFG_SET_BUCKET != 0xe9) return;
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4c0)) return;
    uint8_t* cfgObj = *(uint8_t**)(eng + 0x4bc);
    if (!cfgObj || !Readable(cfgObj, 0x834)) return;
    typedef void(__thiscall * SetBucketFn)(void*, int, int, const char*);
    (*(SetBucketFn)SWAT_FN_CFG_SET_BUCKET)(cfgObj, ch.proxyVk, 1, ch.command);
    (*(SetBucketFn)SWAT_FN_CFG_SET_BUCKET)(cfgObj, ch.proxyVk, 0, "");
}

static void ChordSyncInitial() {
    ConfigParseChords();
    if (!ChordEngineReady()) return;
    uint8_t* km = ChordKeymapObj();
    int* codes = (int*)(km + 0x2c);
    // Cache stock defaults NOW: only pcontrol's plain buckets exist at this point, so the
    // "btn +<action>" lookup returns the real default. Later the proxy buckets would win it.
    for (int i = 0; i < 65; i++) ChordDefaultCode(i);
    bool changed = false;
    for (int i = 0; i < g_cfg.chordCount; i++) {
        Config::Chord& ch = g_cfg.chords[i];
        if (ch.command[0]) {   // bucket-command chord: proxy + bucket string only, no codes[] entry
            if (!ch.proxyVk) ch.proxyVk = ChordAllocProxy();
            if (!ch.proxyVk) { Log("chords: no spare proxy key for cmd:%s - chord inactive", ch.command); continue; }
            ChordPatchKeyName(ch);
            ChordSetBucketCmd(ch);
            Log("chords: active %s+%d = cmd:%s (engine proxy key %d)", CapModName(ch.modVk), ch.keyVk, ch.command, ch.proxyVk);
            continue;
        }
        int idx = ChordActionIndex(ch.action);
        if (idx < 0) { Log("chords: action %s not in the engine keymap table - chord inactive", ch.action); continue; }
        if (!ch.proxyVk) ch.proxyVk = ChordAllocProxy();
        if (!ch.proxyVk) { Log("chords: no spare proxy key for %s - chord inactive", ch.action); continue; }
        ChordPatchKeyName(ch);
        if (codes[idx] != ch.proxyVk) { LogV(2, "chords: codes[%d] (%s) %d -> proxy %d", idx, ch.action, codes[idx], ch.proxyVk); codes[idx] = ch.proxyVk; changed = true; }
        Log("chords: active %s+%d = %s (cfg-encoded %d, engine proxy key %d)", CapModName(ch.modVk), ch.keyVk, ch.action, ChordEncCode(ch), ch.proxyVk);
    }
    if (changed) ChordApplyBinds();
    memcpy(g_snapCodes, codes, sizeof(g_snapCodes));
    g_snapInit = true;
    ChordRewriteCfg();   // migrates legacy ini chords / dual lines into encoded-only storage
}

// The game's capture completes on the first keydown (the modifier alone for chords) and
// set-bind conflict-clears any other action bound to that code (codes[j] = 0). After QoL
// patches the captured action to its proxy, restore victims from the pre-capture snapshot
// so e.g. halfthrow (Shift) survives a Shift+E capture for usegeneric.
static void ChordRestoreVictims(int capturedCode, int excludeIdx) {
    if (!capturedCode) return;
    uint8_t* km = ChordKeymapObj();
    if (!km) return;
    int* codes = (int*)(km + 0x2c);
    bool restored = false;
    for (int j = 0; j < 65; j++) {
        if (j == excludeIdx) continue;
        if (codes[j] == 0 && g_snapCodes[j] == capturedCode) {
            codes[j] = capturedCode;
            g_snapCodes[j] = capturedCode;
            g_pendZeroTick[j] = 0;
            Log("chords: restored %s bind %d (cleared by capture)", ChordActionName(j), capturedCode);
            restored = true;
        }
    }
    if (restored) ChordApplyBinds();
    if (restored && g_lostMsgElem) {
        // replace the false "X is no longer mapped." message with our own confirmation
        const char* cur = Readable(g_lostMsgElem, 4) ? *(const char**)g_lostMsgElem : nullptr;
        Log("chords: lost-msg elem=%p cur='%s'", g_lostMsgElem, cur && Readable(cur, 64) ? cur : "?");
        if (cur && Readable(cur, 16) && (strstr(cur, "no longer mapped") || !cur[0])) {
            typedef void(__thiscall * SetTextFn)(void*, const char*);
            (*(SetTextFn)SWAT_FN_TEXT_SET)(g_lostMsgElem, "");   // through the cave (passthrough for empty text)
            Log("chords: cleared false 'no longer mapped' message");
        }
        g_lostMsgElem = nullptr;
    }
}

// The prompt's yellow message line is the string field at prompt+0x84, drawn by its draw
// handler. Set it exactly like the engine does internally: the generic set-text routine with
// the field's address as the "element" (this is also what the QoL prompt-message cave does
// when it clears the false alarm). The string must persist - set-text keeps the pointer.
static void ChordPromptMessage(uint8_t* prompt, const char* text) {
    if (!prompt || !text || !Readable(prompt, 0x88)) return;
    static char buf[128];
    lstrcpynA(buf, text, sizeof(buf));
    typedef void(__thiscall * SetTextFn)(void*, const char*);
    ((SetTextFn)SWAT_FN_TEXT_SET)(prompt + 0x84, buf);
}

// Called by the gamefix cave at FUN_00428540 (mission scene open): remember the scene name.
extern "C" void QoLNoteSceneName(const char* name) { cells::NoteScene(name); }

// Called from the gamefix cave at FUN_004400a0 (keymap Reset to Defaults): the reset zeroes
// every code and re-applies pcontrol.con defaults, so QoL chords must go too - they own their
// action's code slot and would otherwise re-assert their proxies over the reset.
extern "C" void HooksResetChords() {
    // Sanitize first: a code >= 256 in codes[] makes the engine's reset index past its
    // 256-entry bucket arrays (FUN_00422a20(code,...)) and corrupt memory.
    uint8_t* km0 = ChordKeymapObj();
    if (km0) {
        int* cs = (int*)(km0 + 0x2c);
        for (int i = 0; i < 65; i++)
            if (cs[i] < 0 || cs[i] > 255) { Log("chords: clamping invalid code %d (%s)", cs[i], ChordActionName(i)); cs[i] = cs[i] & 0xff; }
    }
    memset(g_plainOwned, 0, sizeof(g_plainOwned));   // even with no chords: reset ends QoL ownership
    if (!g_cfg.chordCount) return;
    Log("chords: keymap reset to defaults - dropping %d chords", g_cfg.chordCount);
    g_cfg.chordCount = 0;
    memset(g_cfg.chords, 0, sizeof(g_cfg.chords));
    ChordRewriteCfg();
}

static void ChordReconcile() {
    if (!g_snapInit) { ChordSyncInitial(); return; }
    if (!ChordEngineReady()) return;
    {   // re-assert bucket-command strings (game applies/reloads may have overwritten them)
        uint8_t* eng = QolEngine();
        uint8_t* cfgObj = eng && Readable(eng, 0x4c0) ? *(uint8_t**)(eng + 0x4bc) : nullptr;
        if (cfgObj && Readable(cfgObj, 0x834)) {
            for (int i = 0; i < g_cfg.chordCount; i++) {
                Config::Chord& ch = g_cfg.chords[i];
                if (!ch.command[0] || !ch.proxyVk) continue;
                const char* cur = *(const char**)(cfgObj + 0x834 + (256 + ch.proxyVk) * 4);
                if (!cur || !Readable(cur, 2) || strcmp(cur, ch.command)) {
                    ChordSetBucketCmd(ch);
                    LogV(1, "chords: re-asserted bucket command for proxy %d", ch.proxyVk);
                }
            }
        }
    }
    uint8_t* km = ChordKeymapObj();
    int* codes = (int*)(km + 0x2c);
    DWORD now = GetTickCount();
    bool menu = !InMissionSession();
    // codes[] must stay VK-sized: encoded chord codes (>=256) loaded from swat.cfg would be
    // used as bucket indices by the engine and corrupt its tables (crash in FUN_00422a50).
    for (int i = 0; i < 65; i++)
        if (codes[i] < 0 || codes[i] > 255) { Log("chords: clamping invalid code %d (%s)", codes[i], ChordActionName(i)); codes[i] = codes[i] & 0xff; }
    // Actions whose bind was stolen by another chord's proxy key (the engine's bucket scripts
    // can assign a proxy to whichever action they name): put the snapshot back before the
    // change tracking below would accept it as a legit capture.
    for (int idx = 0; idx < 65; idx++) {
        const char* nm = ChordActionName(idx);
        if (!nm[0] || ChordForAction(nm) >= 0) continue;
        int cur = codes[idx];
        if (!cur || cur == g_snapCodes[idx]) continue;
        bool proxy = false;
        for (int i = 0; i < g_cfg.chordCount; i++) if (g_cfg.chords[i].proxyVk == cur) { proxy = true; break; }
        if (!proxy) continue;
        codes[idx] = g_snapCodes[idx];
        ChordApplyBinds();
        Log("chords: restored %s bind %d (proxy %d belongs to another chord)", nm, g_snapCodes[idx], cur);
    }
    for (int idx = 0; idx < 65; idx++) {
        int cur = codes[idx];
        if (cur == g_snapCodes[idx]) continue;
        const char* name = ChordActionName(idx);
        if (!name[0]) { g_snapCodes[idx] = cur; continue; }
        int ci = ChordForAction(name);
        if (ci >= 0) {
            // a chord owns its action's code slot: the screen keeps restoring the stock
            // default for it, which is an artifact - keep the proxy instead of dropping it
            Config::Chord& ch = g_cfg.chords[ci];
            int defc = ChordDefaultCode(idx);
            if (ch.proxyVk && cur != ch.proxyVk && cur == defc) {
                codes[idx] = ch.proxyVk;
                g_snapCodes[idx] = ch.proxyVk;
                ChordApplyBinds();
                Log("chords: kept %s on proxy %d (engine wrote default %d)", name, ch.proxyVk, cur);
                continue;
            }
            if (cur == ch.proxyVk) { g_snapCodes[idx] = cur; continue; }
        }
        if (g_plainOwned[idx] && cur == ChordDefaultCode(idx)) {
            // same writer, but the action's binding is our plain modifier: put it back
            codes[idx] = g_plainOwned[idx];
            g_snapCodes[idx] = g_plainOwned[idx];
            ChordApplyBinds();
            Log("chords: kept %s on %s (engine wrote default %d)", name, CapModName(g_plainOwned[idx]), cur);
            continue;
        }
        g_plainOwned[idx] = 0;   // any other change is deliberate: stop owning the slot
        if (!menu) {
            // capture only happens in menus; in a mission just track (reassert proxy below)
            if (ci >= 0 && g_cfg.chords[ci].proxyVk && cur != g_cfg.chords[ci].proxyVk) {
                codes[idx] = g_cfg.chords[ci].proxyVk;
                ChordApplyBinds();
            }
            g_snapCodes[idx] = codes[idx];
            continue;
        }
        if (ci >= 0 && g_cfg.chords[ci].proxyVk && now - g_lastChordSetTick < 2000 &&
            (cur == g_cfg.chords[ci].modVk || cur == g_cfg.chords[ci].keyVk)) {
            // keyup-driven re-capture of the same chord just applied: quietly re-patch
            // instead of plain-clearing/re-chording (log oscillation in boot logs)
            codes[idx] = g_cfg.chords[ci].proxyVk;
            g_snapCodes[idx] = codes[idx];
            ChordRestoreVictims(cur, idx);
            continue;
        }
        bool candFresh = g_capMod && ((now - g_capTick) < 5000 || (GetKeyState(g_capMod) & 0x8000));
        bool isModCode = cur == VK_SHIFT || cur == VK_CONTROL || cur == VK_MENU;
        if (isModCode) {
            // Capturing chords is QoL's job now (capture takeover in HookProc): a modifier
            // landing in codes[] is a plain modifier bind, so wait briefly for a possible
            // follow-up and then accept it as-is. (The old candidate->chord conversion here
            // mis-attributed the globally remembered Shift+E to whatever action the engine
            // happened to capture next - e.g. turning halfthrow into Shift+E.)
            if (!g_pendModTick[idx]) { g_pendModTick[idx] = now; continue; }
            if (now - g_pendModTick[idx] < 6000) continue;
            g_pendModTick[idx] = 0;
            if (ci >= 0) ChordClearAction(name, "plain modifier bind captured");
            g_snapCodes[idx] = cur;
            continue;
        }
        g_pendModTick[idx] = 0;
        if (cur == 0 && g_snapCodes[idx] != 0) {
            // possibly cleared as a capture victim: keep snapshot until a chord capture
            // restores it (ChordRestoreVictims) or the deferral expires
            if (!g_pendZeroTick[idx]) { g_pendZeroTick[idx] = now; continue; }
            if (now - g_pendZeroTick[idx] < 6000) continue;
            g_pendZeroTick[idx] = 0;
            if (ci >= 0) ChordClearAction(name, "bind cleared");
            g_snapCodes[idx] = 0;
            continue;
        }
        g_pendZeroTick[idx] = 0;
        if (ci >= 0) {
            Config::Chord& ch = g_cfg.chords[ci];
            int enc = ChordEncCode(ch);
            Log("chords: codes[%d] %s: snap %d -> %d (chord %s+%d enc %d proxy %d)", idx, name,
                g_snapCodes[idx], cur, CapModName(ch.modVk), ch.keyVk, enc, ch.proxyVk);
            bool dup = ch.modVk && ch.proxyVk &&
                       (cur == ch.keyVk || cur == enc || cur == (enc & 0xff)) &&
                       now - g_lastChordSetTick < 3000;
            if (dup) {
                // the engine's own capture completed for the same key right after QoL's
                // takeover (its UI keys are polled, not only message-driven): keep the chord
                codes[idx] = ch.proxyVk;
                g_snapCodes[idx] = ch.proxyVk;
                ChordApplyBinds();
                Log("chords: re-asserted proxy %d for %s after duplicate capture of %d", ch.proxyVk, name, cur);
                continue;
            }
            char why[80];
            _snprintf(why, sizeof(why), "plain key %d captured in Keyboard Mapping", cur);
            ChordClearAction(name, why);
        }
        g_snapCodes[idx] = cur;
    }
}

// In-game keymap display: gamefix cave at FUN_00460fa0 (generic set-text) calls this for every
// text assignment; for keymap_btn_key_<action> elements with a QoL chord, substitute the full
// combo. Fallback (element naming varies by screen): if the text being set is exactly the
// game's own key name for a chord's proxy code, it can only be that chord's button - the
// proxy is unique per chord action and allocation avoids every real bind.
static const char* ChordGameKeyName(int code) {   // display name table at engine+0x734 (+0x20 array, name at desc+12)
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x738) || code < 0 || code > 255) return nullptr;
    uint8_t* obj = *(uint8_t**)(eng + 0x734);
    if (!obj || !Readable(obj, 0x24)) return nullptr;
    uint8_t* tab = *(uint8_t**)(obj + 0x20);
    if (!tab || !Readable(tab, (size_t)(code + 1) * 4)) return nullptr;
    uint8_t* desc = *(uint8_t**)(tab + code * 4);
    if (!desc || !Readable(desc, 16)) return nullptr;
    const char* name = *(const char**)(desc + 12);
    return name && Readable(name, 2) ? name : nullptr;
}
static bool ChordCapturePending() {   // a capture-completion conflict is in flight (mod code written or victim zeroed vs snapshot)
    if (!g_snapInit) return false;
    uint8_t* km = ChordKeymapObj();
    if (!km) return false;
    int* codesNow = (int*)(km + 0x2c);
    for (int i = 0; i < 65; i++) {
        int s = g_snapCodes[i];
        bool snapMod = s == VK_SHIFT || s == VK_CONTROL || s == VK_MENU;
        if ((codesNow[i] == VK_SHIFT || codesNow[i] == VK_CONTROL || codesNow[i] == VK_MENU) && codesNow[i] != s) return true;
        if (snapMod && codesNow[i] == 0) return true;
    }
    return false;
}
extern "C" const char* QoLKeybindDisplay(void* elem, const char* orig) {
    if (!elem || !orig || !g_cfg.chordCount) return orig;
    if (strstr(orig, "no longer mapped")) {
        // false alarm from a chord capture's conflict-clear (victim is restored by reconcile):
        // suppress now, replace with our confirmation at restore time. Legit plain-capture
        // conflicts (no capture pending) pass through untouched.
        bool pend = ChordCapturePending();
        if (pend) { g_lostMsgElem = elem; return ""; }   // persistent message elem: overwrite any scratch recording
        return orig;
    }
    static char buf[32];
    auto combo = [&](const Config::Chord& ch) -> const char* {
        char kn[16];
        CapKeyName(ch.keyVk, kn, sizeof(kn));
        _snprintf(buf, sizeof(buf), "%s+%s", CapModName(ch.modVk), kn);
        return buf;
    };
    {   // primary: txt element name at +4 ("#keymap_btn_key_<action>"). NOT +8: that's the
        // background element, whose set-text carries its TEXTURE name ("keymap_default") -
        // substituting there broke texture lookup (grey/green placeholder fill).
        const char* pfx = "keymap_btn_key_";
        for (int oi = 0; oi < 1; oi++) {
            int off = 4;
            if (!Readable(elem, off + 4)) continue;
            const char* name = *(const char**)((uint8_t*)elem + off);
            if (!name || !Readable(name, 16)) continue;
            if (name[0] == '#') name++;
            if (strncmp(name, pfx, 15)) continue;
            const char* action = name + 15;
            for (int i = 0; i < g_cfg.chordCount; i++) {
                const Config::Chord& ch = g_cfg.chords[i];
                if (!ch.action[0] || ch.command[0]) continue;   // bucket-command chords have no action name (empty prefix would match everything)
                if (_stricmp(ch.action, action) && strncmp(action, ch.action, strlen(ch.action))) continue;
                const char* r = combo(ch);
                static bool loggedPrimary;
                if (!loggedPrimary) { loggedPrimary = true; Log("chords: keymap label via element name (+%d) -> %s", off, r); }
                return r;
            }
            break;
        }
    }
    for (int i = 0; i < g_cfg.chordCount; i++) {
        const Config::Chord& ch = g_cfg.chords[i];
        if (!ch.proxyVk) continue;
        const char* kn = ChordGameKeyName(ch.proxyVk);
        if (kn && orig[0] && !_stricmp(kn, orig)) {
            static bool logged;
            const char* r = combo(ch);
            if (!logged) { logged = true; Log("chords: keymap label via proxy-name fallback -> %s (orig '%s')", r, orig); }
            return r;
        }
    }
    {   // capture-conflict message (label-first variant): set-bind's conflict branch clears
        // the victim's code to 0, then sets its label on the message element (appends follow).
        // Record that element when the label's action is currently cleared (vs snapshot) so
        // ChordRestoreVictims can replace the false alarm when it restores the victim.
        if (g_snapInit) {
            uint8_t* tab = ChordActionTable();
            uint8_t* km = ChordKeymapObj();
            if (tab && km) {
                int* codesNow = (int*)(km + 0x2c);
                for (int i = 0; i < 65; i++) {
                    uint8_t* desc = *(uint8_t**)(tab + i * 4);
                    if (!desc || !Readable(desc, 16)) continue;
                    const char* label = *(const char**)(desc + 12);
                    if (label && Readable(label, 2) && !_stricmp(label, orig)) {
                        if (codesNow[i] == 0 && g_snapCodes[i] != 0 && !g_lostMsgElem) g_lostMsgElem = elem;
                        break;
                    }
                }
            }
        }
    }
    return orig;
}

// Prompt-message cave helper (gamefix PatchPromptMsg on FUN_00536fa0): the capture handler
// dispatches the built "X is no longer mapped." string here (msg 0x186a4) for the prompt to
// copy into its message element (prompt+0x84). Mid-chord-capture that message is a false
// alarm (victim restored by reconcile): record the persistent element and neuter the string.
extern "C" void QoLPromptMsg(void* thisObj, int msgId, void* strObj) {
    if (msgId != 0x186a4 || !strObj || !Readable(strObj, 4)) return;
    const char* t = *(const char**)strObj;
    if (!t || !Readable(t, 16) || !strstr(t, "no longer mapped")) return;
    if (!ChordCapturePending()) return;
    g_lostMsgElem = (uint8_t*)thisObj + 0x84;
    *(const char**)strObj = "";
    Log("chords: suppressed 'no longer mapped' prompt message");
}

// Called by the gamefix cave after the engine's cfg save (FUN_004420e0) returns: the engine
// just rewrote swat.cfg from codes[] (plain/proxy codes), so put the encoded chord lines back.
extern "C" void QoLAfterCfgSave() {
    ConfigParseChords();
    if (g_cfg.chordCount) ChordRewriteCfg();
}

// Per-frame poll (frontend BeginScene): deferred cfg writes from in-game capture get detected
// promptly even without further key/mouse events; candidate clears once consumed or in mission.
void HooksPollKeybinds() {
    static DWORD lastPoll = 0;
    DWORD now = GetTickCount();
    if (now - lastPoll < 250) return;
    lastPoll = now;
    if (InMissionSession()) g_capMod = 0;
    ChordReconcile();
}

static LRESULT CALLBACK HookProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (g_rig && ((m == WM_ACTIVATEAPP && !wp) || (m == WM_ACTIVATE && LOWORD(wp) == WA_INACTIVE) || m == WM_KILLFOCUS)) return 0;
    bool hookQol = g_cfg.gameFixes && (g_cfg.gameplay || g_cfg.overlays || g_cfg.debug);
    if (!hookQol) {
        // Vanilla mode: QoL intercepts nothing, but the wrapper's own coordinate
        // translations still apply - without them mouse clicks land in real window
        // coordinates instead of the game's virtual ones and menu buttons never
        // hit (and WM_SIZE would not report the virtual mode). These three cases
        // mirror the translation switch at the end of this function.
        switch (m) {
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN: case WM_MBUTTONUP:
        case WM_MBUTTONDBLCLK: case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
            if (ApiReady()) lp = MapMouse(lp);
            break;
        case WM_MOUSEWHEEL:                                // screen coordinates
            if (ApiReady()) { POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)}; r_ScreenToClient(h, &pt); lp = MapMouse(MAKELPARAM(pt.x, pt.y)); }
            break;
        case WM_SIZE:                                      // the game sees its own resolution
            if (ApiReady() && wp != SIZE_MINIMIZED) { int w, hh; ApiVirtualMode(w, hh); lp = MAKELPARAM(w, hh); }
            break;
        }
        return CallWindowProcA(g_oldProc, h, m, wp, lp);
    }
    // In menus the console toggle is inert: its command checks engine+0x78c,
    // which mission init sets but menu init does not (the -console command-line
    // flag sets it at startup). Set it and call the toggle directly when the
    // console key is pressed outside a mission; in a mission the game's own
    // handling runs as before - it switches element focus (look off, console
    // owns the mouse), which calling the open-helper directly does NOT do
    // (that left the view element active: camera rotated in the console).
    // NOTE: gate on the session itself, not HudSeenRecently (that only ticks
    // when the QoL menu element is drawn, unreliably in missions).
    if (g_cfg.debug && m == WM_KEYDOWN && wp == VK_OEM_3 && !InMissionSession()) {
        uint8_t* eng = QolEngine();
        if (eng && Readable(eng, 0x790)) {
            if (!ConsoleVisible() && !*(uint32_t*)(eng + 0x78c)) *(uint32_t*)(eng + 0x78c) = 1;
            ((void(__thiscall*)(void*))SWAT_FN_CONSOLE_TOGGLE)(eng);
            return 0;
        }
    }
    if (g_cfg.debug && (m == WM_KEYDOWN || m == WM_CHAR) && !ConsoleVisible()) {
        if (g_conMarker) {   // console closed mid-edit: strip the caret marker so it never reaches Execute
            uint8_t* con = ConObj();
            if (con) { ConSync(con); g_conActive = false; ConRewrite(con); }
            else g_conMarker = false;
        }
        g_conActive = false; g_conAnchor = -1;
    }
    if (g_cfg.gameplay && m == WM_KEYDOWN && !ConsoleVisible() && !InMissionSession()) {
        // Remember modifier+key in menus. If the Keyboard Mapping capture just stored the
        // modifier alone for an action (it completes on the first keydown), the per-frame
        // poll turns that into a chord for this key (ChordReconcile).
        int mod = (GetKeyState(VK_SHIFT) & 0x8000) ? VK_SHIFT : (GetKeyState(VK_CONTROL) & 0x8000) ? VK_CONTROL : (GetKeyState(VK_MENU) & 0x8000) ? VK_MENU : 0;
        if (mod && wp != VK_SHIFT && wp != VK_CONTROL && wp != VK_MENU) { g_capMod = mod; g_capKey = (int)wp; g_capTick = GetTickCount(); }
    }
    if (g_cfg.gameplay && (m == WM_KEYDOWN || m == WM_LBUTTONDOWN || m == WM_MOUSEMOVE)) HooksPollKeybinds();   // menus render without BeginScene; messages drive chord sync/capture reconcile (throttled inside)
    // Keyboard Mapping capture takeover: while a KeyMapPrompt has an action armed, QoL owns
    // the next key. A held modifier + key becomes a chord (proxy in codes[], encoded cfg line);
    // a bare key falls through to the engine's own plain-bind path.
    if (g_cfg.gameplay && (m == WM_KEYDOWN || m == WM_SYSKEYDOWN)) {
        uint8_t* cap = KeyCapturePrompt();
        if (cap) {
            int action = *(int*)(cap + 0x7c) - 0x520c;
            const char* an = (action >= 0 && action < 65) ? ChordActionName(action) : "";
            if (wp == VK_ESCAPE) {
                *(int*)(cap + 0x7c) = -1;
                g_capPendingMod = 0;
                Log("chords: capture cancelled");
                return 0;
            }
            if (wp == VK_SHIFT || wp == VK_CONTROL || wp == VK_MENU) {
                if (!g_capPendingMod) { g_capPendingMod = (int)wp; g_capPendingTick = GetTickCount(); }
                return 0;   // never bind a modifier alone here: a key may still follow (chord)
            }
            int mod = (GetKeyState(VK_SHIFT) & 0x8000) ? VK_SHIFT : (GetKeyState(VK_CONTROL) & 0x8000) ? VK_CONTROL : (GetKeyState(VK_MENU) & 0x8000) ? VK_MENU : 0;
            if (mod && an[0]) {
                g_capPendingMod = 0;
                Log("chords: capture takeover %s+%d = %s", CapModName(mod), (int)wp, an);
                ChordSetAction(an, mod, (int)wp);
                *(int*)(cap + 0x7c) = -1;
                return 0;
            }
            g_capPendingMod = 0;   // plain key: engine path
        }
    }
    // Modifier tapped and released during capture: bind it as a plain key (user intent:
    // "press Shift and let go" = key Shift; holding Shift while pressing a key = chord).
    if (g_cfg.gameplay && m == WM_KEYUP && g_capPendingMod && (int)wp == g_capPendingMod) {
        int mod = g_capPendingMod;
        g_capPendingMod = 0;
        uint8_t* cap = KeyCapturePrompt();
        if (cap && GetTickCount() - g_capPendingTick < 2000) {
            int action = *(int*)(cap + 0x7c) - 0x520c;
            const char* an = (action >= 0 && action < 65) ? ChordActionName(action) : "";
            uint8_t* km = ChordKeymapObj();
            int idx = an[0] ? ChordActionIndex(an) : -1;
            if (km && idx >= 0) {
                ChordClearAction(an, "plain modifier captured");
                int* codes = (int*)(km + 0x2c);
                // one key, one action: the engine's set-bind would clear any other action
                // bound to this modifier; we swallowed the key, so do it ourselves
                char lastLost[64] = "";
                for (int j = 0; j < 65; j++) {
                    if (j == idx || codes[j] != mod) continue;
                    codes[j] = 0;
                    if (g_snapInit) g_snapCodes[j] = 0;
                    Log("chords: cleared %s (was %s, now bound to %s)", ChordActionName(j), CapModName(mod), an);
                    lstrcpynA(lastLost, ChordActionLabel(j), sizeof(lastLost));
                }
                codes[idx] = mod;
                if (g_snapInit) g_snapCodes[idx] = mod;
                g_plainOwned[idx] = mod;
                ChordApplyBinds();
                *(int*)(cap + 0x7c) = -1;
                Log("chords: capture %s = %s (plain key)", CapModName(mod), an);
                // The engine normally refreshes the button label as part of its capture; we
                // swallowed it, so reopen the same keymap page to redraw labels from codes[].
                const char* pn = *(const char**)(cap + 0x68);
                if (pn && Readable(pn, 2)) {
                    char page[48], cmd[96];
                    lstrcpynA(page, pn, sizeof(page));
                    for (char* q = page; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 'a' - 'A';
                    _snprintf(cmd, sizeof(cmd), "popprompts 1; run %s.con", page);
                    cap = nullptr;   // the exec destroys the prompt
                    ConsoleExecCmd(cmd);
                }
                if (lastLost[0]) {
                    // after the refresh: the reopened prompt has a fresh message element
                    char msg[96];
                    _snprintf(msg, sizeof(msg), "%s is no longer mapped.", lastLost);
                    ChordPromptMessage(QolTopPrompt(), msg);   // same yellow warning the engine's set-bind shows
                }
            }
        }
        return 0;   // the matching keydown was swallowed too
    }
    // QoL modifier chords: modifier+key synthesizes the action's engine proxy key (the sync
    // patched codes[action] to the proxy, so engine dispatch fires the action). Skipped while
    // the dev console is open (its Ctrl+V/C/X editing takes precedence). The proxy press is
    // offered to the QoL message callbacks first so quick restrain can consume a chord-bound
    // interact key instead of the game action firing. Mission-only: in menus the synthesized
    // proxy keydown lands on the focused UI element (e.g. a keymap button mid-capture) and
    // leaves it stuck in a pressed/awaiting visual, and menu keys should pass through as-is.
    if (g_cfg.gameplay && m == WM_KEYDOWN && !ConsoleVisible() && InMissionSession()) {
        if (!g_chordSwallowInit) { for (int i = 0; i < 256; i++) g_chordSwallow[i] = -1; g_chordSwallowInit = true; }
        { static bool chordsParsed = false; if (!chordsParsed) { chordsParsed = true; ConfigParseChords(); } }
        bool mods[3] = {(GetKeyState(VK_SHIFT) & 0x8000) != 0, (GetKeyState(VK_CONTROL) & 0x8000) != 0, (GetKeyState(VK_MENU) & 0x8000) != 0};
        for (int i = 0; i < g_cfg.chordCount; i++) {
            const Config::Chord& ch = g_cfg.chords[i];
            int mi = ch.modVk == VK_CONTROL ? 1 : (ch.modVk == VK_MENU ? 2 : 0);
            if (wp == (WPARAM)ch.keyVk && mods[mi] && ch.proxyVk) {
                if (g_cb.onMessage) {
                    LRESULT r;
                    if (g_cb.onMessage(h, WM_KEYDOWN, ch.proxyVk, lp, &r)) { g_chordSwallow[ch.keyVk & 255] = ch.proxyVk + 256; return r; }
                }
                g_chordSwallow[ch.keyVk & 255] = ch.proxyVk;
                CallWindowProcA(g_oldProc, h, WM_KEYDOWN, ch.proxyVk, lp);
                return 0;
            }
        }
    }
    if (m == WM_KEYUP && !ConsoleVisible() && g_chordSwallowInit && wp < 256 && g_chordSwallow[wp] >= 0) {
        int v = g_chordSwallow[wp];
        g_chordSwallow[wp] = -1;
        int proxy = v >= 256 ? v - 256 : v;
        bool consumed = v >= 256;
        if (g_cb.onMessage) {
            LRESULT r;
            if (g_cb.onMessage(h, WM_KEYUP, proxy, lp, &r)) return r;
        }
        if (!consumed) CallWindowProcA(g_oldProc, h, WM_KEYUP, proxy, lp);
        return 0;
    }
    // Native .con command menu is modal: it owns its navigation keys before the console
    // editor (which would eat Up/Down/Enter) and before the game.
    if (g_cfg.overlays && m == WM_KEYDOWN && nativeui::Active()) {
        if (m == WM_KEYDOWN) {
            switch (wp) {
            case VK_UP: ctx::NativeMove(-1); return 0;
            case VK_DOWN: ctx::NativeMove(1); return 0;
            case VK_RETURN: ctx::NativeChoose(ctx::NativeSelected()); return 0;
            case VK_ESCAPE: nativeui::Close(); return 0;
            }
        }
        if (m == WM_KEYUP && (wp == VK_UP || wp == VK_DOWN || wp == VK_RETURN || wp == VK_ESCAPE)) return 0;
    }
    if (g_cfg.debug && m == WM_KEYDOWN && ConsoleVisible()) {
        uint8_t* con = ConObj();
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (con && (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_HOME || wp == VK_END || wp == VK_DELETE ||
                    (ctrl && wp == 'V') || (shift && wp == VK_INSERT) || (ctrl && wp == 'C') || (ctrl && wp == 'X') ||
                    (g_conActive && (wp == VK_BACK || wp == VK_RETURN)))) {
            ConSync(con);
            g_conActive = true;
            if (ctrl && wp == 'V') { ConPaste(h, con); return 0; }
            if (shift && wp == VK_INSERT) { ConPaste(h, con); return 0; }
            if (ctrl && wp == 'C') { ConCopy(h, con, false); return 0; }
            if (ctrl && wp == 'X') { ConCopy(h, con, true); return 0; }
            if (wp == VK_RETURN) { g_conActive = false; g_conAnchor = -1; ConRewrite(con); }   // strip marker, then fall through: game executes the clean line
            else if (wp == VK_LEFT) {
                if (shift) { if (g_conAnchor < 0) g_conAnchor = g_conCur; if (g_conCur > 0) g_conCur--; }
                else if (g_conAnchor >= 0) { g_conCur = g_conAnchor < g_conCur ? g_conAnchor : g_conCur; g_conAnchor = -1; }
                else if (g_conCur > 0) g_conCur--;
                ConRewrite(con);
                return 0;
            } else if (wp == VK_RIGHT) {
                if (shift) { if (g_conAnchor < 0) g_conAnchor = g_conCur; if (g_conCur < g_conLen) g_conCur++; }
                else if (g_conAnchor >= 0) { g_conCur = g_conAnchor < g_conCur ? g_conCur : g_conAnchor; g_conAnchor = -1; }
                else if (g_conCur < g_conLen) g_conCur++;
                ConRewrite(con);
                return 0;
            } else if (wp == VK_HOME) {
                if (shift && g_conAnchor < 0) g_conAnchor = g_conCur;
                if (!shift) g_conAnchor = -1;
                g_conCur = 0;
                ConRewrite(con);
                return 0;
            } else if (wp == VK_END) {
                if (shift && g_conAnchor < 0) g_conAnchor = g_conCur;
                if (!shift) g_conAnchor = -1;
                g_conCur = g_conLen;
                ConRewrite(con);
                return 0;
            } else if (wp == VK_DELETE) {
                if (g_conAnchor >= 0) ConEraseSel();
                else if (g_conCur < g_conLen) { memmove(g_conShadow + g_conCur, g_conShadow + g_conCur + 1, g_conLen - g_conCur - 1); g_conLen--; }
                ConRewrite(con);
                return 0;
            } else if (wp == VK_BACK) {
                if (g_conAnchor >= 0) ConEraseSel();
                else if (g_conCur > 0) { memmove(g_conShadow + g_conCur - 1, g_conShadow + g_conCur, g_conLen - g_conCur); g_conLen--; g_conCur--; }
                ConRewrite(con);
                return 0;
            }
        }
    }
    if (g_cfg.debug && m == WM_CHAR && g_conActive && ConsoleVisible()) {
        uint8_t* con = ConObj();
        if (con && wp >= 0x20 && wp != 0x7f) { char ch = (char)wp; ConInsert(con, &ch, 1); return 0; }
    }
    if (g_cfg.debug && m == WM_KEYDOWN && (wp == VK_UP || wp == VK_DOWN) && ConsoleVisible()) {
        wp = (wp == VK_UP) ? VK_PRIOR : VK_NEXT;
        static bool logged;
        if (!logged) { logged = true; Log("console keys: Up/Down mapped to PgUp/PgDn while the console is open"); }
    }
    if (g_cb.onMessage) {
        LRESULT r;
        if (g_cb.onMessage(h, m, wp, lp, &r)) return r;
    }
    switch (m) {
    case WM_KEYDOWN:
        if (g_cfg.overlays && wp == VK_ESCAPE && QolPromptOursTop()) { ConsoleExecCmd("popprompts 1"); return 0; }
        if (g_cfg.debug && wp == VK_F11) TraceStart();
        break;
    case WM_ACTIVATEAPP:
        g_active = wp != 0;
        if (!g_active) ClipCursor(nullptr);   // never leave a stale clip behind for other apps
        break;
    case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: case WM_MBUTTONDOWN: case WM_MBUTTONUP:
    case WM_MBUTTONDBLCLK: case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
        if (ApiReady()) lp = MapMouse(lp);
        if (g_cfg.overlays && nativeui::Active() && (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK)) {
            nativeui::Click((short)LOWORD(lp), (short)HIWORD(lp));
            return 0;   // modal native menu: no game input behind it
        }
        if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) {
            if (g_cfg.overlays && QolPromptOursTop()) {
                QolPromptClick((short)LOWORD(lp), (short)HIWORD(lp));
                return 0;   // modal QoL prompt: swallow (no weapon fire behind the screen)
            }
        }
        break;
    case WM_MOUSEWHEEL:                                // screen coordinates
        if (ApiReady()) { POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)}; r_ScreenToClient(h, &pt); lp = MapMouse(MAKELPARAM(pt.x, pt.y)); }
        break;
    case WM_SIZE:                                      // the game sees its own resolution
        if (ApiReady() && wp != SIZE_MINIMIZED) { int w, hh; ApiVirtualMode(w, hh); lp = MAKELPARAM(w, hh); }
        break;
    }
    return CallWindowProcA(g_oldProc, h, m, wp, lp);
}

// ---- message boxes ------------------------------------------------------------------------------
// The game's error dialogs (its generic error box FUN_00557040 and direct calls) pop a modal
// MessageBox over the borderless window; starting a nonexistent map from the console showed
// one, and after clicking OK the game was left frozen/unresponsive. Suppress them instead:
// log the text (and print it into the game console when it's been used recently) and return
// the safe button for the dialog style, exactly as if the user had clicked it. Rate-limited
// so a game stuck in a message loop still gets a real dialog as an escape hatch.
static DWORD g_mbWindowStart;
static int g_mbCount;
static bool MbRateOk() {
    DWORD now = GetTickCount();
    if ((int)(now - g_mbWindowStart) > 5000) { g_mbWindowStart = now; g_mbCount = 0; }
    return ++g_mbCount <= 30;
}
static int MbReply(UINT type) {
    switch (type & 0xf) {
    case 4: return IDNO;        // MB_YESNO: don't cancel/abort whatever prompted
    case 3: case 5: case 6: return IDCANCEL;
    case 2: return IDIGNORE;    // MB_ABORTRETRYIGNORE: never abort on error text alone
    default: return IDOK;
    }
}
static void MbClean(char* buf, size_t n, const char* s) {
    size_t i = 0;
    if (s) for (; s[i] && i + 1 < n; i++) buf[i] = (s[i] == '\n' || s[i] == '\r') ? ' ' : s[i];
    buf[i] = 0;
}
static int WINAPI h_MessageBoxA(HWND h, LPCSTR text, LPCSTR caption, UINT type) {
    if (!g_cfg.gameFixes || !g_cfg.debug || !MbRateOk()) return r_MessageBoxA(h, text, caption, type);
    char buf[256];
    MbClean(buf, sizeof(buf), text);
    Log("message box suppressed: %s", buf);
    ConsoleNotice(buf);
    return MbReply(type);
}
static int WINAPI h_MessageBoxW(HWND h, LPCWSTR text, LPCWSTR caption, UINT type) {
    if (!g_cfg.gameFixes || !g_cfg.debug || !MbRateOk()) return r_MessageBoxW(h, text, caption, type);
    char buf[256] = "";
    if (text) WideCharToMultiByte(CP_ACP, 0, text, -1, buf, (int)sizeof(buf) - 1, nullptr, nullptr);
    char clean[256];
    MbClean(clean, sizeof(clean), buf);
    Log("message box suppressed: %s", clean);
    ConsoleNotice(clean);
    return MbReply(type);
}

// ---- import table patching ---------------------------------------------------------------------
static void* PatchIAT(HMODULE mod, const char* dll, const char* fn, void* hook) {
    uint8_t* base = (uint8_t*)mod;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char*)(base + d->Name), dll)) continue;
        IMAGE_THUNK_DATA* names = (IMAGE_THUNK_DATA*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA* addrs = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            IMAGE_IMPORT_BY_NAME* ibn = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (strcmp((const char*)ibn->Name, fn)) continue;
            void* old = (void*)addrs->u1.Function;
            DWORD prot;
            VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &prot);
            addrs->u1.Function = (uintptr_t)hook;
            VirtualProtect(&addrs->u1.Function, sizeof(void*), prot, &prot);
            Log("hooked %s!%s", dll, fn);
            return old;
        }
    }
    return nullptr;
}

void HooksInstall(HWND hwnd) {
    if (g_hwnd || !hwnd) return;
    g_hwnd = hwnd;
    HMODULE exe = GetModuleHandleA(nullptr);
    struct { const char* dll; const char* name; void* hook; void** real; } list[] = {
        {"user32.dll", "GetCursorPos", (void*)h_GetCursorPos, (void**)&r_GetCursorPos}, {"user32.dll", "SetCursorPos", (void*)h_SetCursorPos, (void**)&r_SetCursorPos},
        {"user32.dll", "ScreenToClient", (void*)h_ScreenToClient, (void**)&r_ScreenToClient}, {"user32.dll", "ClientToScreen", (void*)h_ClientToScreen, (void**)&r_ClientToScreen},
        {"user32.dll", "GetClientRect", (void*)h_GetClientRect, (void**)&r_GetClientRect}, {"user32.dll", "GetWindowRect", (void*)h_GetWindowRect, (void**)&r_GetWindowRect},
        {"user32.dll", "GetSystemMetrics", (void*)h_GetSystemMetrics, (void**)&r_GetSystemMetrics}, {"user32.dll", "SetWindowPos", (void*)h_SetWindowPos, (void**)&r_SetWindowPos},
        {"user32.dll", "GetKeyState", (void*)h_GetKeyState, (void**)&r_GetKeyState},
        {"user32.dll", "MessageBoxA", (void*)h_MessageBoxA, (void**)&r_MessageBoxA},
        {"user32.dll", "MessageBoxW", (void*)h_MessageBoxW, (void**)&r_MessageBoxW}};   // CoCreateInstance (movies) hook lives in the renderer (api.cpp)
    for (auto& e : list) {
        void* old = PatchIAT(exe, e.dll, e.name, e.hook);
        if (old) *e.real = old;
    }
    g_oldProc = (WNDPROC)SetWindowLongA(hwnd, GWL_WNDPROC, (LONG)(uintptr_t)HookProc);
    Log("input translation installed on window %p", hwnd);
    QolInstall();
    if (GetEnvironmentVariableA("SWAT3D9_TRACE_NOW", nullptr, 0)) TraceStart();
}

void HooksSetCallbacks(const HookCallbacks& cb) { g_cb = cb; }
HWND HooksWindow() { return g_hwnd; }
LRESULT HooksCallOriginal(HWND h, UINT m, WPARAM wp, LPARAM lp) { return CallWindowProcA(g_oldProc, h, m, wp, lp); }

// ---- controller / extra mouse look --------------------------------------------------------------
bool HooksMouseLook() { return AnchorValid() && GetTickCount() - g_lookTick < 200; }
bool HooksFocused() { return g_rig || GetForegroundWindow() == g_hwnd; }

void HooksMoveCursor(double dx, double dy) {
    int w, h; ApiVirtualMode(w, h);
    static double fx, fy;                          // less than one pixel: carried over
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    fx += dx * scale; fy += dy * scale;
    int ix = (int)fx, iy = (int)fy;
    if (!ix && !iy) return;
    fx -= ix; fy -= iy;
    POINT p;
    if (!RealGet(&p)) return;
    double x = p.x + ix, y = p.y + iy;             // stay on the picture
    double x1 = offX + w * scale - 1, y1 = offY + h * scale - 1;
    if (x < offX) x = offX; if (y < offY) y = offY; if (x > x1) x = x1; if (y > y1) y = y1;
    p.x = (LONG)x; p.y = (LONG)y;
    RealSetRaw(p);
}
void HooksSetCursor(int x, int y) {
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    POINT p = {(LONG)floor(offX + (x + 0.5) * scale), (LONG)floor(offY + (y + 0.5) * scale)};
    RealSet(p);
}
bool HooksCursor(int* x, int* y) {
    POINT p;
    if (!RealGet(&p)) return false;
    double scale, offX, offY; ApiMapping(scale, offX, offY);
    *x = (int)floor((p.x - offX) / scale); *y = (int)floor((p.y - offY) / scale);
    return true;
}
static LPARAM PointerParam() {                     // the pointer in window pixels, as Windows sends it
    POINT p = {};
    RealGet(&p);
    return MAKELPARAM(p.x, p.y);
}
void HooksMouseButton(bool down) { PostMessageA(g_hwnd, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, PointerParam()); }
void HooksKey(int vk, bool down) {
    LPARAM lp = 1 | (LPARAM)(MapVirtualKeyA(vk, 0) << 16);
    PostMessageA(g_hwnd, down ? WM_KEYDOWN : WM_KEYUP, vk, down ? lp : lp | (LPARAM)0xC0000000);
}
