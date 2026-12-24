// Shared basics: settings (swat3d11.ini), log file, small containers (no C++ runtime library).
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define SWAT3D11_VERSION "0.17.0"

// ---- settings ---------------------------------------------------------------------------------
struct Config {
    // [Game] feature categories (each 0 disables its whole group; Enabled=0 disables all):
    int postEffects = 1;   // visual effects pipeline (scaling, AA, AO, bloom, sharpen, grade, lightmap/texture enhancements, flashlight)
    int overlays = 1;      // on-screen overlays (nametags, arrest prompt, command menu, qol_cells)
    int gameplay = 1;      // gameplay tweaks (quick restrain, team yield, speech occlusion, key chords)
    int visualPatches = 1; // presentation patches (loading-screen stretch, 32-bit modes, resolution forcing/lists, borderless work area)
    int misc = 1;          // small tweaks (skip intro, field of view, texture limit, draw distance)
    int debug = 1;         // QoL console + commands, console editing fixes, debug views, F11 trace
    int lastResort = 1;    // [LastResort] Enabled: 1 = mount Last Resort, 0 = unmount it (the ASI always owns Swat.ini while it runs; the launcher's setting only matters without the ASI)
    // [Display]
    int fullscreen = 1;
    int outputW = 0, outputH = 0;          // 0 = monitor size
    int windowW = 1280, windowH = 720;
    int vsync = 1;
    int fpsLimit = 0;                      // frames per second, 0 = no limit (renderer Present)
    int msaa = 0;
    int anisotropy = 8;
    int renderScale = 150;                 // percent of output-fit size to render at: < 100 upscales (spatial filter), > 100 supersamples and downsamples (150 = shipped default; costs ~nothing on a 1999 game)
    int mipmaps = 1;
    int upscaleKernel = 0;                // spatial upscale (RenderScale < 100): 0 = Catmull-Rom, 1 = Lanczos-2 (sharper)
    float mipBias = 0.f;                   // sampler LOD bias: negative = sharper textures at distance (can shimmer)
    float mipBiasSmall = 0.f;              // LOD bias for small stage-0 textures (<=128px: decals, sprites); defaults to mipBias when unset in ini
    float mipBiasLightmap = 0.f;           // LOD bias for stage-1 lightmap pages; defaults to mipBias when unset in ini
    int forceMip0 = 0;                     // clamp MaxLOD to 0: always the full-resolution mip (sharp at distance, shimmers)
    int fov = 0;                           // horizontal degrees, 0 = game default
    int modernMenu = 1;                    // redrawn main menu, when swat3d11_menu.jpg is there (ASI shell)
    int smoothUI = 1;
    int sharpBilinear = 0;                // sharp-bilinear magnification of 3D textures (crisp texels, no halo)
    float sharpBilinearCap = 4.f;         // max sharpening (pixels per texel treated as fully sharp), 1..16
    int sharpTexture = 0;                 // texture-space unsharp on stage 0 of 3D draws (magnified texels only)
    int sharpTextureStrength = 50;        // percent
    int lightmapFilter = 1;              // force linear/aniso+clamp lightmap sampling (0 = leave the game's own filter)
    int lightmapSmooth = 0;                // bicubic upsample of lightmaps (smoother gradients, clamped)
    float lightmapBlur = 0.f;              // gaussian soften of lightmaps at sample time, percent
    float lightmapTonemap = 0.f;           // filmic curve on the lightmap product, percent (lifts dark areas)
    int lightmapDeband = 0;               // ordered noise proportional to the lightmap's local step (kills 5/6-bit bands)
    int ambientOcclusion = 1;              // soft shading where surfaces meet
    int aoStrength = 100;                  // percent
    int aoRadius = 14;                     // game units (about inches; small radius keeps distant translucent quads out of reach)
    int aoView = 0;                        // 1 = show only the shading (to see what it does)
    int aoTransparentDepth = 1;            // let transparent 3D surfaces (doors, glass, models) write the AO distance buffer too
    int aoHalfRes = 1;                     // compute AO at half resolution, upsample with a wider bilateral gather
    int aoFadeStart = 500;                 // distance fade (game units): AO starts fading out here, 0 = off
    int aoFadeEnd = 1500;                  // ...and is gone by here
    int aoShadowTint = 60;                 // percent: cool ambient tint in deep occlusion (0 = neutral grey multiply)
    int flashlightFix = 0;                 // per-pixel player flashlight (sharper pool)
    int flashlightView = 0;                // debug view: 0 normal, 1 sharp term only, 2 subtracted term only, 3 difference (red/blue), 4 texture scale only, 5 game diffuse only, 6 game specular only, 7 stage-1 lightmap texture only
    int loadingScreens = 1;                // stretch top-left 1:1 loading-screen blits to the full virtual screen
    int borderlessWork = 0;                // fullscreen window fills the work area instead of covering the taskbar
    int texture32 = 0;                     // experimental: textures (incl. lightmap pages) 32-bit 8888, display stays 16-bit
    char tex32Exclude[160] = "";            // comma list of WxH sizes kept 16-bit (bisect Texture32Bit artefacts)
    int menu32 = 0;                        // experimental: sprite/menu bitmaps 32-bit 8888 (display stays 16-bit)
    int lightmap32 = 0;                    // experimental: lightmap page texels written as 8888 (patched converter loop)
    int dither = 1;                        // ordered dither on the final present (breaks up 565 banding)
    int filmGrain = 0;                     // animated luma noise on the final present
    int grainShadows = 1;                   // 1 = stronger grain in the darks, 0 = uniform
    float grainSize = 1.f;                  // noise cell size in output pixels (1 = per pixel)
    float grainResponse = 10.f;              // amplitude in 8-bit steps at full weight
    int grainNoise = 1;                    // 1 = interleaved gradient noise (blue-noise-ish), 0 = white hash
    char lutFile[260] = "";                 // [PostEffects] LutFile: .cube 3D LUT (wins over LutPreset)
    int lutPreset = 0;                     // 0 = none, 1 = warm, 2 = cool, 3 = noir, 4 = film
    int lutStrength = 100;                 // LUT mix in percent (0..100)
    int sharpen = 0;                       // CAS-lite sharpen on the final present at native scale (RenderScale=100)
    int sharpenStrength = 35;             // sharpen strength in percent (low-res textures need more)
    float gradeGamma = 1.f;               // present grade: gamma (1 = off)
    float gradeLift = 0.f;                //             lift (added before gamma)
    float gradeGain = 1.f;                //             gain (multiplied before lift)
    float exposure = 1.f;                 // present exposure (multiplied in before the tone curve)
    int toneMap = 0;                     // 1 = filmic (ACES) tone curve on the present (fake HDR)
    int colorGrade = 0;                    // present colour grade: saturation 1.15 + contrast 1.06
    int vignette = 0;                      // present vignette (multiplicative, gently: corners ~0.88)
    int fxaa = 0;                          // FXAA-style single-pass AA on the scene RT (native scale only)
    int smaa = 1;                         // SMAA 1x instead of FXAA (needs the area/search LUTs; native scale only)
    int bloom = 1;                         // bloom on the scene RT (bright pass + downsample/blur/upsample chain, added in present)
    int bloomView = 0;                     // debug: 1 = final bloom, 2 = bright pass, 3 = quarter-res blur (needs Bloom=1)
    float bloomThreshold = 0.40f;           // bright-pass luma threshold
    float bloomKnee = 0.25f;                // soft-knee width around the threshold (0 = hard cut)
    float bloomStrength = 0.30f;            // how much of the bloom chain is added in the present
    float bloomRadius = 1.0f;               // weight of the coarser mips when upsampling (higher = wider glow)
    // Modifier chords: storage is swat.cfg encoded lines (modIndex*256+keyVk, 1=Shift 2=Ctrl
    // 3=Alt) REPLACING the action's plain line, plus legacy [Chords] ini entries merged at
    // parse. The engine ignores codes >= 256, so QoL (hooks.cpp) patches the engine's bind
    // for the action to a spare proxy key code and synthesizes that on chord press.
    struct Chord { int modVk, keyVk, proxyVk; char action[32]; char combo[32]; char command[128]; };   // combo = "Shift+E" (patched into game's key-name table for proxyVk); command non-empty = bucket-command chord (no action/codes entry)
    Chord chords[16];
    int chordCount = 0;
    // [Game]
    int gameFixes = 1;
    int movieFix = 1;
    int allResolutions = 1;
    char missionRes[32] = "game";
    char menuRes[32] = "game";
    int skipIntro = 0;
    int maxTexture = 2048;
    int drawDistance = 2800;
    int bloodWall = 1;          // [Misc.Blood] WallSplatter: wall blood behind shot people (engine does suspects; QoL adds officers)
    int bloodOfficers = 1;      // [Misc.Blood] IncludeOfficers
    int bloodExtra = 3;         // [Misc.Blood] ExtraSplats: extra jittered wall splats per blood hit (suspects + officers)
    int bloodBig = 1;           // [Misc.Blood] BigSplat: add a large rotated bleed_preplaced splat (6in sprite) per hit
    int fogScale = 100;         // [PostEffects] FogScale percent: 100 = the game's fog, 0 = none, >100 = denser
    int aiSuspectTime = 0;      // [Gameplay.AI] SuspectTime: override AISuspectTime (engine+0x680) at mission entry, 0 = leave
    int aiOfficerTime = 0;      // [Gameplay.AI] OfficerTime: override AIOfficerTime (engine+0x67C) at mission entry, 0 = leave
    int aiViewRange = 0;       // [Gameplay.AI] ViewRange: AI MaxViewRange in world units (game 1000), 0 = leave
    int aiReactShort = 0;      // [Gameplay.AI] ReactionShort: near reaction range (game 250), 0 = leave
    int aiReactMed = 0;        // [Gameplay.AI] ReactionMed: medium reaction range (game 750), 0 = leave
    int aiSoundUnits = 0;     // SoundDecayUnits: world units per sound decay step (game 75), 0 = leave
    int aiSoundDecay = 0;     // SoundDecayPerSecond: decay per second (game 5), 0 = leave
    int aiRememberSound = 0;  // RememberSound: how long AI remembers a sound (game -100), 0 = leave
    int aiFlashThreat = 0;    // FlashbangThreat: stimulus threat of a flashbang (game 150), 0 = leave
    int aiYellThreat = 0;     // YellThreat: threat of yelling at a suspect (game 45), 0 = leave
    int suspectWeapon = -1;   // [Gameplay.AISpawn] SuspectWeapon: primary weapon index for spawned suspects (-1 = keep the variant's)
    int suspectWeapon2 = -1;  // SuspectWeapon2: secondary weapon index (-1 = keep)
    int charStartPick = -1;   // CharStartPick: variant pick for duplicate char_start groups (-1 = mission random, 0 = first, -2 = last, N = index clamped)
    int suspectCount = -1;    // SuspectCount: mission-wide suspect char_start groups (-1 = mission default, 0 = none, N = at most N)
    int civilianCount = -1;   // CivilianCount: mission-wide civilian/hostage char_start groups (-1 = mission default, 0 = none, N = at most N)
    int forcePoint = 0;         // [Debug] ForcePointFilter: nearest sampling, no aniso (sampling A/B test)
    // [PostEffects] TextureMode preset applied over the filter knobs: retro = point + mips,
    // classic = plain filtering, smooth = aniso-16 + trilinear, custom = the knobs as-is.
    // [Arguments] - equivalents of the classic swat.exe command-line switches
    // (furrycat commandline.html), applied from the ini instead of a shortcut.
    // Load-time ones override the matching ini keys above when set.
    int argConsole = 0;         // -console: enable the engine console from startup
    int argNoIntro = 0;         // -nointro
    int argHandsUp = 0;         // -handsup: exec "handsup" on mission entry
    int argPaintball = 0;       // -paintball: exec "paintball" on mission entry
    int argModem = 0;           // -modem <limit>: decal limit on mission entry (0 = off, engine default 100)
    int argWindow = 0;          // -window: windowed (see [Display] for size)
    int argFullscreen = 0;      // -fullscreen (wins over -window when both set)
    int argHiResTex = 0;        // -hirestex: MaxTextureSize 2048
    int argLowResTex = 0;       // -lowrestex: MaxTextureSize 256 (wins over hirestex)
    int argNoAI = 0;            // -noai: AI movement/reaction flag on mission entry (like qol_noai)
    int argBlMaps = 0;          // -blmaps: exec "blmaps" on mission entry (mapper tool)
    int argWonUnreliable = 0;   // -wonunreliable (multiplayer only; like qol_wonunreliable)
    char argScript[128] = "";   // -script <file>: run once at startup
    char argMap[64] = "";       // -map <map>: exec "single <map>" at startup
    char argPtFile[128] = "";   // -ptfile <file>: exec on mission entry (mapper tool)
    char argResolution[32] = "";// -resolution <WxH>: broken in the engine; QoL honors it as mission resolution
    int argSeedSet = 0;         // -seed <n> present in ini
    unsigned argSeed = 0;       // -seed <n>: reseeds the engine RNG at first present
    int argEditPrompts = 0;     // -editprompts: prompt editing enabled (engine global SWAT_G_EDIT_PROMPTS)
    int argMonoLMaps = 0;       // -monolmaps: monochrome lightmaps in the shader
    int argNoMultitex = 0;      // -nomultitex: stage 1 (lightmap multiply) disabled in the game pipe
    char argOfficerName[64] = "";// -officername <name>: renames the player officer's wrapper name (engine's own field is a dead store)
    char argScreenSize[32] = "";// -screensize <w> <h>: the engine's working resolution switch (furrycat documented a nonexistent -resolution); QoL honors as mission resolution
    int argNoP2P = 0;           // -nop2p: global SWAT_G_NO_P2P (like qol_nop2p)
    char argHost[64] = "";      // -host <map>: exec "start host <map>" at startup
    int argDeathmatch = 0;      // -deathmatch: eng+0x794 on mission entry
    int argLR = 0;              // ScreenSize=lr/lastresort: follow the launcher's exe-variant tier
    int argSSW = 0, argSSH = 0; // ScreenSize resolved to pixels for the native display-size fields (0 = none)
    // [UI]
    int extraResolutions = 1;
    // [Debug]
    int logLevel = 1;
    int builtinShaders = 0;
};
extern Config g_cfg;
extern char g_dir[MAX_PATH];               // game folder, with trailing backslash
extern char g_iniPath[MAX_PATH];
extern const char* g_baseName;             // "swat3d11"
void ConfigLoad();
void ConfigParseChords();   // lazy [Chords] resolution (first keydown; fopen in DllMain crashed)
int IniInt(const char* sec, const char* key, int def);
void IniStr(const char* sec, const char* key, const char* def, char* out, int n);
void IniWrite(const char* sec, const char* key, const char* value);   // one line of swat3d11.ini, rest untouched
void IniWriteInt(const char* sec, const char* key, int value);
int ExeVariantTier();   // running swat.exe's menu variant by marker byte at file offset 721: 800/1366/1920, 0 = original/no-menu, -1 = unreadable
// Ini readers with legacy-section fallback (settings were reorganized into category
// sections; old ini files with the previous section names keep working). A null
// legacy key means "same key name"; a null legacy section disables that fallback.
int IniIntL(const char* sec, const char* key, int def, const char* legSec1 = nullptr, const char* legKey1 = nullptr,
            const char* legSec2 = nullptr, const char* legKey2 = nullptr);
void IniStrL(const char* sec, const char* key, const char* def, char* out, int n, const char* legSec1 = nullptr, const char* legKey1 = nullptr,
             const char* legSec2 = nullptr, const char* legKey2 = nullptr);

// ---- log ------------------------------------------------------------------------------------
void LogInit();
void QolMarker(const char* tag);                       // append an init marker to qol_marker.txt (crash localization)
void Log(const char* fmt, ...);
void LogV(int level, const char* fmt, ...);            // only when LogLevel >= level
void LogOnce(const char* key, const char* fmt, ...);   // once per key
void Unimpl(const char* what);                         // once per name: "UNIMPLEMENTED: ..."
bool Tracing();                                        // F11 frame trace active
void TraceLog(const char* fmt, ...);
void TraceFrameEnd();
void TraceStart();

// ---- tiny growable array (POD-ish element types) --------------------------------------------
template <class T> struct Vec {
    T* p = nullptr; int n = 0, cap = 0;
    constexpr Vec() {}
    Vec(const Vec&) = delete; Vec& operator=(const Vec&) = delete;
    ~Vec() { free(p); }
    void reserve(int c) { if (c <= cap) return; int nc = cap ? cap : 8; while (nc < c) nc *= 2; p = (T*)realloc(p, sizeof(T) * nc); cap = nc; }
    void resize(int m) { reserve(m); if (m > n) memset((void*)(p + n), 0, sizeof(T) * (m - n)); n = m; }
    void push(const T& v) { reserve(n + 1); memcpy((void*)(p + n), (const void*)&v, sizeof(T)); n++; }
    void clear() { n = 0; }
    void erase(int i) { memmove((void*)(p + i), (void*)(p + i + 1), sizeof(T) * (n - i - 1)); n--; }
    T& operator[](int i) { return p[i]; }
    const T& operator[](int i) const { return p[i]; }
    T* begin() { return p; } T* end() { return p + n; }
    const T* begin() const { return p; } const T* end() const { return p + n; }
    int size() const { return n; }
    bool empty() const { return n == 0; }
    T& back() { return p[n - 1]; }
};

// Simple lock for state shared with the window thread
struct CritSec {
    CRITICAL_SECTION cs; CritSec() { InitializeCriticalSection(&cs); }
    void lock() { EnterCriticalSection(&cs); } void unlock() { LeaveCriticalSection(&cs); }
};
struct Guard { CritSec& c; Guard(CritSec& x) : c(x) { c.lock(); } ~Guard() { c.unlock(); } };

static inline bool Readable(const void* p, size_t n) { return p && !IsBadReadPtr(p, n); }
uint8_t* TestAddr(const char* envName);    // test-harness address override (nullptr = none)
