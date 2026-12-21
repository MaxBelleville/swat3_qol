# Rework plan: move swat3_qol from DLL hijacking to the Ultimate ASI Loader

Written 2026-12-15 after reviewing `SWAT3Enhancedv1` (another developer's
decompile-based plugin) against our current `ddraw.dll` + `dsound.dll` setup.

**Decisions already made (2026-12-15):**

1. **Full split.** The D3D11 renderer stays `ddraw.dll` (it has to — see
   constraints). Everything else — game patches, QoL features, ragdoll —
   moves into `plugins\SwatLastResortASI.asi`, loaded by the Ultimate ASI Loader
   (`winmm.dll`). The fake `dsound.dll` is deleted.
2. **Adopt SWAT3Enhanced's extra features** into our ASI (manual mode,
   shoot distance, incremental doors, radio queue, random mission,
   same-build multiplayer check, fatal/crash logging). Its texture-limit
   and draw-distance replacements are *not* ported — ours already do the
   same job and also work on the exe variants.
3. **Keep exe-variant support** (800x600 / 1366 / 1920 / 4GB / no-menu
   exes). Per-patch byte checks stay; Enhanced's exact-hash gate does not.
4. **Stay on llvm-mingw** (one toolchain, builds in WSL). Enhanced's
   MSVC-only assembly gets rewritten in our GAS style.

One blocker outside our code: **ask the Enhanced author before reusing
their code** (phases 0–3 below are 100% our own code and can proceed
regardless; phase 4 needs the OK).

---

## 1. What SWAT3Enhancedv1 does (review summary)

Layout: `winmm.dll` (Ultimate ASI Loader 9.7.4) in the game folder,
`plugins\SWAT3Enhanced.asi` + `.ini` beside it. Source in
`SWAT3Enhancedv1\source\`, built by a Python script with MSVC 2022
(static CRT) or VC6.

How it works:

- The loader loads each `plugins\*.asi` with `LoadLibrary` and calls its
  exported `InitializeASI()`. By default (`DontLoadFromDllMain=1`)
  plugins load *when the game's own code starts running*, i.e. after the
  exe's entry point, but outside the Windows loader lock.
- `plugin.cpp` is tiny: `DllMain` only remembers the module handle;
  `InitializeASI` verifies the host is the original 2.1 exe
  (`GetModuleHandle(NULL) == 0x400000` plus a FNV hash of the exe file,
  `0xead1ce70`), then installs hooks grouped by INI feature flags.
- Hooks are plain 5-byte `jmp` patches at function entries. Original
  first-8-bytes are embedded in a generated table (from `game.json`:
  28 hooks with addresses, mangled symbols and feature groups) and
  verified against the running process before anything is patched;
  any mismatch aborts all hooks. A Python smoke test maps the original
  exe as data and checks the entry jumps offline.
- Game functions/data are reached through MSVC symbols resolved to
  fixed addresses by a generated COFF object (`game.obj` in build.py) —
  function calls go through indirect jump slots so the ASI can be
  relocated. This is MSVC-specific machinery we don't need (see §5).
- Features (9 INI groups): `DisableAutoDynamic`, `ShootDistance`,
  `MaxTextureSize`, `DrawDistance`, incremental wheel doors,
  `RandomMission`, radio queue/compliance limit, `RequireSameBuild`
  (multiplayer checksum of exe+ASI appended to join packets), and a
  fatal-error/crash log. Log + INI live in `plugins\` next to the ASI.
- Build-time safety: build.py checks the exe SHA-256
  (`038bb1ee…7737` — matches our `swat_original.exe` exactly), verifies
  the 28 `// PATCH: SWAT3 0x…` comments match `game.json`, and runs
  offline tests. Note it rejects VS 18 (version range `[17.0,18.0)`),
  which is what's installed on Marvin's machine — moot under decision 4.

## 2. What our QoL does today (review summary)

Two hijacked system DLLs, both imported by swat.exe:

- **`ddraw.dll`** (renderer + QoL): `DllMain` loads config, installs
  crash filters, rewrites `Swat.ini` (Last Resort mount), runs the
  *early* patches (menu resolution immediates + `swat.cfg` rewrite,
  skip-intro flag, `-editprompts`/`-nop2p` globals) and installs the
  QoL console. First `DirectDrawCreate` runs `GameFixInstall` (FOV,
  chords machinery, texture limit + draw distance immediates, mode
  filter, SetMode slot, blood-wall hook, scene-name hook, movie time
  format). When the game hands over its window
  (`SetCooperativeLevel`), `HooksInstall` IAT-hooks user32 cursor/key
  functions + ole32 `CoCreateInstance` (movies), subclasses the window
  proc, and `QolInstall` adds the HUD-draw hook (`0x4999da`), the
  speech hook (`0x603320`), command menu, nametags, quick restrain.
  Per frame, the backend's present callback draws overlays.
- **`dsound.dll`** (ragdoll): pure pass-through to the system DLL
  except `DllMain` detours the skin update (`0x5744c0`) and the bullet
  hit handler (`0x61cbb0`) — the *same* address the renderer's
  blood-wall patch hooks. Today they coexist because the renderer
  detects the ragdoll detour at `GameFixInstall` time and chains its
  cave in front of the ragdoll stub (`gamefix.cpp:1190`).

Everything is glued to the renderer: QoL overlays draw through the
backend, the HUD hook triggers AO, the console suspends the renderer's
lightmap-32 flip for `blmaps`, and movie fixing rides the IAT hook.

## 3. Hard constraints (verified, not assumed)

1. **The renderer must remain `ddraw.dll`.** The game imports
   `DirectDrawCreate` from `ddraw.dll` and drives our COM objects
   (`IDirectDraw`/`IDirect3DDevice7`/surfaces in `frontend.cpp`).
   An `.asi` can't intercept that without patching imports or the
   real DirectDraw's vtables — fragile nonsense. So: renderer stays,
   everything else moves out.
2. **`winmm.dll` is the only free proxy name.** swat.exe imports
   WINMM, DDRAW and DSOUND. DDRAW is the renderer; DSOUND becomes free
   once ragdoll moves, but winmm is the proven slot (Enhanced uses it)
   and keeps `dsound.dll` available for the system sound path.
3. **Three QoL jobs must land before the game reads its config:**
   Last Resort mount (rewrites `Swat.ini paths=`/`Mods=`), menu
   resolution (exe immediates + `swat.cfg res=`), skip-intro flag.
   Today they run in `ddraw`'s `DllMain` (imports load before the exe
   entry point). A normal-pass `InitializeASI` runs *after* the exe
   entry point — probably too late for at least the menu layout.
   The loader's answer is **UAL_EARLY**: a plugin with a
   `UAL_EARLY RCDATA {1}` resource gets its `DllMain` called from the
   loader's own `DllMain`, before the game's entry point, while
   `InitializeASI` still runs at the normal time. **Phase 0 (done
   2026-12-15, `asi/spike/`): UAL_EARLY works with loader 10.1.2 —
   ship the v10.1.2 full-ZIP build renamed to `winmm.dll`.** (10.1.3
   is Defender-flagged as Trojan:Win32/Tecabans.ST!cl — verified
   false positive by hash; 10.1.2 scans clean, has UAL_EARLY, and was
   spike-verified renamed. UAL_EARLY arrived in v10.1.0; 9.7.4 and
   10.0.x lack it. `DontLoadFromDllMain=0` on 9.7.4 also proven as
   fallback.) Bonus
   finding: the normal pass triggers at the game's `GetStartupInfoA`
   (CRT startup), still before the engine object exists, and the ASI
   resolved/called a renderer export in every mode.
4. **Exe variants differ only in immediates/strings.** Byte-diffed
   `swat_original.exe` against all five variants found in Marvin's
   folder: differences are the marker byte (offset 721), the 4GB
   header flag, texture-limit immediates (256→1024), draw-distance
   float (1400→2800), menu-resolution immediates, menu `.dat` names
   and server strings — ~85 bytes total. No function prologue differs,
   so every hook address (ours and Enhanced's 28) is valid on all
   variants. Enhanced's hash gate is stricter than necessary; our
   per-patch checks already handle the differing immediates.
5. **Loader-lock rules for early code:** no windows, threads, COM or
   risky `LoadLibrary` in early `DllMain`. Our early work is
   INI reads + file rewrites + `VirtualProtect` patches — the same
   class of work our current `ddraw` `DllMain` already survives.
   Keep it raw Win32, keep the lazy chord parsing lazy.
6. **Two modules, one INI, two logs.** Both DLLs will read the same
   root `swat3d11.ini` (and `swat3ragdoll.ini` for ragdoll settings
   in phase 1). Each keeps its own log handle: renderer keeps
   `swat3d11.log`; the ASI writes `plugins\SwatLastResortASI.log` (Enhanced
   convention: log next to the plugin). `qol_marker.txt` stays in the
   game root (existing diagnostic habit/scripts).

## 4. Target layout in the game folder

```
winmm.dll                  Ultimate ASI Loader (shipped in our ZIP)
ddraw.dll                  renderer only (frontend + backend + API exports)
swat3d11.ini               all renderer + QoL settings (unchanged location)
swat3ragdoll.ini           ragdoll settings (unchanged for now)
plugins\SwatLastResortASI.asi       all game patches + QoL + ragdoll + Enhanced features
plugins\SwatLastResortASI.log       ASI log (created per run)
plugins\global.ini         optional loader settings (DebugLog=0 default)
swatavifix.res             transcoded movies (unchanged)
```

Gone: `dsound.dll` (old installs must delete it — the launcher will
warn if it's still there, and warn if `plugins\SWAT3Enhanced.asi` is
still present so features don't double up).

Fallbacks: no `winmm.dll` → no ASI → renderer still runs the game
(graphics only). No renderer API (system ddraw) → ASI still patches
the game but overlays/AO/flashlight-post stay off, logged once.

## 5. The seam between renderer and ASI

The renderer keeps a clean internal API already (`be::` in
`backend.h`). We export a versioned function table from `ddraw.dll`:

```c
typedef struct QolRendererApi {
    uint32_t version;                    // bump on incompatible change
    void (*setPresentCallback)(void (*fn)(void));
    void (*onWindow)(void (*fn)(HWND));  // called now if window known
    HWND (*window)(void);
    // overlay backend (used by qol.cpp's OverlayText/OverlayImage)
    void* (*texCreate)(int w, int h, bool mipmaps);
    void  (*texUpload)(void* t, const uint32_t* argb, int pitchBytes);
    void  (*texDestroy)(void* t);
    void  (*overlayClear)(void);
    void  (*overlayAdd)(void* t, int x, int y, int w, int h);
    // mapping/projection/AO/flashlight, called from the HUD hook
    void  (*getMapping)(double* scale, double* offX, double* offY); // approx: return struct by value in a mingw-safe way — finalize in code
    void  (*setProjection)(float fx, float fy, float cx, float cy);
    void  (*applyAO)(void);
    void  (*setFlashlight)(const float* pos, const float* col, float range, float inner, int on, const float* camPos, const float* basis9);
    void  (*lightmap32SetEnabled)(int on);   // blmaps suspend/resume
} QolRendererApi;
__declspec(dllexport) const QolRendererApi* Swat3d11GetRendererApi(void);
__declspec(dllexport) void Swat3d11OnWindow(void (*fn)(HWND)); // convenience if table shape changes
```

That's ~12 function pointers, all thin wrappers over existing `be::`
functions plus `FrontLightmap32SetEnabled`. The ASI resolves it in
`InitializeASI` via `GetModuleHandleA("ddraw.dll")`
+ `GetProcAddress("Swat3d11GetRendererApi")` — ddraw is a static
import, so it's loaded before the ASI's normal pass.

Window timing both ways: the frontend currently calls
`HooksInstall(h)` from `SetCooperativeLevel` (and the surface path).
After the move the frontend calls the registered callback instead and
remembers the window; if the ASI registers *after* the window exists,
`onWindow` registration fires immediately. No polling, no `FindWindow`.

`common.cpp/h` compiles into both modules (ragdoll already sets the
precedent of a second copy). Parameterize by macro: log file name
(`swat3d11.log` vs `plugins\SwatLastResortASI.log`), base name for paths.
Both copies read the same INI files from the exe directory — the ASI
must *not* use Enhanced's "INI next to the ASI" rule, or the launcher
and user habits break. One shared source, two builds, `-DQOL_MODULE_LOG=…`.

Crash filters move to the ASI (installed in `InitializeASI`), with
the module-name check extended to accept `SwatLastResortASI.asi` faults (today
it only logs faults inside `ddraw.dll`/the exe). The renderer
installs none; renderer-only installs lose crash logs — accepted,
documented. (Enhanced's simpler unhandled-filter is dropped; ours is
strictly better and covers the vectored case too.)

## 6. Module-by-module move table

| File | From → To | Notes |
|---|---|---|
| `frontend.cpp`, `backend_d3d11.cpp`, `stubs.h`, `shader_*.h`, `smaa_luts.h` | stays in `ddraw.dll` | Slim `main.cpp`: exports stay, `DllMain` shrinks to `DisableThreadLibraryCalls`; config/log/crash init moves to first use (backend init), not `DllMain`. Remove `GameFixInstall` call from `DirectDrawCreate`. Add API exports + window callback dispatch. |
| `common.cpp/h` | compiled into both | Log name/path macro (`QOL_LOG_NAME`, `QOL_LOG_SUBDIR`). `g_dir` = exe dir in both (already). |
| `gamefix.cpp/h` | → ASI | `GameFixEarly` runs from ASI early `DllMain`; `GameFixInstall` from `InitializeASI` (screensize engine-pointer write is already null-guarded). `ApplyLastResortMount` early, as today. |
| `hooks.cpp/h` | → ASI | Driven by the renderer window callback → `HooksInstall` → `QolInstall`, same as today. IAT list unchanged (incl. ole32 `CoCreateInstance` for movies). |
| `qol.cpp/h`, `ctxmenu.cpp`, `nametags.cpp`, `quickcuff.cpp`, `nativeui.cpp`, `cells.cpp` | → ASI | `be::` calls become renderer-API calls. HUD hook still triggers AO via API. Present callback registered via API. |
| `gameconsole.cpp/h` | → ASI | `ConsoleInstall` moves from `DllMain` to `InitializeASI`. `blmaps` calls ASI's own `GameFixLightmap32Set` + API `lightmap32SetEnabled`. |
| `movieproxy.cpp/h`, `inflate.h` | **stays in renderer** (revised in phase 2) | Renderer-only installs died at the intro movie without it; MovieFix was always renderer-active even with QoL off. Renderer installs the `CoCreateInstance` IAT hook + time-format patch in `RendererInstallMovieFix` (api.cpp). |
| `ragdoll/src/rag.cpp`, `rag.h`, `vmath.h` | → ASI | Physics untouched. `ragdoll/tests/` harness keeps compiling `rag.cpp` standalone (update include paths only). |
| `ragdoll/src/main.cpp` | deleted | The dsound pass-through macros go away with the hijack. Detour code moves into the ASI entry; hit hook merges with blood-wall (below). |
| Enhanced feature files (new `asi/src/enhanced_*.cpp`) | → ASI | Ported per §7; texture-limit and draw-distance files dropped (ours kept). |

**Merged hit hook:** blood-wall and ragdoll both hook `0x61cbb0`.
After the move there's *one* cave installed by the ASI that calls
`QoLBloodHit` (if `[Misc.Blood]` on) and `RagOnHit` (if ragdoll on),
then jumps to `0x61cbb0+7`. The fragile "detect the other guy's
detour and chain" logic in `gamefix.cpp:1190` is deleted.

**Renderer `build.sh` change:** it compiles `src/*.cpp` by glob.
After the moves it must list its files explicitly
(`main frontend backend_d3d11` + `../renderer/src/common.cpp` stays
put — common doesn't move). The ASI gets its own `build.sh` modeled
on ragdoll's (same wcc/rt flags), linking `SwatLastResortASI.asi` with a `.def`
exporting undecorated `InitializeASI` (`--kill-at`), entry
`_DllMainCRTStartup@12` like the others. The `UAL_EARLY` resource is
built with `llvm-windres` from a 1-line `.rc` (launcher already uses
windres; spike confirms availability in the WSL toolchain, with a
Python-generated `.res` as fallback).

## 7. Porting Enhanced's features (phase 4)

Rewrite to QoL idioms, don't import their build system:

- **Symbol declarations:** Enhanced declares game methods with mangled
  names (`?IsKindOf@M71HitEntity@@…`) resolved by the generated COFF
  jump slots. In mingw we use QoL's existing style: function-pointer
  typedefs cast from absolute addresses
  (`((void(__thiscall*)(void*,…))0x00434780)(…)`), globals as
  `*(T*)0x006B0448`. The structs (layouts/offsets) port verbatim —
  they're the valuable decompile output.
- **Entry hooks:** 5-byte `jmp` via our `Patch()` with expected-byte
  checks (per-feature degradation instead of their all-or-nothing
  abort — matches our variant support). Where a replacement needs the
  original body past the prologue (doors `StockOpen` etc.), Enhanced's
  gateways replay a few instructions then jump to `entry+6/+7/ml`.
  Those become small GAS stubs in our existing style
  (`asm(".text …")`), exactly like `QolSpeechStub`/`RagSkinStub`.
  MSVC `__asm` blocks exist in `enhanced_mod.cpp` (3 small naked
  gateways), `incremental_doors.cpp` (6), `random_mission.cpp` (1) —
  all simple register/stack shuffles, portable by hand.
- **Feature-by-feature disposition:**

  | Enhanced feature | Hooks | Disposition |
  |---|---|---|
  | Manual mode (`DisableAutoDynamic`) | `ReleaseSide 0x507680`, `Refresh 0x4defb0`, cover `Think 0x4f45b0` | Port. New keys `[Gameplay.ManualMode] Enabled=1`. Check interplay with ctxmenu's DynamicStack. |
  | Shoot distance | `TraceAndFire 0x61ac10` (full reimplementation) | Port. New `[Misc] ShootDistance=6000` default-on (Enhanced default). Entry-jmp only; calls originals via absolute addresses. Note: trace fn `0x46f710` vs our `0x46f8b0` — different wrappers, both verified in notes. |
  | Incremental doors | wheel `0x405d00/0x405d70`, `WheelSendInput 0x42f2a0`, door Open/Close/Tick/ClientTick, `Receive 0x41f980` | Port, incl. GAS gateways. New `[Gameplay.Doors] Incremental=1`. Test with ctxmenu open (wheel is WndProc there — different layer). |
  | Radio queue/limit | dialog `Update 0x6035c0`, `AddConversation 0x6037f0` | Port. New `[Gameplay.Radio] QueueReports=1, LimitCompliance=1`. Distinct addresses from our speech hook `0x603320` — combined test mandatory. |
  | Random mission | `SetMap 0x452a20`, `GetMaps 0x407890`, `Apply 0x53f710` | Port (GetMaps naked register-capture → GAS stub). New `[Multiplayer] RandomMission=1`. No overlap with our SetMode slot hook `0x407c30`. |
  | Same-build MP check | sources `0x4277b0/0x4277d0/0x42ac60/0x427810`, host `Forward 0x548c40`, join `ApplyOnline 0x554810`/`ApplyLan 0x546210` | Port. New `[Multiplayer] RequireSameBuild=1`. Checksum now hashes exe + *our* ASI; document "ship the identical ASI file to every PC". |
  | Fatal-error log | `0x556e70` | Port as a small entry hook (logs + calls real handler). Tie to `[Debug] LogLevel`. Our crash filters cover the rest; Enhanced's own unhandled filter is dropped. |
  | Texture limit / draw distance | — | **Not ported.** Ours (immediate patches) stay; ini keys/defaults unchanged (`MaxTextureSize=2048`, `DrawDistance=2800`). |

- **Build-time verification (adopt their discipline, our way):**
  new `tools/verify_hooks.py` + `asi/hooks.json` manifest. Every
  patch site gets a `// PATCH: SWAT3 0x…` comment (their convention);
  the manifest lists address, length, expected bytes for the original
  exe and the allowed variant alternates at the known immediate sites.
  `asi/build.sh` runs the verifier against a `--game` path (default:
  the Marvin-folder original if present) and fails the build on
  mismatch — the mingw equivalent of their 28-mark check. Runtime
  `Bytes()` checks stay as the safety net.

## 8. ASI entry design (`asi/src/plugin.cpp`)

```cpp
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = h;
        DisableThreadLibraryCalls(h);
        // UAL_EARLY pass only: runs before the exe entry point.
        // Raw Win32, no windows/threads/COM/LoadLibrary.
        EarlyInit();   // base check (exe @0x400000) → early config subset
                       // → ApplyLastResortMount → GameFixEarly
    }
    return TRUE;
}

extern "C" void __cdecl InitializeASI() {
    static LONG started;
    if (InterlockedExchange(&started, 1)) return;   // once, either path
    LogInit();  ConfigLoad();  InstallCrashFilters();
    ResolveRendererApi();          // may be absent → overlays off, logged
    GameFixInstall();
    ConsoleInstall();
    RagdollInstall();              // merged hit hook with blood-wall
    EnhancedInstall();             // per-feature, ini-gated
    // HooksInstall/QolInstall follow via renderer window callback.
}
```

Fallback for other loaders: if Ultimate ASI Loader is *not* on the
module list (its `IsUltimateASILoader` export on winmm), plain
`LoadLibrary` loaders never call `InitializeASI` — call it from
`DllMain` in that case (ThirteenAG's documented pattern), accepting
loader-lock constraints (our init is the same work the current
`ddraw DllMain` already does). The once-guard covers both paths.

Also ship `plugins\global.ini` with `[GlobalSets] DebugLog=0`
( documented knob if plugin loading ever misbehaves). Only if the
phase-0 spike shows early patches landing too late *without*
UAL_EARLY would we consider `DontLoadFromDllMain=0` (whole init
inside the loader's lock) — UAL_EARLY is the cleaner tool.

## 9. Launcher changes

- Presence checks: renderer = `ddraw.dll`; QoL = `winmm.dll` +
  `plugins\SwatLastResortASI.asi`. Warnings when old `dsound.dll` or
  `plugins\SWAT3Enhanced.asi` linger.
- New rows on the Gameplay tab: ManualMode, ShootDistance (combo:
  3600/4200/4800/5400/6000), IncrementalDoors, RadioQueue,
  RadioLimitCompliance, RandomMission, RequireSameBuild — written to
  the new `[Gameplay.*]`/`[Multiplayer]`/`[Misc]` keys in
  `swat3d11.ini` via the existing options table machinery.
- Ragdoll tab: same INI file, new explanatory text ("now part of
  SwatLastResortASI.asi"). Exe picker untouched (variants kept).

## 10. Phases (each ends with a build + in-game test by Marvin; commit per phase)

- **Phase 0 — spike (DONE 2026-12-15, see `asi/spike/README.md`).**
  Stub ASI logging timestamps from early `DllMain` and from
  `InitializeASI`, dropped into `plugins\` next to the current build.
  Answers: UAL_EARLY needs loader ≥v10.1.0 (Enhanced's 9.7.4 lacks
  it; ship v10.1.2 renamed — 10.1.3 is Defender-flagged); normal-pass init fires at the game's
  `GetStartupInfoA` (CRT startup), pre-engine, so it also beats the
  `Swat.ini` read; ASI resolved/called a dummy renderer export in
  all modes; `llvm-windres --target=pe-i386` builds the resource.
- **Phase 1 — renderer API (DONE 2026-12-15).** `renderer/src/qolapi.h`
  (shared `QolRendererApi` v1 table) + `api.cpp` (`Swat3d11GetRendererApi`,
  `Swat3d11OnWindow`, wrappers over `be::` + `FrontLightmap32SetEnabled`).
  Frontend's two `HooksInstall` sites now call `RendererNoteWindow`:
  ASI callback if registered, else legacy in-renderer install.
  `DllMain` slimming deferred to phase 2 (files move then). Tested in
  game both ways: no ASI → behaviour identical (QoL installs);
  spike ASI registered → window callback fired, present counter ran,
  renderer QoL install correctly suppressed, game stable.
  Phase-2 wiring found: `frontend.cpp` also calls QoL directly —
  `QolFlashlightFrame`/`QolTeamYieldFrame`/`HooksPollKeybinds` per
  frame (lines ~1191) and `ConsoleExecCmd` for `[Arguments]`
  script/map/host/ptfile/blmaps/paintball/handsup (lines ~505, ~1184).
  Those move into the ASI's present callback / mission-entry logic in
  phase 2 (1-frame lag for flashlight feed is acceptable).
  **Known limitation:** `tools/rt.c` `__alloca`/`___chkstk_ms`
  under-probes multi-page frames — a >4 KB stack frame (3072-byte
  buffer ×2 nested in the spike) crashed; ≤1 KB frames are fine.
  Keep moved-code stack buffers modest in phase 2; fix rt.c properly
  before allowing big frames.
- **Phase 2 — move QoL to the ASI (DONE 2026-12-15).** Single ASI
  named **SwatLastResortASI** (`plugins\SwatLastResortASI.asi`; it
  becomes the Last Resort mod eventually). `git mv`'d
  gamefix/hooks/qol/ctxmenu/nametags/quickcuff/nativeui/cells/
  gameconsole into `asi/src/`; `asi/src/plugin.cpp` entry per §8
  (early DllMain: mount/menu/intro/console; InitializeASI: API
  resolve, GameFixInstall, window/present registration). Renderer
  slimmed: `DllMain` trivial, log/config at first `DirectDrawCreate`,
  frontend no longer calls QoL directly (flashlight/yield/keybinds/
  `[Arguments]` now run from the ASI present callback). API grew to
  v4 (ready/virtual/output modes, effect states, lm32 registry
  addresses — lightmap32 registry stays renderer-owned).
  MovieFix stays in the renderer (see §6 revision).
  Tested in game: menu (moot mount/menu/console/HUD all in ASI log),
  mission via `Map=missiona` (nametags, doors cache, AO, lm32 flip),
  800x600 variant exe (immediates handled), renderer-only fallback
  (alive past intro via renderer movie proxy, QoL off), ASI package
  zip layout. Blood-wall still chains onto the dsound ragdoll hook
  until phase 3 merges them.
- **Phase 3 — ragdoll in (DONE 2026-12-15).** `rag.cpp`/`rag.h`/`vmath.h`
  moved to `asi/src/`; new `asi/src/ragdoll.cpp` glue (config from
  root `swat3ragdoll.ini`, skin detour, standalone hit-detour fallback).
  `PatchHitHooks` in gamefix.cpp: merged cave when blood+ragdoll on
  (frame copies args, call alignments match the old separate caves),
  blood-only cave and ragdoll-only detour kept verbatim, and any
  leftover `dsound.dll` is detected (skin entry already hooked →
  ASI ragdoll inactive + chained blood cave + loud log lines).
  `dsound.def/build.sh/package.sh/main.cpp/dist` deleted; offline
  harness (`ragdoll/tests/run.sh`, paths updated) green — all 6
  scenarios exit 0 (plot step needs matplotlib, absent in WSL).
  In-game: both-on merged install in a mission, blood-only and
  ragdoll-only menu installs, legacy-dsound transition — all logged
  as designed. Launcher ragdoll-tab check updated in source
  (binary rebuild in phase 5).
  **Symbols registry (done 2026-12-15, pre-phase-4):** all hard-coded
  exe addresses in asi/src + renderer/src (119 unique, 277 refs) now
  resolve through `shared/swat_symbols.h` (`SWAT_FN_*`/`SWAT_G_*`/
  `SWAT_VT_*`/`SWAT_SITE_*`, sites as `BaseFn + offset` where known),
  included via per-folder `symbols.h`. The header also carries the
  full SWAT3Enhanced registry (28 hooks + imports from their
  game.json, original mangled names in comments) ready for the
  phase-4 port. Launcher/tests/tools have no exe addresses.
  Remaining literals are deliberate: cell-count limits, colours, and
  two GAS asm-string immediates (macros don't expand in strings).
- **Phase 4 — Enhanced features (DONE 2026-12-15, needs author OK
  retroactively).** All seven ported to our patch style, each behind
  its INI flag (see enhanced-decomp-findings.md for the mined layouts):
  diagnostics (FatalError hook, [Debug]-gated), manual mode
  ([Gameplay.ManualMode]), radio queue/limit ([Gameplay.Radio]),
  shoot distance ([Misc] ShootDistance), random mission
  ([Multiplayer] RandomMission), incremental doors
  ([Gameplay.Doors]), same-build MP check ([Multiplayer]
  RequireSameBuild; marker "SwatLastResortASI", tag 'SLR1').
  Texture-limit/draw-distance replacements NOT ported (ours stay).
  Hard-won fixes during the port: (1) GetMaps lazy-init replicates the
  original's stack quirk (slot4 leaves its arg; Load ret 8 cleans both)
  in one asm block — as separate C++ calls it corrupted the return
  stack; (2) door gateways are true-fastcall GAS stubs (a __cdecl
  conversion overwrote the return slot with `this` -> heap-exec
  crashes); (3) all entry patches write rel32 payload before the
  opcode byte (atomic single-byte publish); (4) phase-4 hooks install
  deferred at first present frame, and flashlight/team-yield/keybind
  poll moved to a new renderer BeginScene callback (API v5) restoring
  ddraw-era timing — present-time execution at the menu (half-built
  entity/keymap lists) caused intermittent startup corruption.
  **Known remaining issue — RESOLVED 2026-12-15:** the intermittent
  menu-idle crash was two bugs, both ours: (1) missing root `Swat.ini`
  (removed by Steam verify) left the engine paths object null, faulting
  the startup cfg save at 0x522363 — ASI now recreates it in
  GameFixEarly; (2) the blood-only bullet-hit cave never restored ecx
  across the QoLBloodHit (__cdecl) call, so the handler's Vec3* (ebx=ecx)
  was callee residue, intermittently 0 → fault at handler+0x69
  (fsub [ebx+8]) during attract-mode fire. Fixed by saving ecx in the
  cave pad slot; verified 6x12s + 3x30s menu soak + mission boot, zero
  crashes (tools/soak.py). Mission entry was always stable because the
  early-out residue differs in-session.
- **Phase 5 — packaging/docs (DONE 2026-12-15).** Launcher: seven new
  toggles (manual mode, radio ×2, doors, shoot distance combo, random
  mission, require-same-build) + presence warnings (missing renderer/
  ASI, leftover dsound.dll, leftover SWAT3Enhanced.asi); built static
  with mingw64 and verified via LAUNCHER_TEST -flip/-save (new launcher
  deployed to the game folder). Verifier: `tools/verify_hooks.py` +
  `tools/patch_manifest.json` (66 sites generated from the original
  exe by `tools/gen_patch_manifest.py`) — checks all five exes (66/66
  each) and audits sources for undefined SWAT_* names / stray address
  literals; wired into asi+renderer builds behind `$SWAT_EXE`.
  Packaging: asi/package.sh (loader + LICENSE + plugins + ragdoll ini)
  and renderer/package.sh verified; renderer ZIP entry renamed to
  SWAT3-Renderer-README.txt after it clobbered the game's ReadMe.txt
  in testing (placeholder note left in its place — restore via Steam
  verify). Final matrix beyond boot/install logs (MP host/client,
  doors wheel feel, random draw) needs Marvin's playtest.

Rollback at every phase: previous ZIPs still work (old `ddraw.dll`
+ old `dsound.dll` pair); removing `winmm.dll` disables the ASI
without breaking the renderer.

## 11. Risks & open questions

- **UAL_EARLY vs loader version:** RESOLVED by phase 0 — ship loader
  v10.1.2 renamed to `winmm.dll` (UAL_EARLY arrived in v10.1.0;
  v10.1.3 is Defender-flagged, v10.1.2 scans clean by hash as of
  2026-12-15 — re-scan before shipping). 9.7.4 lacks UAL_EARLY;
  `DontLoadFromDllMain=0` on 9.7.4 proven as fallback (§8).
- **Init timing:** `GameFixInstall` moving from first
  `DirectDrawCreate` to `InitializeASI` changes when engine-pointer
  writes happen. The one write that reads the live engine object
  (`-screensize` fields) is already guarded; phase 2 playtest covers
  screensize/menu tiers.
- **Door gateways** are the riskiest port (replayed instructions must
  match exactly). Offline smoke tests can't validate behaviour —
  in-game test per gateway. Enhanced's own smoke test only checks
  entry jumps; we match that bar plus Marvin's playtest.
- **MP checksum:** rebuilds change the ASI hash (Enhanced warns the
  same). Ship one built file for all PCs; launcher/README say so.
- **Permission/license** from the Enhanced author for phase 4 code
  reuse (their structs/asm/layouts). Phase 0–3 don't depend on it.
- **Config drift:** two compiled copies of `common.cpp` read one INI.
  Both parse the whole file today (renderer copy already reads QoL
  keys for gating). Keep one source file; macro only for log path.
- Tests on this machine are simulations only (Wine/offline image
  checks) — per repo rules, every phase gate is a real-game session.
- **Future: external HLSL files.** The backend runtime-compiles HLSL
  string literals from `renderer/src/shader_src.h` via d3dcompiler_47
  (`shader_blob.h` is the precompiled fallback for BuiltInShaders=1).
  Splitting the strings into loose `.hlsl` files next to swat.exe
  (loaded when present, embedded fallback otherwise) would make shader
  experimentation rebuild-free. Post-processing stays in the renderer
  by design (it owns the render targets; an ASI has no advantage —
  see phase-2 discussion).
