// Native .con command menu (item 5).
//
// A console-popped EPrompt draws and hover-tests but never gets button-script/keyboard focus
// from the menu driver, so QoL drives the screen itself: the game's command-menu state (ctx)
// supplies the rows/selection/actions, this module authors a small .con (background, title,
// hint) in the current frame space, opens it through the game's console execute, and draws the
// dynamic row labels as overlay text at design-space rects derived from the prompt's runtime
// origin. Navigation keys are intercepted (hooks.cpp) while the menu is up and forwarded to
// ctx. Mission only: the mission frame is already full-size, so no 800x600 menu confinement.
//
// Row labels are overlay text, not native text elements: the engine's set-text (SWAT_FN_TEXT_SET)
// frees element+0 first, which is the VTABLE on promptctrl-created elements - calling it
// crashed the renderer (heap corruption surfacing in the D3D11 driver).
#include "symbols.h"
#include "qol.h"
#include "gameconsole.h"
#include <stdio.h>

namespace nativeui {

static const int kRows = 10;
// design space (800x600, the op_background texture size)
static const int kX = 100, kW = 600, kTop = 100, kRH = 40, kH = 37;
static const int kTitleX = 200, kTitleY = 30;

static bool g_active;
static DWORD g_lostTick;   // tolerate brief HUD-less frames (console closing, pauses)
static char g_rowText[kRows][80];

static uint8_t* TopPrompt() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x740)) return nullptr;
    uint8_t* mgr = *(uint8_t**)(eng + 0x73c);
    if (!mgr || !Readable(mgr, 0x3c)) return nullptr;
    int n = *(int*)(mgr + 0x38);
    uint8_t** a = *(uint8_t***)(mgr + 0x34);
    if (n < 1 || n > 64 || !a || !Readable(a, 4)) return nullptr;
    uint8_t* top = a[n - 1];
    if (!top || !Readable(top, 0x80) || *(void**)top != (void*)SWAT_VT_EPROMPT) return nullptr;
    const char* nm = *(const char**)(top + 0x68);
    return nm && Readable(nm, 8) && !strncmp(nm, "qolmenu", 7) ? top : nullptr;
}

// Element names: probe-verified at +0x8c for promptctrl-created elements (the keymap txt
// elements used +4 instead), so check +0x8c first and keep a short scan as fallback.
static const char* NameOf(uint8_t* el) {
    const char* s = *(const char**)(el + 0x8c);
    if (s && Readable(s, 3) && !strncmp(s, "qol", 3)) return s;
    for (int off = 4; off <= 0x80; off += 4) {
        s = *(const char**)(el + off);
        if (!s || !Readable(s, 4)) continue;
        if (*s == '#') s++;                 // keymap names are stored with a leading '#'
        if (!Readable(s, 3)) continue;
        if (!strncmp(s, "qol", 3)) return s;
    }
    return nullptr;
}

// The prompt lays its 800x600 design out centred in the frame; the title element's runtime
// origin tells us the exact offset the engine used (it can differ from ((frame-800)/2) when
// the frame changes after the prompt was created), so everything else is origin + design.
static bool PromptOrigin(int* ox, int* oy) {
    uint8_t* top = TopPrompt();
    if (!top) return false;
    uint8_t** ea = *(uint8_t***)(top + 0x34);
    int ec = *(int*)(top + 0x38);
    if (!ea || ec < 0 || ec > 128 || !Readable(ea, 4)) return false;
    for (int j = 0; j < ec; j++) {
        uint8_t* el = ea[j];
        if (!el || !Readable(el, 0x70)) continue;
        const char* nm = NameOf(el);
        if (!nm || strcmp(nm, "qolmenu_title")) continue;
        *ox = *(int*)(el + 0x28) - kTitleX;
        *oy = *(int*)(el + 0x2c) - kTitleY;
        return true;
    }
    return false;
}

static bool RowRect(int i, int ox, int oy, int* l, int* t, int* r, int* b) {
    if (i < 0 || i >= kRows) return false;
    *l = ox + kX; *r = ox + kX + kW;
    *t = oy + kTop + i * kRH; *b = *t + kH;
    return true;
}

static void WriteCon() {
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sqolmenu.con", g_dir);
    FILE* f = fopen(path, "w");
    if (!f) { Log("qolmenu: cannot write %s", path); return; }
    // The prompt's design size is the BACKGROUND TEXTURE's size (FUN_0054ba00 centres the
    // texture on screen and every element is placed relative to that origin) - the header
    // corner numbers only matter when the lookup fails. op_background is the stock 800x600
    // plate and is known to resolve in mission, so author in exactly that space.
    fprintf(f, "prompt EPrompt qolmenu op_background 0 0 800 600 0\n");
    fprintf(f, "promptctrl \"text 6 %d %d %d %d ((qolmenu_title %d %d %d %d 0 0 0 0 1 1 0 1)baz_15pt_white (COMMAND MENU) 0 0 2 0)\"\n",
            kTitleX, kTitleY, kTitleX + 400, kTitleY + 34, kTitleX, kTitleY, kTitleX + 400, kTitleY + 34);
    fprintf(f, "promptctrl \"text 6 100 520 700 550 ((qolmenu_hint 100 520 700 550 0 0 0 0 1 1 0 1)baz_15pt_white (UP/DOWN SELECT, ENTER ACTIVATE, ESC CLOSE) 0 2 0)\"\n");
    fclose(f);
    Log("qolmenu: authored 800x600 design (op_background), %d rows", kRows);
}

bool Active() { return g_active && TopPrompt() != nullptr; }
bool Opened() { return g_active; }

void Open() {
    if (!InMissionSession() || !ctx::InGame()) { Log("qolmenu: mission only (menus keep their 800x600 frame)"); return; }
    if (g_active) return;
    WriteCon();
    ctx::NativeOpen();
    if (!ctx::NativeActive()) return;
    ConsoleExecCmd("run qolmenu.con");
    g_active = true;
    g_lostTick = 0;
    memset(g_rowText, 0, sizeof(g_rowText));
    Log("qolmenu: opened native command menu");
}

void Close() {
    if (!g_active) return;
    g_active = false;
    g_lostTick = 0;
    ConsoleExecCmd("popprompts 1");
    ctx::NativeClose();
    Log("qolmenu: closed");
}

void Toggle() { if (g_active) Close(); else Open(); }

void Frame() {
    if (!g_active) return;
    if (!ctx::NativeActive()) {
        // The game's menu state can briefly disappear when the console closes or a frame has
        // no HUD. Give it a moment to come back before treating it as a real close.
        if (!g_lostTick) g_lostTick = GetTickCount();
        if (GetTickCount() - g_lostTick > 800) Close();
        return;
    }
    g_lostTick = 0;
    int ox = 0, oy = 0;
    if (!TopPrompt() || !PromptOrigin(&ox, &oy)) { g_active = false; ctx::NativeClose(); return; }
    int vw = 800, vh = 600, ow = 800, oh = 600;
    if (g_qolApi) g_qolApi->getVirtualMode(&vw, &vh);
    if (g_qolApi) g_qolApi->getOutputSize(&ow, &oh);
    for (int i = 0; i < kRows; i++) {
        int l, t, r, b;
        if (!RowRect(i, ox, oy, &l, &t, &r, &b)) continue;
        const char* label = ctx::NativeLabel(i);
        bool sel = i == ctx::NativeSelected();
        _snprintf(g_rowText[i], sizeof(g_rowText[i]), "%s%s%s", sel ? "> " : "  ",
                  label && *label ? label : "-", ctx::NativeAvail(i) ? "" : " (n/a)");
        int x, y;
        VirtToOut((l + r) / 2.0, (t + b) / 2.0, &x, &y);
        int fh = vh > 0 ? (b - t) * oh / vh : 14;
        if (fh < 12) fh = 12;
        OverlayText(g_rowText[i], sel ? 0x00ffff : 0xffffff, fh, x, y, 1);
    }
}

bool Click(int vx, int vy) {
    int ox = 0, oy = 0;
    if (!PromptOrigin(&ox, &oy)) return false;
    for (int i = 0; i < kRows; i++) {
        int l, t, r, b;
        if (!RowRect(i, ox, oy, &l, &t, &r, &b)) continue;
        if (vx < l || vy < t || vx >= r || vy >= b) continue;
        Log("qolmenu: click row %d", i + 1);
        ctx::NativeChoose(i);
        return true;
    }
    return false;
}

} // namespace nativeui
