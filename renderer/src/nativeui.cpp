// Native .con command menu (item 5).
//
// A console-popped EPrompt draws and hover-tests but never gets button-script/keyboard focus
// from the menu driver, so QoL drives the screen itself: the game's command-menu state (ctx)
// supplies the rows/selection/actions, while this module authors the .con in the current frame
// space, opens it through the game's console execute, rewrites the row labels through the game's
// generic set-text, and hit-tests clicks against the runtime element rects. Mission only: the
// mission frame is already full-size, so no 800x600 menu confinement applies.
#include "qol.h"
#include "gameconsole.h"
#include <stdio.h>

namespace nativeui {

static const int kRows = 10;

static bool g_active;
static DWORD g_lostTick;   // tolerate brief HUD-less frames (console closing, pauses)
// Row labels are drawn by QoL on top of the native prompt (OverlayText), not written into the
// .con text elements: the engine's set-text (0x460fa0) frees element+0 first, which is the
// VTABLE on promptctrl-created elements - calling it crashed the renderer.
static char g_rowText[kRows][80];
static bool g_closeConsole;   // pop the console next frame so keys drive the open command menu

static uint8_t* TopPrompt() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x740)) return nullptr;
    uint8_t* mgr = *(uint8_t**)(eng + 0x73c);
    if (!mgr || !Readable(mgr, 0x3c)) return nullptr;
    int n = *(int*)(mgr + 0x38);
    uint8_t** a = *(uint8_t***)(mgr + 0x34);
    if (n < 1 || n > 64 || !a || !Readable(a, 4)) return nullptr;
    uint8_t* top = a[n - 1];
    if (!top || !Readable(top, 0x80) || *(void**)top != (void*)0x663b04) return nullptr;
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

static void WriteCon() {
    int vw = 1920, vh = 1080;
    be::GetVirtualMode(&vw, &vh);
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sqolmenu.con", g_dir);
    FILE* f = fopen(path, "w");
    if (!f) { Log("qolmenu: cannot write %s", path); return; }
    // The prompt's design size is the BACKGROUND TEXTURE's size (FUN_0054ba00 centres the
    // texture on screen and every element is placed relative to that origin) - the header
    // corner numbers only matter when the lookup fails. op_background is the stock 800x600
    // plate and is known to resolve in mission, so author in exactly that space.
    fprintf(f, "prompt EPrompt qolmenu op_background 0 0 800 600 0\n");
    fprintf(f, "promptctrl \"text 6 200 30 600 64 ((qolmenu_title 200 30 600 64 0 0 0 0 1 1 0 1)baz_15pt_white (COMMAND MENU) 0 0 2 0)\"\n");
    int top = 100, rh = 40, h = 37, bx = 100, bw = 600;
    for (int i = 0; i < kRows; i++) {
        int y = top + i * rh;
        // No button graphic: a stretched stock button texture shows a seam, and EPrompt's
        // click scripts never fire on console-popped prompts. QoL hit-tests this text rect.
        fprintf(f, "promptctrl \"text 6 %d %d %d %d ((qolcmd_slot_%d %d %d %d %d 0 0 0 0 1 1 0 1)baz_15pt_white (SLOT %d) 0 2 0)\"\n",
                bx, y, bx + bw, y + h, i, bx, y, bx + bw, y + h, i + 1);
    }
    fprintf(f, "promptctrl \"text 6 100 520 700 550 ((qolmenu_hint 100 520 700 550 0 0 0 0 1 1 0 1)baz_15pt_white (UP/DOWN SELECT, ENTER ACTIVATE, ESC CLOSE) 0 2 0)\"\n");
    fclose(f);
    Log("qolmenu: authored 800x600 design (op_background), frame %dx%d, %d rows", vw, vh, kRows);
}

bool Active() { return g_active && TopPrompt() != nullptr; }

void Open() {
    if (!InMissionSession() || !ctx::InGame()) { Log("qolmenu: mission only (menus keep their 800x600 frame)"); return; }
    if (g_active) return;
    WriteCon();
    ctx::NativeOpen();
    if (!ctx::NativeActive()) return;
    ConsoleExecCmd("run qolmenu.con");
    g_active = true;
    g_lostTick = 0;
    g_closeConsole = true;   // done from Frame(): toggling console state mid-execute is unsafe
    memset(g_rowText, 0, sizeof(g_rowText));   // fresh prompt: force every label to be written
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
    if (g_closeConsole) {   // leave the console: keys then go to the open command menu
        g_closeConsole = false;
        uint8_t* eng = QolEngine();
        if (eng && Readable(eng, 0x4c0)) {
            uint8_t* sub = *(uint8_t**)(eng + 0x4bc);
            if (sub && Readable(sub, 0x28) && *(void**)(sub + 0x24))
                ((void(__thiscall*)(void*))0x4063e0)(eng);
        }
    }
    if (!ctx::NativeActive()) {
        // The game's menu state can briefly disappear when the console closes or a frame has
        // no HUD. Give it a moment to come back before treating it as a real close.
        if (!g_lostTick) g_lostTick = GetTickCount();
        if (GetTickCount() - g_lostTick > 800) Close();
        return;
    }
    g_lostTick = 0;
    if (!TopPrompt()) { g_active = false; ctx::NativeClose(); return; }
    // No throttle: the labels are overlay text, redrawn every frame (the string is only
    // rebuilt when the menu state actually changes).
    uint8_t* top = TopPrompt();
    uint8_t** ea = *(uint8_t***)(top + 0x34);
    int ec = *(int*)(top + 0x38);
    if (!ea || ec < 0 || ec > 128 || !Readable(ea, 4)) return;
    int n = 0, found = 0;    int vw = 800, vh = 600, ow = 800, oh = 600;
    be::GetVirtualMode(&vw, &vh);
    be::GetOutputSize(&ow, &oh);
    for (int j = 0; j < ec; j++) {
        uint8_t* el = ea[j];
        if (!el || !Readable(el, 0x70)) continue;
        const char* nm = NameOf(el);
        if (!nm || strncmp(nm, "qolcmd_slot_", 12)) continue;
        int row = atoi(nm + 12);
        if (row < 0 || row >= kRows) continue;
        found++;
        int l = *(int*)(el + 0x60), t = *(int*)(el + 0x64), r = *(int*)(el + 0x68), b = *(int*)(el + 0x6c);
        if (r <= l || b <= t) continue;
        const char* label = ctx::NativeLabel(row);
        bool sel = row == ctx::NativeSelected();
        char nb[80];
        _snprintf(nb, sizeof(nb), "%s%s%s", sel ? "> " : "  ", label && *label ? label : "-", ctx::NativeAvail(row) ? "" : " (n/a)");
        if (strcmp(g_rowText[row], nb)) { strncpy(g_rowText[row], nb, sizeof(g_rowText[row]) - 1); n++; }
        int ox, oy;
        VirtToOut((l + r) / 2.0, (t + b) / 2.0, &ox, &oy);
        int fh = vh > 0 ? (b - t) * oh / vh : 14;
        if (fh < 12) fh = 12;
        OverlayText(g_rowText[row], sel ? 0x00ffff : 0xffffff, fh, ox, oy, 1);
    }
    static int lastFound = -1, lastN = -1;
    if (found != lastFound || n != lastN) {
        lastFound = found; lastN = n;
        Log("qolmenu: %d of %d rows found, %d labels updated", found, kRows, n);
    }
}

bool Click(int vx, int vy) {
    uint8_t* top = TopPrompt();
    if (!top) return false;
    uint8_t** ea = *(uint8_t***)(top + 0x34);
    int ec = *(int*)(top + 0x38);
    if (!ea || ec < 0 || ec > 128 || !Readable(ea, 4)) return false;
    for (int j = 0; j < ec; j++) {
        uint8_t* el = ea[j];
        if (!el || !Readable(el, 0x70)) continue;
        int l = *(int*)(el + 0x60), t = *(int*)(el + 0x64), r = *(int*)(el + 0x68), b = *(int*)(el + 0x6c);
        if (r <= l || b <= t) continue;
        int fx = *(int*)(el + 0x28), fy = *(int*)(el + 0x2c);
        if (vx < fx || vy < fy || vx >= fx + (r - l) || vy >= fy + (b - t)) continue;
        const char* nm = NameOf(el);
        if (!nm || strncmp(nm, "qolcmd_slot_", 12)) continue;
        int row = atoi(nm + 12);
        if (row < 0 || row >= kRows) continue;
        Log("qolmenu: click row %d", row + 1);
        ctx::NativeChoose(row);
        return true;
    }
    return false;
}

} // namespace nativeui
