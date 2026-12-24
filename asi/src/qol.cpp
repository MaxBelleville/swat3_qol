// Shared pieces of the QoL features: settings, the two patches into swat.exe (HUD hook and speech
// mute), key names, and text / pictures drawn over the game's picture.
#include "symbols.h"
#include "qol.h"
#include "gunsmoke_icon.h"   // extracted gunsmoke0-8.tga frames (Swatdata.res), premultiplied
#include "hooks.h"
#include "pad.h"
#include "shell.h"
#include "options.h"
#include "testrig.h"
#include "enhanced.h"
#include "trace.h"
#include <stdio.h>
#include <math.h>

QolConfig g_qol;
const QolRendererApi* g_qolApi = nullptr;   // set by plugin.cpp at InitializeASI
static bool g_qolInstalled;                 // QolInstall ran (window seen)

// ---- keys ---------------------------------------------------------------------------------
static const struct { const char* name; int code; } kKeys[] = {
    {"LMOUSE", 1}, {"RMOUSE", 2}, {"MMOUSE", 4}, {"XMOUSE", 5}, {"YMOUSE", 6},
    {"TAB", VK_TAB}, {"SPACE", VK_SPACE}, {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN}, {"BACKSPACE", VK_BACK},
    {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"CONTROL", VK_CONTROL}, {"ALT", VK_MENU}, {"CAPSLOCK", VK_CAPITAL},
    {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT},
    {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT},
    {"NUMPAD0", VK_NUMPAD0}, {"NUMPAD1", VK_NUMPAD1}, {"NUMPAD2", VK_NUMPAD2}, {"NUMPAD3", VK_NUMPAD3}, {"NUMPAD4", VK_NUMPAD4},
    {"NUMPAD5", VK_NUMPAD5}, {"NUMPAD6", VK_NUMPAD6}, {"NUMPAD7", VK_NUMPAD7}, {"NUMPAD8", VK_NUMPAD8}, {"NUMPAD9", VK_NUMPAD9},
    {"`", VK_OEM_3}, {"TILDE", VK_OEM_3}, {"-", VK_OEM_MINUS}, {"=", VK_OEM_PLUS}, {"[", VK_OEM_4}, {"]", VK_OEM_6},
    {";", VK_OEM_1}, {"'", VK_OEM_7}, {",", VK_OEM_COMMA}, {".", VK_OEM_PERIOD}, {"/", VK_OEM_2}, {"\\", VK_OEM_5},
};

int ParseKey(const char* s) {
    while (*s == ' ') s++;
    if (!*s || !_stricmp(s, "NONE") || !strcmp(s, "0")) return 0;
    for (auto& k : kKeys) if (!_stricmp(s, k.name)) return k.code;
    if (!s[1] && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return toupper((unsigned char)s[0]);
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') { int n = atoi(s + 1); if (n >= 1 && n <= 12) return VK_F1 + n - 1; }
    if (s[0] >= '0' && s[0] <= '9') {
        if (!s[1]) return s[0];                                  // a digit key
        char* e; long v = strtol(s, &e, 10);
        if (!*e && v > 0 && v < 256) return (int)v;              // a key code like in swat.cfg
    }
    LogOnce(_strdup(s), "key name '%s' not recognised - ignored", s);
    return 0;
}

const char* KeyName(int code, char* buf, int n) {
    buf[0] = 0;
    switch (code) {
    case 0: lstrcpynA(buf, "NONE", n); return buf;
    case 1: lstrcpynA(buf, "LMB", n); return buf;
    case 2: lstrcpynA(buf, "RMB", n); return buf;
    case 4: lstrcpynA(buf, "MMB", n); return buf;
    case 5: lstrcpynA(buf, "Mouse 4", n); return buf;
    case 6: lstrcpynA(buf, "Mouse 5", n); return buf;
    }
    if (code >= VK_F1 && code <= VK_F12) { _snprintf(buf, n, "F%d", code - VK_F1 + 1); buf[n - 1] = 0; return buf; }
    UINT sc = MapVirtualKeyA(code, 0);
    if (sc && GetKeyNameTextA(sc << 16, buf, n)) return buf;
    buf[0] = (code >= '0' && code < '0' + 0x2b) ? (char)code : '?'; buf[1] = 0;
    return buf;
}

int KeyOfMessage(UINT m, WPARAM wp, LPARAM lp, bool* repeat) {
    *repeat = false;
    switch (m) {
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: return 1;
    case WM_LBUTTONUP: return -1;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: return 2;
    case WM_RBUTTONUP: return -2;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: return 4;
    case WM_MBUTTONUP: return -4;
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: return HIWORD(wp) == 1 ? 5 : 6;
    case WM_XBUTTONUP: return HIWORD(wp) == 1 ? -5 : -6;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: *repeat = (lp & 0x40000000) != 0; return (int)wp;
    case WM_KEYUP: case WM_SYSKEYUP: return -(int)wp;
    }
    return 0;
}

// ---- game objects -------------------------------------------------------------------------
uint8_t* QolEngine() {
    static uint8_t* test = TestAddr("SWAT3D9_TEST_ENGINE");
    if (test) return test;
    return Readable((void*)SWAT_G_ENGINE, 4) ? *(uint8_t**)SWAT_G_ENGINE : nullptr;
}
uint8_t* QolRenderer() {
    static uint8_t* g = TestAddr("SWAT3D9_TEST_GLOBALS");
    uint8_t* base = g ? g : (uint8_t*)SWAT_G_ENGINE_HEAD_DATA;
    return Readable(base + 0xc, 4) ? *(uint8_t**)(base + 0xc) : nullptr;
}

// ---- patches into swat.exe ----------------------------------------------------------------
static bool WriteCode(uintptr_t at, const void* bytes, size_t n) {
    DWORD old;
    if (!VirtualProtect((void*)at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (n >= 5 && ((const uint8_t*)bytes)[0] == 0xe9) {   // payload first, opcode last (atomic; see gamefix Patch)
        memcpy((void*)(at + 1), (const uint8_t*)bytes + 1, n - 1);
        __asm__ volatile("" ::: "memory");
        *(uint8_t*)at = 0xe9;
    } else {
        memcpy((void*)at, bytes, n);
    }
    VirtualProtect((void*)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, n);
    return true;
}

static bool g_hudFrame;
static DWORD g_hudTick;
bool HudSeenRecently() { return g_hudTick && GetTickCount() - g_hudTick < 500; }

// One-frame muzzle light, set by enhanced_shoot.cpp at NotifyBulletFX (shot time, during
// game update) and consumed by the next BeginScene flashlight poll below.
static float g_muzPos[3] = {};
static int g_muzFrames = 0;
static DWORD g_smokeTick = 0;   // player shot time for the screen-space smoke puff (0 = inactive)
extern "C" void QolMuzzleFlash(const float* pos, const float* dir, bool isPlayer) {
    if (!pos) return;
    float ox = 0, oy = 0, oz = 0;
    if (dir) {   // sit just ahead of the origin so nearby geometry catches the light
        float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (dl > 1e-4f) { float s = 18.f / dl; ox = dir[0] * s; oy = dir[1] * s; oz = dir[2] * s; }
    }
    g_muzPos[0] = pos[0] + ox; g_muzPos[1] = pos[1] + oy; g_muzPos[2] = pos[2] + oz;
    g_muzFrames = 2;
    if (isPlayer && !g_cfg.argHandsUp) {   // handsup on: the engine already shows its own smoke
        // Screen-space gunsmoke puff (SmokeFrame at present): in FP with handsup off there
        // is no visible gun, so a world-space puff at the helmet/bullet origin looks wrong.
        // [Misc] MuzzleSmoke=0 disables it.
        static int s_smokeOn = -1;
        if (s_smokeOn < 0) s_smokeOn = IniIntL("Misc", "MuzzleSmoke", 1);
        if (s_smokeOn && InMissionSession()) {
            g_smokeTick = GetTickCount();
            LogOnce("muzsmoke", "muzzle smoke: screen-space puff started at player shot ([Misc] MuzzleSmoke)");
        }
    }
}

// Player flashlight, fed to the backend once per frame at BeginScene (before the
// world is drawn, so no lag). Chain (runtime-verified): nearest officer (session
// Char) +0xfa0 -> owner Char; its embedded subobject at +0x8f8 (the weapon rig)
// has the light wrapper array at +0x78; wrapper+0x10 is the light object
// (152 bytes, vtable SWAT_VT_FLASHLIGHT_LIGHT: pos +0x10, colour +0x28, flags +0x0c, range +0x5c).
static bool g_flLogged;
void QolFlashlightFrame() {
    bool muzzle = g_muzFrames > 0;
    bool wantFl = g_cfg.flashlightFix || muzzle;
    if (!InMissionSession()) {   // BeginScene-only semantics (see QolTeamYieldFrame)
        if (!wantFl && g_qolApi) g_qolApi->setFlashlight(nullptr, nullptr, 0, 0, 0, nullptr, nullptr, 0);
        return;
    }
    bool on = false;
    bool basisOk = false;
    float pos[3] = {}, col[3] = {1, 1, 1}, range = 0, inner = 0, camPos[3] = {}, basis[9] = {};
    uint8_t* r = QolRenderer();
    if (r && Readable(r, 0x80)) {
        float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
        bool projOk = kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f;
        if (projOk && g_qolApi) g_qolApi->setProjection(kx, ky, cx, cy);
        uint8_t* mm = *(uint8_t**)(r + 0x7c);
        if (projOk && mm && Readable(mm, 0x5c)) {
            // World -> camera as the game (and nametags) use it: cam = A*p + t with
            // A rows (M0,M3,M6) / (M1,M4,M7) / (M2,M5,M8), t = (M9,M10,M11). A is NOT a
            // pure rotation - its rows are scaled camera axes (lengths ~0.458/1/0.577
            // at 1920x1080, runtime-logged) - so the transpose is not the inverse.
            // Invert A properly: a screen vertex gives cam components
            // ((sx-cx)/kx, (cy-sy)/ky, 1) * (1/rhw), and world = A^-1 * cam - A^-1 * t.
            // basis[k] = column k of A^-1, camPos = -A^-1 * t (the backend evaluates
            // world = camPos + basis0*vx + basis1*vy + basis2*w with cam components).
            // Computed independently of the flashlight's owner chain: the muzzle light and
            // per-draw diagnostics need the camera basis even without a nearby officer.
            const float* M = (const float*)(mm + 0x2c);
            float a00 = M[0], a01 = M[3], a02 = M[6];
            float a10 = M[1], a11 = M[4], a12 = M[7];
            float a20 = M[2], a21 = M[5], a22 = M[8];
            float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
            if (det > 1e-12f || det < -1e-12f) {
                float inv = 1.0f / det;
                float i00 = (a11 * a22 - a12 * a21) * inv, i01 = (a02 * a21 - a01 * a22) * inv, i02 = (a01 * a12 - a02 * a11) * inv;
                float i10 = (a12 * a20 - a10 * a22) * inv, i11 = (a00 * a22 - a02 * a20) * inv, i12 = (a02 * a10 - a00 * a12) * inv;
                float i20 = (a10 * a21 - a11 * a20) * inv, i21 = (a01 * a20 - a00 * a21) * inv, i22 = (a00 * a11 - a01 * a10) * inv;
                float iv[3][3] = {{i00, i01, i02}, {i10, i11, i12}, {i20, i21, i22}};
                float t[3] = {M[9], M[10], M[11]};
                for (int j = 0; j < 3; j++) {
                    basis[j] = iv[j][0]; basis[3 + j] = iv[j][1]; basis[6 + j] = iv[j][2];
                    camPos[j] = -(iv[j][0] * t[0] + iv[j][1] * t[1] + iv[j][2] * t[2]);
                }
                basisOk = true;
            } else { muzzle = false; g_muzFrames = 0; basisOk = false; }   // no usable camera matrix this frame
        }
    }
    if (wantFl && basisOk) {
        tags::Projection proj;
        const Vec<tags::CharView>* cs = tags::Chars(&proj);
        const tags::CharView* best = nullptr;
        if (cs)
            for (auto& v : *cs)
                if (v.c && v.kind == 1 && (!best || v.dist < best->dist)) best = &v;
        if (best && best->dist < 200) {
            uint8_t* sc = best->c;
            uint8_t* oc = Readable(sc + 0xfa0, 4) ? *(uint8_t**)(sc + 0xfa0) : nullptr;
            if (oc && Readable(oc, 4) && *(uint32_t*)oc == *(uint32_t*)sc) {
                uint8_t* sub = oc + 0x8f8;
                uint8_t* arr = Readable(sub + 0x78, 4) ? *(uint8_t**)(sub + 0x78) : nullptr;
                if (arr && Readable(arr, 0x28)) {
                    for (int i = 0; i < 2 && !on; i++) {
                        uint8_t* lt = *(uint8_t**)(arr + i * 0x14 + 0x10);
                        if (!lt || !Readable(lt, 0x98) || *(uint32_t*)lt != SWAT_VT_FLASHLIGHT_LIGHT) continue;
                        if (!(*(uint32_t*)(lt + 0x0c) & 1)) continue;
                        float rg = *(float*)(lt + 0x5c);
                        if (!(rg > 0 && rg < 10000)) continue;
                        memcpy(pos, lt + 0x10, sizeof(pos));
                        memcpy(col, lt + 0x28, sizeof(col));
                        range = rg;
                        // inner ("startrange", +0x58) radius of full strength in the game's
                        // evaluator (FUN_005712d0); the weapon setter never sets it, so it is
                        // 0 for the player flashlight (runtime-verified), but read it anyway.
                        inner = *(float*)(lt + 0x58);
                        if (!(inner >= 0 && inner < 10000)) inner = 0;
                        on = true;
                    }
                }
            }
        }
    }
    if (muzzle && basisOk) {   // one/two-frame muzzle point light (engine muzzle colour, range/intensity up for visibility + bloom)
        memcpy(pos, g_muzPos, sizeof(pos));
        col[0] = 0.9f; col[1] = 0.55f; col[2] = 0.25f;
        range = 100.f; inner = 0.f; on = true;
        if (--g_muzFrames < 0) g_muzFrames = 0;
        LogOnce("muzzleflash", "muzzle flash: one-frame light applied");
    } else if (!g_cfg.flashlightFix) on = false;
    if (g_qolApi) g_qolApi->setFlashlight(pos, col, range, inner, on ? 1 : 0, camPos, basis, (muzzle && basisOk) ? 1 : 0);
    if (on && !g_flLogged) { g_flLogged = true; Log("flashlight fix: on (per-pixel player flashlight)"); }
}

// Native team yield: issue real move-to-position orders via CMD_SET_50D900
// (element state 16 -> 15 on arrival) using position-based element selection
// and cells:: BSP clearance. Replaces the dead v4 cover-record path.
// See notes/re/ai/teamyield-native-prep.md.
extern "C" void QolFormationStub();
extern "C" void QolArrivalStub();
namespace {
struct YieldSnap {
    int state = 0;
    float time = 0;
    int dest[3] = {};
    uint16_t cell = 0xffff;
    int route[3] = {};
    uint16_t startCell = 0xffff;
    uint8_t ready = 0;
    uint8_t fF8 = 0, fF9 = 0;
    // Follow (state 4) fields:
    float f104 = 0;
    uint8_t f108 = 0;
    int f110[3] = {};
    uint8_t f120[4] = {};
    int f124[3] = {};
    int f130 = 0;
    uint8_t f134 = 0;
};
struct YieldHold {
    bool active = false;
    uint8_t* actor = nullptr;
    int idx = -1;
    YieldSnap snap;
    int startPos[3] = {};
    int yieldDest[3] = {};
    uint16_t yieldCell = 0xffff;
    float pushX = 0, pushZ = 0;
    bool isDoor = false;
    float doorX = 0, doorZ = 0;
    DWORD startTick = 0;
    DWORD lastMoveTick = 0;
    int lastDist = 0;
    bool parked = false;      // arrived: element handed back to Idle at the yield spot
    DWORD parkedTick = 0;
    bool flipped = false;
    int refights = 0;
    int maxDist = 0;          // leash: 2x the initial step-aside distance
    bool walking = false;     // native walk posted; keep state 16 until arrival
    // Team slot pin: actor+0x0C is the anchor 511090/50DD80 re-home to.
    bool pinOnly = false;     // no move order posted; only the slot is pinned
    uint8_t* slotPtr = nullptr;
    int slotSaved[3] = {};
    bool slotPinned = false;
    uint8_t* cmdPtr = nullptr;    // actor+0x5C4: command target (SET_CMD_STATE copies the slot here)
    int cmdSaved[3] = {};
    bool cmdPinned = false;
    uint8_t* cmdStatePtr = nullptr;   // actor+0x594: active command id (9 = moving)
    int cmdStateSaved = 0;
    uint8_t teamByteSaved = 0;
    bool statePinned = false;
};
struct YieldCooldown {
    uint8_t* actor = nullptr;
    DWORD until = 0;
};
YieldHold g_hold[8];
YieldCooldown g_cool[8];
uint8_t* g_holdWorld = nullptr;

static const int kSentinel = 0x98967f;   // 9999999

// Grid-int space = world units / scale (engine constant SWAT_G_WORLD_TO_GRID_SCALE = 1.5f).
float YieldScale() {
    float s = Readable((void*)(uintptr_t)SWAT_G_WORLD_TO_GRID_SCALE, 4)
                  ? *(float*)(uintptr_t)SWAT_G_WORLD_TO_GRID_SCALE : 1.5f;
    return (s > 0.01f && s < 100.f) ? s : 1.5f;
}
uint8_t* YieldWorld() {
    uint8_t* w = *(uint8_t**)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_WORLD;
    return (w && Readable(w, 0x278F8)) ? w : nullptr;
}
bool YieldValidTriple(const int t[3]) {
    return t[0] != kSentinel && t[1] != kSentinel && t[2] != kSentinel;
}
int YieldDistGrid(const int a[3], const int b[3]) {
    long long dx = (long long)a[0] - b[0], dy = (long long)a[1] - b[1], dz = (long long)a[2] - b[2];
    return (int)sqrt((double)(dx * dx + dy * dy + dz * dz));
}
void YieldActorGrid(uint8_t* c, float scale, int out[3]) {
    out[0] = (int)lrintf(*(float*)(c + 0x1c) / scale);
    out[1] = (int)lrintf(*(float*)(c + 0x20) / scale);
    out[2] = (int)lrintf(*(float*)(c + 0x24) / scale);
}
// OFC_SLOT_PTR_A: the team slot position PROCESS_511090 retargets a same-cell
// destination to (world+0x770 + idx*0x688 + 0x0C, or +0x77C when unassigned).
void YieldSlotPtr(uint8_t* w, int id, int out[3], int* outIdx) {
    int arg = (id > 2) ? 1 : 0;
    uint8_t idx = 0xff;
    if (Readable((void*)(w + 0x278fa + arg), 1)) idx = *(uint8_t*)(w + 0x278fa + arg);
    uint8_t* p = (idx == 0xff) ? (w + 0x77c) : (w + 0x770 + (size_t)idx * 0x688 + 0x0c);
    if (Readable(p, 12)) memcpy(out, p, 12);
    else { out[0] = out[1] = out[2] = kSentinel; }
    if (outIdx) *outIdx = (idx == 0xff) ? -1 : (int)idx;
}
// Pin the team slot (actor+0x0C - the anchor PROCESS_511090 re-homes to and
// SET_CMD_STATE copies into the officer's command target) to dest while the
// player passes. YieldRestore puts the saved triple back.
bool YieldPinSlot(uint8_t* w, YieldHold& hd, const int dest[3]) {
    if (!hd.slotPtr) {
        int arg = (hd.idx < 3) ? 0 : 1;
        uint8_t sidx = Readable((void*)(w + 0x278fa + arg), 1) ? *(uint8_t*)(w + 0x278fa + arg) : 0xff;
        uint8_t* sp = (sidx == 0xff) ? (w + 0x77c) : (w + 0x770 + (size_t)sidx * 0x688 + 0x0c);
        if (!Readable(sp, 12)) return false;
        memcpy(hd.slotSaved, sp, 12);
        hd.slotPtr = sp;
        hd.slotPinned = true;
        // SET_CMD_STATE early-outs once the command is active, so the target it
        // copied earlier has to be rewritten as well.
        uint8_t* cp = sp - 0x0c + 0x5c4;
        if (Readable(cp, 12)) {
            memcpy(hd.cmdSaved, cp, 12);
            hd.cmdPtr = cp;
            hd.cmdPinned = true;
        }
        uint8_t* cst = sp - 0x0c + 0x594;
        if (Readable(cst - 4, 8)) {
            hd.cmdStatePtr = cst;
            hd.cmdStateSaved = *(int*)cst;
            hd.teamByteSaved = cst[-4];
            hd.statePinned = true;
        }
        Log("teamyield slot-pin: elem %d arg=%d actor=%d slot=%d,%d,%d cmd=%d,%d,%d st=%d team=%d -> %d,%d,%d",
            hd.idx, arg, (int)sidx,
            hd.slotSaved[0], hd.slotSaved[1], hd.slotSaved[2],
            hd.cmdSaved[0], hd.cmdSaved[1], hd.cmdSaved[2],
            hd.cmdStateSaved, (int)hd.teamByteSaved, dest[0], dest[1], dest[2]);
    }
    memcpy(hd.slotPtr, dest, 12);
    if (hd.cmdPinned && Readable(hd.cmdPtr, 12)) memcpy(hd.cmdPtr, dest, 12);
    return true;
}
// One-shot probe: locate a grid triple (as ints or as float world units)
// inside a record, to see where the engine keeps its copies of the formation
// anchor / route.
void YieldProbeTriple(const char* tag, uint8_t* base, int len, const int t[3], float scale) {
    if (!base || !Readable(base, len) || !YieldValidTriple(t)) return;
    if (t[0] == 0 && t[1] == 0 && t[2] == 0) return;
    int n = 0;
    for (int off = 0; off + 12 <= len; off += 4) {
        int a[3]; memcpy(a, base + off, 12);
        if (a[0] == t[0] && a[1] == t[1] && a[2] == t[2]) {
            Log("teamyield anchor-probe: %s +0x%x = %d,%d,%d (int)", tag, off, a[0], a[1], a[2]);
            if (++n >= 8) return;
            continue;
        }
        float f[3]; memcpy(f, base + off, 12);
        if (fabsf(f[0] - t[0] * scale) < 0.6f && fabsf(f[1] - t[1] * scale) < 0.6f &&
            fabsf(f[2] - t[2] * scale) < 0.6f) {
            Log("teamyield anchor-probe: %s +0x%x = %.1f,%.1f,%.1f (float)", tag, off, f[0], f[1], f[2]);
            if (++n >= 8) return;
        }
    }
}
bool YieldHeld(uint8_t* actor) {
    for (int h = 0; h < 8; h++) if (g_hold[h].active && g_hold[h].actor == actor) return true;
    return false;
}
bool YieldIdxHeld(int idx) {
    for (int h = 0; h < 8; h++) if (g_hold[h].active && g_hold[h].idx == idx) return true;
    return false;
}
bool YieldOnCooldown(uint8_t* actor, DWORD nowTick) {
    for (int i = 0; i < 8; i++)
        if (g_cool[i].actor == actor && (int)(g_cool[i].until - nowTick) > 0) return true;
    return false;
}
void YieldSetCooldown(uint8_t* actor, DWORD until) {
    for (int i = 0; i < 8; i++) if (g_cool[i].actor == actor) { g_cool[i].until = until; return; }
    for (int i = 0; i < 8; i++) if (!g_cool[i].actor || (int)(g_cool[i].until - GetTickCount()) <= 0) {
        g_cool[i].actor = actor; g_cool[i].until = until; return;
    }
}
void YieldSnapshot(uint8_t* e, YieldSnap& s) {
    s.state = *(int*)(e + 0x14);
    s.time = *(float*)(e + 0x24);
    memcpy(s.dest, e + 0x28, 12);
    s.cell = *(uint16_t*)(e + 0x38);
    memcpy(s.route, e + 0x3c, 12);
    s.startCell = *(uint16_t*)(e + 0x4c);
    s.ready = e[0x64];
    s.fF8 = e[0xf8];
    s.fF9 = e[0xf9];
    s.f104 = *(float*)(e + 0x104);
    s.f108 = e[0x108];
    memcpy(s.f110, e + 0x110, 12);
    memcpy(s.f120, e + 0x120, 4);
    memcpy(s.f124, e + 0x124, 12);
    s.f130 = *(int*)(e + 0x130);
    s.f134 = e[0x134];
}
bool YieldPostMove(uint8_t* w, uint8_t* e, uint16_t cell, const int dest[3]) {
    typedef void(__thiscall * ResetFn)(void*);
    typedef void(__thiscall * CmdSet50D900Fn)(void*, int, int*, float, int);
    ResetFn resetFn = (ResetFn)(uintptr_t)RESET_5124F0;
    CmdSet50D900Fn cmdSet = (CmdSet50D900Fn)(uintptr_t)SWAT_FN_CMD_SET_50D900;
    // Match 4E2950 template: reset flags + clear +0x28 to sentinel so 50DD80 does
    // not skip 511090/511710 when the new destination is close to a prior one.
    resetFn(e);
    *(int*)(e + 0x28) = kSentinel;
    *(int*)(e + 0x2c) = kSentinel;
    *(int*)(e + 0x30) = kSentinel;
    int dest4[4] = {dest[0], dest[1], dest[2], 0};
    float t = *(float*)(w + 0x278f4) + 0.01f;
    cmdSet(e, (int)cell, dest4, t, 1);
    // 511090 replaces a same-cell destination with the team slot; if that
    // happened the order is already aimed at the start position - report it.
    int got[3] = {*(int*)(e + 0x28), *(int*)(e + 0x2c), *(int*)(e + 0x30)};
    return YieldValidTriple(got) && YieldDistGrid(got, dest) <= 20;
}
void YieldRestore(uint8_t* w, YieldHold& hd, const char* reason, bool isNear) {
    uint8_t* e = w + 0x20 + hd.idx * 0x138;
    if (Readable(e, 0x138)) {
        typedef void(__thiscall * SetStateFn)(void*, int, float);
        SetStateFn setState = (SetStateFn)(uintptr_t)SET_OFFICER_ACTION_STATE_512ED0;
        float now = *(float*)(w + 0x278f4);
        int curSt = *(int*)(e + 0x14);
        if (hd.pinOnly) {
            memcpy(e + 0x28, hd.snap.dest, 12);
            *(uint16_t*)(e + 0x38) = hd.snap.cell;
            memcpy(e + 0x3c, hd.snap.route, 12);
            *(uint16_t*)(e + 0x4c) = hd.snap.startCell;
            e[0x64] = hd.snap.ready;
            Log("teamyield restore: elem %d element dest %d,%d,%d cell %d route %d,%d,%d restored (reason=%s near=%d)",
                hd.idx, hd.snap.dest[0], hd.snap.dest[1], hd.snap.dest[2], (int)hd.snap.cell,
                hd.snap.route[0], hd.snap.route[1], hd.snap.route[2],
                reason, isNear ? 1 : 0);
        }
        else if (hd.snap.state == 4) {
            *(float*)(e + 0x104) = hd.snap.f104;
            e[0x108] = hd.snap.f108;
            memcpy(e + 0x110, hd.snap.f110, 12);
            memcpy(e + 0x120, hd.snap.f120, 4);
            memcpy(e + 0x124, hd.snap.f124, 12);
            *(int*)(e + 0x130) = hd.snap.f130;
            e[0x134] = hd.snap.f134;
            setState(e, 4, now);
            Log("teamyield restore: elem %d resumed Follow (was=%d now=%d reason=%s near=%d)",
                hd.idx, curSt, *(int*)(e + 0x14), reason, isNear ? 1 : 0);
        } else if (hd.parked && !isNear) {
            // Player has passed: hand the officer back to his original order so
            // he returns to his post. While the player was near he stayed Idle.
            if (hd.snap.state != 0 && curSt != hd.snap.state) setState(e, hd.snap.state, now);
            Log("teamyield restore: elem %d released (saved=%d was=%d now=%d reason=%s near=%d)",
                hd.idx, hd.snap.state, curSt, *(int*)(e + 0x14), reason, isNear ? 1 : 0);
        } else {
            // Still near the player (or the order failed): leave him Idle so the
            // team formation cannot drag him back in front of the player.
            if (curSt == 15 || curSt == 16) setState(e, 0, now);
            Log("teamyield restore: elem %d done (saved=%d was=%d now=%d reason=%s near=%d)",
                hd.idx, hd.snap.state, curSt, *(int*)(e + 0x14), reason, isNear ? 1 : 0);
        }
    }
    if (hd.slotPtr && hd.slotPinned && Readable(hd.slotPtr, 12)) {
        memcpy(hd.slotPtr, hd.slotSaved, 12);
        Log("teamyield slot-restore: elem %d slot=%d,%d,%d cmd=%d,%d,%d",
            hd.idx, hd.slotSaved[0], hd.slotSaved[1], hd.slotSaved[2],
            hd.cmdSaved[0], hd.cmdSaved[1], hd.cmdSaved[2]);
    }
    if (hd.cmdPtr && hd.cmdPinned && Readable(hd.cmdPtr, 12)) memcpy(hd.cmdPtr, hd.cmdSaved, 12);
    if (hd.cmdStatePtr && hd.statePinned && Readable(hd.cmdStatePtr, 4)) {
        hd.cmdStatePtr[-4] = hd.teamByteSaved;
        *(int*)hd.cmdStatePtr = hd.cmdStateSaved;
    }
    hd.slotPtr = nullptr;
    hd.slotPinned = false;
    hd.cmdPtr = nullptr;
    hd.cmdPinned = false;
    hd.cmdStatePtr = nullptr;
    hd.statePinned = false;
    if (hd.actor) YieldSetCooldown(hd.actor, GetTickCount() + 1500);
    hd.active = false;
    hd.parked = false;
}

// Arrived at the yield spot: drop the move order and hand the element to Idle.
// Keeping state 15 would let 50DD80 -> 511090 run its same-cell branch, which
// retargets the destination to the team slot (the officer's starting spot).
void YieldPark(uint8_t* w, YieldHold& hd, const int cur[3]) {
    uint8_t* e = w + 0x20 + hd.idx * 0x138;
    typedef void(__thiscall * SetStateFn)(void*, int, float);
    SetStateFn setState = (SetStateFn)(uintptr_t)SET_OFFICER_ACTION_STATE_512ED0;
    int was = *(int*)(e + 0x14);
    setState(e, 0, *(float*)(w + 0x278f4));
    hd.parked = true;
    hd.parkedTick = GetTickCount();
    Log("teamyield parked: elem %d at %d,%d,%d st=%d->%d saved=%d",
        hd.idx, cur[0], cur[1], cur[2], was, *(int*)(e + 0x14), hd.snap.state);
}

// Mapping probe (2 s): element position, state, linked officer count/indices,
// destination/start cells, route, ready byte, fF8/fF9 and the team slot.
void YieldMapDump(const Vec<tags::CharView>& cs, float px, float pz) {
    uint8_t* w = YieldWorld();
    if (!w) return;
    float scale = YieldScale();
    Log("teamyield map: player=%d,%d", (int)lrintf(px / scale), (int)lrintf(pz / scale));
    for (int a = 0; a < 2; a++) {
        uint8_t sidx = Readable((void*)(w + 0x278fa + a), 1) ? *(uint8_t*)(w + 0x278fa + a) : 0xff;
        if (sidx == 0xff || !Readable(w + 0x770 + (size_t)sidx * 0x688, 0x5d8)) {
            Log("teamyield slot: arg%d actor=%d -", a, (int)sidx);
            continue;
        }
        uint8_t* rec = w + 0x770 + (size_t)sidx * 0x688;
        int pos[3]; memcpy(pos, rec + 0x0c, 12);
        int tgt[3]; memcpy(tgt, rec + 0x5c4, 12);
        Log("teamyield slot: arg%d actor=%d pos=%d,%d,%d cmdSt=%d team=%d tgt=%d,%d,%d",
            a, (int)sidx, pos[0], pos[1], pos[2],
            *(int*)(rec + 0x594), (int)rec[0x590], tgt[0], tgt[1], tgt[2]);
    }
    for (int i = 0; i < 6; i++) {
        uint8_t* e = w + 0x20 + i * 0x138;
        if (!Readable(e, 0x100)) continue;
        int ex = *(int*)(e + 4), ey = *(int*)(e + 8), ez = *(int*)(e + 0xc);
        const char* nm = "?";
        long long bd = 100;
        for (auto& v : cs) {
            if (v.kind != 1 || !v.active || !Readable(v.c, 0x28)) continue;
            int g[3]; YieldActorGrid(v.c, scale, g);
            long long dx = (long long)ex - g[0], dy = (long long)ey - g[1], dz = (long long)ez - g[2];
            long long d = dx * dx + dy * dy + dz * dz;
            if (d < bd) { bd = d; nm = v.name; }
        }
        int slot[3]; int sIdx = -1;
        YieldSlotPtr(w, (int)e[0], slot, &sIdx);
        Log("teamyield map: idx%d id=%d n=%d [%d,%d,%d,%d] elem=%d,%d,%d dest=%d,%d,%d dC=%d sC=%d route=%d,%d,%d rd=%d t=%.2f st=%d fF8=%d fF9=%d slot=%d,%d,%d(s%d) | nearest=%s d=%d",
            i, (int)e[0], (int)e[0x1d],
            (int)(signed char)e[0x19], (int)(signed char)e[0x1a],
            (int)(signed char)e[0x1b], (int)(signed char)e[0x1c],
            ex, ey, ez, *(int*)(e + 0x28), *(int*)(e + 0x2c), *(int*)(e + 0x30),
            (int)*(uint16_t*)(e + 0x38), (int)*(uint16_t*)(e + 0x4c),
            *(int*)(e + 0x3c), *(int*)(e + 0x40), *(int*)(e + 0x44),
            (int)e[0x64], (double)*(float*)(e + 0x24), *(int*)(e + 0x14),
            (int)e[0xf8], (int)e[0xf9],
            slot[0], slot[1], slot[2], sIdx, nm, (int)bd);
    }
}

// Select the live element driving this officer by position (<= 3 grid units),
// requiring linked officers (e[0x1d] > 0), preferring smallest linked count
// then lowest index, and applying the 0/4/15 state + team-busy gates.
int YieldSelectElem(uint8_t* w, uint8_t* officer, float scale, int* outSt) {
    int og[3]; YieldActorGrid(officer, scale, og);
    int idx = -1; long long bestD = 10; int bestN = 999; int stBest = -1; bool ambiguous = false;
    for (int i = 0; i < 6; i++) {
        uint8_t* e = w + 0x20 + i * 0x138;
        if (!Readable(e, 0x138) || *(int*)(e + 4) == kSentinel) continue;
        int n = (int)e[0x1d];
        if (n <= 0) continue;   // empty element: 50D900 drives nobody
        long long mx = (long long)*(int*)(e + 4) - og[0];
        long long my = (long long)*(int*)(e + 8) - og[1];
        long long mz = (long long)*(int*)(e + 0xc) - og[2];
        long long d = mx * mx + my * my + mz * mz;
        if (d > 9) continue;
        int st0 = *(int*)(e + 0x14);
        bool better = (idx < 0) || (d < bestD) || (d == bestD && n < bestN);
        if (better) {
            idx = i; bestD = d; bestN = n; stBest = st0; ambiguous = false;
        } else if (d == bestD && n == bestN && st0 != stBest) {
            ambiguous = true;
        }
    }
    if (idx < 0 || ambiguous) return -1;
    if (stBest != 0 && stBest != 4 && stBest != 15 && stBest != 16) return -1;   // active order: leave them
    if (YieldIdxHeld(idx)) return -1;
    // Team-busy gate: if any live teammate element (0..2 red / 3..5 blue) has an
    // active action state (not 0/4/15 and not held by us), skip yielding.
    int base = (idx < 3) ? 0 : 3;
    for (int i = base; i < base + 3; i++) {
        if (i == idx || YieldIdxHeld(i)) continue;
        uint8_t* te = w + 0x20 + i * 0x138;
        if (!Readable(te, 0x20) || *(int*)(te + 4) == kSentinel || te[0x1d] == 0) continue;
        int tst = *(int*)(te + 0x14);
        if (tst != 0 && tst != 4 && tst != 15 && tst != 16) return -1;
    }
    if (outSt) *outSt = stBest;
    return idx;
}

bool YieldPickPoint(const Vec<tags::CharView>& cs, uint8_t* me, uint8_t* officer, uint8_t* e,
                    float pushX, float pushZ, bool isDoor, float doorX, float doorZ,
                    float mvX, float mvZ, bool moving, float scale,
                    int outDest[3], uint16_t* outCell) {
    uint8_t* cellsPtr = *(uint8_t**)(uintptr_t)SWAT_G_OFC_COVER_CHOICE_CELLS;
    if (!cellsPtr || !Readable(cellsPtr, 8)) return false;
    typedef int(__thiscall * GridCellFn)(void*, float, float, float);
    GridCellFn gridCell = (GridCellFn)(uintptr_t)SWAT_FN_GRID_FN_4D1040;
    float ox = *(float*)(officer + 0x1c), oy = *(float*)(officer + 0x20), oz = *(float*)(officer + 0x24);
    float px = *(float*)(me + 0x1c), pz = *(float*)(me + 0x24);
    float offWorld[3] = {ox, oy, oz};
    bool useCells = cells::Loaded();
    int offCell = useCells ? cells::CellAt(offWorld) : -1;
    // PROCESS_511090 compares the start cell (element position, int grid) with
    // the destination cell. On a match it swaps the destination for the team
    // slot - the officer walks back to where he started. Mirror that cell here.
    int ex = *(int*)(e + 4), ey = *(int*)(e + 8), ez = *(int*)(e + 0xc);
    int offEngineCell = gridCell(cellsPtr, ex * scale, ey * scale, ez * scale) & 0xffff;
    static const float kDirs[8][2] = {
        { 1.f,        0.f       },
        { 0.7071068f, 0.7071068f}, { 0.7071068f,-0.7071068f},
        { 0.f,        1.f       }, { 0.f,       -1.f       },
        {-0.7071068f, 0.7071068f}, {-0.7071068f,-0.7071068f},
        {-1.f,        0.f       },
    };
    static const float kDists[3] = {40.f, 55.f, 70.f};
    float bestScore = -1e9f;
    bool found = false;
    for (float dist : kDists) {
        for (int ai = 0; ai < 8; ai++) {
            float ca = kDirs[ai][0], sa = kDirs[ai][1];
            float dx = pushX * ca - pushZ * sa, dz = pushX * sa + pushZ * ca;
            float wx = ox + dx * dist, wz = oz + dz * dist;
            // Destination as the engine sees it: int grid triple, then *1.5.
            int cd[3] = { (int)lrintf(wx / scale), (int)lrintf(oy / scale), (int)lrintf(wz / scale) };
            float candW[3] = { cd[0] * scale, cd[1] * scale, cd[2] * scale };
            // Doorway/player clearance checks.
            if (isDoor) {
                float ddx = wx - doorX, ddz = wz - doorZ;
                if (ddx * ddx + ddz * ddz < 45.f * 45.f) continue;
            } else {
                float pdx = wx - px, pdz = wz - pz;
                if (pdx * pdx + pdz * pdz < 35.f * 35.f) continue;
                if (moving) {
                    float along = pdx * mvX + pdz * mvZ;
                    if (along >= 0) {
                        float sx = pdx - mvX * along, sz = pdz - mvZ * along;
                        if (sx * sx + sz * sz < 30.f * 30.f) continue;
                    }
                }
            }
            // Engine grid cell check (required) and same-cell guard: a
            // destination in the officer's current cell is retargeted to the
            // team slot by PROCESS_511090 instead of being walked to.
            int ec = gridCell(cellsPtr, candW[0], candW[1], candW[2]) & 0xffff;
            if (ec == 0xffff || ec == offEngineCell) continue;
            // BSP cells:: check when loaded: valid, non-solid, same/portal-adjacent, in bbox.
            if (useCells) {
                int cc = cells::CellAt(candW);
                if (cc < 0 || cells::IsSolid(cc)) continue;
                if (offCell >= 0 && !cells::PortalAdjacent(offCell, cc)) continue;
                if (!cells::InCellBounds(cc, candW)) continue;
            }
            // Clearance from other active officers.
            float minOther = 120.f;
            for (auto& v : cs) {
                if (v.kind != 1 || v.c == me || v.c == officer || !v.active || !Readable(v.c, 0x28)) continue;
                float bx = wx - *(float*)(v.c + 0x1c), bz = wz - *(float*)(v.c + 0x24);
                float d = sqrtf(bx * bx + bz * bz);
                if (d < minOther) minOther = d;
            }
            float dot = dx * pushX + dz * pushZ;
            float penalty = (minOther < 24.f) ? -60.f : 0.f;
            float score = dot * 40.f + minOther + penalty - (dist - 40.f) * 0.25f;
            if (score > bestScore) {
                bestScore = score;
                outDest[0] = cd[0];
                outDest[1] = cd[1];
                outDest[2] = cd[2];
                *outCell = (uint16_t)ec;
                found = true;
            }
        }
    }
    return found;
}

void YieldPump(const Vec<tags::CharView>& cs, const tags::CharView* me) {
    uint8_t* w = YieldWorld();
    if (!w) return;
    if (w != g_holdWorld) {
        memset(g_hold, 0, sizeof(g_hold));
        memset(g_cool, 0, sizeof(g_cool));
        g_holdWorld = w;
    }
    float scale = YieldScale();
    float px = *(float*)(me->c + 0x1c), pz = *(float*)(me->c + 0x24);
    DWORD nowTick = GetTickCount();
    for (int h = 0; h < 8; h++) {
        YieldHold& hd = g_hold[h];
        if (!hd.active) continue;
        uint8_t* e = w + 0x20 + hd.idx * 0x138;
        if (!Readable(e, 0x138) || !Readable(hd.actor, 0x28)) { hd.active = false; continue; }
        if (hd.slotPinned && Readable(hd.slotPtr, 12)) memcpy(hd.slotPtr, hd.yieldDest, 12);
        if (hd.cmdPinned && Readable(hd.cmdPtr, 12)) memcpy(hd.cmdPtr, hd.yieldDest, 12);
        if (hd.pinOnly && !hd.walking) {
            // Redirecting elem+0x28/+0x3C does not move him (223317/223934: he
            // still walks to the old point), but an invalid destination does
            // stop the path. Invalidate it while pinned; sliding moves him.
            int sent3[3] = { kSentinel, kSentinel, kSentinel };
            memcpy(e + 0x28, sent3, 12);
            memcpy(e + 0x3c, sent3, 12);
            *(uint16_t*)(e + 0x38) = 0xffff;
            *(uint16_t*)(e + 0x4c) = 0xffff;
            e[0x64] = 0;
        }
        int st = *(int*)(e + 0x14);
        int cur[3]; YieldActorGrid(hd.actor, scale, cur);
        float ox = *(float*)(hd.actor + 0x1c), oz = *(float*)(hd.actor + 0x24);
        bool isNear;
        if (hd.isDoor) {
            float dx = px - hd.doorX, dz = pz - hd.doorZ;
            isNear = dx * dx + dz * dz < 200.f * 200.f;
        } else {
            float dx = px - ox, dz = pz - oz;
            float sx = px - hd.startPos[0] * scale, sz = pz - hd.startPos[2] * scale;
            isNear = (dx * dx + dz * dz < 90.f * 90.f) || (sx * sx + sz * sz < 70.f * 70.f);
        }
        // Leash: never let the yield drag an officer further than 2x the
        // initial step-aside distance from where he started.
        int movedNow = YieldDistGrid(cur, hd.startPos);
        if (hd.maxDist > 0 && movedNow > hd.maxDist) {
            YieldRestore(w, hd, "leash", isNear);
            YieldSetCooldown(hd.actor, nowTick + 4000);
            continue;
        }
        // Slot-pin only: the team slot is pointed at the yield spot; no move
        // order was posted and the sliding push does the actual displacement.
        if (hd.pinOnly) {
            if (!isNear) { YieldRestore(w, hd, "player-left", false); continue; }
            if (nowTick - hd.startTick > 10000) {
                YieldRestore(w, hd, "timeout", true);
                YieldSetCooldown(hd.actor, nowTick + 4000);
                continue;
            }
            if (st != 0 && st != 4 && st != 15 && st != 16) {
                Log("teamyield release: elem %d took order st=%d", hd.idx, st);
                YieldRestore(w, hd, "taken", true);
                continue;
            }
            int dNow = YieldDistGrid(cur, hd.yieldDest);
            if (hd.walking) {
                if (dNow <= 10 || st == 15) {
                    hd.walking = false;
                    Log("teamyield walk-arrived: elem %d at %d,%d,%d dDest=%d st=%d",
                        hd.idx, cur[0], cur[1], cur[2], dNow, st);
                } else {
                    // Keep the walk destination alive at the yield point.
                    *(int*)(e + 0x28) = hd.yieldDest[0];
                    *(int*)(e + 0x2c) = hd.yieldDest[1];
                    *(int*)(e + 0x30) = hd.yieldDest[2];
                    *(uint16_t*)(e + 0x38) = hd.yieldCell;
                }
            }
            continue;
        }
        // Parked: the element is Idle at the yield spot. It no longer runs the
        // same-cell branch, so just wait for the player to leave.
        if (hd.parked) {
            if (!isNear) { YieldRestore(w, hd, "player-left", false); continue; }
            if (nowTick - hd.parkedTick > 15000) {
                YieldRestore(w, hd, "park-timeout", true);
                YieldSetCooldown(hd.actor, nowTick + 4000);
                continue;
            }
            if (st != 0) {
                // Team order or player command took the element back: let it.
                Log("teamyield release: elem %d taken by order st=%d", hd.idx, st);
                hd.active = false;
            }
            continue;
        }
        // Leave / 10 s cap -> restore (with a longer cooldown after the cap).
        if (!isNear) { YieldRestore(w, hd, "player-left", false); continue; }
        if (nowTick - hd.startTick > 10000) {
            YieldRestore(w, hd, "timeout", true);
            YieldSetCooldown(hd.actor, nowTick + 4000);
            continue;
        }
        // Player/AI issued an unrelated active order: cancel silently, never fight it.
        if (st != 0 && st != 4 && st != 15 && st != 16) {
            Log("teamyield cancel: elem %d taken by order st=%d", hd.idx, st);
            hd.active = false;
            continue;
        }
        int dDest = YieldDistGrid(cur, hd.yieldDest);
        int destField[3] = { *(int*)(e + 0x28), *(int*)(e + 0x2c), *(int*)(e + 0x30) };
        int dField = YieldValidTriple(destField) ? YieldDistGrid(destField, hd.yieldDest) : 99999;
        int route[3]; memcpy(route, e + 0x3c, 12);
        int dRoute = YieldValidTriple(route) ? YieldDistGrid(cur, route) : 99999;
        int moved = YieldDistGrid(cur, hd.startPos);
        // The engine rewrote the destination to the team slot (511090 same-cell
        // branch): stop before he walks back to where he started.
        if (st == 15 && dField > 20) {
            YieldRestore(w, hd, "pulled-to-slot", true);
            continue;
        }
        // Arrived: at the yield point, or the executor posted 15 while our
        // destination is still in place and he actually moved. Park him in
        // Idle right here.
        if (dDest <= 10 || (st == 15 && dField <= 12 && moved >= 6)) {
            Log("teamyield arrived: elem %d st=%d dDest=%d dRoute=%d moved=%d",
                hd.idx, st, dDest, dRoute, moved);
            YieldPark(w, hd, cur);
            continue;
        }
        // Re-post once if the element silently dropped back to 0/4 before arrival.
        if (st != 16) {
            if (hd.refights < 1) {
                hd.refights++;
                if (YieldPostMove(w, e, hd.yieldCell, hd.yieldDest))
                    Log("teamyield refight: elem %d dropped to st=%d, re-posted", hd.idx, st);
                else
                    YieldRestore(w, hd, "repost-retarget", true);
            } else {
                YieldRestore(w, hd, "dropped", isNear);
            }
            continue;
        }
        // Progress / stuck detection (moved < 6 grid units over 2.5 s).
        if (hd.lastDist - dDest >= 3) {
            hd.lastDist = dDest;
            hd.lastMoveTick = nowTick;
        } else if (nowTick - hd.lastMoveTick > 2500) {
            if (!hd.flipped) {
                hd.flipped = true;
                hd.pushX = -hd.pushX; hd.pushZ = -hd.pushZ;
                int newDest[3]; uint16_t newCell = 0xffff;
                if (YieldPickPoint(cs, me->c, hd.actor, e, hd.pushX, hd.pushZ,
                                   hd.isDoor, hd.doorX, hd.doorZ, 0, 0, false, scale,
                                   newDest, &newCell)) {
                    memcpy(hd.yieldDest, newDest, 12);
                    hd.yieldCell = newCell;
                    hd.lastDist = YieldDistGrid(cur, newDest);
                    hd.lastMoveTick = nowTick;
                    if (YieldPostMove(w, e, newCell, newDest))
                        Log("teamyield stuck: elem %d flipping side -> %d,%d,%d cell=%d (moved=%d)",
                            hd.idx, newDest[0], newDest[1], newDest[2], newCell, moved);
                    else
                        YieldRestore(w, hd, "flip-retarget", isNear);
                } else {
                    YieldRestore(w, hd, "stuck-no-alt", isNear);
                }
            } else {
                YieldRestore(w, hd, "stuck", isNear);
            }
        }
    }
}

// Returns true if this officer is now owned by the native yield path (skip push).
bool YieldTryStart(const Vec<tags::CharView>& cs, const tags::CharView* me, const tags::CharView& v,
                   float pushX, float pushZ, bool isDoor, float doorX, float doorZ,
                   float mvX, float mvZ, bool moving) {
    bool pinnedHold = false;
    for (int h = 0; h < 8; h++) if (g_hold[h].active && g_hold[h].actor == v.c) {
        if (g_hold[h].pinOnly) pinnedHold = true; else return true;
    }
    if (pinnedHold) return false;   // slot already pinned: sliding continues
    DWORD nowTick = GetTickCount();
    if (YieldOnCooldown(v.c, nowTick)) return true;
    uint8_t* w = YieldWorld();
    if (!w) return false;
    float scale = YieldScale();
    int st = -1;
    int idx = YieldSelectElem(w, v.c, scale, &st);
    if (idx < 0) return false;
    // If the team leader element is executing a formation order (stack, clear,
    // move), redirect that order instead of the officer's own element: the
    // formation would otherwise re-home every individual move order.
    int lidx = (idx < 3) ? 2 : 5;
    uint8_t* le = w + 0x20 + lidx * 0x138;
    bool teamOrder = Readable(le, 0x138) && (int)le[0] != 255 && le[0x1d] > 0 &&
                     (*(int*)(le + 0x14) == 15 || *(int*)(le + 0x14) == 16) &&
                     YieldValidTriple((int*)(le + 0x28)) && YieldValidTriple((int*)(le + 0x3c));
    int slot = -1;
    for (int h = 0; h < 8; h++) if (!g_hold[h].active) { slot = h; break; }
    if (slot < 0) return false;
    if (teamOrder) {
        // A formation order is active. QolFormationSkip suppresses the layout
        // while the element is stationary; pin the team slot to the yield spot
        // so the actor command target goes there instead of the old anchor.
        int dest[3]; uint16_t cell = 0xffff;
        if (!YieldPickPoint(cs, me->c, v.c, le, pushX, pushZ, isDoor, doorX, doorZ, mvX, mvZ, moving, scale, dest, &cell))
            return false;
        YieldHold& hd = g_hold[slot];
        memset(&hd, 0, sizeof(hd));
        hd.active = true; hd.actor = v.c; hd.idx = lidx; hd.pinOnly = true;
        YieldSnapshot(le, hd.snap);
        YieldActorGrid(v.c, scale, hd.startPos);
        memcpy(hd.yieldDest, dest, 12);
        hd.yieldCell = cell;
        hd.startTick = nowTick; hd.lastMoveTick = nowTick;
        hd.lastDist = YieldDistGrid(hd.startPos, dest);
        hd.maxDist = hd.lastDist * 2;
        if (hd.maxDist < 60) hd.maxDist = 60;
        Log("teamyield team-pin: elem %d (%s) st=%d order=%d,%d,%d route=%d,%d,%d -> %d,%d,%d cell=%d leash=%d",
            lidx, v.name, *(int*)(le + 0x14),
            hd.snap.dest[0], hd.snap.dest[1], hd.snap.dest[2],
            hd.snap.route[0], hd.snap.route[1], hd.snap.route[2],
            dest[0], dest[1], dest[2], cell, hd.maxDist);
        if (!YieldPinSlot(w, hd, dest)) { hd.active = false; return false; }
        // Native walk was tried here (50D900 + 512230 forced false): the route
        // rebuild did not take, the officer stayed near his start in state 16
        // and returned on restore. Back to pin + invalidate, which works.
        if (hd.slotPtr) {
            YieldProbeTriple("actor", hd.slotPtr - 0x0c, 0x688, hd.snap.route, scale);
            YieldProbeTriple("actor", hd.slotPtr - 0x0c, 0x688, hd.snap.dest, scale);
        }
        YieldProbeTriple("elem", le, 0x138, hd.snap.route, scale);
        YieldProbeTriple("elem", le, 0x138, hd.snap.dest, scale);
        YieldProbeTriple("char", v.c, 0x1000, hd.snap.route, scale);
        YieldProbeTriple("char", v.c, 0x1000, hd.snap.dest, scale);
        return false;   // sliding also moves the officer
    }
    uint8_t* e = w + 0x20 + idx * 0x138;
    int dest[3]; uint16_t cell = 0xffff;
    if (!YieldPickPoint(cs, me->c, v.c, e, pushX, pushZ, isDoor, doorX, doorZ, mvX, mvZ, moving, scale, dest, &cell)) {
        static DWORD lastFail;
        if (nowTick - lastFail > 2000) {
            lastFail = nowTick;
            Log("teamyield pick-fail: elem %d (%s) isDoor=%d cells=%d push=%.2f,%.2f",
                idx, v.name, isDoor ? 1 : 0, cells::Loaded() ? 1 : 0, pushX, pushZ);
        }
        return false;
    }
    YieldHold& hd = g_hold[slot];
    memset(&hd, 0, sizeof(hd));
    hd.active = true; hd.actor = v.c; hd.idx = idx;
    YieldSnapshot(e, hd.snap);
    YieldActorGrid(v.c, scale, hd.startPos);
    memcpy(hd.yieldDest, dest, 12);
    hd.yieldCell = cell;
    hd.pushX = pushX; hd.pushZ = pushZ;
    hd.isDoor = isDoor; hd.doorX = doorX; hd.doorZ = doorZ;
    hd.startTick = nowTick; hd.lastMoveTick = nowTick;
    hd.lastDist = YieldDistGrid(hd.startPos, dest);
    hd.maxDist = hd.lastDist * 2;
    if (hd.maxDist < 60) hd.maxDist = 60;
    if (!YieldPostMove(w, e, cell, dest)) {
        int got[3] = { *(int*)(e + 0x28), *(int*)(e + 0x2c), *(int*)(e + 0x30) };
        Log("teamyield post-retarget: elem %d wanted=%d,%d,%d got=%d,%d,%d - back to idle",
            idx, dest[0], dest[1], dest[2], got[0], got[1], got[2]);
        YieldRestore(w, hd, "post-retarget", true);
        return false;
    }
    YieldPinSlot(w, hd, dest);
    Log("teamyield move: elem %d (%s) st=%d n=%d [%d,%d,%d,%d] -> %d,%d,%d cell=%d (%s%s)",
        idx, v.name, *(int*)(e + 0x14), (int)e[0x1d],
        (int)(signed char)e[0x19], (int)(signed char)e[0x1a],
        (int)(signed char)e[0x1b], (int)(signed char)e[0x1c],
        dest[0], dest[1], dest[2], cell, isDoor ? "door" : "path",
        cells::Loaded() ? "+bsp" : "");
    return true;
}

void InstallYieldCoverHook() {
    Log("teamyield native: CMD_SET_50D900 move-order path");
    // PROCESS_BIG_511710 is the formation layout: it distributes slots to the
    // linked officers and snaps the element destination onto the formation.
    // Suppress it for stationary/held elements (see QolFormationSkip).
    static const uint8_t expect[5] = {0x55, 0x8b, 0xec, 0x83, 0xe4};   // swat_original @0x511710
    if (EnhancedHookEntry(PROCESS_BIG_511710, expect, (void*)&QolFormationStub))
        Log("teamyield: formation layout suppressed while stationary/held (511710)");
    else
        Log("teamyield: formation layout hook skipped");
    // PROCESS_512230 is the arrival gate that collapses 16 -> 15 on the first
    // call (200-unit formation threshold). Keep it false for a held element
    // that is still walking to the yield point.
    static const uint8_t expectArr[5] = {0x83, 0xec, 0x08, 0x53, 0x55};   // swat_original @0x512230
    if (EnhancedHookEntry(PROCESS_512230, expectArr, (void*)&QolArrivalStub))
        Log("teamyield: arrival gate guarded while walking (512230)");
    else
        Log("teamyield: arrival gate hook skipped");
}
}   // namespace

// Called from the 511710 entry stub with the element in the pushed arg.
// Skip the layout while the element is stationary (Idle/Follow/In Position)
// or owned by a yield: that pass is what correlates the officers and re-homes
// move destinations onto the formation. Moving elements keep the original.
extern "C" int QolFormationSkip(void* elemPtr) {
    if (!g_qol.teamYield || !g_qol.teamYieldNative) return 0;
    uint8_t* w = YieldWorld();
    uint8_t* e = (uint8_t*)elemPtr;
    if (!w || !e || !Readable(e, 0x138)) return 0;
    int idx = (int)((e - (w + 0x20)) / 0x138);
    int st = *(int*)(e + 0x14);
    int skip = (idx >= 0 && idx < 6 && YieldIdxHeld(idx))
               || st == 0 || st == 4 || st == 15;
    static int nSkip, nRun;
    if (skip) { if (++nSkip == 1 || nSkip % 1000 == 0) Log("teamyield: formation layout skipped x%d", nSkip); }
    else if (++nRun == 1 || nRun % 1000 == 0) Log("teamyield: formation layout ran x%d (elem %d st %d)", nRun, idx, st);
    return skip;
}
// Entry trampoline: replays the overwritten prologue (push ebp; mov ebp,esp;
// and esp,-8), then either returns (skip) or re-enters the body just past it.
asm(".text\n"
    ".globl _QolFormationStub\n"
    "_QolFormationStub:\n"
    "  push %ebp\n"
    "  mov %esp, %ebp\n"
    "  and $-8, %esp\n"
    "  push %ecx\n"
    "  call _QolFormationSkip\n"
    "  pop %ecx\n"
    "  test %al, %al\n"
    "  jnz 1f\n"
    "  mov $0x511716, %eax\n"
    "  jmp *%eax\n"
    "1:\n"
    "  mov %ebp, %esp\n"
    "  pop %ebp\n"
    "  ret $8\n");

// Called from the 512230 entry stub. Returns 1 to force the arrival predicate
// false while a held element is still walking to its yield point, so the
// executor keeps state 16 (and the actor keeps following the path).
extern "C" int QolArrivalSkip(void* elemPtr) {
    if (!g_qol.teamYield || !g_qol.teamYieldNative) return 0;
    uint8_t* w = YieldWorld();
    uint8_t* e = (uint8_t*)elemPtr;
    if (!w || !e || !Readable(e, 0x138)) return 0;
    int idx = (int)((e - (w + 0x20)) / 0x138);
    if (idx < 0 || idx >= 6) return 0;
    float scale = YieldScale();
    for (int h = 0; h < 8; h++) {
        YieldHold& hd = g_hold[h];
        if (!hd.active || !hd.walking || hd.idx != idx || !Readable(hd.actor, 0x28)) continue;
        int cur[3]; YieldActorGrid(hd.actor, scale, cur);
        if (YieldDistGrid(cur, hd.yieldDest) > 10) return 1;
    }
    return 0;
}
asm(".text\n"
    ".globl _QolArrivalStub\n"
    "_QolArrivalStub:\n"
    "  sub $8, %esp\n"                 // replay the overwritten prologue
    "  push %ebx\n"
    "  push %ebp\n"
    "  push %ecx\n"
    "  call _QolArrivalSkip\n"
    "  pop %ecx\n"
    "  test %al, %al\n"
    "  jnz 1f\n"
    "  mov $0x512235, %eax\n"          // re-enter just past the patched bytes
    "  jmp *%eax\n"
    "1:\n"
    "  pop %ebp\n"
    "  pop %ebx\n"
    "  add $8, %esp\n"
    "  xor %al, %al\n"
    "  ret\n");

// Kept for the manual-mode idle branch (enhanced_manual_cover.cpp): native yield
// uses CMD_SET_50D900 move orders, so Idle is left to run normally.
bool QolYieldCoverOverride(void* self, const void* actorPtr) {
    (void)self; (void)actorPtr;
    return false;
}

// Team yield: officers in the player's path step sideways out of the way (hallways).
// With Native on (default), eligible officers receive a native CMD_SET_50D900
// move-to-position order; ineligible ones (active orders, busy team) keep the
// direct position-push fallback while Sliding is on.
void QolTeamYieldFrame() {
    if (!InMissionSession()) return;   // was BeginScene-only in the ddraw era; at the menu the entity lists are still being built - scanning/writing them corrupts startup (intermittent heap-exec crashes, found in phase-4 bisect)
    const Vec<tags::CharView>* cs = tags::Chars(nullptr);
    if (!cs || cs->empty()) return;
    const tags::CharView* me = nullptr; float best = 1e9f;
    for (auto& v : *cs) if (v.kind == 1 && v.dist < best) { best = v.dist; me = &v; }
    if (!g_qol.teamYield) return;
    if (!me || best > 150 || !Readable(me->c, 0x28)) return;
    if (g_qol.teamYieldNative) YieldPump(*cs, me);
    float px = *(float*)(me->c + 0x1c), pz = *(float*)(me->c + 0x24);
    static DWORD lastMap;   // mapping probe (2 s): all 6 elements, cells, slot + player
    if (g_qol.teamYieldNative && GetTickCount() - lastMap > 2000) { lastMap = GetTickCount(); YieldMapDump(*cs, px, pz); }
    static float lx = 0, lz = 0; static DWORD ltick = 0; static bool have = false;
    DWORD now = GetTickCount();
    float dt = have ? (now - ltick) / 1000.f : 0.016f;
    ltick = now;
    if (dt <= 0 || dt > 0.05f) dt = 0.016f;
    float mx = px - lx, mz = pz - lz;
    lx = px; lz = pz;
    float mlen = sqrtf(mx * mx + mz * mz);
    bool moving = have && mlen >= 1e-4f && mlen / dt >= 8.f;
    if (mlen >= 1e-4f) { mx /= mlen; mz /= mlen; }
    have = true;
    if (moving) for (auto& v : *cs) {
        if (v.kind != 1 || v.c == me->c || !v.active || !Readable(v.c, 0x28)) continue;
        float ox = *(float*)(v.c + 0x1c), oz = *(float*)(v.c + 0x24);
        float dx = ox - px, dz = oz - pz;
        float d2 = dx * dx + dz * dz;
        if (d2 > 72.f * 72.f || d2 < 1.f) continue;   // start yielding a bit further out
        float along = dx * mx + dz * mz;
        if (along < 0) continue;   // behind the player: leave them be
        float sx = dx - mx * along, sz = dz - mz * along;
        float sl = sqrtf(sx * sx + sz * sz);
        float pushx, pushz;
        if (sl > 2.f) { pushx = sx / sl; pushz = sz / sl; }
        else {   // dead ahead: sidestep toward the officer's own side
            float side = mz * dx - mx * dz;
            float s = side >= 0 ? 1.f : -1.f;
            pushx = -mz * s; pushz = mx * s;
        }
        if (g_qol.teamYieldNative) YieldTryStart(*cs, me, v, pushx, pushz, false, 0, 0, mx, mz, moving);
    }
    if (g_qol.teamYieldDoorways) {   // clear officers out of doorways the player is approaching
        const Vec<tags::DoorPoint>* doors = tags::Doors();
        if (doors) for (auto& d : *doors) {
            float pdx = px - d.x, pdz = pz - d.z;
            if (pdx * pdx + pdz * pdz > 130.f * 130.f) continue;
            for (auto& v : *cs) {
                if (v.kind != 1 || v.c == me->c || !v.active || !Readable(v.c, 0x28)) continue;
                float ox = *(float*)(v.c + 0x1c), oz = *(float*)(v.c + 0x24);
                float dx = ox - d.x, dz = oz - d.z;
                float d2 = dx * dx + dz * dz;
                if (d2 > 60.f * 60.f) continue;   // not in/around the doorway opening (officers beside the door count too)
                float pushx, pushz;
                if (d2 >= 16.f) { float ol = sqrtf(d2); pushx = dx / ol; pushz = dz / ol; }   // radially out of the doorway
                else if (moving) {   // centred: sidestep like the dead-ahead path case
                    float side = mz * (ox - px) - mx * (oz - pz);
                    float s = side >= 0 ? 1.f : -1.f;
                    pushx = -mz * s; pushz = mx * s;
                } else {   // centred + player stationary: push away from the player
                    float ax = ox - px, az = oz - pz, al = sqrtf(ax * ax + az * az);
                    if (al < 1.f) continue;
                    pushx = ax / al; pushz = az / al;
                }
                if (g_qol.teamYieldNative) YieldTryStart(*cs, me, v, pushx, pushz, true, d.x, d.z, mx, mz, moving);
            }
        }
    }
}

// Replaces "mov edx,[ecx]; call [edx+0x60]" in the game's HUD loop (ecx = HUD element)
static void __fastcall HudDrawElement(void* elem) {
    // the 3D world of this frame is finished: ambient occlusion goes on before the HUD
    // the 3D world of this frame is finished: ambient occlusion goes on before the HUD
    if (g_cfg.ambientOcclusion) {
        uint8_t* r = QolRenderer();
        if (r && Readable(r, 0x54)) {
            float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
            if (kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f) (g_qolApi ? g_qolApi->setProjection(kx, ky, cx, cy) : (void)0);
        }
        if (g_qolApi) g_qolApi->applyAO();
    }
    if (elem && Readable(elem, 0x40)) {
        void* root = *(void**)((uint8_t*)elem + 0x3c);
        if (root && Readable(root, 0x3c)) HooksNoteHudRoot(root);
    }
    ctx::OnHudElement(elem);
    typedef void(__thiscall * DrawFn)(void*);
    ((DrawFn)(*(void***)elem)[0x60 / 4])(elem);
    if (ctx::IsMenuElement(elem)) { g_hudFrame = true; g_hudTick = GetTickCount(); }
}

static void InstallHudPatch() {
    uint8_t* t = TestAddr("SWAT3D9_TEST_HUDSITE");
    uintptr_t at = t ? (uintptr_t)t : SWAT_SITE_HUD_DRAW_CALL;
    if (!Readable((void*)at, 5) || memcmp((void*)at, "\x8b\x11\xff\x52\x60", 5)) {
        Log("HUD hook: this swat.exe build is not recognised - command menu, nametags and quick restrain unavailable");
        return;
    }
    uint8_t call[5] = {0xe8};
    int32_t rel = (int32_t)((uintptr_t)&HudDrawElement - (at + 5));
    memcpy(call + 1, &rel, 4);
    if (WriteCode(at, call, 5)) Log("HUD hook installed");
}

// Speech: while the command menu hops between menu levels the officers would announce every
// level ("Element", "Report"...). The game's speech routine is skipped for a moment.
static volatile DWORD g_muteUntil;
void SpeechMute(int ms) { g_muteUntil = ms > 0 ? GetTickCount() + ms : 0; }
extern "C" int __cdecl QolSpeechMuted() { DWORD u = g_muteUntil; return u && (int)(u - GetTickCount()) > 0; }

// World trace (FUN_0046f8b0, same fn/verify as quickcuff LOS): result[4] = hit distance (1e8 = clear).
static float TraceDistance(const float* from, const float* to, void* ignore, int mask, int mode) {
    static uintptr_t fn = 0;
    static bool tried = false;
    if (!tried) {
        tried = true;
        uint8_t* t = TestAddr("SWAT3D9_TEST_TRACE");
        if (t) fn = (uintptr_t)t;
        else if (Readable((void*)SWAT_FN_WORLD_TRACE, 6) && !memcmp((void*)SWAT_FN_WORLD_TRACE, "\x81\xec\x88\x00\x00\x00", 6)) fn = SWAT_FN_WORLD_TRACE;
    }
    if (!fn) return 1e8f;   // no trace available: treat as clear (never hide everything)
    float res[16] = {};
    res[4] = 1e8f;
    typedef void(__cdecl * TraceFn)(float*, float*, float*, void*, int, int);
    float f[3] = {from[0], from[1], from[2]}, t[3] = {to[0], to[1], to[2]};   // the trace may clamp/modify its inputs
    ((TraceFn)fn)(res, f, t, ignore, mask, mode);
    // res[4] is NOT the hit distance (seen: 16832 while the hit position was 130 units away),
    // so measure the returned hit position instead; a clear trace ends at `to` (== dist).
    float dx = res[0] - from[0], dy = res[1] - from[1], dz = res[2] - from[2];
    float hd = sqrtf(dx * dx + dy * dy + dz * dz);
    return hd >= 0 && hd < 1e7f ? hd : 1e8f;   // NaN/garbage = clear
}
static bool TraceBlocked(const float* from, const float* to, void* ignore) {
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    float want = sqrtf(dx * dx + dy * dy + dz * dz);
    float hit = TraceDistance(from, to, ignore, 0x10088, 0);
    bool blocked = hit < want - 12.f;
    LogV(2, "trace: hit=%.1f want=%.1f blocked=%d", hit, want, blocked ? 1 : 0);
    return blocked;
}

// Speech occlusion factor for the SWAT_FN_SPEECH_WRAPPER wrapper: 0 when muted (existing menu-chatter
// mute), else [Audio] OcclusionPercent when a direct voice is walled off from the player,
// else 1. The talker is a scanned Char: arg0 is the talker's name - its Char sits at
// namePtr-0xb44 (the game's Char name field), or matches a scanned entity name. Team/radio
// lines (static talker strings like RED_TEAM) match no Char and are never occluded -
// radio bypasses walls by design.
extern "C" float __cdecl QoLSpeechFactor(void* thiz, uint32_t* a) {
    (void)thiz;
    if (!g_cfg.gameFixes || !g_cfg.gameplay) return 1.f;
    if (QolSpeechMuted()) return 0.f;
    static int occOn = IniIntL("Gameplay.Speech", "Occlusion", 1, "Audio");
    static int occPct = IniIntL("Gameplay.Speech", "OcclusionPercent", 35, "Audio");
    if (!occOn || !a) return 1.f;
    if (!HudSeenRecently()) { LogV(2, "speech factor: HUD stale - treating as not in mission"); return 1.f; }   // session data may be in flux while loading
    const char* namePtr = (const char*)(uintptr_t)a[0];
    if (!namePtr || (uintptr_t)namePtr < 0x100000 || !Readable(namePtr, 1)) return 1.f;
    const Vec<tags::CharView>* cs0 = tags::Chars(nullptr);
    if (!cs0) return 1.f;
    const tags::CharView* me = nullptr; float best = 1e9f;
    for (auto& v : *cs0) if (v.kind == 1 && v.dist < best) { best = v.dist; me = &v; }
    if (!me || best > 150 || !Readable(me->c, 0x28)) { LogV(2, "speech factor: no player char (nearest officer dist %.0f)", best); return 1.f; }
    const tags::CharView* talker = nullptr;
    uint8_t* cand = (uint8_t*)(uintptr_t)namePtr - 0xb44;
    for (auto& v : *cs0) if ((uint8_t*)v.c == cand) { talker = &v; break; }
    if (!talker) {
        char talk[40]; int i = 0;
        while (i < 39 && Readable(namePtr + i, 1)) { char ch = namePtr[i]; if (ch < 0x20 || ch >= 0x7f) break; talk[i++] = ch; }
        talk[i] = 0;
        if (i >= 2) for (auto& v : *cs0) if (v.name[0] && !strcmp(v.name, talk)) {
            talker = &v;
            static char seen[8][40]; static int nseen;   // log each talker once (name match is the norm)
            bool logged = false;
            for (int k = 0; k < nseen; k++) if (!strcmp(seen[k], talk)) logged = true;
            if (!logged) { strncpy(seen[nseen & 7], talk, 39); nseen++; LogV(2, "speech occlusion: talker '%s' matched by entity name (not +0xb44)", talk); }
            break;
        }
        if (!talker) LogV(2, "speech factor: talker '%s' is not a scanned char (radio line?)", talk);
    }
    if (!talker || talker->c == me->c || !Readable(talker->c, 0x28)) return 1.f;
    float from[3] = { *(float*)(me->c + 0x1c), *(float*)(me->c + 0x20) + me->eye, *(float*)(me->c + 0x24) };
    float to[3] = { *(float*)(talker->c + 0x1c), *(float*)(talker->c + 0x20) + talker->eye * 0.6f, *(float*)(talker->c + 0x24) };
    float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    float d2 = dx * dx + dy * dy + dz * dz;
    if (d2 < 24.f * 24.f) { LogV(2, "speech factor: talker '%s' too close (%.0f) - no trace", talker->name, sqrtf(d2 < 0 ? 0 : d2)); return 1.f; }
    if (!(d2 < 5000.f * 5000.f)) { LogV(2, "speech factor: talker '%s' insane distance - no trace", talker->name); return 1.f; }   // NaN/inf/huge
    bool blocked = TraceBlocked(from, to, me->c);
    LogV(2, "speech occlusion: talker '%s' dist %.0f blocked=%d", talker->name, sqrtf(d2), blocked ? 1 : 0);
    if (!blocked) return 1.f;
    float f = occPct / 100.f;
    if (f != 1.f) LogV(1, "speech occlusion: direct voice scaled x%.2f (%s)", f, talker->name);
    return f;
}

// Occluded-call state for the trampoline stub below. Kept in QoL globals (not on the
// stack - the game body's callees stack below its frame and would overwrite stack
// slots): one slot per nesting depth, claimed by QoLSpeechPrep, released by the
// continuation. Single-threaded game, speech cannot nest absurdly; depth >= 16
// degrades to the normal path.
extern "C" float g_spFactor[16] = {};
extern "C" void* g_spCaller[16] = {};
extern "C" int g_spDepth = 0;

// Decide the path for one speech call and, when occluded, claim a depth slot.
extern "C" float __cdecl QoLSpeechPrep(void* thiz, uint32_t* a, void* callerRet) {
    float f = QoLSpeechFactor(thiz, a);
    if (f == 0.f || f == 1.f) return f;
    int d = g_spDepth;
    if (d >= 16) return 1.f;
    g_spFactor[d] = f;
    g_spCaller[d] = callerRet;
    g_spDepth = d + 1;
    LogV(2, "speech prep: occluded factor %.2f depth=%d", f, d + 1);
    return f;
}

// Stub behind the SWAT_FN_SPEECH_WRAPPER hook (trampoline design; entry esp=S, [S]=caller return,
// args at S+4.., ecx=this). Paths:
//  - muted (factor 0.0): return 0 gain without calling the game (old menu-chatter mute).
//  - normal (factor 1.0): jump into the game body at +6 exactly as the pre-occlusion hook did.
//  - occluded: swap [S] to the continuation and jump to the body entry; on its ret the
//    continuation multiplies ST0 (the gain) by the factor in place and jumps to the real
//    caller. The body runs with stock entry conditions and any x87 state it leaves is
//    passed through untouched, unlike calling through a thunk. (A thunk build crashed
//    after repeated occluded lines - fault in unknown module - hence this design.)
extern "C" void QolSpeechStub();
asm(".text\n"
    ".globl _QolSpeechStub\n"
    "_QolSpeechStub:\n"
    "  push %ecx\n"                    // save this at [S-4]
    "  push 4(%esp)\n"                 // arg3: caller return ([S]) (esp=S-8 here)
    "  lea 12(%esp), %eax\n"           // &a0 = S+4 (esp=S-12 here)
    "  push %eax\n"                    // arg2: args
    "  push 8(%esp)\n"                 // arg1: saved this (esp=S-16 here)
    "  call _QoLSpeechPrep\n"
    "  add $12, %esp\n"                // esp=S-4
    "  sub $4, %esp\n"                 // esp=S-8: factor temp slot on top
    "  fstps (%esp)\n"
    "  mov (%esp), %eax\n"
    "  test %eax, %eax\n"              // 0.0f?
    "  jz QoLSpeechMute\n"
    "  cmp $0x3f800000, %eax\n"        // 1.0f?
    "  je QoLSpeechNormal\n"
    "  movl $QoLSpeechCont, 8(%esp)\n" // [S] = continuation (esp=S-8 here)
    "  mov 4(%esp), %ecx\n"            // this
    "  add $8, %esp\n"                 // esp=S: patch return slot, emulate prologue, enter body at +6
    "  sub $0xa8, %esp\n"
    "  mov $0x603326, %eax\n"          // NOT 0x603320: that is the hook (would re-enter the stub)
    "  jmp *%eax\n"
    "QoLSpeechMute:\n"
    "  fldz\n"
    "  add $8, %esp\n"
    "  ret $0x24\n"
    "QoLSpeechNormal:\n"
    "  mov 4(%esp), %ecx\n"            // this
    "  add $8, %esp\n"                 // esp=S: jump into the game body (old trick)
    "  sub $0xa8, %esp\n"
    "  push $0x603326\n"
    "  ret\n"
    "QoLSpeechCont:\n"                 // esp=S+40 here, ST0 = game gain
    "  mov _g_spDepth, %ecx\n"
    "  dec %ecx\n"
    "  mov %ecx, _g_spDepth\n"
    "  lea _g_spFactor, %eax\n"
    "  fmuls (%eax,%ecx,4)\n"
    "  lea _g_spCaller, %eax\n"
    "  mov (%eax,%ecx,4), %ecx\n"
    "  jmp *%ecx\n");

static void InstallSpeechMute() {
    const uintptr_t at = SWAT_FN_SPEECH_WRAPPER;
    if (TestAddr("SWAT3D9_TEST_SPEECH") || !Readable((void*)at, 6) || memcmp((void*)at, "\x81\xec\xa8\x00\x00\x00", 6)) {
        Log("speech mute/occlusion: this swat.exe build is not recognised - menu navigation stays audible");
        return;
    }
    uint8_t jmp[6] = {0xe9, 0, 0, 0, 0, 0x90};
    int32_t rel = (int32_t)((uintptr_t)&QolSpeechStub - (at + 5));
    memcpy(jmp + 1, &rel, 4);
    if (WriteCode(at, jmp, 6)) Log("speech mute/occlusion installed");
}

// ---- overlay text and pictures ------------------------------------------------------------
void VirtToOut(double vx, double vy, int* ox, int* oy) {
    double scale = 1, offX = 0, offY = 0;
    if (g_qolApi) g_qolApi->getMapping(&scale, &offX, &offY);
    if (!scale) scale = 1;
    *ox = (int)floor(offX + vx * scale + 0.5);
    *oy = (int)floor(offY + vy * scale + 0.5);
}

struct Sprite { char text[64]; COLORREF color; int h; void* tex; int w, th; DWORD used; };
static Sprite g_sprites[64];

static HFONT FontFor(int h) {
    static struct { int h; HFONT f; } cache[8];
    static int next;
    for (auto& c : cache) if (c.f && c.h == h) return c.f;
    auto& c = cache[next++ & 7];
    if (c.f) DeleteObject(c.f);
    c.h = h;
    c.f = CreateFontA(-h, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Tahoma");
    return c.f;
}

// White text on black into a DIB: returns the coverage (0..255) per pixel
static bool RenderMask(HDC dc, uint32_t* bits, int w, int h, const char* s, int o, bool outline) {
    memset(bits, 0, (size_t)w * h * 4);
    GdiFlush();
    SetTextColor(dc, 0xffffff);
    int n = (int)strlen(s);
    if (outline) {
        for (int dy = -o; dy <= o; dy++) for (int dx = -o; dx <= o; dx++) if (dx || dy) TextOutA(dc, o + dx, o + dy, s, n);
    } else TextOutA(dc, o, o, s, n);
    GdiFlush();
    return true;
}

static Sprite* MakeSprite(const char* text, COLORREF color, int h) {
    DWORD now = GetTickCount();
    Sprite* slot = nullptr;
    for (auto& s : g_sprites)
        if (s.tex && s.color == color && s.h == h && !strcmp(s.text, text)) { s.used = now; return &s; }
    for (auto& s : g_sprites) if (!s.tex) { slot = &s; break; }
    if (!slot) {                                   // reuse the least recently used one
        slot = &g_sprites[0];
        for (auto& s : g_sprites) if (now - s.used > now - slot->used) slot = &s;
        if (g_qolApi) g_qolApi->texDestroy(slot->tex); slot->tex = nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ oldF = SelectObject(dc, FontFor(h));
    SetBkMode(dc, TRANSPARENT);
    SIZE sz; GetTextExtentPoint32A(dc, text, (int)strlen(text), &sz);
    int o = h >= 24 ? 2 : 1;
    int w = sz.cx + 2 * o + 2, th = sz.cy + 2 * o;
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
    Sprite* result = nullptr;
    if (bmp && bits) {
        HGDIOBJ oldB = SelectObject(dc, bmp);
        Vec<uint8_t> outline; outline.resize(w * th);
        RenderMask(dc, bits, w, th, text, o, true);
        for (int i = 0; i < w * th; i++) outline[i] = (uint8_t)(bits[i] & 255);
        RenderMask(dc, bits, w, th, text, o, false);
        Vec<uint32_t> px; px.resize(w * th);
        uint32_t cr = GetRValue(color), cg = GetGValue(color), cb = GetBValue(color);
        for (int i = 0; i < w * th; i++) {
            uint32_t a = bits[i] & 255;                      // text coverage
            uint32_t ao = outline[i] * 220 / 255;            // dark outline, slightly see-through
            uint32_t alpha = a + ao * (255 - a) / 255;
            px[i] = (alpha << 24) | ((cr * a / 255) << 16) | ((cg * a / 255) << 8) | (cb * a / 255);
        }
        SelectObject(dc, oldB);
        void* t = g_qolApi ? g_qolApi->texCreate(w, th, 0) : nullptr;
        if (t) {
            g_qolApi->texUpload(t, px.p, w * 4);
            lstrcpynA(slot->text, text, sizeof(slot->text));
            slot->color = color; slot->h = h; slot->tex = t; slot->w = w; slot->th = th; slot->used = now;
            result = slot;
        }
        DeleteObject(bmp);
    }
    SelectObject(dc, oldF);
    DeleteDC(dc);
    return result;
}

void OverlayText(const char* text, COLORREF color, int h, int x, int y, int align) {
    if (!text || !*text || !g_qolApi) return;
    Sprite* s = MakeSprite(text, color, h);
    if (!s) return;
    int x0 = x - s->w / 2, y0 = align == 0 ? y - s->th : y - s->th / 2;
    g_qolApi->overlayAdd(s->tex, x0, y0, s->w, s->th);
}

void OverlayImage(const uint32_t* px, int w, int h, int x, int y) {
    if (!g_qolApi) return;
    static void* tex; static int tw, th;
    if (!tex || tw != w || th != h) {
        if (tex) g_qolApi->texDestroy(tex);
        tex = g_qolApi->texCreate(w, h, 0); tw = w; th = h;
        if (!px) return;                              // nothing to fill it with yet
    }
    if (px && tex) g_qolApi->texUpload(tex, px, w * 4);
    if (tex) g_qolApi->overlayAdd(tex, x, y, w, h);
}

void OverlayImageTo(const uint32_t* px, int tw2, int th2, int dx, int dy, int dw, int dh, bool upload) {
    if (!g_qolApi) return;
    static void* tex; static int cw, ch;
    if (!tex || cw != tw2 || ch != th2) {
        if (tex) g_qolApi->texDestroy(tex);
        tex = g_qolApi->texCreate(tw2, th2, 0); cw = tw2; ch = th2;
        if (!px) return;
    }
    if (px && tex && upload) g_qolApi->texUpload(tex, px, tw2 * 4);
    if (tex) g_qolApi->overlayAdd(tex, dx, dy, dw, dh);   // destination size: the backend stretches
}

// ---- per frame ----------------------------------------------------------------------------
// Screen-space muzzle smoke: the game's own gunsmoke frames (gunsmoke_icon.h, extracted
// from Swatdata.res like the handcuff icon), CPU-resampled to the drawn size each frame
// (the overlay pipe point-samples), emerging from the bottom of the frame where the hidden
// FP gun would be, rising and dissipating over ~0.8 s - camera-only, never in the world.
static void* g_smokeTex[3];
static int g_smokeTexN[3];
static uint32_t* SmokeResample(int frame, int n, float env) {
    static uint32_t* px;
    static int cap;
    if (cap < n * n) { free(px); px = (uint32_t*)malloc((size_t)n * n * 4); cap = n * n; }
    float sx = (float)kGunSmokeW / n, sy = (float)kGunSmokeH / n;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float fx = (x + 0.5f) * sx - 0.5f, fy = (y + 0.5f) * sy - 0.5f;
        int x0 = (int)fx; if (fx < 0 && (float)x0 != fx) x0--;
        int y0 = (int)fy; if (fy < 0 && (float)y0 != fy) y0--;
        float tx = fx - x0, ty = fy - y0;
        uint32_t out[4] = {0, 0, 0, 0};
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
            int cx = x0 + i < 0 ? 0 : (x0 + i >= kGunSmokeW ? kGunSmokeW - 1 : x0 + i);
            int cy = y0 + j < 0 ? 0 : (y0 + j >= kGunSmokeH ? kGunSmokeH - 1 : y0 + j);
            float w = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
            uint32_t p = kGunSmokePx[frame][cy * kGunSmokeW + cx];
            out[0] += (uint32_t)((p >> 24) * w + 0.5f);
            out[1] += (uint32_t)(((p >> 16) & 255) * w + 0.5f);
            out[2] += (uint32_t)(((p >> 8) & 255) * w + 0.5f);
            out[3] += (uint32_t)((p & 255) * w + 0.5f);
        }
        uint32_t a = (uint32_t)(out[0] * env), r = (uint32_t)(out[1] * env), g = (uint32_t)(out[2] * env), b = (uint32_t)(out[3] * env);
        if (a > 255) a = 255; if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
        px[y * n + x] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    return px;
}
static void SmokeFrame() {
    if (!g_smokeTick || !g_qolApi || !g_qolApi->overlayAddColor) return;
    const DWORD LIFE = 800;
    DWORD age = GetTickCount() - g_smokeTick;
    if (age >= LIFE) { g_smokeTick = 0; return; }
    int ow = 0, oh = 0;
    g_qolApi->getOutputSize(&ow, &oh);
    if (ow <= 0 || oh <= 0) return;
    float t = age / (float)LIFE;
    float cx = ow * 0.505f + t * ow * 0.01f;
    int size = (int)((0.10f + 0.30f * t) * oh);
    if (size < 8) size = 8;
    float cy = oh - size * 0.5f + oh * 0.04f - t * oh * 0.05f;   // bottom tip starts just below the screen edge, then rises into frame as it grows
    int frame = (int)(t * kGunSmokeFrames);
    if (frame > kGunSmokeFrames - 1) frame = kGunSmokeFrames - 1;
    float env = age < 60 ? age / 60.f : 1.f;   // frames themselves dissipate; env only softens the first frames in
    env *= 2.4f;   // the source frames are very faint (peak alpha ~88): boost density
    // three layered copies (the engine spawns count=3 particles), each offset, scaled,
    // rotated and frame-shifted a little so the puff reads volumetric, not a stamp
    struct Layer { float dx, dy, scale, ca, sa, alpha; int frameOff; };
    static const Layer kLayers[3] = {
        {0.f, 0.f, 1.f, 1.f, 0.f, 1.f, 0},
        {0.16f, -0.08f, 0.8f, 0.4536f, 0.8912f, 0.7f, 2},    // rotate ~63 deg, later frame
        {-0.13f, -0.05f, 0.65f, 0.6216f, -0.7833f, 0.5f, -1}, // rotate ~-52 deg, earlier frame
    };
    for (int li = 0; li < 3; li++) {
        const Layer& L = kLayers[li];
        int sz = (int)(size * L.scale);
        if (sz < 4) continue;
        int fr = frame + L.frameOff;
        if (fr < 0) fr = 0; if (fr > kGunSmokeFrames - 1) fr = kGunSmokeFrames - 1;
        uint32_t* px = SmokeResample(fr, sz, env * L.alpha);
        if (!px) continue;
        if (!g_smokeTex[li] || g_smokeTexN[li] != sz) {
            if (g_smokeTex[li]) g_qolApi->texDestroy(g_smokeTex[li]);
            g_smokeTex[li] = g_qolApi->texCreate(sz, sz, 0);
            g_smokeTexN[li] = sz;
            if (!g_smokeTex[li]) continue;
        }
        g_qolApi->texUpload(g_smokeTex[li], px, sz * 4);
        int lx = (int)(cx + L.dx * size - sz * 0.5f), ly = (int)(cy + L.dy * size - sz * 0.5f);
        if (g_qolApi->version >= 10 && g_qolApi->overlayAddQuad && (L.sa != 0.f))
            g_qolApi->overlayAddQuad(g_smokeTex[li], lx, ly, sz, sz, L.ca, L.sa, 0xffffffff);
        else
            g_qolApi->overlayAddColor(g_smokeTex[li], lx, ly, sz, sz, 0xffffffff);
    }
}
static void OnPresent() {
    bool hud = g_hudFrame;
    g_hudFrame = false;
    {   // projection in renderer pixels - needed before the opaque/translucent split of the next frame
        uint8_t* r = QolRenderer();
        if (r && Readable(r, 0x54)) {
            float kx = *(float*)(r + 0x4c), ky = *(float*)(r + 0x50), cx = *(float*)(r + 0x44), cy = *(float*)(r + 0x48);
            if (kx > 10 && kx < 1e5f && ky > 10 && ky < 1e5f && cx > 0 && cx < 1e5f && cy > 0 && cy < 1e5f) (g_qolApi ? g_qolApi->setProjection(kx, ky, cx, cy) : (void)0);
        }
    }
    if (g_qolApi) g_qolApi->overlayClear();
    SmokeFrame();
    tags::NewFrame();
    if (hud && g_cfg.overlays) tags::Draw();
    if (g_cfg.overlays) { ctx::FrameEnd(hud); nativeui::Frame(); cells::Frame(); }
    if (hud && g_cfg.gameplay) qc::Update();
    menu::Frame();
    shell::DrawFocus();
}

// [Arguments] execs + runtime switches. Formerly in the renderer's
// PresentFrame/BeginScene (frontend.cpp); now driven from the present
// callback (one frame later than BeginScene for the flashlight/yield
// feeds below — imperceptible, and the engine collision-resolves nudges
// next frame anyway).
static void QolArgsFrame() {
    uint8_t* eng = QolEngine();
    if (g_cfg.argConsole && eng && Readable(eng, 0x790) && !*(uint32_t*)(eng + 0x78c)) {
        *(uint32_t*)(eng + 0x78c) = 1;   // -console: engine console enabled from startup
        LogOnce("argconsole", "arguments: -console enabled");
    }
    static bool argsDone = false;
    if (!argsDone && g_cfg.gameFixes && eng && Readable(eng, 0x4dc)) {
        argsDone = true;
        if (g_cfg.argNoAI && Readable(eng, 0x794)) *(int*)(eng + 0x790) = 0;   // -noai: must land before mission load (load-time AI object creation gates on it; field 1 = AI enabled, the engine default)
        if (g_cfg.argDeathmatch && Readable(eng, 0x798)) *(int*)(eng + 0x794) = 1;   // -deathmatch: before load like -noai (mission setup may read it)
        // AI reaction-time overrides ([Gameplay.AI]): the engine re-applies its built-in
        // defaults at startup (CONFIG_APPLY_BIG clamps AISuspectTime 1..20), so write the
        // fields it parses into (config struct = eng+0x534; suspect +0x14C, officer +0x148).
        if (g_cfg.aiSuspectTime > 0 && eng && Readable(eng, 0x684)) *(int*)(eng + 0x680) = g_cfg.aiSuspectTime <= 20 ? g_cfg.aiSuspectTime : 20;
        if (g_cfg.aiOfficerTime > 0 && eng && Readable(eng, 0x680)) *(int*)(eng + 0x67c) = g_cfg.aiOfficerTime <= 20 ? g_cfg.aiOfficerTime : 20;
        {   // AI awareness radii ([Gameplay.AI]): the startup init (SWAT_FN_BIG_4E7BC0) stores
            // config-table values scaled by 2/3 into globals - override them the same way.
            uintptr_t at[3] = {SWAT_G_AI_MAX_VIEW_RANGE, SWAT_G_AI_REACT_SHORT, SWAT_G_AI_REACT_MED};
            int val[3] = {g_cfg.aiViewRange, g_cfg.aiReactShort, g_cfg.aiReactMed};
            bool any = false;
            for (int i = 0; i < 3; i++)
                if (val[i] > 0 && Readable((void*)at[i], 4)) { *(int*)at[i] = (int)(val[i] * (2.f / 3.f)); any = true; }
            if (any) Log("AI ranges: view %d near %d medium %d (world units, 0 = game default)", g_cfg.aiViewRange, g_cfg.aiReactShort, g_cfg.aiReactMed);
        }
        {   // AI hearing/stimulus weights ([Gameplay.AI]): same startup block, 16-bit threat words
            struct { uintptr_t at; int v; bool word; } ai[] = {
                {SWAT_G_AI_SOUND_UNITS, g_cfg.aiSoundUnits, false},
                {SWAT_G_AI_SOUND_DECAY, g_cfg.aiSoundDecay, true},
                {SWAT_G_AI_REMEMBER_SOUND, g_cfg.aiRememberSound, true},
                {SWAT_G_AI_THREAT_FLASHBANG, g_cfg.aiFlashThreat, true},
                {SWAT_G_AI_THREAT_YELL, g_cfg.aiYellThreat, true},
            };
            bool any = false;
            for (auto& e : ai) {
                if (e.v == 0 || !Readable((void*)e.at, 4)) continue;
                if (e.word) *(uint16_t*)e.at = (uint16_t)e.v; else *(int*)e.at = (int)(e.v * (2.f / 3.f));
                any = true;
            }
            if (any) Log("AI stimulus: sound units %d decay %d remember %d flashbang %d yell %d (0 = game default)",
                         g_cfg.aiSoundUnits, g_cfg.aiSoundDecay, g_cfg.aiRememberSound, g_cfg.aiFlashThreat, g_cfg.aiYellThreat);
        }
        if (g_cfg.argSeedSet) {   // -seed: reseed the engine RNG (its srand wrapper); the native switch seeds at ctor end instead
            typedef void(__cdecl * SrandFn)(unsigned);
            ((SrandFn)SWAT_FN_SRAND)(g_cfg.argSeed);
            LogOnce("argseed", "arguments: RNG seeded with %u", g_cfg.argSeed);
        }
        if (g_cfg.argScript[0]) { char cmd[160]; _snprintf(cmd, sizeof(cmd), "run %s", g_cfg.argScript); ConsoleExecCmd(cmd); }
        if (g_cfg.argMap[0]) { char cmd[96]; _snprintf(cmd, sizeof(cmd), "single %s", g_cfg.argMap); ConsoleExecCmd(cmd); }
        if (g_cfg.argHost[0]) { char cmd[96]; _snprintf(cmd, sizeof(cmd), "start host %s", g_cfg.argHost); ConsoleExecCmd(cmd); }
    }
    static bool wasInMis = false;
    bool inMis = InMissionSession();
    if (inMis && !wasInMis && g_cfg.gameFixes) {
        if (g_cfg.argNoAI && eng && Readable(eng, 0x794)) *(int*)(eng + 0x790) = 0;          // -noai (like qol_noai; field 0 = AI disabled)
        if (g_cfg.argModem > 0 && eng && Readable(eng, 0x7a4)) *(int*)(eng + 0x7a0) = g_cfg.argModem;   // -modem (like qol_modem)
        if (g_cfg.argWonUnreliable && Readable((void*)SWAT_G_WON_UNRELIABLE, 4)) *(int*)SWAT_G_WON_UNRELIABLE = 1;     // -wonunreliable (like qol_wonunreliable)
        if (g_cfg.argPtFile[0]) { char cmd[160]; _snprintf(cmd, sizeof(cmd), "ptfile %s", g_cfg.argPtFile); ConsoleExecCmd(cmd); }
        if (g_cfg.argBlMaps) ConsoleExecCmd("blmaps");
        {   // -paintball/-handsup: exec once per launch (vanilla flags are set-once at ctor;
            // per-mission exec would flip toggle-style commands on every load)
            static bool modeExecDone = false;
            if (!modeExecDone) {
                modeExecDone = true;
                if (g_cfg.argPaintball) ConsoleExecCmd("paintball");
                if (g_cfg.argHandsUp) ConsoleExecCmd("handsup");
            }
        }
    }
    wasInMis = inMis;
}

void HooksPollKeybinds();   // hooks.cpp

// Registered with the renderer by plugin.cpp (replaces the frontend's
// per-frame calls + be::SetPresentCallback registration in QolInstall).
void QolPresentFrame() {
    rig::Frame();
    static bool s_enhancedDeferred;
    if (!s_enhancedDeferred) { s_enhancedDeferred = true; EnhancedInstallDeferred(); }
    if (g_qolInstalled) OnPresent();
    QolArgsFrame();
    TracePumpNotices();   // trace hits queued by the exception handler
    TraceDrawOverlay();   // on-screen list of hit breakpoints
    FnDumpRecord();       // stack-scan sampler for qol_fn_dump (10 Hz cap)
    // Flashlight/team-yield/keybind poll run from QolBeginSceneFrame instead:
    // at the menu (no BeginScene) the entity/keymap lists are still being
    // built, and touching them from present corrupts startup intermittently.
}

// Per-3D-scene work (renderer BeginScene callback, API v5): restores the
// ddraw-era timing for these three (they ran from the frontend's
// BeginScene before the ASI split; present-time runs at the menu crash).
void QolBeginSceneFrame() {
    QolFlashlightFrame();
    QolTeamYieldFrame();
    HooksPollKeybinds();
    pad::Poll();
}

static bool FreezeCursor() { return ctx::Active(); }
static void MouseDelta(int dx, int dy) { ctx::OnMouseDelta(dx, dy); }
static bool OnMessage(HWND h, UINT m, WPARAM wp, LPARAM lp, LRESULT* r) {
    *r = 0;
    if (m == WM_KEYDOWN && wp != VK_ESCAPE) pad::OtherInput();
    if (g_cfg.overlays && ctx::OnMessage(h, m, wp, lp)) return true;
    if (g_cfg.gameplay && qc::OnMessage(h, m, wp, lp)) return true;
    return false;
}

static int KeySetting(const char* key, const char* def) {
    char buf[64]; IniStrL("Overlays.CommandMenu", key, def, buf, sizeof(buf), "Controls");
    return ParseKey(buf);
}

void QolInstall() {
    static bool done;
    if (done) return;
    done = true;
    if (!g_cfg.gameFixes) { Log("QoL overlay/features disabled ([Game] Enabled=0) - no nametags, menus, speech or yield hooks installed"); return; }
    QolConfig& q = g_qol;
    q.menuKey = KeySetting("ContextMenuKey", "RMOUSE");
    q.cycleKey = KeySetting("TeamCycleKey", "XMOUSE");
    q.elementKey = KeySetting("TeamElementKey", "NONE");
    q.redKey = KeySetting("TeamRedKey", "NONE");
    q.blueKey = KeySetting("TeamBlueKey", "NONE");
    q.openAtTeam = IniIntL("Overlays.CommandMenu", "OpenAtSelectedTeam", 1, "Controls");
    q.contextReports = IniIntL("Overlays.CommandMenu", "ContextReports", 1, "Controls");
    q.dynamicStack = IniIntL("Overlays.CommandMenu", "DynamicStack", 1, "Controls");
    q.menuSize = IniIntL("Overlays.CommandMenu", "MenuSize", 70, "Controls");
    if (q.menuSize < 40) q.menuSize = 40; if (q.menuSize > 200) q.menuSize = 200;
    q.tagsOn = IniIntL("Overlays.Nametags", "Show", 1, "Nametags");
    q.tagsMaxDist = IniIntL("Overlays.Nametags", "MaxDistance", 1500, "Nametags");
    q.tagsTextSize = IniIntL("Overlays.Nametags", "TextSize", 0, "Nametags");
    q.tagsStates = IniIntL("Overlays.Nametags", "States", 1, "Nametags");
    q.tagsNonOfficers = IniIntL("Overlays.Nametags", "NonOfficers", 0, "Nametags");
    q.qcOn = IniIntL("Gameplay.QuickRestrain", "Enabled", 1, "QuickRestrain");
    q.teamYield = IniIntL("Gameplay.TeamYield", "Enabled", 0, "TeamYield");
    q.teamYieldDoorways = IniIntL("Gameplay.TeamYield", "Doorways", 1, "TeamYield");
    q.teamYieldNative = IniIntL("Gameplay.TeamYield", "Native", 1, "TeamYield");
    q.qcReach = IniIntL("Gameplay.QuickRestrain", "Reach", 80, "QuickRestrain");
    if (!g_cfg.overlays) q.tagsOn = 0;                                  // category gates (runtime settings above stay as configured)
    if (!g_cfg.gameplay) { q.qcOn = 0; q.teamYield = 0; }
    if (g_cfg.overlays || g_cfg.gameplay) InstallHudPatch();
    if (g_cfg.gameplay) InstallSpeechMute();
    if (g_cfg.overlays) ctx::Init();
    if (g_cfg.gameplay) qc::Init();
    if (g_cfg.gameplay) InstallYieldCoverHook();
    rig::Init();
    pad::Init();
    menu::Init();
    shell::Init();
    Log("nametags: %s (max distance %d, text size %d)", q.tagsOn ? "on" : "off", q.tagsMaxDist, q.tagsTextSize);
    HookCallbacks cb;
    cb.freezeCursor = FreezeCursor;
    cb.mouseDelta = MouseDelta;
    cb.onMessage = OnMessage;
    HooksSetCallbacks(cb);
    g_qolInstalled = true;   // present callback is registered by plugin.cpp (QolPresentFrame)
}
