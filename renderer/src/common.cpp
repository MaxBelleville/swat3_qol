#include "common.h"
#include <stdio.h>
#include <stdarg.h>

Config g_cfg;
char g_dir[MAX_PATH];
char g_iniPath[MAX_PATH];
const char* g_baseName = "swat3d11";

static FILE* g_log = nullptr;
static CritSec g_logLock;

void LogInit() {
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    strcpy(g_dir, exe);
    char* sl = strrchr(g_dir, '\\'); if (sl) sl[1] = 0; else g_dir[0] = 0;
    _snprintf(g_iniPath, MAX_PATH, "%s%s.ini", g_dir, g_baseName);
    int level = GetPrivateProfileIntA("Debug", "LogLevel", 1, g_iniPath);
    if (level > 0) {
        char path[MAX_PATH];
        _snprintf(path, MAX_PATH, "%s%s.log", g_dir, g_baseName);
        g_log = fopen(path, "w");
    }
    SYSTEMTIME t; GetLocalTime(&t);
    Log("SWAT 3 Direct3D 11 renderer %s - %04d-%02d-%02d %02d:%02d - %s", SWAT3D11_VERSION, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, exe);
}

static void LogWrite(const char* fmt, va_list ap) {
    if (!g_log) return;
    Guard g(g_logLock);
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    fflush(g_log);
}
void Log(const char* fmt, ...) { va_list ap; va_start(ap, fmt); LogWrite(fmt, ap); va_end(ap); }
void LogV(int level, const char* fmt, ...) {
    if (g_cfg.logLevel < level) return;
    va_list ap; va_start(ap, fmt); LogWrite(fmt, ap); va_end(ap);
}

static const char* g_onceKeys[256]; static int g_onceN = 0;
static bool FirstTime(const char* key) {
    Guard g(g_logLock);
    for (int i = 0; i < g_onceN; i++) if (g_onceKeys[i] == key || !strcmp(g_onceKeys[i], key)) return false;
    if (g_onceN < 256) g_onceKeys[g_onceN++] = key;
    return true;
}
void LogOnce(const char* key, const char* fmt, ...) {
    if (!FirstTime(key)) return;
    va_list ap; va_start(ap, fmt); LogWrite(fmt, ap); va_end(ap);
}
void Unimpl(const char* what) { if (FirstTime(what)) Log("UNIMPLEMENTED: %s (please send this log)", what); }

// ---- F11 frame trace ------------------------------------------------------------------------
static FILE* g_trace = nullptr;
static int g_traceFrames = 0;
bool Tracing() { return g_trace != nullptr; }
void TraceStart() {
    if (g_trace) return;
    char path[MAX_PATH];
    _snprintf(path, MAX_PATH, "%s%s_trace.txt", g_dir, g_baseName);
    g_trace = fopen(path, "w");
    g_traceFrames = 0;
    if (g_trace) { fprintf(g_trace, "%s %s frame trace\n", g_baseName, SWAT3D11_VERSION); Log("F11: tracing 2 frames"); }
}
void TraceLog(const char* fmt, ...) {
    if (!g_trace) return;
    va_list ap; va_start(ap, fmt); vfprintf(g_trace, fmt, ap); va_end(ap);
    fputc('\n', g_trace);
}
void TraceFrameEnd() {
    if (!g_trace) return;
    fprintf(g_trace, "==== end of frame %d ====\n", g_traceFrames);
    if (++g_traceFrames >= 2) { fclose(g_trace); g_trace = nullptr; Log("trace written to %s_trace.txt", g_baseName); }
}

// ---- settings -------------------------------------------------------------------------------
int IniInt(const char* sec, const char* key, int def) {
    char buf[64];
    IniStr(sec, key, "", buf, sizeof(buf));
    if (!buf[0]) return def;
    return atoi(buf);
}
void IniStr(const char* sec, const char* key, const char* def, char* out, int n) {
    char tmp[256];
    GetPrivateProfileStringA(sec, key, "", tmp, sizeof(tmp), g_iniPath);
    char* c = strchr(tmp, ';'); if (c) *c = 0;                       // trailing comment
    int len = (int)strlen(tmp);
    while (len && (tmp[len - 1] == ' ' || tmp[len - 1] == '\t')) tmp[--len] = 0;
    const char* s = tmp; while (*s == ' ' || *s == '\t') s++;
    if (!*s) s = def;
    strncpy(out, s, n - 1); out[n - 1] = 0;
}

void ConfigLoad() {
    Config& c = g_cfg;
    c.fullscreen = IniInt("Display", "Fullscreen", c.fullscreen);
    c.outputW = IniInt("Display", "OutputWidth", c.outputW);
    c.outputH = IniInt("Display", "OutputHeight", c.outputH);
    c.windowW = IniInt("Display", "WindowWidth", c.windowW);
    c.windowH = IniInt("Display", "WindowHeight", c.windowH);
    c.vsync = IniInt("Display", "VSync", c.vsync);
    c.msaa = IniInt("Display", "MSAA", c.msaa);
    c.anisotropy = IniInt("Display", "Anisotropy", c.anisotropy);
    c.renderScale = IniInt("Display", "RenderScale", c.renderScale);
    c.mipmaps = IniInt("Display", "Mipmaps", c.mipmaps);
    c.upscaleKernel = IniInt("Display", "UpscaleKernel", c.upscaleKernel);
    { char tb[32]; IniStr("Display", "MipBias", "0.0", tb, sizeof(tb)); c.mipBias = (float)atof(tb); if (c.mipBias < -2.f) c.mipBias = -2.f; if (c.mipBias > 2.f) c.mipBias = 2.f; }
    c.fov = IniInt("Display", "FieldOfView", c.fov);
    c.smoothUI = IniInt("Display", "SmoothUI", c.smoothUI);
    c.sharpBilinear = IniInt("Display", "SharpBilinear", c.sharpBilinear);
    c.sharpTexture = IniInt("Display", "SharpTexture", c.sharpTexture);
    c.sharpTextureStrength = IniInt("Display", "SharpTextureStrength", c.sharpTextureStrength);
    c.lightmapSmooth = IniInt("Display", "LightmapSmooth", c.lightmapSmooth);
    c.lightmapFilter = IniInt("Display", "LightmapFilter", c.lightmapFilter);
    { char tb[32]; IniStr("Display", "LightmapBlur", "0", tb, sizeof(tb)); c.lightmapBlur = (float)atof(tb); if (c.lightmapBlur < 0.f) c.lightmapBlur = 0.f; if (c.lightmapBlur > 100.f) c.lightmapBlur = 100.f; }
    { char tb[32]; IniStr("Display", "LightmapTonemap", "0", tb, sizeof(tb)); c.lightmapTonemap = (float)atof(tb); if (c.lightmapTonemap < 0.f) c.lightmapTonemap = 0.f; if (c.lightmapTonemap > 100.f) c.lightmapTonemap = 100.f; }
    c.lightmapDeband = IniInt("Display", "LightmapDeband", c.lightmapDeband);
    { char tb[32]; IniStr("Display", "SharpBilinearCap", "4.0", tb, sizeof(tb)); c.sharpBilinearCap = (float)atof(tb); if (c.sharpBilinearCap < 1.f) c.sharpBilinearCap = 1.f; if (c.sharpBilinearCap > 16.f) c.sharpBilinearCap = 16.f; }
    c.ambientOcclusion = IniInt("Display", "AmbientOcclusion", c.ambientOcclusion);
    c.aoStrength = IniInt("Display", "AOStrength", c.aoStrength);
    if (c.aoStrength < 0) c.aoStrength = 0; if (c.aoStrength > 300) c.aoStrength = 300;
    c.aoRadius = IniInt("Display", "AORadius", c.aoRadius);
    if (c.aoRadius < 4) c.aoRadius = 4; if (c.aoRadius > 200) c.aoRadius = 200;
    c.aoView = IniInt("Display", "AOViewOnly", 0);
    c.aoTranslucentSkip = IniInt("Display", "AOTranslucentSkip", c.aoTranslucentSkip);
    c.flashlightFix = IniInt("Display", "FlashlightFix", c.flashlightFix);
    c.flashlightView = IniInt("Display", "FlashlightView", c.flashlightView);
    if (c.flashlightView < 0) c.flashlightView = 0; if (c.flashlightView > 7) c.flashlightView = 7;
    c.loadingScreens = IniInt("Display", "LoadingScreens", c.loadingScreens);
    c.surface32 = IniInt("Display", "Surface32Bit", c.surface32);
    c.borderlessWork = IniInt("Display", "BorderlessWorkArea", c.borderlessWork);
    c.texture32 = IniInt("Display", "Texture32Bit", c.texture32);
    c.lightmap32 = IniInt("Display", "Lightmap32Bit", c.lightmap32);
    c.dither = IniInt("Display", "Dither", c.dither);
    c.sharpen = IniInt("Display", "Sharpen", c.sharpen);
    c.sharpenStrength = IniInt("Display", "SharpenStrength", c.sharpenStrength);
    {
        char tb[32];
        IniStr("Display", "GradeGamma", "1.0", tb, sizeof(tb)); c.gradeGamma = (float)atof(tb);
        IniStr("Display", "GradeLift", "0.0", tb, sizeof(tb)); c.gradeLift = (float)atof(tb);
        IniStr("Display", "GradeGain", "1.0", tb, sizeof(tb)); c.gradeGain = (float)atof(tb);
        IniStr("Display", "Exposure", "1.0", tb, sizeof(tb)); c.exposure = (float)atof(tb);
        c.toneMap = IniInt("Display", "ToneMap", c.toneMap);
    }
    c.colorGrade = IniInt("Display", "ColorGrade", c.colorGrade);
    c.vignette = IniInt("Display", "Vignette", c.vignette);
    c.fxaa = IniInt("Display", "Fxaa", c.fxaa);
    c.smaa = IniInt("Display", "Smaa", c.smaa);
    c.bloom = IniInt("Display", "Bloom", c.bloom);
    c.bloomView = IniInt("Display", "BloomView", c.bloomView);
    c.gameFixes = IniInt("Game", "Enabled", c.gameFixes);
    c.postEffects = IniInt("Game", "PostEffects", c.postEffects);
    c.overlays = IniInt("Game", "Overlays", c.overlays);
    c.gameplay = IniInt("Game", "Gameplay", c.gameplay);
    c.visualPatches = IniInt("Game", "VisualPatches", c.visualPatches);
    c.misc = IniInt("Game", "Misc", c.misc);
    c.debug = IniInt("Game", "Debug", c.debug);
    if (IniInt("QoL", "Enabled", 1) == 0) c.gameFixes = 0;   // legacy master alias ([QoL] Enabled predates [Game] Enabled as master)
    c.movieFix = IniInt("Game", "MovieFix", c.movieFix);
    c.allResolutions = IniInt("Game", "InGameResolutions", c.allResolutions);
    IniStr("Game", "MissionResolution", "game", c.missionRes, sizeof(c.missionRes));
    IniStr("Game", "MenuResolution", "game", c.menuRes, sizeof(c.menuRes));
    c.skipIntro = IniInt("Game", "SkipIntro", c.skipIntro);
    c.maxTexture = IniInt("Game", "MaxTextureSize", c.maxTexture);
    c.drawDistance = IniInt("Game", "DrawDistance", c.drawDistance);
    c.extraResolutions = IniInt("UI", "ExtraResolutions", c.extraResolutions);
    c.logLevel = IniInt("Debug", "LogLevel", c.logLevel);
    c.builtinShaders = IniInt("Debug", "BuiltInShaders", c.builtinShaders);
    if (c.msaa != 0 && c.msaa != 2 && c.msaa != 4 && c.msaa != 8) c.msaa = 0;
    if (c.anisotropy < 1) c.anisotropy = 1; if (c.anisotropy > 16) c.anisotropy = 16;
    if (c.renderScale < 25) c.renderScale = 25; if (c.renderScale > 200) c.renderScale = 200;
    // Feature categories: a category set to 0 forces original-game values for its
    // group here (install sites additionally check the category flags directly).
    // [Game] Enabled=0 (master) forces every category. Only the wrapper basics
    // above (fullscreen/output/window/vsync and the debug log settings) always
    // stay user-controlled. MovieFix is the one exception to the master switch:
    // it stays as configured (default on) because modern Windows cannot decode
    // the original movies and movie screens fail without it.
    auto vanillaPost = [&]() {
        c.msaa = 0; c.anisotropy = 1; c.renderScale = 100; c.mipmaps = 1; c.upscaleKernel = 0; c.mipBias = 0.f;
        c.smoothUI = 0; c.sharpBilinear = 0; c.sharpTexture = 0;
        c.lightmapFilter = 0; c.lightmapSmooth = 0; c.lightmapBlur = 0.f; c.lightmapTonemap = 0.f; c.lightmapDeband = 0;
        c.ambientOcclusion = 0; c.aoView = 0; c.aoTranslucentSkip = 0; c.flashlightFix = 0; c.flashlightView = 0;
        c.dither = 0; c.sharpen = 0; c.gradeGamma = 1.f; c.gradeLift = 0.f; c.gradeGain = 1.f; c.exposure = 1.f;
        c.toneMap = 0; c.colorGrade = 0; c.vignette = 0; c.fxaa = 0; c.smaa = 0; c.bloom = 0; c.bloomView = 0;
    };
    auto vanillaVisual = [&]() {
        c.loadingScreens = 0; c.surface32 = 0; c.borderlessWork = 0; c.texture32 = 0; c.lightmap32 = 0;
        c.allResolutions = 0; c.extraResolutions = 0;
        strcpy(c.missionRes, "game"); strcpy(c.menuRes, "game");
    };
    auto vanillaMisc = [&]() {   // small tweaks only (skip-intro, FOV, texture limit, draw distance)
        c.fov = 0; c.skipIntro = 0;
        c.maxTexture = 256; c.drawDistance = 1400;
    };
    auto vanillaDebug = [&]() { c.aoView = 0; c.bloomView = 0; c.flashlightView = 0; };   // debug views (the QoL console itself is gated at install)
    if (!c.gameFixes) { vanillaPost(); vanillaVisual(); vanillaMisc(); vanillaDebug(); c.chordCount = 0; }
    else {
        if (!c.postEffects) vanillaPost();
        if (!c.visualPatches) vanillaVisual();
        if (!c.misc) vanillaMisc();
        if (!c.debug) vanillaDebug();
        if (!c.gameplay) c.chordCount = 0;
    }
    // [Chords] parsing is deferred to ConfigParseChords() (first use from HookProc):
    // fopen/fgets of swat.cfg during DllMain (loader lock) crashed the process.
    if (c.windowW < 320) c.windowW = 320; if (c.windowH < 240) c.windowH = 240;
    Log("settings: fullscreen %d, output %dx%d, window %dx%d, vsync %d, msaa %d, anisotropy %d, renderscale %d%%, mipmaps %d, fov %d, smooth UI %d",
        c.fullscreen, c.outputW, c.outputH, c.windowW, c.windowH, c.vsync, c.msaa, c.anisotropy, c.renderScale, c.mipmaps, c.fov, c.smoothUI);
    Log("feature categories: master %d, post %d, overlays %d, gameplay %d, visual %d, misc %d, debug %d",
        c.gameFixes, c.postEffects, c.overlays, c.gameplay, c.visualPatches, c.misc, c.debug);
    if (!c.gameFixes) Log("QoL: disabled ([Game] Enabled=0) - vanilla pass-through, D3D11 wrapper + movie fix only");
}

// Chord storage (single source of truth): swat.cfg encoded lines (modIndex*256+keyVk,
// 1=Shift 2=Ctrl 3=Alt) replacing the action's plain line. The engine's loader skips
// codes >= 256 (and physical keys never produce them), so QoL owns encoded binds:
// hooks.cpp patches the engine bind for the action to a spare proxy key and synthesizes
// the proxy on chord press. Legacy [Chords] ini entries (Shift+E=usegeneric) are merged
// in at parse (cfg wins per action) and migrated into swat.cfg on the next cfg rewrite.
// Called lazily on first keydown/poll (fopen during DllMain crashed).
void ConfigParseChords() {
    Config& c = g_cfg;
    if (!c.gameFixes || !c.gameplay) return;
    if (c.chordCount > 0) return;
    auto keyVkOf = [](const char* s) -> int {
        if (!s || !*s) return 0;
        if (s[1] == 0) { char u = (char)toupper((unsigned char)s[0]); return (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') ? u : 0; }
        if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9' && !s[2]) return VK_F1 + (s[1] - '1');
        if ((s[0] == 'F' || s[0] == 'f') && s[1] == '1' && s[2] >= '0' && s[2] <= '2' && !s[3]) return VK_F10 + (s[2] - '0');
        if (!_stricmp(s, "SPACE")) return VK_SPACE;
        if (!_stricmp(s, "TAB")) return VK_TAB;
        if (!_stricmp(s, "ESCAPE")) return VK_ESCAPE;
        if (!_stricmp(s, "DELETE")) return VK_DELETE;
        if (!_stricmp(s, "HOME")) return VK_HOME;
        if (!_stricmp(s, "END")) return VK_END;
        if (!_stricmp(s, "PGUP")) return VK_PRIOR;
        if (!_stricmp(s, "PGDN")) return VK_NEXT;
        if (!_stricmp(s, "LEFT")) return VK_LEFT;
        if (!_stricmp(s, "RIGHT")) return VK_RIGHT;
        if (!_stricmp(s, "UP")) return VK_UP;
        if (!_stricmp(s, "DOWN")) return VK_DOWN;
        return 0;
    };
    static char bindNames[128][32];
    static int bindCodes[128];
    int bindN = 0;
    {
        char path[MAX_PATH]; _snprintf(path, sizeof(path), "%sswat.cfg", g_dir);
        FILE* f = fopen(path, "rb");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f) && bindN < 128) {
                char* eq = strchr(line, '=');
                if (!eq) continue;
                *eq = 0;
                char* v = eq + 1;
                v[strcspn(v, " \t\r\n")] = 0;
                int code = atoi(line);
                if (code > 0 && v[0]) { strncpy(bindNames[bindN], v, 31); bindNames[bindN][31] = 0; bindCodes[bindN] = code; bindN++; }
            }
            fclose(f);
        }
    }
    auto addChord = [&](int mod, int kv, const char* act, const char* how, const char* cmd = nullptr) {
        // one chord per action, one action per modifier+key (first wins); cmd chords have no action
        for (int k = 0; k < c.chordCount; k++) {
            if (!cmd && act[0] && !_stricmp(c.chords[k].action, act)) { Log("chords: %s ignored for %s (already has a chord) - %s", how, act, act); return; }
            if (c.chords[k].modVk == mod && c.chords[k].keyVk == kv) { Log("chords: %s ignored (combo already bound to %s)", how, c.chords[k].action[0] ? c.chords[k].action : c.chords[k].command); return; }
        }
        if (c.chordCount >= 16) { Log("chords: %s ignored (table full)", how); return; }
        Config::Chord& ch = c.chords[c.chordCount++];
        ch.modVk = mod; ch.keyVk = kv; ch.proxyVk = 0;   // proxy assigned by hooks.cpp at engine sync
        ch.combo[0] = 0; ch.command[0] = 0;
        if (cmd) strncpy(ch.command, cmd, sizeof(ch.command) - 1);
        else { strncpy(ch.action, act, 31); ch.action[31] = 0; }
        Log("chords: %s+%d = %s (%s)", mod == VK_SHIFT ? "Shift" : mod == VK_CONTROL ? "Ctrl" : "Alt", kv, cmd ? cmd : act, how);
    };
    // primary storage: cfg-encoded lines (code >= 256), replacing the plain line
    for (int j = 0; j < bindN; j++) {
        int code = bindCodes[j];
        if (code < 256) continue;
        int modIdx = code / 256, kv = code % 256;
        int mod = modIdx == 1 ? VK_SHIFT : modIdx == 2 ? VK_CONTROL : modIdx == 3 ? VK_MENU : 0;
        if (!mod || !kv) continue;
        addChord(mod, kv, bindNames[j], "cfg-encoded");
    }
    // legacy: [Chords] ini entries, migrated into the same table (cfg-encoded wins per action)
    static char sec[8192];
    DWORD sn = GetPrivateProfileSectionA("Chords", sec, sizeof(sec), g_iniPath);
    for (DWORD i = 0; i + 1 < sn; ) {
        const char* ln = sec + i;
        i += (DWORD)strlen(ln) + 1;
        if (!*ln || *ln == ';') continue;
        const char* eq = strchr(ln, '=');
        if (!eq) continue;
        char spec[48], act[160];
        _snprintf(spec, sizeof(spec), "%.*s", (int)(eq - ln), ln);
        _snprintf(act, sizeof(act), "%s", eq + 1);
        int mod = 0; const char* key = spec;
        if (!_strnicmp(spec, "Shift+", 6)) { mod = VK_SHIFT; key = spec + 6; }
        else if (!_strnicmp(spec, "Ctrl+", 5)) { mod = VK_CONTROL; key = spec + 5; }
        else if (!_strnicmp(spec, "Alt+", 4)) { mod = VK_MENU; key = spec + 4; }
        else continue;
        int kv = keyVkOf(key);
        if (!kv) { Log("chords: %s=%s unknown key - skipped", spec, act); continue; }
        if (!_strnicmp(act, "cmd:", 4)) {
            const char* cmd = act + 4;
            while (*cmd == ' ') cmd++;
            if (*cmd) addChord(mod, kv, "", "ini [Chords] cmd", cmd);
            continue;
        }
        addChord(mod, kv, act, "ini [Chords]");
    }
}

uint8_t* TestAddr(const char* name) {
    char env[32];
    return GetEnvironmentVariableA(name, env, sizeof(env)) ? (uint8_t*)(uintptr_t)strtoul(env, nullptr, 16) : nullptr;
}
