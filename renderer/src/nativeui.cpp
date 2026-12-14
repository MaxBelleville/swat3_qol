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

static bool g_active;
static int g_tick;
static DWORD g_lostTick;   // tolerate brief HUD-less frames (console closing, pauses)
static bool g_probed;      // one-shot structure dump per open (BISECT-DIAG, remove after)

static const int kRows = 10;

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

// Element names: text elements carry the name at +4 (the keymap cave relies on it); buttons
// may differ, so scan a short prefix for our "qol" names.
static const char* NameOf(uint8_t* el) {
    for (int off = 4; off <= 0x80; off += 4) {
        const char* s = *(const char**)(el + off);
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
    g_tick = 0;
    g_lostTick = 0;
    g_probed = false;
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
    if (!TopPrompt()) { g_active = false; ctx::NativeClose(); return; }
    if (++g_tick % 6) return;   // labels change only when the game menu changes; 10 Hz is plenty
    uint8_t* top = TopPrompt();
    uint8_t** ea = *(uint8_t***)(top + 0x34);
    int ec = *(int*)(top + 0x38);
    if (!ea || ec < 0 || ec > 128 || !Readable(ea, 4)) return;
    if (!g_probed) {   // BISECT-DIAG: where do element names live, and what geometry do rows get?
        g_probed = true;
        Log("qolmenu probe: prompt top=%p +0x24=%d +0x28=%d +0x2c=%d ecnt=%d", top,
            *(int*)(top + 0x24), *(int*)(top + 0x28), *(int*)(top + 0x2c), ec);
        for (int j = 0; j < ec && j < 3; j++) {
            uint8_t* el = ea[j];
            if (!el || !Readable(el, 0x90)) continue;
            Log("qolmenu probe: elem[%d] %p vt=%p fx=%d fy=%d rect=%d,%d,%d,%d", j, el, *(void**)el,
                *(int*)(el + 0x28), *(int*)(el + 0x2c), *(int*)(el + 0x60), *(int*)(el + 0x64),
                *(int*)(el + 0x68), *(int*)(el + 0x6c));
            for (int off = 0; off < 0x90; off += 4) {
                const char* s = *(const char**)(el + off);
                if (!s || (uintptr_t)s < 0x10000 || !Readable(s, 3)) continue;
                char t[40]; int i = 0;
                while (i < 39 && Readable(s + i, 1) && s[i] >= 0x20 && s[i] < 0x7f) { t[i] = s[i]; i++; }
                t[i] = 0;
                if (i >= 2) Log("qolmenu probe:   elem[%d]+%02x -> '%s'", j, off, t);
            }
        }
    }
    typedef void(__thiscall * SetTextFn)(void*, const char*);
    SetTextFn setText = (SetTextFn)0x460fa0;
    char buf[80];
    int n = 0;
    for (int j = 0; j < ec; j++) {
        uint8_t* el = ea[j];
        if (!el || !Readable(el, 0x70)) continue;
        const char* nm = NameOf(el);
        if (!nm || strncmp(nm, "qolcmd_slot_", 12)) continue;
        int row = atoi(nm + 12);
        if (row < 0 || row >= kRows) continue;
        const char* label = ctx::NativeLabel(row);
        bool sel = row == ctx::NativeSelected();
        _snprintf(buf, sizeof(buf), "%s%s%s", sel ? "> " : "  ", label && *label ? label : "-", ctx::NativeAvail(row) ? "" : " (n/a)");
        setText(el, buf);
        n++;
    }
    static bool logged;
    if (!logged) { logged = true; Log("qolmenu: refreshed %d of %d row labels", n, kRows); }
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
