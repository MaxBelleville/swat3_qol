#include "common.h"
#include <stdio.h>
#include <stdarg.h>

Config g_cfg;
char g_dir[MAX_PATH];
char g_iniPath[MAX_PATH];
const char* g_baseName = "swat3d11";

static FILE* g_log = nullptr;
static CritSec g_logLock;

// Per-module log identity: the renderer (default) logs to swat3d11.log in the
// game folder; the ASI build (-DQOL_LOG_NAME/-DQOL_LOG_SUBDIR/-DQOL_LOG_TITLE)
// logs to plugins\SwatLastResortASI.log. The INI is shared (g_baseName) in both.
#ifndef QOL_LOG_NAME
#define QOL_LOG_NAME "swat3d11"
#endif
#ifndef QOL_LOG_SUBDIR
#define QOL_LOG_SUBDIR ""
#endif
#ifndef QOL_LOG_TITLE
#define QOL_LOG_TITLE "SWAT 3 Direct3D 11 renderer"
#endif

void LogInit() {
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    strcpy(g_dir, exe);
    char* sl = strrchr(g_dir, '\\'); if (sl) sl[1] = 0; else g_dir[0] = 0;
    _snprintf(g_iniPath, MAX_PATH, "%s%s.ini", g_dir, g_baseName);
    int level = GetPrivateProfileIntA("Debug", "LogLevel", 1, g_iniPath);
    SYSTEMTIME t; GetLocalTime(&t);
    if (level > 0) {
        // One log per launch: <name>-HHMMSS.log (a _N suffix keeps a same-second
        // name from a previous day/run from being overwritten).
        char path[MAX_PATH];
        _snprintf(path, MAX_PATH, "%s%s%s-%02d%02d%02d.log", g_dir, QOL_LOG_SUBDIR, QOL_LOG_NAME, t.wHour, t.wMinute, t.wSecond);
        for (int i = 1; i < 10 && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; i++)
            _snprintf(path, MAX_PATH, "%s%s%s-%02d%02d%02d_%d.log", g_dir, QOL_LOG_SUBDIR, QOL_LOG_NAME, t.wHour, t.wMinute, t.wSecond, i);
        g_log = fopen(path, "w");
    }
    Log("%s %s - %04d-%02d-%02d %02d:%02d - %s", QOL_LOG_TITLE, SWAT3D11_VERSION, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, exe);
}

// Independent of the log file: a plain marker file appended at each init step, so a crash
// between two log lines can still be located. Raw Win32 (no CRT) on purpose.
void QolMarker(const char* tag) {
    static bool first = true;
    char path[MAX_PATH];
    _snprintf(path, sizeof(path), "%sqol_marker.txt", g_dir);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           first ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    first = false;
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD n = 0;
    WriteFile(h, tag, (DWORD)strlen(tag), &n, nullptr);
    WriteFile(h, "\r\n", 2, &n, nullptr);
    CloseHandle(h);
}

// Milliseconds since process start, so the ASI log, the renderer log and
// the loader's WINMM.log can be interleaved precisely when hunting a crash.
static unsigned long LogStampMs() {
    static ULONGLONG create100ns = 0;
    if (!create100ns) {
        FILETIME ct, et, kt, ut;
        if (GetProcessTimes(GetCurrentProcess(), &ct, &et, &kt, &ut))
            create100ns = ((ULONGLONG)ct.dwHighDateTime << 32) | ct.dwLowDateTime;
    }
    if (!create100ns) return (unsigned long)GetTickCount64();
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG n = ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
    return (unsigned long)((n - create100ns) / 10000);
}
static void LogWrite(const char* fmt, va_list ap) {
    if (!g_log) return;
    Guard g(g_logLock);
    fprintf(g_log, "[%08lu] ", LogStampMs());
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
    IniStrL(sec, key, def, out, n);
}
void IniStrL(const char* sec, const char* key, const char* def, char* out, int n, const char* legSec1, const char* legKey1, const char* legSec2, const char* legKey2) {
    const char* secs[3] = {sec, legSec1, legSec2};
    const char* keys[3] = {key, legKey1 ? legKey1 : key, legKey2 ? legKey2 : key};
    for (int i = 0; i < 3; i++) {
        if (!secs[i]) continue;
        char tmp[256];
        GetPrivateProfileStringA(secs[i], keys[i], "", tmp, sizeof(tmp), g_iniPath);
        char* c = strchr(tmp, ';'); if (c) *c = 0;                       // trailing comment
        int len = (int)strlen(tmp);
        while (len && (tmp[len - 1] == ' ' || tmp[len - 1] == '\t')) tmp[--len] = 0;
        const char* s = tmp; while (*s == ' ' || *s == '\t') s++;
        if (*s) { strncpy(out, s, n - 1); out[n - 1] = 0; return; }
    }
    strncpy(out, def, n - 1); out[n - 1] = 0;
}
int IniIntL(const char* sec, const char* key, int def, const char* legSec1, const char* legKey1, const char* legSec2, const char* legKey2) {
    char buf[64];
    IniStrL(sec, key, "", buf, sizeof(buf), legSec1, legKey1, legSec2, legKey2);
    if (!buf[0]) return def;
    return atoi(buf);
}

// Changes one line of the settings file; everything else in it, comments included, stays.
// Windows adds a missing line at the end of its section.
void IniWrite(const char* sec, const char* key, const char* value) {
    if (!WritePrivateProfileStringA(sec, key, value, g_iniPath)) LogOnce("iniwrite", "could not save settings to %s (error %lu)", g_iniPath, GetLastError());
}
void IniWriteInt(const char* sec, const char* key, int value) { char b[16]; _snprintf(b, sizeof(b), "%d", value); b[15] = 0; IniWrite(sec, key, b); }

// Which menu variant the running swat.exe is, by the marker byte at file offset 721
// (the Last Resort launcher identifies its per-resolution exes the same way):
// 1=800x600, 2=1366x768, 3=1920x1080 hacked exes; 15=no-hacked-menu exe; 0=plain original.
int ExeVariantTier() {
    static int cached = -2;
    if (cached != -2) return cached;
    cached = -1;
    char path[MAX_PATH];
    if (!GetModuleFileNameA(nullptr, path, MAX_PATH)) return cached;
    FILE* f = fopen(path, "rb");
    if (!f) return cached;
    int v = -1;
    if (fseek(f, 721, SEEK_SET) == 0) v = fgetc(f);
    fclose(f);
    if (v == 1) cached = 800;
    else if (v == 2) cached = 1366;
    else if (v == 3) cached = 1920;
    else if (v == 0 || v == 15) cached = 0;
    return cached;
}

void ConfigLoad() {
    Config& c = g_cfg;
    c.fullscreen = IniInt("Display", "Fullscreen", c.fullscreen);
    c.outputW = IniInt("Display", "OutputWidth", c.outputW);
    c.outputH = IniInt("Display", "OutputHeight", c.outputH);
    c.windowW = IniInt("Display", "WindowWidth", c.windowW);
    c.windowH = IniInt("Display", "WindowHeight", c.windowH);
    c.vsync = IniInt("Display", "VSync", c.vsync);
    c.fpsLimit = IniInt("Display", "FrameLimit", c.fpsLimit);
    if (c.fpsLimit) { if (c.fpsLimit < 20) c.fpsLimit = 20; if (c.fpsLimit > 1000) c.fpsLimit = 1000; }
    c.msaa = IniIntL("PostEffects", "MSAA", c.msaa, "Display");
    c.anisotropy = IniIntL("PostEffects", "Anisotropy", c.anisotropy, "Display");
    c.renderScale = IniIntL("PostEffects", "RenderScale", c.renderScale, "Display");
    c.mipmaps = IniIntL("PostEffects", "Mipmaps", c.mipmaps, "Display");
    c.upscaleKernel = IniIntL("PostEffects", "UpscaleKernel", c.upscaleKernel, "Display");
    { char tb[32]; IniStrL("PostEffects", "MipBias", "0.0", tb, sizeof(tb), "Display"); c.mipBias = (float)atof(tb); if (c.mipBias < -2.f) c.mipBias = -2.f; if (c.mipBias > 2.f) c.mipBias = 2.f;
      _snprintf(tb, sizeof(tb), "%.2f", c.mipBias);   // per-class biases follow the global one when unset
      IniStrL("PostEffects", "MipBiasSmall", tb, tb, sizeof(tb), "Display"); c.mipBiasSmall = (float)atof(tb); if (c.mipBiasSmall < -2.f) c.mipBiasSmall = -2.f; if (c.mipBiasSmall > 2.f) c.mipBiasSmall = 2.f;
      _snprintf(tb, sizeof(tb), "%.2f", c.mipBias);
      IniStrL("PostEffects", "MipBiasLightmap", tb, tb, sizeof(tb), "Display"); c.mipBiasLightmap = (float)atof(tb); if (c.mipBiasLightmap < -2.f) c.mipBiasLightmap = -2.f; if (c.mipBiasLightmap > 2.f) c.mipBiasLightmap = 2.f; }
    c.forceMip0 = IniIntL("PostEffects", "ForceMip0", c.forceMip0, "Display");
    c.fov = IniIntL("Misc", "FieldOfView", c.fov, "Display");
    c.modernMenu = IniInt("Display", "ModernMenu", c.modernMenu);
    c.smoothUI = IniIntL("PostEffects", "SmoothUI", c.smoothUI, "Display");
    c.sharpBilinear = IniIntL("PostEffects", "SharpBilinear", c.sharpBilinear, "Display");
    c.sharpTexture = IniIntL("PostEffects", "SharpTexture", c.sharpTexture, "Display");
    c.sharpTextureStrength = IniIntL("PostEffects", "SharpTextureStrength", c.sharpTextureStrength, "Display");
    c.lightmapSmooth = IniIntL("PostEffects", "LightmapSmooth", c.lightmapSmooth, "Display");
    c.lightmapFilter = IniIntL("PostEffects", "LightmapFilter", c.lightmapFilter, "Display");
    { char tb[32]; IniStrL("PostEffects", "LightmapBlur", "0", tb, sizeof(tb), "Display"); c.lightmapBlur = (float)atof(tb); if (c.lightmapBlur < 0.f) c.lightmapBlur = 0.f; if (c.lightmapBlur > 100.f) c.lightmapBlur = 100.f; }
    { char tb[32]; IniStrL("PostEffects", "LightmapTonemap", "0", tb, sizeof(tb), "Display"); c.lightmapTonemap = (float)atof(tb); if (c.lightmapTonemap < 0.f) c.lightmapTonemap = 0.f; if (c.lightmapTonemap > 100.f) c.lightmapTonemap = 100.f; }
    c.lightmapDeband = IniIntL("PostEffects", "LightmapDeband", c.lightmapDeband, "Display");
    { char tb[32]; IniStrL("PostEffects", "SharpBilinearCap", "4.0", tb, sizeof(tb), "Display"); c.sharpBilinearCap = (float)atof(tb); if (c.sharpBilinearCap < 1.f) c.sharpBilinearCap = 1.f; if (c.sharpBilinearCap > 16.f) c.sharpBilinearCap = 16.f; }
    c.ambientOcclusion = IniIntL("PostEffects", "AmbientOcclusion", c.ambientOcclusion, "Display", "AmbientOcclusion", "Audio");
    c.aoStrength = IniIntL("PostEffects", "AOStrength", c.aoStrength, "Display", "AOStrength", "Audio");
    if (c.aoStrength < 0) c.aoStrength = 0; if (c.aoStrength > 300) c.aoStrength = 300;
    c.aoRadius = IniIntL("PostEffects", "AORadius", c.aoRadius, "Display", "AORadius", "Audio");
    if (c.aoRadius < 4) c.aoRadius = 4; if (c.aoRadius > 200) c.aoRadius = 200;
    c.aoView = IniIntL("PostEffects", "AOViewOnly", 0, "Display", "AOViewOnly", "Audio");
    c.aoTransparentDepth = IniIntL("PostEffects", "AOTransparentDepth", c.aoTransparentDepth, "Display");
    c.aoHalfRes = IniIntL("PostEffects", "AOHalfRes", c.aoHalfRes, "Display");
    if (c.aoHalfRes < 0) c.aoHalfRes = 0; if (c.aoHalfRes > 1) c.aoHalfRes = 1;
    c.aoFadeStart = IniIntL("PostEffects", "AOFadeStart", c.aoFadeStart, "Display");
    c.aoFadeEnd = IniIntL("PostEffects", "AOFadeEnd", c.aoFadeEnd, "Display");
    if (c.aoFadeStart < 0) c.aoFadeStart = 0; if (c.aoFadeStart > 20000) c.aoFadeStart = 20000;
    if (c.aoFadeEnd < 0) c.aoFadeEnd = 0; if (c.aoFadeEnd > 20000) c.aoFadeEnd = 20000;
    if (c.aoFadeEnd > 0 && c.aoFadeEnd < c.aoFadeStart) c.aoFadeEnd = c.aoFadeStart;
    c.aoShadowTint = IniIntL("PostEffects", "AOShadowTint", c.aoShadowTint, "Display");
    if (c.aoShadowTint < 0) c.aoShadowTint = 0; if (c.aoShadowTint > 100) c.aoShadowTint = 100;
    c.flashlightFix = IniIntL("PostEffects", "FlashlightFix", c.flashlightFix, "Display");
    c.flashlightView = IniIntL("PostEffects", "FlashlightView", c.flashlightView, "Display");
    if (c.flashlightView < 0) c.flashlightView = 0; if (c.flashlightView > 7) c.flashlightView = 7;
    c.loadingScreens = IniIntL("VisualPatches", "LoadingScreens", c.loadingScreens, "Display");
    c.borderlessWork = IniIntL("VisualPatches", "BorderlessWorkArea", c.borderlessWork, "Display");
    c.texture32 = IniIntL("VisualPatches", "Texture32Bit", c.texture32, "Display");
    IniStrL("VisualPatches", "Texture32Exclude", "", c.tex32Exclude, sizeof(c.tex32Exclude), "Display");
    c.menu32 = IniIntL("VisualPatches", "Menu32Bit", c.menu32, "Display");
    c.lightmap32 = IniIntL("VisualPatches", "Lightmap32Bit", c.lightmap32, "Display");
    c.dither = IniIntL("PostEffects", "Dither", c.dither, "Display");
    c.filmGrain = IniIntL("PostEffects", "FilmGrain", c.filmGrain, "Display");
    c.grainShadows = IniIntL("PostEffects", "GrainShadows", c.grainShadows, "Display");
    c.grainNoise = IniIntL("PostEffects", "GrainNoise", c.grainNoise, "Display");
    {
        char tb[32];
        IniStrL("PostEffects", "GrainSize", "1.0", tb, sizeof(tb), "Display"); c.grainSize = (float)atof(tb);
        IniStrL("PostEffects", "GrainResponse", "10.0", tb, sizeof(tb), "Display"); c.grainResponse = (float)atof(tb);
    }
    if (c.grainSize < 1.f) c.grainSize = 1.f; if (c.grainSize > 8.f) c.grainSize = 8.f;
    if (c.grainResponse < 0.f) c.grainResponse = 0.f; if (c.grainResponse > 64.f) c.grainResponse = 64.f;
    IniStrL("PostEffects", "LutFile", "", c.lutFile, sizeof(c.lutFile), "Display");
    c.lutPreset = IniIntL("PostEffects", "LutPreset", c.lutPreset, "Display");
    if (c.lutPreset < 0) c.lutPreset = 0; if (c.lutPreset > 4) c.lutPreset = 4;
    c.lutStrength = IniIntL("PostEffects", "LutStrength", c.lutStrength, "Display");
    if (c.lutStrength < 0) c.lutStrength = 0; if (c.lutStrength > 100) c.lutStrength = 100;
    c.sharpen = IniIntL("PostEffects", "Sharpen", c.sharpen, "Display");
    c.sharpenStrength = IniIntL("PostEffects", "SharpenStrength", c.sharpenStrength, "Display");
    {
        char tb[32];
        IniStrL("PostEffects", "GradeGamma", "1.0", tb, sizeof(tb), "Display"); c.gradeGamma = (float)atof(tb);
        IniStrL("PostEffects", "GradeLift", "0.0", tb, sizeof(tb), "Display"); c.gradeLift = (float)atof(tb);
        IniStrL("PostEffects", "GradeGain", "1.0", tb, sizeof(tb), "Display"); c.gradeGain = (float)atof(tb);
        IniStrL("PostEffects", "Exposure", "1.0", tb, sizeof(tb), "Display"); c.exposure = (float)atof(tb);
        c.toneMap = IniIntL("PostEffects", "ToneMap", c.toneMap, "Display");
    }
    c.colorGrade = IniIntL("PostEffects", "ColorGrade", c.colorGrade, "Display");
    c.vignette = IniIntL("PostEffects", "Vignette", c.vignette, "Display");
    c.fxaa = IniIntL("PostEffects", "Fxaa", c.fxaa, "Display");
    c.smaa = IniIntL("PostEffects", "Smaa", c.smaa, "Display");
    c.bloom = IniIntL("PostEffects", "Bloom", c.bloom, "Display");
    c.bloomView = IniIntL("PostEffects", "BloomView", c.bloomView, "Display");
    { char tb[32];
      IniStrL("PostEffects", "BloomThreshold", "0.40", tb, sizeof(tb), "Display"); c.bloomThreshold = (float)atof(tb);
      IniStrL("PostEffects", "BloomKnee", "0.25", tb, sizeof(tb), "Display"); c.bloomKnee = (float)atof(tb);
      IniStrL("PostEffects", "BloomStrength", "0.30", tb, sizeof(tb), "Display"); c.bloomStrength = (float)atof(tb);
      IniStrL("PostEffects", "BloomRadius", "1.0", tb, sizeof(tb), "Display"); c.bloomRadius = (float)atof(tb); }
    if (c.bloomThreshold < 0.f) c.bloomThreshold = 0.f; if (c.bloomThreshold > 4.f) c.bloomThreshold = 4.f;
    if (c.bloomKnee < 0.f) c.bloomKnee = 0.f; if (c.bloomKnee > 2.f) c.bloomKnee = 2.f;
    if (c.bloomStrength < 0.f) c.bloomStrength = 0.f; if (c.bloomStrength > 2.f) c.bloomStrength = 2.f;
    if (c.bloomRadius < 0.f) c.bloomRadius = 0.f; if (c.bloomRadius > 4.f) c.bloomRadius = 4.f;
    c.gameFixes = IniInt("Game", "Enabled", c.gameFixes);
    c.postEffects = IniIntL("PostEffects", "Enabled", c.postEffects, "Game", "PostEffects");
    c.overlays = IniIntL("Overlays", "Enabled", c.overlays, "Game", "Overlays");
    c.gameplay = IniIntL("Gameplay", "Enabled", c.gameplay, "Game", "Gameplay");
    c.visualPatches = IniIntL("VisualPatches", "Enabled", c.visualPatches, "Game", "VisualPatches");
    c.misc = IniIntL("Misc", "Enabled", c.misc, "Game", "Misc");
    c.debug = IniIntL("Debug", "Enabled", c.debug, "Game", "Debug");
    c.lastResort = IniInt("LastResort", "Enabled", 1);
    if (c.lastResort != 0) { int a = IniInt("LastResort", "Enable", 1); if (a == 0) c.lastResort = 0; }   // singular alias
    if (c.lastResort < 0) c.lastResort = 1;   // legacy tri-state -1 (leave alone) now means mount
    if (c.lastResort > 1) c.lastResort = 1;
    if (IniInt("QoL", "Enabled", 1) == 0) c.gameFixes = 0;   // legacy master alias ([QoL] Enabled predates [Game] Enabled as master)
    c.movieFix = IniInt("Game", "MovieFix", c.movieFix);
    c.allResolutions = IniIntL("VisualPatches", "InGameResolutions", c.allResolutions, "Game");
    IniStrL("VisualPatches", "MissionResolution", "game", c.missionRes, sizeof(c.missionRes), "Game");
    IniStrL("LastResort", "MenuResolution", "game", c.menuRes, sizeof(c.menuRes), "VisualPatches", nullptr, "Game");
    c.skipIntro = IniIntL("Misc", "SkipIntro", c.skipIntro, "Game");
    c.maxTexture = IniIntL("Misc", "MaxTextureSize", c.maxTexture, "Game");
    c.drawDistance = IniIntL("Misc", "DrawDistance", c.drawDistance, "Game");
    c.bloodWall = IniIntL("Misc.Blood", "WallSplatter", c.bloodWall, "Blood");
    c.bloodOfficers = IniIntL("Misc.Blood", "IncludeOfficers", c.bloodOfficers, "Blood");
    c.bloodExtra = IniIntL("Misc.Blood", "ExtraSplats", c.bloodExtra, "Blood");
    c.bloodBig = IniIntL("Misc.Blood", "BigSplat", c.bloodBig, "Blood");
    c.fogScale = IniIntL("PostEffects", "FogScale", c.fogScale, "Display");
    if (c.fogScale < 0) c.fogScale = 0; if (c.fogScale > 300) c.fogScale = 300;
    c.forcePoint = IniIntL("Debug", "ForcePointFilter", c.forcePoint, "Display");
    c.aiSuspectTime = IniIntL("Gameplay.AI", "SuspectTime", c.aiSuspectTime, "Gameplay");
    c.aiOfficerTime = IniIntL("Gameplay.AI", "OfficerTime", c.aiOfficerTime, "Gameplay");
    c.aiViewRange = IniIntL("Gameplay.AI", "ViewRange", c.aiViewRange, "Gameplay");
    c.aiReactShort = IniIntL("Gameplay.AI", "ReactionShort", c.aiReactShort, "Gameplay");
    c.aiReactMed = IniIntL("Gameplay.AI", "ReactionMed", c.aiReactMed, "Gameplay");
    if (c.aiViewRange < 0) c.aiViewRange = 0; if (c.aiViewRange > 20000) c.aiViewRange = 20000;
    if (c.aiReactShort < 0) c.aiReactShort = 0; if (c.aiReactShort > 20000) c.aiReactShort = 20000;
    if (c.aiReactMed < 0) c.aiReactMed = 0; if (c.aiReactMed > 20000) c.aiReactMed = 20000;
    c.aiSoundUnits = IniIntL("Gameplay.AI", "SoundDecayUnits", c.aiSoundUnits, "Gameplay");
    c.aiSoundDecay = IniIntL("Gameplay.AI", "SoundDecayPerSecond", c.aiSoundDecay, "Gameplay");
    c.aiRememberSound = IniIntL("Gameplay.AI", "RememberSound", c.aiRememberSound, "Gameplay");
    c.aiFlashThreat = IniIntL("Gameplay.AI", "FlashbangThreat", c.aiFlashThreat, "Gameplay");
    c.aiYellThreat = IniIntL("Gameplay.AI", "YellThreat", c.aiYellThreat, "Gameplay");
    c.suspectWeapon = IniIntL("Gameplay.AISpawn", "SuspectWeapon", c.suspectWeapon, "Gameplay.AIWeapons", "SuspectWeapon", "Gameplay", "SuspectWeapon");
    c.suspectWeapon2 = IniIntL("Gameplay.AISpawn", "SuspectWeapon2", c.suspectWeapon2, "Gameplay.AIWeapons", "SuspectWeapon2", "Gameplay", "SuspectWeapon2");
    if (c.suspectWeapon < -1) c.suspectWeapon = -1; if (c.suspectWeapon > 255) c.suspectWeapon = 255;
    if (c.suspectWeapon2 < -1) c.suspectWeapon2 = -1; if (c.suspectWeapon2 > 255) c.suspectWeapon2 = 255;
    c.charStartPick = IniIntL("Gameplay.AISpawn", "CharStartPick", c.charStartPick, "Gameplay.AIWeapons", "CharStartPick", "Gameplay", "CharStartPick");
    c.suspectCount = IniIntL("Gameplay.AISpawn", "SuspectCount", c.suspectCount, "Gameplay");
    c.civilianCount = IniIntL("Gameplay.AISpawn", "CivilianCount", c.civilianCount, "Gameplay");
    if (c.suspectCount < -1) c.suspectCount = -1; if (c.suspectCount > 50) c.suspectCount = 50;
    if (c.civilianCount < -1) c.civilianCount = -1; if (c.civilianCount > 50) c.civilianCount = 50;
    {   // TextureMode preset (applied over the filter knobs above)
        char tb[32];
        IniStrL("PostEffects", "TextureMode", "custom", tb, sizeof(tb), "Display");
        if (!lstrcmpiA(tb, "retro")) { c.forcePoint = 1; c.mipmaps = 1; c.forceMip0 = 0; }
        else if (!lstrcmpiA(tb, "classic")) { c.forcePoint = 0; c.anisotropy = 1; c.mipmaps = 1; c.forceMip0 = 0; }
        else if (!lstrcmpiA(tb, "smooth")) { c.forcePoint = 0; c.anisotropy = 16; c.mipmaps = 1; c.forceMip0 = 0; }
    }
    c.argConsole = IniInt("Arguments", "Console", c.argConsole);
    c.argNoIntro = IniInt("Arguments", "NoIntro", c.argNoIntro);
    c.argHandsUp = IniInt("Arguments", "HandsUp", c.argHandsUp);
    c.argPaintball = IniInt("Arguments", "Paintball", c.argPaintball);
    c.argModem = IniInt("Arguments", "Modem", c.argModem);
    c.argWindow = IniInt("Arguments", "Window", c.argWindow);
    c.argFullscreen = IniInt("Arguments", "Fullscreen", c.argFullscreen);
    c.argHiResTex = IniInt("Arguments", "HiResTex", c.argHiResTex);
    c.argLowResTex = IniInt("Arguments", "LowResTex", c.argLowResTex);
    c.argNoAI = IniInt("Arguments", "NoAI", c.argNoAI);
    c.argBlMaps = IniInt("Arguments", "BlMaps", c.argBlMaps);
    c.argWonUnreliable = IniInt("Arguments", "WonUnreliable", c.argWonUnreliable);
    IniStr("Arguments", "Script", "", c.argScript, sizeof(c.argScript));
    IniStr("Arguments", "Map", "", c.argMap, sizeof(c.argMap));
    IniStr("Arguments", "PtFile", "", c.argPtFile, sizeof(c.argPtFile));
    IniStr("Arguments", "Resolution", "", c.argResolution, sizeof(c.argResolution));
    { int sd = IniInt("Arguments", "Seed", -1); c.argSeedSet = sd >= 0; c.argSeed = sd >= 0 ? (unsigned)sd : 0; }
    c.argEditPrompts = IniInt("Arguments", "EditPrompts", c.argEditPrompts);
    c.argMonoLMaps = IniInt("Arguments", "MonoLMaps", c.argMonoLMaps);
    c.argNoMultitex = IniInt("Arguments", "NoMultitex", c.argNoMultitex);
    IniStr("Arguments", "OfficerName", "", c.argOfficerName, sizeof(c.argOfficerName));
    IniStrL("Display", "ScreenSize", "", c.argScreenSize, sizeof(c.argScreenSize), "Arguments");   // [Display] now; old inis keep it in [Arguments]
    c.argNoP2P = IniInt("Arguments", "NoP2P", c.argNoP2P);
    IniStr("Arguments", "Host", "", c.argHost, sizeof(c.argHost));
    c.argDeathmatch = IniInt("Arguments", "Deathmatch", c.argDeathmatch);
    c.extraResolutions = IniIntL("VisualPatches", "ExtraResolutions", c.extraResolutions, "UI");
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
        c.msaa = 0; c.anisotropy = 1; c.renderScale = 100; c.mipmaps = 1; c.upscaleKernel = 0; c.mipBias = 0.f; c.mipBiasSmall = 0.f; c.mipBiasLightmap = 0.f; c.forceMip0 = 0;
        c.smoothUI = 0; c.sharpBilinear = 0; c.sharpTexture = 0;
        c.lightmapFilter = 0; c.lightmapSmooth = 0; c.lightmapBlur = 0.f; c.lightmapTonemap = 0.f; c.lightmapDeband = 0;
        c.ambientOcclusion = 0; c.aoView = 0; c.aoTransparentDepth = 0; c.flashlightFix = 0; c.flashlightView = 0;
        c.dither = 0; c.filmGrain = 0; c.sharpen = 0; c.gradeGamma = 1.f; c.gradeLift = 0.f; c.gradeGain = 1.f; c.exposure = 1.f;
        c.lutFile[0] = 0; c.lutPreset = 0;
        c.toneMap = 0; c.colorGrade = 0; c.vignette = 0; c.fxaa = 0; c.smaa = 0; c.bloom = 0; c.bloomView = 0;
    };
    auto vanillaVisual = [&]() {
        c.loadingScreens = 0; c.borderlessWork = 0; c.texture32 = 0; c.menu32 = 0; c.lightmap32 = 0;
        c.allResolutions = 0; c.extraResolutions = 0;
        strcpy(c.missionRes, "game");   // menuRes is Last Resort-owned ([LastResort] MenuResolution), not VisualPatches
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
    // [Arguments] load-time overrides (explicit switches win over the keys they mirror;
    // runtime ones -console/-noai/-modem/... are applied in frontend BeginScene/PresentFrame)
    if (c.argNoIntro) c.skipIntro = 1;
    if (c.argHiResTex) c.maxTexture = 2048;
    if (c.argLowResTex) c.maxTexture = 256;
    if (c.argWindow) c.fullscreen = 0;
    if (c.argFullscreen) c.fullscreen = 1;
    if (c.argResolution[0]) {
        int rw = 0, rh = 0;
        if (sscanf(c.argResolution, "%dx%d", &rw, &rh) == 2 && rw >= 640 && rh >= 480 && rw <= 2048 && rh <= 2048)
            strncpy(c.missionRes, c.argResolution, sizeof(c.missionRes) - 1), c.missionRes[sizeof(c.missionRes) - 1] = 0;
    }
    // Unset ScreenSize means "game": one knob, the game decides (the legacy
    // Resolution/MissionResolution/[LastResort] MenuResolution knobs no longer
    // get a say when the user did not pick a size).
    if (!c.argScreenSize[0]) strcpy(c.argScreenSize, "game");
    if (c.argScreenSize[0]) {   // -screensize <w> <h> (two ints natively; WxH/game/desktop here) - wins over Resolution/MissionResolution
        // Menu art tier by width (nearest of the three Last Resort menu sizes), unless
        // [LastResort] MenuResolution was explicitly set to a size.
        bool menuExplicit = !(!c.menuRes[0] || !_stricmp(c.menuRes, "game"));
        auto menuTier = [&](int w) { return w < 1083 ? "800x600" : w < 1643 ? "1366x768" : "1920x1080"; };
        if (!_stricmp(c.argScreenSize, "game")) {
            // No size override from ScreenSize: game decides (legacy MissionResolution/
            // Resolution still apply to missions; menuRes from [LastResort] stands,
            // including its Last-Resort-aware game branch in PatchMenuResolution)
            strncpy(c.missionRes, "game", sizeof(c.missionRes) - 1), c.missionRes[sizeof(c.missionRes) - 1] = 0;
            strncpy(c.menuRes, "game", sizeof(c.menuRes) - 1), c.menuRes[sizeof(c.menuRes) - 1] = 0;   // single knob: game overrides an explicit MenuResolution too (LR forcing suppressed in PatchMenuResolution)
        } else if (!_stricmp(c.argScreenSize, "lr") || !_stricmp(c.argScreenSize, "lastresort")) {
            c.argLR = 1;   // follow the launcher's exe-variant tier (marker byte), like the LR launcher itself
            int vt = ExeVariantTier();
            const char* tier = vt == 800 ? "800x600" : vt == 1366 ? "1366x768" : vt == 1920 ? "1920x1080" : "game";
            strncpy(c.menuRes, tier, sizeof(c.menuRes) - 1), c.menuRes[sizeof(c.menuRes) - 1] = 0;
        } else if (!_stricmp(c.argScreenSize, "desktop")) {
            c.argSSW = GetSystemMetrics(SM_CXSCREEN); c.argSSH = GetSystemMetrics(SM_CYSCREEN);
            if (!menuExplicit) strncpy(c.menuRes, menuTier(c.argSSW), sizeof(c.menuRes) - 1), c.menuRes[sizeof(c.menuRes) - 1] = 0;
        } else {
            int rw = 0, rh = 0;
            if (sscanf(c.argScreenSize, "%dx%d", &rw, &rh) == 2 && rw >= 640 && rh >= 480 && rw <= 2048 && rh <= 2048) {
                c.argSSW = rw; c.argSSH = rh;
                if (!menuExplicit) strncpy(c.menuRes, menuTier(rw), sizeof(c.menuRes) - 1), c.menuRes[sizeof(c.menuRes) - 1] = 0;
            }
        }
    }
    if (c.argConsole || c.argNoIntro || c.argHandsUp || c.argPaintball || c.argModem || c.argWindow || c.argFullscreen ||
        c.argHiResTex || c.argLowResTex || c.argNoAI || c.argBlMaps || c.argWonUnreliable ||
        c.argScript[0] || c.argMap[0] || c.argPtFile[0] || c.argResolution[0] ||
        c.argSeedSet || c.argEditPrompts || c.argMonoLMaps || c.argNoMultitex || c.argOfficerName[0] ||
        c.argScreenSize[0] || c.argNoP2P || c.argHost[0] || c.argDeathmatch)
        Log("arguments: console %d nointro %d handsup %d paintball %d modem %d window %d fullscreen %d hires %d lowres %d noai %d blmaps %d wonunrel %d script '%s' map '%s' ptfile '%s' resolution '%s' seed %s%u editprompts %d monolmaps %d nomultitex %d officername '%s' screensize '%s' nop2p %d host '%s' deathmatch %d",
            c.argConsole, c.argNoIntro, c.argHandsUp, c.argPaintball, c.argModem, c.argWindow, c.argFullscreen,
            c.argHiResTex, c.argLowResTex, c.argNoAI, c.argBlMaps, c.argWonUnreliable,
            c.argScript, c.argMap, c.argPtFile, c.argResolution, c.argSeedSet ? "" : "(off)", c.argSeed,
            c.argEditPrompts, c.argMonoLMaps, c.argNoMultitex, c.argOfficerName,
            c.argScreenSize, c.argNoP2P, c.argHost, c.argDeathmatch);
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
    DWORD sn = GetPrivateProfileSectionA("Gameplay.Chords", sec, sizeof(sec), g_iniPath);
    if (!sn) sn = GetPrivateProfileSectionA("Chords", sec, sizeof(sec), g_iniPath);   // legacy section name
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
            if (*cmd) addChord(mod, kv, "", "ini [Gameplay.Chords] cmd", cmd);
            continue;
        }
        addChord(mod, kv, act, "ini [Gameplay.Chords]");
    }
}

uint8_t* TestAddr(const char* name) {
    char env[32];
    return GetEnvironmentVariableA(name, env, sizeof(env)) ? (uint8_t*)(uintptr_t)strtoul(env, nullptr, 16) : nullptr;
}
