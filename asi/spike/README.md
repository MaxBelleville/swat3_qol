# Phase 0 spike results (2026-12-15)

Probe ASI (`plugin.cpp`) — reads memory and resolves exports only, patches
nothing, writes only `plugins\SWAT3Spike.log`. Run against
`swat_original.exe` in Marvin's folder with the current QoL `ddraw.dll`
(+ temporary `Swat3d11SpikeProbe` export) loaded. All three runs stayed
alive at the menu; game folder restored afterwards (hash-verified).

## Answers

1. **UAL_EARLY works — with loader 10.1.3, not with Enhanced's 9.7.4.**
   The 9.7.4 binary contains no `ual_early`/`debuglog` strings (that
   feature is newer). With 10.1.3 (`Win32-latest/winmm-Win32.zip`), the
   loader log says `early plugin …\SWAT3Spike.asi: loaded` inside its
   own `DllMain`, and our `DllMain` stack shows only WINMM + ntdll
   loader frames — no swat.exe frames — i.e. it ran during import
   resolution, before the exe entry point and even before
   `ddraw.dll`'s `DllMain` (display globals still 0, immediates still
   the exe's baked 800x600).
2. **Normal-pass `InitializeASI` fires at the game's `GetStartupInfoA`
   call (CRT startup)** — loader log: `GetStartupInfoA from
   swat_original.exe+0x233a2b: starts loading the plugins`, ~34 ms after
   the early load. At that moment the engine pointer (`*0x6c0ddc`) is
   still null, engine head flag (`*0x6b0448`+0) is 0 and no window
   exists — so even the normal pass beats the engine reading
   `Swat.ini` / laying out the main menu. We still put the three
   early jobs in the early `DllMain` (guaranteed pre-entry); the
   normal pass timing is a safety net, not the mechanism.
3. **Renderer export resolution from the ASI works** in all modes:
   `GetProcAddress(ddraw, "Swat3d11SpikeProbe")` resolved and returned
   `0x5350494B` ("SPIK") when called from `InitializeASI` — including
   in the `DontLoadFromDllMain=0` run (ddraw was mapped, though its
   `DllMain` had not run yet; the real API functions must therefore
   tolerate being called before renderer init, which registration
   functions naturally do).

## Run matrix

| Run | Loader | Config | `DllMain` stack bottom | `DllMain`→`InitializeASI` |
|---|---|---|---|---|
| A | 10.1.3 | `UAL_EARLY` resource present, defaults | ntdll loader-init ← WINMM (early load in loader `DllMain`) | 33.7 ms (normal pass at `GetStartupInfoA`) |
| B (control) | 10.1.3 | same ASI built **without** resource | WINMM LoadLibrary ← trigger hook ← swat.exe CRT | 0.7 ms |
| C (fallback) | 9.7.4 (Enhanced's) | `plugins\global.ini: DontLoadFromDllMain=0` | ntdll loader-init ← WINMM (`InitializeASI` inside loader `DllMain`) | 0.8 ms |

Loader `DebugLog=1` (10.1.3 keys) wrote `WINMM.log` next to the loader.

## Decisions for the real ASI

- **Ship loader 10.1.2 renamed to `winmm.dll`**, not 10.1.3 and not
  9.7.4. Loader 10.1.3 (released 2026-12-14) is flagged by Windows
  Defender as `Trojan:Win32/Tecabans.ST!cl` (verified false positive:
  download SHA-256 matches GitHub's asset digest). The 10.1.2
  full-ZIP build (`dinput8.dll`, union exports incl. winmm) scans
  clean by hash, has `UAL_EARLY`, and was spike-verified in-game
  renamed to `winmm.dll` (`early plugin … loaded`). `UAL_EARLY`
  arrived in v10.1.0 — v10.0.x and 9.7.4 do not have it (checked
  binaries). Re-scan the shipped file's hash before each release.
- Early jobs (Last Resort mount, menu resolution, skip-intro, the two
  arg globals) run in the ASI's early `DllMain` under `UAL_EARLY`;
  everything else in `InitializeASI`. Base-address guard
  (`exeBase == 0x400000`) before any poke, as planned.
- `DontLoadFromDllMain=0` remains a documented fallback if a future
  loader ever drops early loading (proven working on 9.7.4).

## Reproduce

```
wsl -u root -d archlinux -- bash -lc "cd …/asi/spike && sh build.sh && sh build.sh noearly"
# copy winmm.dll (10.1.3) to game folder, asi/spike/build/SWAT3Spike.asi to plugins\,
# plugins\global.ini with [GlobalSets] DebugLog=1, launch swat_original.exe, read plugins\SWAT3Spike.log + WINMM.log
```
