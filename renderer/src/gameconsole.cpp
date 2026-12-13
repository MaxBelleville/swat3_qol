// Hooks into the game's developer console for QoL debugging/toggles.
//
// The console command registry is a static table at 0x698060
// ({name, func, help} x 44 + zero terminator, tightly packed against the help
// strings behind it). The execute function (0x4218d0) reaches it through three
// immediates (0x4219d8, 0x4219e3, 0x421b93, all holding 0x698064 = &entry[0].func).
// We copy the table to the heap, append our commands, and repoint those three
// immediates - the game's own lookup/help/dispatch then treats ours as native.
// Handlers follow the game's convention: __thiscall with the console object in
// ecx and the argument string on the stack, returning nonzero on success.
// Output goes through the game's console print (0x421e50) and our log.
#include "gameconsole.h"
#include "gamefix.h"
#include "qol.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>

typedef int(__cdecl* ConPrintFn)(void* con, const char* fmt, ...);
static ConPrintFn conPrint = (ConPrintFn)0x421e50;

// ---- stock commands that must not run outside a mission -------------------
// Several handlers dereference the mission session without a null check
// (whereami reads [session+0xc0b4]); with the console now openable in menus
// they crash the game. The execute entry (0x4218d0) is hooked with a
// trampoline: mission-only names are refused while no session exists,
// everything else forwards to the original function untouched.
typedef int(__thiscall* ConExecuteFn)(void*, const char*);
static void* g_trampoline; // executable copy of the execute prologue + jmp back
static bool WriteMem(uintptr_t at, const void* bytes, size_t n);

static bool InMission() {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4dc)) return false;
    return *(uint8_t**)(eng + 0x4d4) || *(uint8_t**)(eng + 0x4d8);
}

// Audited against each handler's prologue: the rest are self-guarded
// ("Simulation must be running first") or only touch globals that exist in
// menus (sound, flat/lmaps, handsup, texstats, ai, dialog, spawn, btn,
// prompt, popprompts, blmaps, stop) and run fine there.
static const char* kMissionOnly[] = {
    "whereami", "ent", "entity", "listents", "paintball", "promptctrl",
    "ptfile", "pan", "testtrace", "screenshot", "texstats", "whichsound",
};

static int __fastcall ConExecuteHook(void* self, void*, const char* line) {
    const char* p = line;
    while (p && (*p == ' ' || *p == '\t' || *p == '>')) p++;
    if (p && *p && !InMission()) {
        char tok[48];
        size_t n = 0;
        while (p[n] && p[n] != ' ' && p[n] != '\t' && p[n] != ';' && n + 1 < sizeof(tok)) {
            tok[n] = p[n];
            n++;
        }
        tok[n] = 0;
        for (auto m : kMissionOnly)
            if (!_stricmp(tok, m)) {
                conPrint(self, "qol: '%s' is only available in a mission", tok);
                Log("console: blocked mission-only command '%s' in menu", tok);
                return 1;
            }
    }
    return ((ConExecuteFn)g_trampoline)(self, line);
}

// The cheat check (0x421c40, reached from execute's not-found path) reads the
// MP session flag through [engine+0x4dc] without a null check - in menus that
// pointer is null, so any unknown command typed there crashes. Guard it: with
// no session, report "not handled" and let execute print Unknown command.
typedef int(__thiscall* CheatCheckFn)(void*, const char*);
static void* g_cheatTramp;

static int __fastcall CheatCheckHook(void* self, void*, const char* line) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4e0) || !*(uint8_t**)(eng + 0x4dc)) return 0;
    return ((CheatCheckFn)g_cheatTramp)(self, line);
}

static void InstallCheatGuard() {
    static const uint8_t orig[6] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8}; // push ebp; mov ebp,esp; and esp,-8
    if (!Readable((void*)0x421c40, 6) || memcmp((void*)0x421c40, orig, 6)) {
        Log("console: cheat-check entry not recognised - menu unknown commands unguarded");
        return;
    }
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { Log("console: trampoline allocation failed - menu unknown commands unguarded"); return; }
    memcpy(t, orig, 6);
    t[6] = 0xe9;
    *(int32_t*)(t + 7) = (int32_t)(0x421c46 - ((uintptr_t)t + 11));
    g_cheatTramp = t;
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)CheatCheckHook - (0x421c40 + 5));
    if (WriteMem(0x421c40, patch, 5)) Log("console: cheat check guarded in menus");
    else Log("console: cheat guard patch failed - menu unknown commands unguarded");
}

static void InstallExecuteGuard() {
    static const uint8_t orig[5] = {0xb8, 0x18, 0x14, 0x00, 0x00}; // mov eax,0x1418
    if (!Readable((void*)0x4218d0, 5) || memcmp((void*)0x4218d0, orig, 5)) {
        Log("console: execute entry not recognised - mission commands unguarded");
        return;
    }
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { Log("console: trampoline allocation failed - mission commands unguarded"); return; }
    memcpy(t, orig, 5);
    t[5] = 0xe9;
    *(int32_t*)(t + 6) = (int32_t)(0x4218d5 - ((uintptr_t)t + 10));
    g_trampoline = t;
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)ConExecuteHook - (0x4218d0 + 5));
    if (WriteMem(0x4218d0, patch, 5)) Log("console: mission-only commands guarded in menus");
    else Log("console: execute guard patch failed - mission commands unguarded");
}

static void Say(void* con, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    conPrint(con, "%s", buf);
    Log("%s", buf);
}

// Parses an optional on/off argument. Empty flips. Returns -1 (and prints
// usage) for anything else.
static int ToggleArg(void* con, const char* args, int cur, const char* cmd) {
    while (args && (*args == ' ' || *args == '\t')) args++;
    if (!args || !*args) return !cur;
    if (!_stricmp(args, "on") || !_stricmp(args, "1") || !_stricmp(args, "true")) return 1;
    if (!_stricmp(args, "off") || !_stricmp(args, "0") || !_stricmp(args, "false")) return 0;
    Say(con, "%s: use on/off, or no argument to toggle (currently %s)", cmd, cur ? "on" : "off");
    return -1;
}

static int __fastcall CmdConfig(void* self, void*, const char*) {
    Say(self, "qol toggles [on|off] or bare to flip:");
    Say(self, "  qol_nametags       %s", g_qol.tagsOn ? "on" : "off");
    Say(self, "  qol_quickrestrain  %s", g_qol.qcOn ? "on" : "off");
    Say(self, "  qol_reports        %s", g_qol.contextReports ? "on" : "off");
    Say(self, "  qol_dynamicstack   %s", g_qol.dynamicStack ? "on" : "off");
    Say(self, "  qol_openatteam     %s", g_qol.openAtTeam ? "on" : "off");
    Say(self, "  qol_smoothui       %s", g_cfg.smoothUI ? "on" : "off");
    Say(self, "  qol_ao             %s", g_cfg.ambientOcclusion ? "on" : "off");
    Say(self, "  qol_flashlight     %s", g_cfg.flashlightFix ? "on" : "off");
    Say(self, "  qol_flview         %d (0 normal, 1 sharp only, 2 subtracted only, 3 difference, 4 scale only, 5 game diffuse only, 6 game specular only, 7 lightmap texture only)", g_cfg.flashlightView);
    Say(self, "  qol_movie          %s", g_cfg.movieFix ? "on" : "off");
    Say(self, "  qol_drawdist <n>   %d", g_cfg.drawDistance);
    Say(self, "  qol_texture <n>    %d", g_cfg.maxTexture);
    Say(self, "  qol_pos            player position");
    Say(self, "  qol_dump           list mission characters");
    Say(self, "  qol_lightdump      dump player light state (diagnostic)");
    Say(self, "  qol_flashscan      find light objects in player object (diagnostic)");
    Say(self, "  qol_flashsnap      diff player object across flashlight toggle (diagnostic)");
    uint8_t* eng = QolEngine();
    Say(self, "  qol_noai           %s", eng && Readable(eng, 0x794) && *(int*)(eng + 0x790) ? "on" : "off");
    Say(self, "  qol_modem <n>      %d", eng && Readable(eng, 0x7a4) ? *(int*)(eng + 0x7a0) : -1);
    Say(self, "  qol_wonunreliable  %s", *(uint32_t*)0x6c9260 ? "on" : "off");
    Say(self, "  qol_nop2p          %s", *(uint32_t*)0x6c0dd8 ? "on" : "off");
    return 1;
}

#define TOGGLE_CMD(fname, field, label) \
    static int __fastcall fname(void* self, void*, const char* args) { \
        int v = ToggleArg(self, args, field, label); \
        if (v >= 0) field = v; \
        Say(self, "%s: %s", label, field ? "on" : "off"); \
        return 1; \
    }

TOGGLE_CMD(CmdNametags, g_qol.tagsOn, "qol_nametags")
TOGGLE_CMD(CmdQuickRestrain, g_qol.qcOn, "qol_quickrestrain")
TOGGLE_CMD(CmdReports, g_qol.contextReports, "qol_reports")
TOGGLE_CMD(CmdDynamicStack, g_qol.dynamicStack, "qol_dynamicstack")
TOGGLE_CMD(CmdOpenAtTeam, g_qol.openAtTeam, "qol_openatteam")
TOGGLE_CMD(CmdSmoothUi, g_cfg.smoothUI, "qol_smoothui")
TOGGLE_CMD(CmdAO, g_cfg.ambientOcclusion, "qol_ao")
TOGGLE_CMD(CmdFlashlight, g_cfg.flashlightFix, "qol_flashlight")
TOGGLE_CMD(CmdMovie, g_cfg.movieFix, "qol_movie")

#undef TOGGLE_CMD

// The last-resort command-line flags that are plain engine/global toggles
// (-noai, -modem, -wonunreliable, -nop2p), exposed at runtime.
static int __fastcall CmdNoAI(void* self, void*, const char* args) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x794)) { Say(self, "qol_noai: engine not available"); return 1; }
    int* flag = (int*)(eng + 0x790);
    int v = ToggleArg(self, args, *flag, "qol_noai");
    if (v >= 0) *flag = v;
    Say(self, "qol_noai: %s (AI movement/reaction %s)", *flag ? "on" : "off", *flag ? "disabled" : "enabled");
    return 1;
}

static int __fastcall CmdModem(void* self, void*, const char* args) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x7a4)) { Say(self, "qol_modem: engine not available"); return 1; }
    int* limit = (int*)(eng + 0x7a0);
    while (args && (*args == ' ' || *args == '\t')) args++;
    if (args && *args) {
        int n = atoi(args);
        if (n < 0) { Say(self, "usage: qol_modem <limit>=0 (currently %d)", *limit); return 1; }
        *limit = n;
    }
    Say(self, "qol_modem: decal limit %d", *limit);
    return 1;
}

#define FLAG_CMD(fname, addr, label) \
    static int __fastcall fname(void* self, void*, const char* args) { \
        int* flag = (int*)(uintptr_t)addr; \
        int v = ToggleArg(self, args, *flag, label); \
        if (v >= 0) *flag = v; \
        Say(self, "%s: %s", label, *flag ? "on" : "off"); \
        return 1; \
    }

FLAG_CMD(CmdWonUnreliable, 0x6c9260, "qol_wonunreliable")
FLAG_CMD(CmdNoP2P, 0x6c0dd8, "qol_nop2p")

#undef FLAG_CMD

static int __fastcall CmdDrawDist(void* self, void*, const char* args) {
    int n = args ? atoi(args) : 0;
    if (n < 700 || n > 6000) { Say(self, "usage: qol_drawdist <700..6000> (currently %d)", g_cfg.drawDistance); return 1; }
    g_cfg.drawDistance = n;
    GameFixApplyDrawDistance();
    Say(self, "qol_drawdist: %d", g_cfg.drawDistance);
    return 1;
}

// Debug views for the per-pixel flashlight: 0 normal fix, 1 sharp term only,
// 2 subtracted term only, 3 difference (red = sharp brighter, blue = subtracted
// brighter), 4 texture scale only, 5 game's own per-vertex diffuse only,
// 6 game's per-vertex specular only, 7 stage-1 lightmap texture only.
// Setting a view also turns the fix on.
static int __fastcall CmdFlashView(void* self, void*, const char* args) {
    static const char* names[8] = {"normal", "sharp term only", "subtracted term only", "difference red/blue", "texture scale only", "game diffuse only", "game specular only", "lightmap texture only"};
    int n = args ? atoi(args) : -1;
    if (n < 0 || n > 7) { Say(self, "usage: qol_flview <0..7> (currently %d: 0 normal, 1 sharp only, 2 subtracted only, 3 difference, 4 scale only, 5 game diffuse only, 6 game specular only, 7 lightmap texture only)", g_cfg.flashlightView); return 1; }
    g_cfg.flashlightView = n;
    if (n > 0) g_cfg.flashlightFix = 1;
    Say(self, "qol_flview: %d (%s)%s", n, names[n], n > 0 ? " - fix on too; qol_flview 0 returns to normal" : "");
    return 1;
}

static int __fastcall CmdTexture(void* self, void*, const char* args) {
    int n = args ? atoi(args) : 0;
    if (n != 256 && n != 512 && n != 1024 && n != 2048 && n != 4096) {
        Say(self, "usage: qol_texture <256|512|1024|2048|4096> (currently %d)", g_cfg.maxTexture);
        return 1;
    }
    g_cfg.maxTexture = n;
    GameFixApplyTextureLimit();
    Say(self, "qol_texture: %d", g_cfg.maxTexture);
    return 1;
}

static uint8_t* Session(uint8_t* eng, int* wrapOffOut, int* cntOffOut) {
    uint8_t* s = *(uint8_t**)(eng + 0x4d8);
    if (s) { *wrapOffOut = 0x4040; *cntOffOut = 0x8040; }
    else { s = *(uint8_t**)(eng + 0x4d4); *wrapOffOut = 0x409c; *cntOffOut = 0x809c; }
    return s;
}

static int __fastcall CmdPos(void* self, void*, const char*) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4e0)) { Say(self, "qol_pos: not in a mission"); return 1; }
    int wrapOff, cntOff;
    uint8_t* s = Session(eng, &wrapOff, &cntOff);
    if (!s || !Readable(s, cntOff + 4)) { Say(self, "qol_pos: not in a mission"); return 1; }
    uint8_t* w = *(uint8_t**)(s + wrapOff);
    uint8_t* c = w && Readable(w, 0x38) ? *(uint8_t**)(w + 0x34) : nullptr;
    if (!c || !Readable(c, 0x28)) { Say(self, "qol_pos: no player object"); return 1; }
    Say(self, "qol_pos: %.1f %.1f %.1f", *(float*)(c + 0x1c), *(float*)(c + 0x20), *(float*)(c + 0x24));
    return 1;
}

// Diagnostic for the flashlight/dynamic-light investigation: dumps the player
// character's light wrapper (char+0x5c8, per the Char light updater at
// 0x60e0a0) and the light object it points to (152 bytes, vtable 0x6659fc).
// Field map from the light setter 0x571560: +0x10 pos, +0x1c dir/target,
// +0x28 colour, +0x34 colour bytes, +0x5c range, +0x60 range^2, +0x64 1/range^2.
static void DumpLightPtr(void* self, const char* label, uint8_t* lt) {
    Say(self, "  %s: light=%p flags08=%08x flags0c=%08x id=%08x", label, (void*)lt,
        *(uint32_t*)(lt + 0x08), *(uint32_t*)(lt + 0x0c), *(uint32_t*)(lt + 0x04));
    Say(self, "    pos   %.2f %.2f %.2f", *(float*)(lt + 0x10), *(float*)(lt + 0x14), *(float*)(lt + 0x18));
    Say(self, "    dir   %.4f %.4f %.4f", *(float*)(lt + 0x1c), *(float*)(lt + 0x20), *(float*)(lt + 0x24));
    Say(self, "    color %.4f %.4f %.4f  bytes %d %d %d %d", *(float*)(lt + 0x28), *(float*)(lt + 0x2c), *(float*)(lt + 0x30),
        lt[0x34], lt[0x35], lt[0x36], lt[0x37]);
    Say(self, "    +38   %.4f %.4f %.4f %.4f", *(float*)(lt + 0x38), *(float*)(lt + 0x3c), *(float*)(lt + 0x40), *(float*)(lt + 0x44));
    Say(self, "    +48   %.4f %.4f %.4f %.4f", *(float*)(lt + 0x48), *(float*)(lt + 0x4c), *(float*)(lt + 0x50), *(float*)(lt + 0x54));
    Say(self, "    +58   %.4f range=%.2f range2=%.1f invrange2=%.6f", *(float*)(lt + 0x58),
        *(float*)(lt + 0x5c), *(float*)(lt + 0x60), *(float*)(lt + 0x64));
    Say(self, "    arrays: +68 cnt=%d ptr=%p  +80 cnt=%d ptr=%p  +7c=%d", *(int*)(lt + 0x70), *(void**)(lt + 0x6c),
        *(int*)(lt + 0x88), *(void**)(lt + 0x84), *(int*)(lt + 0x7c));
}

static void DumpLightObject(void* self, const char* label, uint8_t* wrap) {
    if (!wrap || !Readable(wrap, 0x14)) { Say(self, "  %s: no wrapper", label); return; }
    uint8_t* lt = *(uint8_t**)(wrap + 0x10);
    if (!lt || !Readable(lt, 0x98) || *(uint32_t*)lt != 0x6659fc) {
        Say(self, "  %s: wrapper=%p light=%p (not a light object)", label, (void*)wrap, (void*)lt);
        return;
    }
    DumpLightPtr(self, label, lt);
}

static bool IsLightObject(uint8_t* p) {
    return p && Readable(p, 0x98) && *(uint32_t*)p == 0x6659fc;
}

// ---- global light list -------------------------------------------------------
// The light manager (engine+0x4f8) and scene (engine+0x4f4, lights array at
// +0x4c per 0x472fd0) own every dynamic light. Collect them by scanning those
// objects (and the engine object itself) for arrays of light-object pointers.
static uint8_t* g_lightPtrs[2048];
static char g_lightLabels[2048][64];
static int g_lightCount;

static void AddLight(uint8_t* lt, const char* label) {
    if (!IsLightObject(lt) || g_lightCount >= 2048) return;
    for (int i = 0; i < g_lightCount; i++)
        if (g_lightPtrs[i] == lt) return;
    g_lightPtrs[g_lightCount] = lt;
    _snprintf(g_lightLabels[g_lightCount], 64, "%s", label);
    g_lightCount++;
}

static void ScanLightArray(uint8_t** arr, const char* baseLabel, int baseOff) {
    if (!arr || !Readable(arr, 0x400)) return;
    int bad = 0, foundAny = 0;
    for (int i = 0; i < 4096; i++) {
        if (!Readable(arr + i, 4)) break;
        uint8_t* p = arr[i];
        if (IsLightObject(p)) {
            char label[64];
            _snprintf(label, sizeof(label), "%s+%03x[%d]", baseLabel, baseOff, i);
            AddLight(p, label);
            foundAny = 1;
            bad = 0;
        } else if (++bad > 32 && foundAny) {
            break;
        }
    }
}

static void ScanPtrFields(uint8_t* base, const char* baseLabel, int size) {
    if (!base || !Readable(base, size)) return;
    if (IsLightObject(base)) AddLight(base, baseLabel);
    for (int off = 0; off + 4 <= size; off += 4) {
        uint8_t* p = *(uint8_t**)(base + off);
        if (!p || p == base || !Readable(p, 0x40)) continue;
        if (IsLightObject(p)) {
            char label[64];
            _snprintf(label, sizeof(label), "%s+%03x", baseLabel, off);
            AddLight(p, label);
            continue;
        }
        // pointer to an array of lights?
        bool any = false;
        for (int i = 0; i < 4 && !any; i++) any = IsLightObject(((uint8_t**)p)[i]);
        if (any) ScanLightArray((uint8_t**)p, baseLabel, off);
    }
}

static int CollectLights() {
    g_lightCount = 0;
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x900)) return 0;
    uint8_t* scene = *(uint8_t**)(eng + 0x4f4);
    uint8_t* manager = *(uint8_t**)(eng + 0x4f8);
    if (scene && Readable(scene, 0x200)) {
        uint8_t** arr = *(uint8_t***)(scene + 0x4c);
        if (arr) ScanLightArray(arr, "scene+4c", 0);
        ScanPtrFields(scene, "scene", 0x200);
    }
    if (manager && Readable(manager, 0x200)) ScanPtrFields(manager, "manager", 0x200);
    ScanPtrFields(eng, "eng", 0x900);
    return g_lightCount;
}

static int __fastcall CmdLightDump(void* self, void*, const char*) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x4e0)) { Say(self, "qol_lightdump: not in a mission"); return 1; }
    int wrapOff, cntOff;
    uint8_t* s = Session(eng, &wrapOff, &cntOff);
    if (!s || !Readable(s, cntOff + 4)) { Say(self, "qol_lightdump: not in a mission"); return 1; }
    uint8_t* w = *(uint8_t**)(s + wrapOff);
    uint8_t* c = w && Readable(w, 0x38) ? *(uint8_t**)(w + 0x34) : nullptr;
    if (!c || !Readable(c, 0x660)) { Say(self, "qol_lightdump: no player object"); return 1; }
    Say(self, "qol_lightdump: char=%p pos %.1f %.1f %.1f active(+278)=%d flag(+644)=%d",
        (void*)c, *(float*)(c + 0x1c), *(float*)(c + 0x20), *(float*)(c + 0x24), c[0x278], c[0x644]);
    Say(self, "  char colour vec(+5ec) %.4f %.4f %.4f  range(+614) %.2f", *(float*)(c + 0x5ec), *(float*)(c + 0x5f0), *(float*)(c + 0x5f4), *(float*)(c + 0x614));
    DumpLightObject(self, "char+5c8 (chemlite?)", c + 0x5c8);
    DumpLightObject(self, "char+3f4 (LitActor)", c + 0x3f4);
    DumpLightObject(self, "char+5b4 (LitActor@+1c0)", c + 0x5b4);
    // Flashlight updater (0x612250): wrapper array pointer at +0x58c (20-byte
    // wrappers), colour vec at +0x4dc, range scale at +0x4c4, state byte +0x6a0.
    Say(self, "  flashlight fields: state(+6a0)=%d scale(+4c4)=%.4f colour(+4dc) %.3f %.3f %.3f aimvec(+388) %.3f %.3f %.3f",
        c[0x6a0], *(float*)(c + 0x4c4), *(float*)(c + 0x4dc), *(float*)(c + 0x4e0), *(float*)(c + 0x4e4),
        *(float*)(c + 0x388), *(float*)(c + 0x38c), *(float*)(c + 0x390));
    uint8_t* arr = *(uint8_t**)(c + 0x58c);
    Say(self, "  wrapper array(+58c) = %p", (void*)arr);
    if (arr && Readable(arr, 0x14 * 4)) {
        DumpLightObject(self, "arr[0]", arr);
        DumpLightObject(self, "arr[1]", arr + 0x14);
    }
    return 1;
}

// Generic flashlight hunt over ALL characters (the viewpoint player is the
// nearest to the camera; wrappers[0] is not necessarily the player): scan each
// char object for anything pointing at a light object, directly or through a
// wrapper's +0x10 slot, whatever offset it lives at.
static int __fastcall CmdFlashScan(void* self, void*, const char*) {
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    if (!cs) { Say(self, "qol_flashscan: not in a mission"); return 1; }
    Say(self, "qol_flashscan: %d characters - scanning for light objects...", cs->size());
    int found = 0;
    for (auto& v : *cs) {
        uint8_t* c = v.c;
        if (!c || !Readable(c, 0x800)) continue;
        Say(self, "  char %s kind=%d dist=%.0f pos %.1f %.1f %.1f", v.name[0] ? v.name : "(unnamed)", v.kind, v.dist,
            *(float*)(c + 0x1c), *(float*)(c + 0x20), *(float*)(c + 0x24));
        for (int off = 0; off < 0x800; off += 4) {
            uint8_t* p = *(uint8_t**)(c + off);
            char label[80];
            if (IsLightObject(p)) {
                _snprintf(label, sizeof(label), "%s+%03x direct", v.name[0] ? v.name : "char", off);
                Say(self, "    %s -> light %p", label, (void*)p);
                found++;
            } else if (p && Readable(p, 0x14) && IsLightObject(*(uint8_t**)(p + 0x10))) {
                _snprintf(label, sizeof(label), "%s+%03x wrapper", v.name[0] ? v.name : "char", off);
                DumpLightObject(self, label, p);
                found++;
            }
        }
        for (int i = 0; i < 4; i++) {
            char label[80];
            _snprintf(label, sizeof(label), "%s+58c[%d]", v.name[0] ? v.name : "char", i);
            uint8_t* wrap = c + 0x58c + i * 0x14;
            uint8_t* lt = Readable(wrap, 0x14) ? *(uint8_t**)(wrap + 0x10) : nullptr;
            if (lt && lt != (uint8_t*)0xfff) Say(self, "    %s wrapper=%p light=%p", label, (void*)wrap, (void*)lt);
        }
    }
    Say(self, "qol_flashscan: %d light reference(s) found across all characters", found);
    {
        uint8_t* eng = QolEngine();
        uint8_t* scene = eng && Readable(eng, 0x900) ? *(uint8_t**)(eng + 0x4f4) : nullptr;
        if (scene && Readable(scene, 0x60))
            Say(self, "  scene fields: +40=%d +44=%d +48=%d +4c=%p +50=%d +54=%d +58=%d", *(int*)(scene + 0x40),
                *(int*)(scene + 0x44), *(int*)(scene + 0x48), *(void**)(scene + 0x4c), *(int*)(scene + 0x50),
                *(int*)(scene + 0x54), *(int*)(scene + 0x58));
        uint8_t* manager = eng && Readable(eng, 0x900) ? *(uint8_t**)(eng + 0x4f8) : nullptr;
        if (manager && Readable(manager, 0x40))
            Say(self, "  manager %p fields: +00=%08x +04=%08x +08=%08x +0c=%08x +10=%08x +14=%08x +18=%08x +1c=%08x",
                (void*)manager, *(uint32_t*)(manager), *(uint32_t*)(manager + 4), *(uint32_t*)(manager + 8),
                *(uint32_t*)(manager + 0xc), *(uint32_t*)(manager + 0x10), *(uint32_t*)(manager + 0x14),
                *(uint32_t*)(manager + 0x18), *(uint32_t*)(manager + 0x1c));
    }
    int n = CollectLights();
    Say(self, "qol_flashscan: %d light object(s) in the global light list:", n);
    // compact one-line summary each; full dump only for lights near the player
    float px = 0, py = 0, pz = 0;
    float bestD = 1e30f;
    for (auto& v : *cs)
        if (v.dist < bestD) { bestD = v.dist; px = *(float*)(v.c + 0x1c); py = *(float*)(v.c + 0x20); pz = *(float*)(v.c + 0x24); }
    for (int i = 0; i < n; i++) {
        uint8_t* lt = g_lightPtrs[i];
        float lx = *(float*)(lt + 0x10), ly = *(float*)(lt + 0x14), lz = *(float*)(lt + 0x18);
        float dx = lx - px, dy = ly - py, dz = lz - pz;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        Say(self, "  [%d] %s pos %.1f %.1f %.1f dir %.3f %.3f %.3f col %.3f %.3f %.3f rng %.0f sty %x flg %x dPlayer %.0f",
            i, g_lightLabels[i], lx, ly, lz, *(float*)(lt + 0x1c), *(float*)(lt + 0x20), *(float*)(lt + 0x24),
            *(float*)(lt + 0x28), *(float*)(lt + 0x2c), *(float*)(lt + 0x30), *(float*)(lt + 0x5c),
            *(uint32_t*)(lt + 0x08), *(uint32_t*)(lt + 0x0c), d);
        if (d < 1500) DumpLightPtr(self, g_lightLabels[i], lt);
    }
    return 1;
}

// Snapshot/diff of the first 0x800 bytes of EVERY character object: run once,
// toggle the flashlight with the console closed, run again - whichever
// character changed (the viewpoint player) and which fields, are printed.
struct FlashSnapChar {
    uint8_t* c;
    char name[33];
    uint8_t buf[0x800];
};
static FlashSnapChar g_flashSnaps[128];
static int g_flashSnapCount;

struct FlashSnapLight {
    uint8_t* lt;
    char label[64];
    uint8_t buf[0x98];
};
static FlashSnapLight g_lightSnaps[1024];
static int g_lightSnapCount;
static bool g_lightSnapHave;

static int __fastcall CmdFlashSnap(void* self, void*, const char*) {
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    if (!cs) { Say(self, "qol_flashsnap: not in a mission"); return 1; }
    if (!g_flashSnapCount) {
        g_flashSnapCount = 0;
        for (auto& v : *cs) {
            if (g_flashSnapCount >= 128 || !v.c || !Readable(v.c, 0x800)) continue;
            FlashSnapChar& sc = g_flashSnaps[g_flashSnapCount++];
            sc.c = v.c;
            memcpy(sc.name, v.name, sizeof(sc.name));
            memcpy(sc.buf, v.c, sizeof(sc.buf));
            Say(self, "  snap: %s kind=%d dist=%.0f", v.name[0] ? v.name : "(unnamed)", v.kind, v.dist);
        }
        CollectLights();
        g_lightSnapCount = 0;
        for (int i = 0; i < g_lightCount && g_lightSnapCount < 1024; i++) {
            FlashSnapLight& sl = g_lightSnaps[g_lightSnapCount++];
            sl.lt = g_lightPtrs[i];
            _snprintf(sl.label, sizeof(sl.label), "%s", g_lightLabels[i]);
            memcpy(sl.buf, sl.lt, sizeof(sl.buf));
        }
        g_lightSnapHave = true;
        Say(self, "  (plus %d global light objects)", g_lightSnapCount);
        Say(self, "qol_flashsnap: snapshot of %d characters taken (player = smallest dist)", g_flashSnapCount);
        Say(self, "  now close the console, press F (flashlight), reopen and run qol_flashsnap again");
        return 1;
    }
    int totalShown = 0;
    for (auto& v : *cs) {
        FlashSnapChar* sc = nullptr;
        for (int i = 0; i < g_flashSnapCount; i++)
            if (g_flashSnaps[i].c == v.c) { sc = &g_flashSnaps[i]; break; }
        if (!sc || !Readable(v.c, 0x800)) continue;
        int shown = 0;
        for (int off = 0; off < 0x800; off += 4) {
            uint32_t now = *(uint32_t*)(v.c + off), was = *(uint32_t*)(sc->buf + off);
            if (now != was) {
                float fn, fw;
                memcpy(&fn, &now, 4); memcpy(&fw, &was, 4);
                if (!shown) Say(self, "  char %s (kind=%d dist=%.0f):", sc->name[0] ? sc->name : "(unnamed)", v.kind, v.dist);
                Say(self, "    +0x%03x: %08x (%g) -> %08x (%g)", off, was, fw, now, fn);
                if (++shown >= 32) { Say(self, "    ... (more suppressed)"); break; }
            }
        }
        totalShown += shown;
        memcpy(sc->buf, v.c, sizeof(sc->buf));
    }
    Say(self, "qol_flashsnap: %d changed dword(s) across all characters since snapshot", totalShown);
    int lightShown = 0;
    if (g_lightSnapHave) {
        CollectLights();
        if (g_lightCount != g_lightSnapCount)
            Say(self, "  global lights: %d now vs %d at snapshot", g_lightCount, g_lightSnapCount);
        for (int i = 0; i < g_lightCount; i++) {
            uint8_t* lt = g_lightPtrs[i];
            FlashSnapLight* sl = nullptr;
            for (int j = 0; j < g_lightSnapCount; j++)
                if (g_lightSnaps[j].lt == lt) { sl = &g_lightSnaps[j]; break; }
            if (!sl) {
                Say(self, "  NEW light %p (%s) appeared since snapshot:", (void*)lt, g_lightLabels[i]);
                DumpLightPtr(self, g_lightLabels[i], lt);
                lightShown++;
                continue;
            }
            int shown = 0;
            for (int off = 0; off < 0x98; off += 4) {
                uint32_t now = *(uint32_t*)(lt + off), was = *(uint32_t*)(sl->buf + off);
                if (now != was) {
                    float fn, fw;
                    memcpy(&fn, &now, 4); memcpy(&fw, &was, 4);
                    if (!shown) Say(self, "  light %p (%s):", (void*)lt, sl->label);
                    Say(self, "    +0x%02x: %08x (%g) -> %08x (%g)", off, was, fw, now, fn);
                    shown++;
                }
            }
            lightShown += shown;
        }
        Say(self, "qol_flashsnap: %d changed light field(s) since snapshot", lightShown);
        g_lightSnapCount = 0;
        for (int i = 0; i < g_lightCount && g_lightSnapCount < 1024; i++) {
            FlashSnapLight& sl = g_lightSnaps[g_lightSnapCount++];
            sl.lt = g_lightPtrs[i];
            _snprintf(sl.label, sizeof(sl.label), "%s", g_lightLabels[i]);
            memcpy(sl.buf, sl.lt, sizeof(sl.buf));
        }
    }
    if (!totalShown && !lightShown)
        Say(self, "  nothing changed anywhere: F did not toggle any light this time");
    return 1;
}

// Heap-wide hunt for dynamic light objects (those not in the static scene
// list): scan committed memory for the light vtable, validate the record,
// skip anything CollectLights already found. The player's flashlight light
// (owned via the weapon/manager side) shows up here with a position tracking
// the player/gun.
static bool PlausibleLight(uint8_t* lt) {
    if (!lt || !Readable(lt, 0x98) || *(uint32_t*)lt != 0x6659fc) return false;
    uint32_t style = *(uint32_t*)(lt + 0x08);
    if (style > 2) return false;
    if (*(uint32_t*)(lt + 0x0c) > 0xffff) return false;
    float range = *(float*)(lt + 0x5c);
    if (!(range > 0 && range <= 200000)) return false;
    for (int i = 0; i < 3; i++) {
        float p = *(float*)(lt + 0x10 + i * 4);
        float c = *(float*)(lt + 0x28 + i * 4);
        if (!(p > -200000 && p < 200000) || !(c >= -0.1f && c <= 2.0f)) return false;
    }
    float inv = *(float*)(lt + 0x64);
    float expect = 1.0f / (range * range);
    if (style != 2 && expect > 0 && (inv < expect * 0.5f || inv > expect * 2.0f)) return false;
    return true;
}

// Scan committed heap pages for a dword value; returns hit addresses.
static uint8_t* g_heapHits[16384];
static int ScanHeapDword(uint32_t val) {
    int n = 0;
    MEMORY_BASIC_INFORMATION mbi;
    uint8_t* addr = (uint8_t*)0x10000;
    uint8_t* end = (uint8_t*)0x7fff0000;
    while (addr < end) {
        if (!VirtualQuery(addr, &mbi, sizeof(mbi))) break;
        uint8_t* base = (uint8_t*)mbi.BaseAddress;
        size_t size = mbi.RegionSize;
        uint8_t* next = base + size;
        bool usable = mbi.State == MEM_COMMIT && !(mbi.Protect & PAGE_GUARD) &&
                      (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
        if (usable) {
            for (size_t pageOff = 0; pageOff + 0x1000 <= size; pageOff += 0x1000) {
                uint8_t* page = base + pageOff;
                if (IsBadReadPtr(page, 0x1000)) continue;
                for (int i = 0; i < 0x1000; i += 4) {
                    if (*(uint32_t*)(page + i) == val && n < 16384) g_heapHits[n++] = page + i;
                }
            }
        }
        if (next <= addr) break;
        addr = next;
    }
    return n;
}

static int __fastcall CmdLightHeap(void* self, void*, const char*) {
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    float px = 0, py = 0, pz = 0;
    float bestD = 1e30f;
    if (cs)
        for (auto& v : *cs)
            if (v.dist < bestD) { bestD = v.dist; px = *(float*)(v.c + 0x1c); py = *(float*)(v.c + 0x20); pz = *(float*)(v.c + 0x24); }
    int known = CollectLights();
    Say(self, "qol_lightheap: %d scene lights known; player pos %.1f %.1f %.1f - scanning heap...", known, px, py, pz);
    static uint8_t* dyn[512];
    int dynCount = 0;
    int hits = ScanHeapDword(0x6659fc);
    for (int h = 0; h < hits; h++) {
        uint8_t* lt = g_heapHits[h];
        if (!PlausibleLight(lt)) continue;
        bool isKnown = false;
        for (int k = 0; k < g_lightCount; k++)
            if (g_lightPtrs[k] == lt) { isKnown = true; break; }
        if (isKnown) continue;
        bool dup = false;
        for (int k = 0; k < dynCount; k++)
            if (dyn[k] == lt) { dup = true; break; }
        if (!dup && dynCount < 512) dyn[dynCount++] = lt;
    }
    Say(self, "qol_lightheap: %d dynamic (non-scene) light object(s) found:", dynCount);
    for (int i = 0; i < dynCount; i++) {
        uint8_t* lt = dyn[i];
        float lx = *(float*)(lt + 0x10), ly = *(float*)(lt + 0x14), lz = *(float*)(lt + 0x18);
        float dx = lx - px, dy = ly - py, dz = lz - pz;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        Say(self, "  dyn[%d] %p pos %.1f %.1f %.1f dir %.3f %.3f %.3f col %.3f %.3f %.3f rng %.1f sty %x flg %x dPlayer %.0f id %x owner %x",
            i, (void*)lt, lx, ly, lz, *(float*)(lt + 0x1c), *(float*)(lt + 0x20), *(float*)(lt + 0x24),
            *(float*)(lt + 0x28), *(float*)(lt + 0x2c), *(float*)(lt + 0x30), *(float*)(lt + 0x5c),
            *(uint32_t*)(lt + 0x08), *(uint32_t*)(lt + 0x0c), d, *(uint32_t*)(lt + 0x04), *(uint32_t*)(lt + 0x04));
        if (d < 1500) DumpLightPtr(self, "dyn", lt);
    }
    return 1;
}

// Trace the flashlight light back to its owner (the weapon object): heap-scan
// for the white dynamic light near the player, then for its wrapper (+0x10),
// then for the wrapper array pointer, then for the owner's slot in the player
// Char. Run with the flashlight ON.
static int __fastcall CmdFlashOwner(void* self, void*, const char*) {
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    if (!cs) { Say(self, "qol_flashowner: not in a mission"); return 1; }
    uint8_t* pc = nullptr;
    float px = 0, py = 0, pz = 0, bestD = 1e30f;
    for (auto& v : *cs)
        if (v.dist < bestD) { bestD = v.dist; pc = v.c; px = *(float*)(v.c + 0x1c); py = *(float*)(v.c + 0x20); pz = *(float*)(v.c + 0x24); }
    if (!pc) { Say(self, "qol_flashowner: no characters"); return 1; }
    Say(self, "qol_flashowner: player char=%p pos %.1f %.1f %.1f (flashlight must be ON)", (void*)pc, px, py, pz);
    // Embedded flashlight subobject at char+0x8f8 (caller asm at 0x5ea348):
    // +0x5c enable flag byte, +0x78 light wrapper array pointer (2 x 0x14,
    // per the setter asm at 0x6244f6), wrapper+0x10 = light object.
    // (+0x84 is a model wrapper array, not lights.)
    if (Readable(pc + 0x954, 4)) {
        uint8_t* sub = pc + 0x8f8;
        uint8_t* arr = *(uint8_t**)(sub + 0x78);
        Say(self, "  subobject char+8f8: vt=%08x flag(+5c)=%d lightArray(+78)=%p", *(uint32_t*)sub, sub[0x5c], (void*)arr);
        if (arr && Readable(arr, 0x14 * 2)) {
            DumpLightObject(self, "subobj arr[0]", arr);
            DumpLightObject(self, "subobj arr[1]", arr + 0x14);
        }
        Say(self, "  subobject ptrs +70..+b8:");
        for (int o = 0x70; o <= 0xb8; o += 4)
            Say(self, "    sub+%03x = %p", o, *(void**)(sub + o));
        DumpLightObject(self, "sub inline wrapper(+8c)", sub + 0x8c);
        // session wrapper for this char may hold the weapon/array pointer
        {
            uint8_t* eng = QolEngine();
            int wrapOff2, cntOff2;
            uint8_t* sess = Session(eng, &wrapOff2, &cntOff2);
            if (sess && Readable(sess, cntOff2 + 4)) {
                int n = *(int*)(sess + cntOff2);
                uint8_t** wr = (uint8_t**)(sess + wrapOff2);
                for (int i = 0; i < n && i < 0x1000; i++) {
                    uint8_t* w2 = wr[i];
                    if (!w2 || !Readable(w2, 0x38) || *(uint8_t**)(w2 + 0x34) != pc) continue;
                    Say(self, "  session wrapper %p for player char:", (void*)w2);
                    for (int off = 0; off + 4 <= 0x200; off += 4) {
                        if (!Readable(w2 + off, 4)) break;
                        Say(self, "    wrap+%03x = %p", off, *(void**)(w2 + off));
                    }
                    break;
                }
            }
        }
    }
    CollectLights();
    int hits = ScanHeapDword(0x6659fc);
    uint8_t* lt = nullptr;
    float ltD = 1e30f;
    for (int h = 0; h < hits; h++) {
        uint8_t* cand = g_heapHits[h];
        if (!PlausibleLight(cand)) continue;
        bool known = false;
        for (int k = 0; k < g_lightCount; k++)
            if (g_lightPtrs[k] == cand) { known = true; break; }
        if (known) continue;
        if (*(float*)(cand + 0x28) < 0.9f || *(float*)(cand + 0x2c) < 0.9f || *(float*)(cand + 0x30) < 0.9f) continue;
        if (!(*(uint32_t*)(cand + 0x0c) & 1)) continue;
        float dx = *(float*)(cand + 0x10) - px, dy = *(float*)(cand + 0x14) - py, dz = *(float*)(cand + 0x18) - pz;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < ltD) { ltD = d; lt = cand; }
    }
    if (!lt) { Say(self, "qol_flashowner: no white dynamic light found - is the flashlight on?"); return 1; }
    Say(self, "  flashlight light=%p dPlayer=%.0f", (void*)lt, ltD);
    DumpLightPtr(self, "flashlight", lt);
    // wrappers pointing at it (wrapper+0x10 == lt)
    static uint8_t* wraps[64];
    int wrapCount = 0;
    hits = ScanHeapDword((uint32_t)(uintptr_t)lt);
    for (int h = 0; h < hits && wrapCount < 64; h++) {
        uint8_t* field = g_heapHits[h];
        uint8_t* wrap = field - 0x10;
        if (!Readable(wrap, 0x14)) continue;
        uint32_t vt = *(uint32_t*)wrap;
        if (vt < 0x400000 || vt >= 0x750000) continue;
        wraps[wrapCount++] = wrap;
        Say(self, "  wrapper candidate %p (vtable %08x) at field %p", (void*)wrap, vt, (void*)field);
    }
    auto saneOwner = [](uint8_t* o) {
        if (!o || !Readable(o, 0x6a4)) return false;
        uint32_t vt = *(uint32_t*)o;
        if (vt < 0x600000 || vt >= 0x700000) return false;
        float sc = *(float*)(o + 0x4c4);
        if (!(sc > 0.001f && sc < 100.0f)) return false;
        for (int i = 0; i < 3; i++) {
            float c = *(float*)(o + 0x4dc + i * 4);
            float a = *(float*)(o + 0x388 + i * 4);
            if (!(c >= 0 && c <= 2.0f) || !(a > -200000 && a < 200000)) return false;
        }
        return true;
    };
    auto dumpOwner = [&](uint8_t* owner, int idx, const char* how) {
        Say(self, "  OWNER %p (%s idx=%d) vtable=%08x", (void*)owner, how, idx, *(uint32_t*)owner);
        Say(self, "    +388 aimvec %.3f %.3f %.3f  +4c4 scale %.6f  +4dc colour %.3f %.3f %.3f  +584w=%d +6a0=%d",
            *(float*)(owner + 0x388), *(float*)(owner + 0x38c), *(float*)(owner + 0x390), *(float*)(owner + 0x4c4),
            *(float*)(owner + 0x4dc), *(float*)(owner + 0x4e0), *(float*)(owner + 0x4e4),
            *(uint16_t*)(owner + 0x584), owner[0x6a0]);
    };
    // how far can we read into the player char object?
    int charSize = 0x1000;
    {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery(pc, &mbi, sizeof(mbi)) && mbi.State == MEM_COMMIT)
            charSize = (int)((uint8_t*)mbi.BaseAddress + mbi.RegionSize - pc);
        if (charSize > 0x4000) charSize = 0x4000;
        if (charSize < 0x800) charSize = 0x800;
    }
    Say(self, "  player char readable size ~0x%x", charSize);
    for (int wi = 0; wi < wrapCount; wi++) {
        for (int idx = 0; idx < 8; idx++) {
            uint8_t* arrBase = wraps[wi] - idx * 0x14;
            if (idx == 0 && Readable(arrBase, 0x14 * 4)) {
                for (int s = 0; s < 4; s++)
                    Say(self, "    sibling wrapper[%d] %p vt=%08x val10=%p", s, (void*)(arrBase + s * 0x14),
                        *(uint32_t*)(arrBase + s * 0x14), *(void**)(arrBase + s * 0x14 + 0x10));
            }
            if (idx == 0) {
                for (int off = 0; off + 4 <= charSize; off += 4) {
                    if (!Readable(pc + off, 4)) break;
                    if (*(uint8_t**)(pc + off) == arrBase)
                        Say(self, "  player char +%03x -> heap light array %p", off, (void*)arrBase);
                }
            }
            // Weapon owner: *(owner+0x78) == light array, *(owner+0x48) == pc
            // (per FUN_00623fe0/FUN_00624170 asm: mov edx,[edi+0x78]).
            int h2 = ScanHeapDword((uint32_t)(uintptr_t)arrBase);
            for (int h = 0; h < h2; h++) {
                uint8_t* owner = g_heapHits[h] - 0x78;
                if (!Readable(owner, 0xa0)) continue;
                if (*(uint8_t**)(owner + 0x78) != arrBase) continue;
                uint8_t* oc = *(uint8_t**)(owner + 0x48);
                float ox = 0, oy = 0, oz = 0;
                bool ocPos = oc && Readable(oc, 0x28);
                if (ocPos) { ox = *(float*)(oc + 0x1c); oy = *(float*)(oc + 0x20); oz = *(float*)(oc + 0x24); }
                Say(self, "  ownercand %p vt=%08x flag=%d idx1c=%d +48=%p ocPos=%.1f %.1f %.1f", (void*)owner,
                    *(uint32_t*)owner, owner[0x5c], owner[0x1c], (void*)oc, ox, oy, oz);
                bool posMatch = ocPos && fabsf(ox - px) < 1.0f && fabsf(oy - py) < 1.0f && fabsf(oz - pz) < 1.0f;
                if (!posMatch) continue;
                Say(self, "  WEAPON owner %p vt=%08x flag(+5c)=%d idxByte(+1c)=%d table(+4)=%p", (void*)owner,
                    *(uint32_t*)owner, owner[0x5c], owner[0x1c], *(void**)(owner + 4));
                if (oc && owner == oc + 0x8f8)
                    Say(self, "    CONFIRMED: weapon == ownerChar+0x8f8 (embedded subobject)");
                if (oc && Readable(pc + 0xfa4, 4) && *(uint8_t**)(pc + 0xfa0) == oc)
                    Say(self, "    CONFIRMED: sessionChar+0xfa0 == ownerChar");
                for (int off = 0; off + 4 <= charSize; off += 4) {
                    if (*(uint8_t**)(pc + off) == owner)
                        Say(self, "    session char +%03x -> weapon", off);
                    if (oc && Readable(oc + off, 4) && *(uint8_t**)(oc + off) == owner)
                        Say(self, "    owner-char +%03x -> weapon", off);
                }
                if (oc && oc != pc) {
                    Say(self, "    owner-char %p vt=%08x (vs session char %p vt=%08x)", (void*)oc, *(uint32_t*)oc,
                        (void*)pc, *(uint32_t*)pc);
                    for (int off = 0; off + 4 <= charSize; off += 4) {
                        if (!Readable(oc + off, 4)) break;
                        if (*(uint8_t**)(oc + off) == pc)
                            Say(self, "    owner-char +%03x -> session char", off);
                        if (*(uint8_t**)(pc + off) == oc)
                            Say(self, "    session char +%03x -> owner-char", off);
                    }
                }
            }
        }
    }
    return 1;
}

static int __fastcall CmdDump(void* self, void*, const char*) {
    tags::Projection proj;
    const Vec<tags::CharView>* cs = tags::Chars(&proj);
    if (!cs) { Say(self, "qol_dump: not in a mission"); return 1; }
    Say(self, "qol_dump: %d characters", cs->size());
    int shown = 0;
    for (auto& v : *cs) {
        if (shown++ >= 32) { Say(self, "  ..."); break; }
        Say(self, "  %-24s kind=%d role=%d state=%d dist=%.0f", v.name[0] ? v.name : "(unnamed)", v.kind, v.role, v.state, v.dist);
    }
    return 1;
}

struct CmdEntry {
    const char* name;
    void* func;
    const char* help;
};

static CmdEntry* g_table;
static int g_tableCount;

// The game's own help/? handlers are stubs (return 1, print nothing); ours
// walks the (relocated) registry and lists every command with its help text.
static int __fastcall CmdHelp(void* self, void*, const char*) {
    Say(self, "console commands (%d):", g_tableCount);
    for (int i = 0; i < g_tableCount; i++)
        Say(self, "  %-16s %s", g_table[i].name ? g_table[i].name : "(null)", g_table[i].help ? g_table[i].help : "");
    return 1;
}

static CmdEntry kOurs[] = {
    {"qol_config", (void*)CmdConfig, "show QoL toggle states"},
    {"qol_nametags", (void*)CmdNametags, "toggle nametags (on|off)"},
    {"qol_quickrestrain", (void*)CmdQuickRestrain, "toggle quick restrain (on|off)"},
    {"qol_reports", (void*)CmdReports, "toggle context reports in the command menu (on|off)"},
    {"qol_dynamicstack", (void*)CmdDynamicStack, "toggle dynamic Stack Up in stealth (on|off)"},
    {"qol_openatteam", (void*)CmdOpenAtTeam, "toggle menu opening at the selected team (on|off)"},
    {"qol_smoothui", (void*)CmdSmoothUi, "toggle smooth menu/HUD scaling (on|off)"},
    {"qol_ao", (void*)CmdAO, "toggle ambient occlusion (on|off)"},
    {"qol_flashlight", (void*)CmdFlashlight, "toggle per-pixel flashlight fix (on|off)"},
    {"qol_flview", (void*)CmdFlashView, "flashlight debug view 0..7 (1 sharp only, 2 subtracted only, 3 difference, 4 scale, 5 diffuse, 6 specular, 7 lightmap)"},
    {"qol_movie", (void*)CmdMovie, "toggle transcoded movie redirection (on|off)"},
    {"qol_drawdist", (void*)CmdDrawDist, "set draw distance, e.g. qol_drawdist 2000 (700..6000)"},
    {"qol_texture", (void*)CmdTexture, "set texture size limit (256|512|1024|2048|4096)"},
    {"qol_pos", (void*)CmdPos, "print player position"},
    {"qol_dump", (void*)CmdDump, "list mission characters (name, kind, role, state, distance)"},
    {"qol_lightdump", (void*)CmdLightDump, "dump player flashlight/dynamic light state (diagnostic)"},
    {"qol_flashscan", (void*)CmdFlashScan, "scan player object for light objects (diagnostic)"},
    {"qol_flashsnap", (void*)CmdFlashSnap, "snapshot/diff player object across a flashlight toggle (diagnostic)"},
    {"qol_lightheap", (void*)CmdLightHeap, "heap-scan for dynamic (non-scene) light objects (diagnostic)"},
    {"qol_flashowner", (void*)CmdFlashOwner, "trace flashlight light to its owner weapon object (diagnostic)"},
    {"qol_help", (void*)CmdHelp, "list all console commands"},
    {"qol_noai", (void*)CmdNoAI, "toggle AI movement/reaction off (on|off) - like -noai"},
    {"qol_modem", (void*)CmdModem, "set modem decal limit, e.g. qol_modem 200 (like -modem)"},
    {"qol_wonunreliable", (void*)CmdWonUnreliable, "toggle distrust-WON-server flag for multiplayer (on|off)"},
    {"qol_nop2p", (void*)CmdNoP2P, "toggle no peer-to-peer flag for multiplayer (on|off)"},
};

static bool WriteMem(uintptr_t at, const void* bytes, size_t n) {
    DWORD old;
    if (!VirtualProtect((void*)at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy((void*)at, bytes, n);
    VirtualProtect((void*)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void*)at, n);
    return true;
}

void ConsoleInstall() {
    static bool done;
    if (done) return;
    done = true;
    // The execute function's three table-base immediates (all must currently
    // hold the original table's func field address, 0x698064).
    struct Site { uintptr_t disp; uint8_t op1; };
    static const Site sites[] = {{0x4219d8, 0xa1}, {0x4219e3, 0xbe}, {0x421b93, 0x95}};
    for (auto& s : sites) {
        if (!Readable((void*)s.disp, 4) || *(uint32_t*)s.disp != 0x698064 ||
            *(uint8_t*)(s.disp - 1) != s.op1) {
            Log("console: this swat.exe build is not recognised - qol commands not registered");
            return;
        }
    }
    if (!Readable((void*)0x698060, 12) || !Readable((void*)conPrint, 1)) {
        Log("console: this swat.exe build is not recognised - qol commands not registered");
        return;
    }
    const CmdEntry* orig = (const CmdEntry*)0x698060;
    int count = 0;
    while (count < 512 && orig[count].name) count++;
    int ours = (int)(sizeof(kOurs) / sizeof(kOurs[0]));
    CmdEntry* table = (CmdEntry*)malloc((count + ours + 1) * sizeof(CmdEntry));
    if (!table) { Log("console: out of memory - commands not registered"); return; }
    memcpy(table, orig, (count + 1) * sizeof(CmdEntry));
    memcpy(table + count, kOurs, sizeof(kOurs));
    memset(&table[count + ours], 0, sizeof(CmdEntry));
    // Re-enable the stubbed help/? commands by pointing them at CmdHelp.
    for (int i = 0; i < count; i++)
        if (table[i].name && (!_stricmp(table[i].name, "help") || !strcmp(table[i].name, "?")))
            table[i].func = (void*)CmdHelp;
    g_table = table;
    g_tableCount = count + ours;
    uint32_t base4 = (uint32_t)(uintptr_t)((char*)table + 4); // &table[0].func
    for (auto& s : sites) WriteMem(s.disp, &base4, 4);
    Log("console: %d qol commands registered", ours);
    InstallExecuteGuard();
    InstallCheatGuard();
}
