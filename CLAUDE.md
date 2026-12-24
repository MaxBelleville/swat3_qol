# swat3_qol

Mods for SWAT 3 (1999, GOG Elite Edition) by Marvin (not a coder: explain things plainly, no jargon).

## Parts
- `launcher/` - SWAT3Launcher.exe: settings for the renderer / QoL / ragdoll ini files, mod manager
  (game's own Mods folder + `Mods=` line in swat.ini), Play button. Win32, single file.
- `renderer/` - ddraw.dll (Direct3D 11 renderer, base name swat3d11, ini swat3d11.ini). Since ASI
  phase 2 (2026-12-15) it is graphics-only + the QoLRendererApi exports (qolapi.h/api.cpp) and owns
  MovieFix (movieproxy.cpp). Historically held the QoL features too. Wall blood was dropped on purpose.
- `shared/` - the SWAT 3 exe address registry, split by family under `shared/symbols/`
  (SWAT_FN_/SWAT_G_/SWAT_VT_/SWAT_SITE_ constants, incl. the SWAT3Enhanced set for
  phase 4); `shared/swat_symbols.h` is the umbrella include. Never hard-code a new
  hex address in code — add it to the matching family file. `asi/src/symbols.h` and
  `renderer/src/symbols.h` are the per-folder inclusion points.
- `asi/` - SwatLastResortASI.asi: all game patches + QoL features (moved from the renderer in phase 2),
  incl. controller support (`pad.cpp`), menu-option navigation + redrawn main menu (`shell.cpp`),
  in-game GRAPHICS/CONTROLLER options pages + custom mission list (`options.cpp`), and the
  minimal script test rig (`testrig.cpp`, asleep unless `SWAT3D11_TEST` is set) - all ported from
  upstream main 0.18.0-0.19.1 (2026-12-24);
  loaded by the Ultimate ASI Loader (winmm.dll v10.1.2 renamed; see asi/README.md). Shares swat3d11.ini
  with the renderer; logs to plugins\SwatLastResortASI-HHMMSS.log (one per launch). `asi/spike/` = phase-0 probe (throwaway).
- `ragdoll/` - physics tests only since ASI phase 3 (2026-12-15): the ragdoll code itself moved to
  `asi/src/` (`rag.cpp`, glue `ragdoll.cpp`, merged hit hook in gamefix) and `dsound.dll` was retired.
  Its settings stay in root `swat3ragdoll.ini`; lines go to the ASI log. `ragdoll/tests/run.sh` runs an
  offline physics test against a fake game (a simulation, not SWAT 3) and draws the poses.
- `notes/` - reverse-engineering notes about swat.exe. The main RE workspace (Ghidra decompile,
  symbols, AI internals) now lives on Marvin's PC at `source\repos\swat3-re` (local only).
  Organized by purpose
  (`re/` findings by subsystem, `process/` method and plans, `design/` clean-room
  designs, `reference/` external docs; see `notes/README.md`).
  `notes/process/asi-rework-plan.md` - agreed plan
  (2026-12-15) to move QoL+ragdoll out of ddraw/dsound hijacks into plugins\SWAT3QoL.asi
  (Ultimate ASI Loader via winmm.dll), adopting SWAT3Enhanced's features, keeping exe variants.

## Rules
- Commit and push after every meaningful change, so a workspace reset never loses work again.
- Never commit game files (swat.exe, swat_original.exe, .gsa/.gsm/.res/.dat assets) or build outputs.
- Tests run under Wine are simulations, not the real game: always say so to Marvin.
- Marvin runs the ORIGINAL swat.exe (named swat_original.exe) with Last Resort mod data in the folder.

## Build
Cross-compiled with llvm-mingw (i686 for the game DLLs, which must be 32-bit; x86_64 for the launcher).
Launcher: windres launcher.rc -> res, then clang++ -O2 -mwindows launcher.cpp + res
-lcomctl32 -lshell32 -luser32 -lgdi32 (add -DLAUNCHER_TEST for the -tab/-flip/-save test switches).
