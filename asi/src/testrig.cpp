// Test rig, off unless the game is started with SWAT3D11_TEST set: lets a script play the game
// without touching the real mouse, keyboard or window focus. Commands are read from
// swat3d11_test.txt, one per line:
//   con <console command>    pad <buttons hex> <lx> <ly> <rx> <ry> <lt> <rt>    pad off
//   at <x> <y>    click    key <code>    wait <ms>    say <text>    look    quit
// Minimal ASI rig: no screenshots (shot lines are logged as unsupported), no off-screen window.
#include "testrig.h"
#include "qol.h"
#include "hooks.h"
#include "options.h"
#include <stdio.h>

namespace rig {
Pad g_padState;
static bool g_on;
static char* g_text; static char* g_pos;
static DWORD g_until;

void Init() {
    if (!GetEnvironmentVariableA("SWAT3D11_TEST", nullptr, 0)) return;
    g_on = g_rig = true;
    Log("TEST RIG on (minimal ASI rig: no screenshots, window stays put)");
}

static void Look() {
    uint8_t* r = QolRenderer(); uint8_t* e = QolEngine();
    Log("rig: look mode %d, ingame %d, orders %d, sens %g, invert %d, projection %g %g", HooksMouseLook(), ctx::InGame(), ctx::Active(),
        e && Readable(e + 0x678, 4) ? *(float*)(e + 0x678) : -1, e && Readable(e + 0x55c, 4) ? *(int*)(e + 0x55c) : -1,
        r && Readable(r, 0x54) ? *(float*)(r + 0x4c) : 0, r && Readable(r, 0x54) ? *(float*)(r + 0x50) : 0);
    const Vec<tags::CharView>* cs = ctx::InGame() ? tags::Chars(nullptr) : nullptr;
    int left = 7;
    if (cs) for (auto& c : *cs) if (left-- > 0) Log("rig: char %p %s role %d eye %.0f state %d at %.0f %.0f %.0f, camera %.0f %.0f %.0f", (void*)c.c, c.name, c.role, *(float*)(c.c + 0x9d4), c.state,
        *(float*)(c.c + 0x1c), *(float*)(c.c + 0x20), *(float*)(c.c + 0x24), c.chest[0], c.chest[1], c.chest[2]);
}

void Frame() {
    if (!g_on) return;
    char path[MAX_PATH]; _snprintf(path, MAX_PATH, "%sswat3d11_test.txt", g_dir);
    if (!g_text) {
        static DWORD next;
        if ((int)(GetTickCount() - next) < 0) return;
        next = GetTickCount() + 100;
        FILE* f = fopen(path, "rb");
        if (!f) return;
        g_text = (char*)calloc(1, 65536);
        fread(g_text, 1, 65535, f); fclose(f);
        DeleteFileA(path);
        g_pos = g_text; g_until = 0;
    }
    while (*g_pos) {
        if (g_until) { if ((int)(GetTickCount() - g_until) < 0) return; g_until = 0; }
        char* l = g_pos;
        char* e = strchr(l, '\n');
        if (e) { *e = 0; g_pos = e + 1; } else g_pos = l + strlen(l);
        l[strcspn(l, "\r")] = 0;
        int x, y;
        if (!strncmp(l, "con ", 4)) menu::Typed(l + 4);
        else if (!strncmp(l, "pad off", 7)) g_padState = Pad();
        else if (!strncmp(l, "pad ", 4)) {
            unsigned b = 0; Pad p = {}; p.on = true;
            sscanf(l + 4, "%x %f %f %f %f %f %f", &b, &p.lx, &p.ly, &p.rx, &p.ry, &p.lt, &p.rt); p.buttons = (uint16_t)b;
            g_padState = p;
        } else if (sscanf(l, "at %d %d", &x, &y) == 2) { HooksMoveCursor(-10000, -10000); HooksMoveCursor(x, y); }
        else if (!strncmp(l, "click", 5)) { HooksMouseButton(true); HooksMouseButton(false); }
        else if (!strncmp(l, "key ", 4)) { int k = atoi(l + 4); HooksKey(k, true); HooksKey(k, false); }
        else if (!strncmp(l, "wait ", 5)) { g_until = GetTickCount() + atoi(l + 5); if (!g_until) g_until = 1; }
        else if (!strncmp(l, "shot ", 5)) Log("rig: shot unsupported in the minimal ASI rig - line ignored: %s", l);
        else if (!strncmp(l, "say ", 4)) Log("rig: %s [%u ms]", l + 4, GetTickCount());
        else if (!strncmp(l, "look", 4)) Look();
        else if (!strncmp(l, "quit", 4)) PostMessageA(HooksWindow(), WM_CLOSE, 0, 0);
    }
    free(g_text); g_text = nullptr;
    Log("rig: done");
}
}  // namespace rig
