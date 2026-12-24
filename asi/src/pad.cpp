// Controller support via XInput. In-game only: the right stick drives look
// (g_lookX/g_lookY), the left stick drives movement, and buttons run the
// game's own console commands ("btn +fire", etc.) or QoL menu commands.
// Menus are not driven by the controller. XInput controllers (Xbox and
// compatible). PlayStation controllers work through Steam Input or DS4Windows.
#include "qol.h"
#include "hooks.h"
#include "pad.h"
#include <math.h>
#include <stdio.h>

PadConfig g_pad;

namespace pad {

enum { B_A, B_B, B_X, B_Y, B_LB, B_RB, B_LT, B_RT, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_L3, B_R3, B_BACK, B_START, B_COUNT };
static const struct { const char* ini; const char* name; const char* def; } kButtons[B_COUNT] = {
    {"A", "A", "usegeneric"}, {"B", "B", "crouch"}, {"X", "X", "reload"}, {"Y", "Y", "@weapon"},
    {"LB", "Left bumper", "templeanleft"}, {"RB", "Right bumper", "templeanright"},
    {"LT", "Left trigger", "@orders"}, {"RT", "Right trigger", "fire"},
    {"Up", "D-pad up", "comply"}, {"Down", "D-pad down", "flashlight"}, {"Left", "D-pad left", "@team"}, {"Right", "D-pad right", "flashbang"},
    {"LS", "Left stick click", "movefast"}, {"RS", "Right stick click", "zoom"}, {"Back", "Back / View", "mstatusprompt"}, {"Start", "Start / Menu", "quitprompt"}};

static const struct { const char* cmd; const char* label; } kActions[] = {
    {"", "Nothing"}, {"fire", "Fire"}, {"usegeneric", "Interact"}, {"@orders", "Command menu"}, {"@team", "Switch team"},
    {"comply", "Shout for compliance"}, {"reload", "Reload"}, {"@weapon", "Switch weapon"}, {"gun1", "Primary weapon"}, {"gun2", "Sidearm"},
    {"zoom", "Zoom"}, {"flashlight", "Flashlight"}, {"movefast", "Run"}, {"crouch", "Crouch / stand"},
    {"templeanleft", "Lean left"}, {"templeanright", "Lean right"}, {"flashbang", "Flashbang"}, {"mstatusprompt", "Mission status"},
    {"quitprompt", "Pause menu"}};
static const int kActionCount = sizeof(kActions) / sizeof(kActions[0]);

static int ActionByName(const char* s) {
    if (!_stricmp(s, "none")) return 0;
    for (int i = 0; i < kActionCount; i++) if (!_stricmp(kActions[i].cmd, s)) return i;
    return -1;
}

// ---- XInput ----------------------------------------------------------------------------------
struct XGamepad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
struct XState { uint32_t packet; XGamepad pad; };
typedef DWORD(WINAPI* XGetStateFn)(DWORD, XState*);
static XGetStateFn g_get;
static int g_index = -1;
static DWORD g_nextLook;
static DWORD g_lastPad, g_lastOther;

static bool ReadPad(XState* x) {
    if (!g_get) return false;
    if (g_index < 0) {
        DWORD now = GetTickCount();
        if ((int)(now - g_nextLook) < 0) return false;
        g_nextLook = now + 2000;
        for (int i = 0; i < 4; i++) if (g_get(i, x) == ERROR_SUCCESS) { g_index = i; Log("controller %d connected", i + 1); break; }
        if (g_index < 0) return false;
    } else if (g_get(g_index, x) != ERROR_SUCCESS) { Log("controller %d disconnected", g_index + 1); g_index = -1; return false; }
    return true;
}
bool Connected() { return g_index >= 0; }
void OtherInput() { g_lastOther = GetTickCount(); }
bool InUse() { return g_pad.on && g_lastPad && (int)(g_lastPad - g_lastOther) >= 0 && Connected(); }

// ---- commands --------------------------------------------------------------------------------
static bool g_held[B_COUNT];
static bool g_btnDown[B_COUNT];
static bool g_dir[5];                        // up, down, left, right, run
static bool g_secondary;

static void Btn(const char* cmd, bool down) {
    char line[64];
    _snprintf(line, sizeof(line), "btn %c%s", down ? '+' : '-', cmd); line[sizeof(line) - 1] = 0;
    ConsoleExecCmd(line);
}

static void Action(int b, bool down) {
    const char* c = kActions[g_pad.bind[b]].cmd;
    if (!c[0]) return;
    if (c[0] == '@') {
        if (!down) return;
        if (!strcmp(c, "@orders")) ctx::MenuKey();
        else if (!strcmp(c, "@team")) ctx::CycleTeam();
        else if (!strcmp(c, "@weapon")) { g_secondary = !g_secondary; const char* g = g_secondary ? "gun2" : "gun1"; Btn(g, true); Btn(g, false); }
        return;
    }
    if (!strcmp(c, "crouch")) {
        if (down) { const char* s = g_secondary ? "stand" : "crouch"; Btn(s, true); Btn(s, false); g_secondary = !g_secondary; }
        return;
    }
    if (!strcmp(c, "gun1") && down) g_secondary = false;
    if (!strcmp(c, "gun2") && down) g_secondary = true;
    if (down) { g_btnDown[b] = true; Btn(c, true); }
    else if (g_btnDown[b]) { g_btnDown[b] = false; Btn(c, false); }
}

static const char* kDirCmd[5] = {"up", "down", "left", "right", "movefast"};
static void Dir(int i, bool on) { if (g_dir[i] != on) { g_dir[i] = on; Btn(kDirCmd[i], on); } }

static void ReleaseAll() {
    for (int i = 0; i < 5; i++) Dir(i, false);
    for (int b = 0; b < B_COUNT; b++) if (g_btnDown[b]) Action(b, false);
}

// Stick with a round deadzone: x, y keep their direction, the length runs 0..1 outside the deadzone
static float Stick(float& x, float& y) {
    float m = sqrtf(x * x + y * y), dz = g_pad.deadzone / 100.f;
    if (m <= dz) { x = y = 0; return 0; }
    float n = (m - dz) / (0.98f - dz); if (n > 1) n = 1;
    x = x / m * n; y = y / m * n;
    return n;
}

static float LookSensitivity() {
    uint8_t* e = QolEngine();
    float s = e && Readable(e + 0x678, 4) ? *(float*)(e + 0x678) : 0;
    return s >= 0.0001f && s <= 0.1f ? s : 0.003f;
}
static bool GameInverted() { uint8_t* e = QolEngine(); return e && Readable(e + 0x55c, 4) && *(int*)(e + 0x55c) != 0; }

// ---- poll ------------------------------------------------------------------------------------
void Poll() {
    static LARGE_INTEGER freq, last;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    double dt = last.QuadPart ? (double)(now.QuadPart - last.QuadPart) / freq.QuadPart : 0;
    if (dt && dt < 0.001) return;
    last = now;
    if (dt > 0.1) dt = 0.1;

    bool ok = g_pad.on && HooksFocused() && !ctx::Active() && InMissionSession();
    XState x = {};
    if (ok) ok = ReadPad(&x);

    static const uint16_t bits[B_COUNT] = {0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0, 0, 1, 2, 4, 8, 0x40, 0x80, 0x20, 0x10};
    bool now_[B_COUNT];
    for (int b = 0; b < B_COUNT; b++) now_[b] = ok && (x.pad.buttons & bits[b]) != 0;
    now_[B_LT] = ok && x.pad.lt > (g_held[B_LT] ? 0.3f : 0.45f);
    now_[B_RT] = ok && x.pad.rt > (g_held[B_RT] ? 0.3f : 0.45f);

    float mx = x.pad.lx / 32767.f, my = x.pad.ly / 32767.f;
    float lx = x.pad.rx / 32767.f, ly = x.pad.ry / 32767.f;
    if (g_pad.swapSticks) { mx = x.pad.rx / 32767.f; my = x.pad.ry / 32767.f; lx = x.pad.lx / 32767.f; ly = x.pad.ly / 32767.f; }
    float mm = Stick(mx, my), lm = Stick(lx, ly);
    bool any = mm > 0 || lm > 0;
    for (int b = 0; b < B_COUNT; b++) any |= now_[b];
    if (any) g_lastPad = GetTickCount();

    bool pressed[B_COUNT], released[B_COUNT];
    for (int b = 0; b < B_COUNT; b++) { pressed[b] = now_[b] && !g_held[b]; released[b] = !now_[b] && g_held[b]; g_held[b] = now_[b]; }

    if (ok) {
        Dir(0, my > 0.38f); Dir(1, my < -0.38f); Dir(2, mx < -0.38f); Dir(3, mx > 0.38f);
        Dir(4, g_pad.run && mm > (g_dir[4] ? 0.8f : 0.93f));

        for (int b = 0; b < B_COUNT; b++) if (pressed[b]) Action(b, true); else if (released[b]) Action(b, false);

        if (lm > 0) {
            double k = pow(lm, 0.9) * 3.0 * dt / LookSensitivity();
            double dy = -ly * k * g_pad.speedV / 100.0 * (g_pad.invert ? -1 : 1) * (GameInverted() ? -1 : 1);
            g_lookX += lx * k * g_pad.speed / 100.0;
            g_lookY += dy;
        }
    } else {
        ReleaseAll();
    }
}

// ---- settings --------------------------------------------------------------------------------
void Defaults() {
    PadConfig d;
    for (int b = 0; b < B_COUNT; b++) d.bind[b] = ActionByName(kButtons[b].def);
    g_pad = d;
    g_pad.on = 0; g_pad.speed = 100; g_pad.speedV = 100; g_pad.invert = 0;
    g_pad.deadzone = 15; g_pad.swapSticks = 0; g_pad.run = 1;
}

static int Between(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void Init() {
    Defaults();
    PadConfig& p = g_pad;
    p.on = IniInt("Controller", "Enabled", p.on);
    p.speed = Between(IniInt("Controller", "LookSpeed", p.speed), 10, 400);
    p.speedV = Between(IniInt("Controller", "LookSpeedVertical", p.speedV), 10, 400);
    p.invert = IniInt("Controller", "InvertLook", p.invert);
    p.deadzone = Between(IniInt("Controller", "Deadzone", p.deadzone), 0, 60);
    p.swapSticks = IniInt("Controller", "SwapSticks", p.swapSticks);
    p.run = IniInt("Controller", "RunAtFullTilt", p.run);
    for (int b = 0; b < B_COUNT; b++) {
        char k[32], v[64]; _snprintf(k, sizeof(k), "Button%s", kButtons[b].ini);
        IniStrL("Controller", k, "", v, sizeof(v));
        if (!v[0]) continue;
        int a = ActionByName(v);
        if (a >= 0) p.bind[b] = a; else Log("controller: Button%s=%s not recognised - default kept", kButtons[b].ini, v);
    }
    const char* dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    const char* found = "none";
    for (auto d : dlls) {
        HMODULE m = LoadLibraryA(d);
        g_get = m ? (XGetStateFn)GetProcAddress(m, "XInputGetState") : nullptr;
        if (g_get) { found = d; break; }
    }
    g_onCursorPoll = Poll;
    Log("controller support: %s (%s)", p.on ? "on" : "off", found);
}

}  // namespace pad
