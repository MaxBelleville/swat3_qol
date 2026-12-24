// Hooks into the game's developer console for QoL debugging/toggles.
//
// The console command registry is a static table at SWAT_G_CONSOLE_COMMAND_TABLE
// ({name, func, help} x 44 + zero terminator, tightly packed against the help
// strings behind it). The execute function (SWAT_FN_CONSOLE_EXECUTE) reaches it through three
// immediates (SWAT_SITE_CONSOLE_TABLE_IMM1, SWAT_SITE_CONSOLE_TABLE_IMM2, SWAT_SITE_CONSOLE_TABLE_IMM3, all holding SWAT_G_CONSOLE_TABLE_FUNC0 = &entry[0].func).
// We copy the table to the heap, append our commands, and repoint those three
// immediates - the game's own lookup/help/dispatch then treats ours as native.
// Handlers follow the game's convention: __thiscall with the console object in
// ecx and the argument string on the stack, returning nonzero on success.
// Output goes through the game's console print (SWAT_FN_CONSOLE_PRINT) and our log.
#include "symbols.h"
#include "gameconsole.h"
#include "gamefix.h"
#include "options.h"
#include "qol.h"
#include "trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>

typedef int(__cdecl* ConPrintFn)(void* con, const char* fmt, ...);
static ConPrintFn conPrint = (ConPrintFn)SWAT_FN_CONSOLE_PRINT;

// Last console object seen (command dispatch / Say), so non-console code such as
// the message-box hook can still print a line into the game's console when the
// user has recently had it open.
static void* g_lastConsole;
static DWORD g_lastConsoleTick;
static void NoteConsole(void* con) {
    if (con) { g_lastConsole = con; g_lastConsoleTick = GetTickCount(); }
}

// ---- stock commands that must not run outside a mission -------------------
// Several handlers dereference the mission session without a null check
// (whereami reads [session+0xc0b4]); with the console now openable in menus
// they crash the game. The execute entry (SWAT_FN_CONSOLE_EXECUTE) is hooked with a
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
// promptctrl is NOT here: it is script-internal (FUN_00424b10 operates on the
// current screen's element stack at eng+0x73c) and .con menu screens
// (options/multiplayer/custom) call it constantly in menus to set control
// values - blocking it left option values empty and buttons dead.
static const char* kMissionOnly[] = {
    "whereami", "ent", "entity", "listents", "paintball",
    "ptfile", "pan", "testtrace", "screenshot", "texstats", "whichsound",
};

// ---- bad-map start guard ----------------------------------------------------------------------
// Starting a nonexistent map from the console (`single <name>`, `start ... <name>`) makes the
// game's start function (FUN_00406a00) show its error box, return without setting up the
// session, and leaves the caller in an in-mission state with nothing drawn - the screen
// freezes (cursor still updates, leaving trails). Replicate the game's own two existence
// checks here and refuse the command instead: (1) engine filesystem resolve of "<name>.scn"
// (suffix global at SWAT_G_CONSOLE_SUFFIX, fs object at *(*(SWAT_G_PENGINE)+4), vtable slot 3), (2) the name
// hash lookup FUN_0042abc0 on *(*(SWAT_G_ENGINE)+0x7f8). Returns 1 found, 0 checked-not-found,
// -1 could not check (caller then lets the game handle it as before).
static int MapProbe(const char* name) {
    bool checked = false;
    uint8_t* owner = Readable((void*)SWAT_G_PENGINE, 4) ? *(uint8_t**)SWAT_G_PENGINE : nullptr;
    const char* suffix = Readable((void*)SWAT_G_CONSOLE_SUFFIX, 4) ? *(const char**)SWAT_G_CONSOLE_SUFFIX : nullptr;
    if (owner && suffix && Readable(owner + 4, 4)) {
        uint8_t* fs = *(uint8_t**)(owner + 4);
        if (fs && Readable(fs, 4)) {
            void** vt = *(void***)fs;
            if (vt && Readable(&vt[3], 4)) {
                uintptr_t fa = (uintptr_t)vt[3];
                if (fa >= SWAT_EXE_BASE && fa < SWAT_EXE_IMAGE_END && Readable((void*)fa, 1)) {
                    char buf[272], out[260];
                    _snprintf(buf, sizeof(buf), "%s%s", name, suffix);
                    checked = true;
                    int r = ((int(__thiscall*)(void*, const char*, char*, int))vt[3])(fs, buf, out, 0x104);
                    if (r) return 1;
                }
            }
        }
    }
    uint8_t* eng2 = QolEngine();
    if (eng2 && Readable(eng2 + 0x7f8, 4)) {
        uint8_t* hash = *(uint8_t**)(eng2 + 0x7f8);
        if (hash && Readable(hash, 0x20)) {
            checked = true;
            if (((int(__thiscall*)(void*, const char*))SWAT_FN_RM_MODS_REGISTERED)(hash, name)) return 1;
        }
    }
    return checked ? 0 : -1;
}

static const char* SkipSpaces(const char* p) {
    while (p && (*p == ' ' || *p == '\t')) p++;
    return p ? p : "";
}
static size_t TokLen(const char* p) {
    size_t n = 0;
    while (p[n] && p[n] != ' ' && p[n] != '\t' && p[n] != ';') n++;
    return n;
}
static void StripQuotes(char* s) {
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == ';')) s[--n] = 0;
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '\'' && s[n - 1] == '\''))) {
        memmove(s, s + 1, n - 2);
        s[n - 2] = 0;
    }
}

static int __fastcall ConExecuteHook(void* self, void*, const char* line) {
    NoteConsole(self);
    const char* p = line;
    while (p && (*p == ' ' || *p == '\t' || *p == '>')) p++;
    if (p && *p) {
        char tok[48];
        size_t tn = TokLen(p), n = tn < sizeof(tok) - 1 ? tn : sizeof(tok) - 1;
        memcpy(tok, p, n);
        tok[n] = 0;
        if (!_stricmp(tok, "qol_teamyield") || !_stricmp(tok, "screenshot") || !_stricmp(tok, "popprompts"))
            Log("console: exec '%s'", line);   // item 5 prototype: clicks reaching execute?
        if (menu::HandleLine(p)) return 1;    // options.cpp pages ("swopt ...")
        if (!InMission())
            for (auto m : kMissionOnly)
                if (!_stricmp(tok, m)) {
                    conPrint(self, "qol: '%s' is only available in a mission", tok);
                    Log("console: blocked mission-only command '%s' in menu", tok);
                    return 1;
                }
        // bad-map guard for the start commands (single / + / start [single|host|join] <map>)
        bool isSingle = !_stricmp(tok, "single") || !strcmp(tok, "+");
        bool isStart = !_stricmp(tok, "start");
        if (isSingle || isStart) {
            const char* rest = SkipSpaces(p + tn);
            if (isStart && *rest) {
                size_t m = TokLen(rest);
                char mode[16];
                size_t mn = m < sizeof(mode) - 1 ? m : sizeof(mode) - 1;
                memcpy(mode, rest, mn);
                mode[mn] = 0;
                if (!_stricmp(mode, "single") || !_stricmp(mode, "host") || !_stricmp(mode, "join"))
                    rest = SkipSpaces(rest + m);
            }
            if (*rest) {
                char cand1[160], cand2[256];
                size_t c1 = TokLen(rest);
                if (c1 >= sizeof(cand1)) c1 = sizeof(cand1) - 1;
                memcpy(cand1, rest, c1);
                cand1[c1] = 0;
                StripQuotes(cand1);
                int probe = MapProbe(cand1);
                if (probe == 0) {
                    // map names with spaces: also try the whole remainder before blocking
                    size_t c2 = strlen(rest);
                    if (c2 >= sizeof(cand2)) c2 = sizeof(cand2) - 1;
                    memcpy(cand2, rest, c2);
                    cand2[c2] = 0;
                    StripQuotes(cand2);
                    if (strcmp(cand2, cand1) && MapProbe(cand2) > 0) probe = 1;
                }
                if (probe == 0) {
                    conPrint(self, "qol: map '%s' not found - not starting", cand1);
                    Log("console: blocked start of missing map '%s'", cand1);
                    return 1;
                }
            }
        }
    }
    return ((ConExecuteFn)g_trampoline)(self, line);
}

// The cheat check (SWAT_FN_CONSOLE_CHEAT_CHECK, reached from execute's not-found path) reads the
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
    if (!Readable((void*)SWAT_FN_CONSOLE_CHEAT_CHECK, 6) || memcmp((void*)SWAT_FN_CONSOLE_CHEAT_CHECK, orig, 6)) {
        Log("console: cheat-check entry not recognised - menu unknown commands unguarded");
        return;
    }
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { Log("console: trampoline allocation failed - menu unknown commands unguarded"); return; }
    memcpy(t, orig, 6);
    t[6] = 0xe9;
    *(int32_t*)(t + 7) = (int32_t)((SWAT_FN_CONSOLE_CHEAT_CHECK + 6) - ((uintptr_t)t + 11));
    g_cheatTramp = t;
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)CheatCheckHook - (SWAT_FN_CONSOLE_CHEAT_CHECK + 5));
    if (WriteMem(SWAT_FN_CONSOLE_CHEAT_CHECK, patch, 5)) Log("console: cheat check guarded in menus");
    else Log("console: cheat guard patch failed - menu unknown commands unguarded");
}

static void InstallExecuteGuard() {
    static const uint8_t orig[5] = {0xb8, 0x18, 0x14, 0x00, 0x00}; // mov eax,0x1418
    if (!Readable((void*)SWAT_FN_CONSOLE_EXECUTE, 5) || memcmp((void*)SWAT_FN_CONSOLE_EXECUTE, orig, 5)) {
        Log("console: execute entry not recognised - mission commands unguarded");
        return;
    }
    uint8_t* t = (uint8_t*)VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { Log("console: trampoline allocation failed - mission commands unguarded"); return; }
    memcpy(t, orig, 5);
    t[5] = 0xe9;
    *(int32_t*)(t + 6) = (int32_t)((SWAT_FN_CONSOLE_EXECUTE + 5) - ((uintptr_t)t + 10));
    g_trampoline = t;
    uint8_t patch[5];
    patch[0] = 0xe9;
    *(int32_t*)(patch + 1) = (int32_t)((uintptr_t)ConExecuteHook - (SWAT_FN_CONSOLE_EXECUTE + 5));
    if (WriteMem(SWAT_FN_CONSOLE_EXECUTE, patch, 5)) Log("console: mission-only commands guarded in menus");
    else Log("console: execute guard patch failed - mission commands unguarded");
}

static void Say(void* con, const char* fmt, ...) {
    NoteConsole(con);
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    buf[sizeof(buf) - 1] = 0;
    conPrint(con, "%s", buf);
    Log("%s", buf);
}

// Print a line into the game's console from outside command handling (used by the
// message-box hook in hooks.cpp for suppressed game dialogs). Only if a console
// object was seen recently, so a stale/freed object is never called through.
void ConsoleNotice(const char* msg) {
    if (!g_lastConsole || !msg) return;
    if ((int)(GetTickCount() - g_lastConsoleTick) > 120000) return;
    if (!Readable(g_lastConsole, 0x100)) return;
    conPrint(g_lastConsole, "qol: %s", msg);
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
    Say(self, "  qol_teamyield      %s", g_qol.teamYield ? "on" : "off");
    Say(self, "  qol_yielddoors     %s", g_qol.teamYieldDoorways ? "on" : "off");
    Say(self, "  qol_yieldnative    %s", g_qol.teamYieldNative ? "on" : "off");
    Say(self, "  qol_tagstates      %s", g_qol.tagsStates ? "on" : "off");
    Say(self, "  qol_tagnonofficers %s", g_qol.tagsNonOfficers ? "on" : "off");
    Say(self, "  qol_flview         %d (0 normal, 1 sharp only, 2 subtracted only, 3 difference, 4 scale only, 5 game diffuse only, 6 game specular only, 7 lightmap texture only)", g_cfg.flashlightView);
    Say(self, "  qol_movie          %s", g_cfg.movieFix ? "on" : "off");
    Say(self, "  qol_drawdist <n>   %d", g_cfg.drawDistance);
    Say(self, "  qol_texture <n>    %d", g_cfg.maxTexture);
    Say(self, "  qol_scrapelightmaps <file.scn>  strip lightmaps (blmaps rebuild prep)");
    Say(self, "  qol_pos            player position");
    Say(self, "  qol_dump           list mission characters");
    uint8_t* eng = QolEngine();
    Say(self, "  qol_noai           %s", eng && Readable(eng, 0x794) && *(int*)(eng + 0x790) ? "off" : "on");   // field 1 = AI enabled (engine default), 0 = noai
    Say(self, "  qol_modem <n>      %d", eng && Readable(eng, 0x7a4) ? *(int*)(eng + 0x7a0) : -1);
    Say(self, "  qol_wonunreliable  %s", *(uint32_t*)SWAT_G_WON_UNRELIABLE ? "on" : "off");
    Say(self, "  qol_nop2p          %s", *(uint32_t*)SWAT_G_NO_P2P ? "on" : "off");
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
TOGGLE_CMD(CmdTeamYield, g_qol.teamYield, "qol_teamyield")
TOGGLE_CMD(CmdYieldDoors, g_qol.teamYieldDoorways, "qol_yielddoors")
TOGGLE_CMD(CmdYieldNative, g_qol.teamYieldNative, "qol_yieldnative")
TOGGLE_CMD(CmdTagStates, g_qol.tagsStates, "qol_tagstates")
TOGGLE_CMD(CmdTagNonOfficers, g_qol.tagsNonOfficers, "qol_tagnonofficers")
TOGGLE_CMD(CmdMovie, g_cfg.movieFix, "qol_movie")

#undef TOGGLE_CMD

static int __fastcall CmdQolMenu(void* self, void*, const char*) {
    nativeui::Toggle();
    Say(self, "qolmenu: %s", nativeui::Active() ? "open" : "closed");
    return 1;
}

void ConsoleExecCmd(const char* line) {
    if (!g_trampoline || !g_lastConsole || !line) return;
    ((ConExecuteFn)g_trampoline)(g_lastConsole, line);
}

// The last-resort command-line flags that are plain engine/global toggles
// (-noai, -modem, -wonunreliable, -nop2p), exposed at runtime.
static int __fastcall CmdNoAI(void* self, void*, const char* args) {
    uint8_t* eng = QolEngine();
    if (!eng || !Readable(eng, 0x794)) { Say(self, "qol_noai: engine not available"); return 1; }
    int* flag = (int*)(eng + 0x790);
    // User semantics are inverted vs the field: AI enabled is field==1 (engine default),
    // -noai is field==0. Pass the inverted current value so bare toggle/on/off mean what
    // the labels say, and invert the parsed result back into the field.
    int v = ToggleArg(self, args, *flag ? 0 : 1, "qol_noai");
    if (v >= 0) *flag = v ? 0 : 1;
    Say(self, "qol_noai: %s (AI movement/reaction %s)", *flag ? "off" : "on", *flag ? "enabled" : "disabled");
    if (!*flag) Say(self, "qol_noai: takes effect from the next mission load (AI object is created at load)");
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

FLAG_CMD(CmdWonUnreliable, SWAT_G_WON_UNRELIABLE, "qol_wonunreliable")
FLAG_CMD(CmdNoP2P, SWAT_G_NO_P2P, "qol_nop2p")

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

// Strip the lightmap section from a loose .scn file, SCNEdit-scrape style: the file is
// truncated at header.lmaps_offset (0x40) and the header left untouched - loaders detect
// "no lightmap" by EOF there (CScnLoader::loadLightmap peek check). Needed because blmaps
// will not rebuild a map whose surfaces already carry lightmaps. Backs up to <file>.bak
// first (refuses if that already exists). Stock missions live packed in Scenes.res - this
// only applies to loose .scn files (editor/custom maps).
static int __fastcall CmdScrapeLightmaps(void* self, void*, const char* args) {
    const char* p = SkipSpaces(args);
    char tok[MAX_PATH];
    if (*p == '"') {
        const char* e = strchr(p + 1, '"');
        size_t n = e ? (size_t)(e - (p + 1)) : strlen(p + 1);
        if (n >= sizeof(tok)) n = sizeof(tok) - 1;
        memcpy(tok, p + 1, n); tok[n] = 0;
    } else {
        size_t n = TokLen(p);
        if (n >= sizeof(tok)) n = sizeof(tok) - 1;
        memcpy(tok, p, n); tok[n] = 0;
    }
    if (!tok[0]) { Say(self, "usage: qol_scrapelightmaps <file.scn>  (strips lightmaps so blmaps can rebuild; makes .bak)"); return 1; }
    char path[MAX_PATH];
    if (strchr(tok, ':') || tok[0] == '\\') _snprintf(path, sizeof(path), "%s", tok);
    else _snprintf(path, sizeof(path), "%s%s", g_dir, tok);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Say(self, "qol_scrapelightmaps: cannot open %s (error %lu)", path, GetLastError()); return 1; }
    uint32_t size = GetFileSize(h, nullptr);
    uint8_t hdr[0x48];
    DWORD got = 0;
    bool ok = size >= sizeof(hdr) && ReadFile(h, hdr, sizeof(hdr), &got, nullptr) && got == sizeof(hdr);
    CloseHandle(h);
    if (!ok) { Say(self, "qol_scrapelightmaps: %s is not a plausible .scn (too small/unreadable)", path); return 1; }
    uint32_t lmo = *(uint32_t*)(hdr + 0x40);
    if (!lmo || lmo >= size) { Say(self, "qol_scrapelightmaps: %s has no lightmap section (offset %u, size %u) - nothing to scrape", path, lmo, size); return 1; }
    char bak[MAX_PATH];
    _snprintf(bak, sizeof(bak), "%s.bak", path);
    if (!CopyFileA(path, bak, TRUE)) { Say(self, "qol_scrapelightmaps: backup %s failed (error %lu) - aborting, file untouched", bak, GetLastError()); return 1; }
    h = CreateFileA(path, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Say(self, "qol_scrapelightmaps: cannot reopen %s for writing (error %lu)", path, GetLastError()); return 1; }
    bool trunc = SetFilePointer(h, (LONG)lmo, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER && SetEndOfFile(h);
    DWORD err = GetLastError();
    CloseHandle(h);
    if (!trunc) { Say(self, "qol_scrapelightmaps: truncate failed (error %lu); backup at %s", err, bak); return 1; }
    Say(self, "qol_scrapelightmaps: %s scraped at offset %u (removed %u bytes; backup %s.bak) - now run blmaps to rebuild", path, lmo, size - lmo, path);
    Log("qol_scrapelightmaps: %s truncated %u -> %u (backup .bak)", path, size, lmo);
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

static int __fastcall CmdEntities(void* self, void*, const char* args) {
    int radius = 1500;
    char filter[64] = "";
    while (args && *args) {
        while (*args == ' ' || *args == '\t') args++;
        if (!*args) break;
        const char* st = args;
        while (*args && *args != ' ' && *args != '\t') args++;
        int len = (int)(args - st);
        bool digits = len > 0;
        for (int i = 0; i < len; i++) if (st[i] < '0' || st[i] > '9') digits = false;
        if (digits) { radius = atoi(st); if (radius < 0) radius = 0; }
        else if (len < (int)sizeof(filter)) { memcpy(filter, st, len); filter[len] = 0; }
    }
    const Vec<tags::EntityView>* es = tags::Entities(radius, filter);
    if (!es) { Say(self, "qol_entities: not in a mission"); return 1; }
    Say(self, "qol_entities: %d nearby%s%s, nearest first", es->size(),
        radius ? " (distance-filtered)" : "", filter[0] ? filter : "");
    int shown = 0;
    for (auto& e : *es) {
        if (shown++ >= 60) { Say(self, "  ..."); break; }
        Say(self, "  %5.0f  %-20s %-40s %.0f,%.0f,%.0f", e.dist, e.name[0] ? e.name : "(unnamed)",
            e.cls[0] ? e.cls : "(no class)", e.pos[0], e.pos[1], e.pos[2]);
    }
    return 1;
}

static int __fastcall CmdCells(void* self, void*, const char* args) {
    const char* a = args;
    while (a && *a == ' ') a++;
    bool showSummary = false;
    if (!a || !*a) {
        if (!cells::Loaded()) {
            cells::RequestAuto();
            Say(self, "qol_cells: scanning candidate scenes for the running mission - overlay turns on when found (qol_cells off cancels the overlay)");
            return 1;
        }
        cells::OverlaySet(!cells::OverlayOn());
        Say(self, "qol_cells: overlay %s", cells::OverlayOn() ? "on" : "off");
        return 1;
    } else if (!_stricmp(a, "off")) {
        cells::OverlaySet(false);
        Say(self, "qol_cells: overlay off");
        return 1;
    } else if (!_stricmp(a, "all") || !_stricmp(a, "near")) {
        cells::OverlaySetAll(!_stricmp(a, "all"));
        Say(self, "qol_cells: showing %s portals", cells::OverlayAll() ? "all" : "current-cell");
        return 1;
    } else {
        char path[MAX_PATH];
        if (*a == '"') {
            a++;
            int i = 0;
            while (a[i] && a[i] != '"' && i < MAX_PATH - 1) { path[i] = a[i]; i++; }
            path[i] = 0;
        } else lstrcpynA(path, a, MAX_PATH);
        bool ok = false;
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) ok = cells::Load(path);
        if (!ok) {
            // not a loose file: try it as a scene member name through the engine's file manager
            // (Scenes.res members like missionb.scn resolve and inflate there)
            char member[MAX_PATH];
            lstrcpynA(member, path, MAX_PATH);
            for (char* q = member; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 'a' - 'A';
            if (!strchr(member, '.')) lstrcatA(member, ".scn");
            ok = cells::LoadFromManager(member);
            if (!ok) { Say(self, "qol_cells: could not read %s (loose file or engine member)", path); return 1; }
        }
        cells::OverlaySet(true);
        showSummary = true;
    }
    if (showSummary) {
        Say(self, "qol_cells: %d cells, %d portals, %d leaf boxes", cells::CellCount(), cells::PortalCount(), cells::LeafCount());
        int shown = 0;
        for (int i = 0; i < cells::CellCount(); i++) {
            const cells::CellInfo* c = cells::GetCell(i);
            if (!c) continue;
            if (shown++ >= 24) { Say(self, "  ..."); break; }
            Say(self, "  cell[%d] %-16s solid=%d nodes=%d portals=%d occluders=%d sky=%s", i,
                c->name[0] ? c->name : "(unnamed)", c->solid, c->nodes, c->portals, c->occluders, c->sky);
        }
        shown = 0;
        for (int i = 0; i < cells::PortalCount(); i++) {
            const cells::PortalInfo* p = cells::GetPortal(i);
            if (!p) continue;
            if (shown++ >= 40) { Say(self, "  ..."); break; }
            Say(self, "  portal[%d] cell %d -> %d verts=%d bb %.0f,%.0f,%.0f .. %.0f,%.0f,%.0f", i, p->cell,
                p->nextCell, p->nVerts, p->bb[0], p->bb[1], p->bb[2], p->bb[3], p->bb[4], p->bb[5]);
        }
    }
    return 1;
}

static int __fastcall CmdPost(void* self, void*, const char* args) {
    struct { const char* name; int* field; } opts[] = {
        {"dither", &g_cfg.dither}, {"sharpen", &g_cfg.sharpen}, {"grade", &g_cfg.colorGrade},
        {"vignette", &g_cfg.vignette}, {"fxaa", &g_cfg.fxaa}, {"smaa", &g_cfg.smaa}, {"bloom", &g_cfg.bloom},
        {"tonemap", &g_cfg.toneMap}, {"sharpbilinear", &g_cfg.sharpBilinear},
        {"upscalekernel", &g_cfg.upscaleKernel}, {"sharptexture", &g_cfg.sharpTexture},
        {"lightmapsmooth", &g_cfg.lightmapSmooth}, {"lmdeband", &g_cfg.lightmapDeband},
        {"lmfilter", &g_cfg.lightmapFilter},
    };
    char name[24] = "";
    const char* a = args;
    while (a && *a == ' ') a++;
    int n = 0;
    while (a && *a && *a != ' ' && n < (int)sizeof(name) - 1) name[n++] = *a++;
    name[n] = 0;
    if (!name[0]) {
        Say(self, "qol_post [dither|sharpen|grade|vignette|fxaa|bloom] [on|off] | bloomview [0-3] - current:");
        for (auto& o : opts) Say(self, "  %-8s %s", o.name, *o.field ? "on" : "off");
        Say(self, "  bloomview %d (1 blurred, 2 bright pass, 3 horizontal blur), exposure %.2f", g_cfg.bloomView, g_cfg.exposure);
        return 1;
    }
    if (!_stricmp(name, "bloomview")) {
        const char* v = a;
        while (v && *v == ' ') v++;
        int mode = (v && *v >= '0' && *v <= '9') ? atoi(v) : (g_cfg.bloomView ? 0 : 1);
        if (mode < 0) mode = 0;
        if (mode > 3) mode = 3;
        g_cfg.bloomView = mode;
        Say(self, "bloomview: %d (%s)", mode, mode == 1 ? "blurred bloom" : mode == 2 ? "bright pass" : mode == 3 ? "horizontal blur" : "off");
        return 1;
    }
    {
        struct { const char* name; float* field; float minv, maxv; } fopts[] = {
            {"gamma", &g_cfg.gradeGamma, 0.2f, 3.f},
            {"lift", &g_cfg.gradeLift, -0.5f, 0.5f},
            {"gain", &g_cfg.gradeGain, 0.2f, 3.f},
            {"exposure", &g_cfg.exposure, 0.2f, 4.f},
            {"sharpcap", &g_cfg.sharpBilinearCap, 1.f, 16.f},
            {"lmblur", &g_cfg.lightmapBlur, 0.f, 100.f},
            {"lmtonemap", &g_cfg.lightmapTonemap, 0.f, 100.f},
        };        for (auto& o : fopts)
            if (!_stricmp(name, o.name)) {
                const char* v = a;
                while (v && *v == ' ') v++;
                if (v && *v) {
                    float f = (float)atof(v);
                    if (f < o.minv) f = o.minv;
                    if (f > o.maxv) f = o.maxv;
                    *o.field = f;
                }
                Say(self, "%s: %.2f", o.name, *o.field);
                return 1;
            }
        if (!_stricmp(name, "texstrength")) {
            const char* v = a;
            while (v && *v == ' ') v++;
            if (v && *v) {
                int n = atoi(v);
                if (n < 0) n = 0;
                if (n > 200) n = 200;
                g_cfg.sharpTextureStrength = n;
            }
            Say(self, "texture sharpen strength: %d%%", g_cfg.sharpTextureStrength);
            return 1;
        }
        if (!_stricmp(name, "sharpenstrength")) {
            const char* v = a;
            while (v && *v == ' ') v++;
            if (v && *v) {
                int n = atoi(v);
                if (n < 0) n = 0;
                if (n > 200) n = 200;
                g_cfg.sharpenStrength = n;
            }
            Say(self, "sharpen strength: %d%%", g_cfg.sharpenStrength);
            return 1;
        }
    }
    for (auto& o : opts)
        if (!_stricmp(name, o.name)) {
            int v = ToggleArg(self, a, *o.field, o.name);
            if (v >= 0) *o.field = v;
            Say(self, "%s: %s", o.name, *o.field ? "on" : "off");
            if (!_stricmp(name, "fxaa") || !_stricmp(name, "smaa") || !_stricmp(name, "bloom") || !_stricmp(name, "bloomview"))
                Say(self, "%s: engine active = %d (needs to have been on at startup for its shaders)", o.name,
                    !_stricmp(name, "fxaa") ? (g_qolApi && g_qolApi->fxaaActiveNow() ? 1 : 0) : !_stricmp(name, "smaa") ? (g_qolApi && g_qolApi->smaaActiveNow() ? 1 : 0) : (g_qolApi && g_qolApi->bloomActiveNow() ? 1 : 0));
            return 1;
        }
    Say(self, "qol_post: unknown effect '%s'", name);
    return 1;
}

static int __fastcall CmdDrawTrace(void* self, void*, const char*) {
    if (g_qolApi) g_qolApi->setDrawTrace(1);
    Say(self, "draw trace: recording the next frame to qoldrawtrace.txt");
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

// blmaps runs the editor builder, whose own page writer assumes 565 packing - it must not
// see flipped 8888 pages or the cave patches. Suspend lightmap32 around the game's own
// handler (unpatch caves + unflip pages), then restore; pages re-flip at next stage-1 bind.
typedef int(__fastcall* CmdFn)(void*, void*, const char*);
static CmdFn g_blmapsOrig;
static int __fastcall WrapBlmaps(void* self, void* edx, const char* args) {
    DWORD t0 = GetTickCount();
    bool was = g_cfg.lightmap32 != 0;
    if (was) {
        GameFixLightmap32Set(false);
        if (g_qolApi) g_qolApi->lightmap32SetEnabled(0);
        Say(self, "lightmap32: temporarily disabled for blmaps rebuild");
    }
    int r = g_blmapsOrig ? g_blmapsOrig(self, edx, args) : 1;
    Log("blmaps: rebuild took %lu ms", (unsigned long)(GetTickCount() - t0));
    if (was) {
        GameFixLightmap32Set(true);
        if (g_qolApi) g_qolApi->lightmap32SetEnabled(1);
        Say(self, "lightmap32: re-enabled");
    }
    return r;
}

static int __fastcall CmdTrace(void* self, void*, const char* args) {
    if (args && *args) {
        while (*args == ' ') args++;
        if (!_stricmp(args, "off")) { TraceDisarmAll(); Say(self, "trace: all targets disarmed"); return 1; }
        const char* p = args;
        bool del = false;
        if (!_strnicmp(p, "del ", 4)) { del = true; p += 4; while (*p == ' ') p++; }
        // Address list: comma/space/semicolon separated, e.g.
        // qol_trace 0x4C8C20,0x4C9930  (same syntax for `del`).
        int parsed = 0, ok = 0;
        while (*p) {
            while (*p == ' ' || *p == ',' || *p == ';' || *p == '\t') p++;
            if (!*p) break;
            char* end = nullptr;
            unsigned long v = strtoul(p, &end, 16);
            if (end == p) break;
            parsed++;
            bool done = del ? TraceDisarm(v) : TraceArm(v);
            if (done) ok++;
            if (del) Say(self, done ? "trace: disarmed %08lX" : "trace: %08lX was not armed", v);
            else Say(self, done ? "trace: armed %08lX" : "trace: could not arm %08lX", v);
            p = end;
        }
        if (parsed > 0) {
            if (parsed > 1) Say(self, "trace: %s %d of %d addresses", del ? "disarmed" : "armed", ok, parsed);
            return 1;
        }
        Say(self, "trace: use qol_trace | qol_trace <addr>[,<addr>...] | qol_trace del <addr>[,<addr>...] | qol_trace off");
        return 1;
    }
    uintptr_t addrs[64];
    LONG hits[64];
    int n = TraceList(addrs, hits, 64);
    Say(self, "trace: %d targets armed", n);
    for (int i = 0; i < n; i++) Say(self, "  %08lX  hits %ld", (unsigned long)addrs[i], (long)hits[i]);
    return 1;
}

static bool FnHas(const char* name, const char* kw) {
    if (!name || !kw) return false;
    for (const char* p = name; *p; p++) {
        const char* a = p;
        const char* b = kw;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
            if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
            if (ca != cb) break;
            a++;
            b++;
        }
        if (!*b) return true;
    }
    return false;
}
static bool FnStarts(const char* name, const char* kw) {
    while (*kw) {
        char ca = *name++, cb = *kw++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return false;
    }
    return true;
}

// Family of a symbol name, for `qol_fn_dump <family>` filtering. The
// families are the PLAN.md drivers plus the hub/input systems. Any other
// word is treated as a case-insensitive substring filter instead.
static const char* FnCategoryOf(const char* name) {
    if (FnStarts(name, "AI_") || FnStarts(name, "OFC_") || FnStarts(name, "ROSTER_") ||
        FnHas(name, "OFFICER") || FnStarts(name, "ACTOR") || FnHas(name, "_ACTOR") ||
        FnHas(name, "COVER") || FnHas(name, "SUSPECT") || FnHas(name, "CIVILIAN"))
        return "ai";
    if (FnHas(name, "BROADCAST") || FnHas(name, "FRAMEWORK") ||
        FnHas(name, "FRAME_UPDATE") || FnHas(name, "VT4C") || FnHas(name, "_HUB"))
        return "hub";
    if (FnStarts(name, "KEY_") || FnHas(name, "_KEY") || FnHas(name, "INPUT"))
        return "input";
    if (FnHas(name, "MENU") || FnHas(name, "WIDGET") || FnStarts(name, "CONSOLE_"))
        return "menu";
    if (FnStarts(name, "ENTITY_") || FnStarts(name, "WORLD_") || FnStarts(name, "MODEL_") ||
        FnHas(name, "DATATABLE") || FnHas(name, "SCN") || FnHas(name, "PORTAL") ||
        FnHas(name, "LIGHTMAP") || FnHas(name, "MESH"))
        return "map";
    if (FnHas(name, "RENDER") || FnHas(name, "TEXTURE") || FnHas(name, "SURFACE") ||
        FnStarts(name, "DRAW_"))
        return "render";
    return nullptr;
}
static const char* kFnCategories[] = {"ai", "hub", "input", "menu", "map", "render"};

static bool FnMatches(const char* name, const char* filter) {
    if (!filter || !*filter) return true;
    for (size_t i = 0; i < sizeof(kFnCategories) / sizeof(kFnCategories[0]); i++) {
        if (!_stricmp(filter, kFnCategories[i])) {
            const char* c = FnCategoryOf(name);
            return c && !_stricmp(c, filter);
        }
    }
    return FnHas(name, filter);   // arbitrary substring, e.g. "cover"
}

static void FnDumpSay(void* self, int i, const char* filter, int* shown) {
    char buf[80];
    uintptr_t a = FnDumpAt(i);
    const char* nm = TraceSymName(a, buf, sizeof(buf));
    if (!FnMatches(nm, filter)) return;
    (*shown)++;
    Say(self, "  %2d %08lX %s", i, (unsigned long)a, nm);
}

// qol_fn_dump [family|<substring>] [recent|all|<n>] (either order): unique
// functions seen this run (stack-scan sampler, first-seen order). `recent`
// lists entries since the last `recent` call and advances the cursor;
// `all`/`<n>` are read-only views. No argument prints per-family counts.
static int __fastcall CmdFnDump(void* self, void*, const char* args) {
    FnDumpRecord();   // fold the current stack in before reporting
    int count = FnDumpCount();
    char tok1[48] = "", tok2[48] = "";
    int ntok = args ? sscanf(args, "%47s %47s", tok1, tok2) : 0;
    if (ntok <= 0) {
        Say(self, "fn_dump: %d functions this run (%d since last recent)",
            count, count - FnDumpCursor());
        for (size_t c = 0; c < sizeof(kFnCategories) / sizeof(kFnCategories[0]); c++) {
            int n = 0;
            for (int i = 0; i < count; i++) {
                char buf[80];
                if (FnMatches(TraceSymName(FnDumpAt(i), buf, sizeof(buf)), kFnCategories[c])) n++;
            }
            Say(self, "  %-6s %d", kFnCategories[c], n);
        }
        Say(self, "use: qol_fn_dump [ai|hub|input|menu|map|render|<substring>] [recent|all|<n>]");
        return 1;
    }
    char filter[48] = "", mode[48] = "all";
    long latest = 0;
    const char* toks[2] = {tok1, tok2};
    for (int t = 0; t < ntok; t++) {
        const char* tok = toks[t];
        if (!_stricmp(tok, "recent") || !_stricmp(tok, "all")) {
            strncpy(mode, tok, sizeof(mode) - 1);
        } else {
            char* e = nullptr;
            long v = strtol(tok, &e, 10);
            if (e && *e == 0 && e != tok && v > 0) latest = v;
            else if (!*filter) strncpy(filter, tok, sizeof(filter) - 1);
        }
    }
    int from = 0;
    bool recent = !_stricmp(mode, "recent");
    if (recent) from = FnDumpCursor();
    else if (latest > 0) from = count - (int)latest < 0 ? 0 : count - (int)latest;
    int shown = 0;
    for (int i = from; i < count; i++) {
        char buf[80];
        if (FnMatches(TraceSymName(FnDumpAt(i), buf, sizeof(buf)), filter)) shown++;
    }
    Say(self, "fn_dump %s%s%s: %d shown (of %d total)",
        *filter ? filter : "", *filter ? " " : "", mode, shown, count);
    shown = 0;
    if (latest > 0 && *filter) {
        // Latest <n> *matching* entries: walk backwards to the cut point.
        from = count;
        int taken = 0;
        for (int i = count - 1; i >= 0; i--) {
            char buf[80];
            if (!FnMatches(TraceSymName(FnDumpAt(i), buf, sizeof(buf)), filter)) continue;
            from = i;
            if (++taken >= latest) break;
        }
    }
    for (int i = from; i < count; i++) FnDumpSay(self, i, filter, &shown);
    if (recent) FnDumpSetCursor(count);
    return 1;
}

static CmdEntry kOurs[] = {
    {"qol_config", (void*)CmdConfig, "show QoL toggle states"},
    {"qol_trace", (void*)CmdTrace, "arm/disarm live trace targets: qol_trace [<addr>[,<addr>...]|del <addr>[,<addr>...]|off]"},
    {"qol_fn_dump", (void*)CmdFnDump, "list unique functions seen this run: qol_fn_dump [ai|hub|input|menu|map|render|<substring>] [recent|all|<n>]"},
    {"qol_nametags", (void*)CmdNametags, "toggle nametags (on|off)"},
    {"qol_quickrestrain", (void*)CmdQuickRestrain, "toggle quick restrain (on|off)"},
    {"qol_reports", (void*)CmdReports, "toggle context reports in the command menu (on|off)"},
    {"qol_dynamicstack", (void*)CmdDynamicStack, "toggle dynamic Stack Up in stealth (on|off)"},
    {"qol_openatteam", (void*)CmdOpenAtTeam, "toggle menu opening at the selected team (on|off)"},
    {"qol_smoothui", (void*)CmdSmoothUi, "toggle smooth menu/HUD scaling (on|off)"},
    {"qol_ao", (void*)CmdAO, "toggle ambient occlusion (on|off)"},
    {"qol_flashlight", (void*)CmdFlashlight, "toggle per-pixel flashlight fix (on|off)"},
    {"qol_teamyield", (void*)CmdTeamYield, "toggle officers stepping aside for the player (on|off)"},
    {"qol_yielddoors", (void*)CmdYieldDoors, "toggle doorway clearing for team yield (on|off)"},
    {"qol_yieldnative", (void*)CmdYieldNative, "toggle native move orders for team yield (on|off)"},
    {"qolmenu", (void*)CmdQolMenu, "open/close the native .con command menu (mission only)"},
    {"qol_tagstates", (void*)CmdTagStates, "toggle nametag condition suffixes (on|off)"},
    {"qol_tagnonofficers", (void*)CmdTagNonOfficers, "toggle nametags on non-officers (on|off)"},
    {"qol_flview", (void*)CmdFlashView, "flashlight debug view 0..7 (1 sharp only, 2 subtracted only, 3 difference, 4 scale, 5 diffuse, 6 specular, 7 lightmap)"},
    {"qol_movie", (void*)CmdMovie, "toggle transcoded movie redirection (on|off)"},
    {"qol_drawdist", (void*)CmdDrawDist, "set draw distance, e.g. qol_drawdist 2000 (700..6000)"},
    {"qol_texture", (void*)CmdTexture, "set texture size limit (256|512|1024|2048|4096)"},
    {"qol_scrapelightmaps", (void*)CmdScrapeLightmaps, "strip lightmap section from a loose .scn (SCNEdit-style), so blmaps can rebuild"},
    {"qol_pos", (void*)CmdPos, "print player position"},
    {"qol_dump", (void*)CmdDump, "list mission characters (name, kind, role, state, distance)"},
    {"qol_entities", (void*)CmdEntities, "list nearby mission entities with class and distance, e.g. qol_entities door 800 (radius default 1500, 0 = all)"},
    {"qol_cells", (void*)CmdCells, "dump cells/portals of a loose .scn, e.g. qol_cells C:\\maps\\missiona.scn"},
    {"qol_post", (void*)CmdPost, "toggle present effects: dither|sharpen|grade|vignette|fxaa|bloom [on|off]"},
    {"qol_drawtrace", (void*)CmdDrawTrace, "write one frame of draw-state runs to qoldrawtrace.txt"},
    {"qol_help", (void*)CmdHelp, "list all console commands"},
    {"qol_noai", (void*)CmdNoAI, "toggle AI movement/reaction off (on|off) - like -noai"},
    {"qol_modem", (void*)CmdModem, "set modem decal limit, e.g. qol_modem 200 (like -modem)"},
    {"qol_wonunreliable", (void*)CmdWonUnreliable, "toggle distrust-WON-server flag for multiplayer (on|off)"},
    {"qol_nop2p", (void*)CmdNoP2P, "toggle no peer-to-peer flag for multiplayer (on|off)"},
};

static bool WriteMem(uintptr_t at, const void* bytes, size_t n) {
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

void ConsoleInstall() {
    static bool done;
    if (done) return;
    done = true;
    QolMarker("console: enter");
    Log("console: install start");
    // The execute function's three table-base immediates (all must currently
    // hold the original table's func field address, SWAT_G_CONSOLE_TABLE_FUNC0).
    struct Site { uintptr_t disp; uint8_t op1; };
    static const Site sites[] = {{SWAT_SITE_CONSOLE_TABLE_IMM1, 0xa1}, {SWAT_SITE_CONSOLE_TABLE_IMM2, 0xbe}, {SWAT_SITE_CONSOLE_TABLE_IMM3, 0x95}};
    for (auto& s : sites) {
        if (!Readable((void*)s.disp, 4) || *(uint32_t*)s.disp != SWAT_G_CONSOLE_TABLE_FUNC0 ||
            *(uint8_t*)(s.disp - 1) != s.op1) {
            Log("console: this swat.exe build is not recognised - qol commands not registered");
            return;
        }
    }
    if (!Readable((void*)SWAT_G_CONSOLE_COMMAND_TABLE, 12) || !Readable((void*)conPrint, 1)) {
        Log("console: this swat.exe build is not recognised - qol commands not registered");
        return;
    }
    const CmdEntry* orig = (const CmdEntry*)SWAT_G_CONSOLE_COMMAND_TABLE;
    int count = 0;
    while (count < 512 && orig[count].name) count++;
    Log("console: command table has %d entries", count);
    int ours = (int)(sizeof(kOurs) / sizeof(kOurs[0]));
    CmdEntry* table = (CmdEntry*)malloc((count + ours + 1) * sizeof(CmdEntry));
    if (!table) { Log("console: out of memory - commands not registered"); return; }
    memcpy(table, orig, (count + 1) * sizeof(CmdEntry));
    memcpy(table + count, kOurs, sizeof(kOurs));
    memset(&table[count + ours], 0, sizeof(CmdEntry));
    Log("console: command table copied (%d qol commands)", ours);
    // Re-enable the stubbed help/? commands by pointing them at CmdHelp.
    for (int i = 0; i < count; i++)
        if (table[i].name && (!_stricmp(table[i].name, "help") || !strcmp(table[i].name, "?")))
            table[i].func = (void*)CmdHelp;
    Log("console: help commands restored");
    for (int i = 0; i < count; i++)
        if (table[i].name && !_stricmp(table[i].name, "blmaps")) {
            g_blmapsOrig = (CmdFn)table[i].func;
            table[i].func = (void*)WrapBlmaps;
            Log("console: blmaps wrapped (lightmap32 auto-suspends around rebuild)");
            break;
        }
    g_table = table;
    g_tableCount = count + ours;
    QolMarker("console: table copied");
    uint32_t base4 = (uint32_t)(uintptr_t)((char*)table + 4); // &table[0].func
    for (auto& s : sites) WriteMem(s.disp, &base4, 4);
    Log("console: %d qol commands registered", ours);
    InstallExecuteGuard();
    QolMarker("console: execute guard");
    InstallCheatGuard();
    QolMarker("console: cheat guard");
    Log("console: install complete");
}
