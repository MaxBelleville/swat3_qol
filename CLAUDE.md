# swat3_qol

Mods for SWAT 3 (1999, GOG Elite Edition) by Marvin (not a coder: explain things plainly, no jargon).

## Parts
- `launcher/` - SWAT3Launcher.exe: settings for the renderer / QoL / ragdoll ini files, mod manager
  (game's own Mods folder + `Mods=` line in swat.ini), Play button. Win32, single file.
- `renderer/` - ddraw.dll (Direct3D 11 renderer, base name swat3d11, ini swat3d11.ini) with the QoL
  features built in (command menu, nametags, quick restrain, game fixes, controller support in `pad.cpp`, and the
  GRAPHICS / CONTROLLER pages in the game's Options menu and the custom mission list in `options.cpp`, menu navigation and the
  redrawn main menu in `shell.cpp`; its picture `swat3d11_menu.jpg` is game art: never commit it). Rewritten after the
  2026-11-18 workspace reset; 0.15.1 confirmed working by Marvin. Wall blood was dropped on purpose.
- `ragdoll/` - dsound.dll (swat3ragdoll.ini). Rewritten after the reset (0.5). `ragdoll/tests/run.sh`
  runs an offline physics test against a fake game (a simulation, not SWAT 3) and draws the poses.
- `notes/` - reverse-engineering notes about swat.exe. The main RE workspace (Ghidra decompile, symbols,
  AI internals) now lives on Marvin's PC at `source\repos\swat3-re` (local only).

## Rules
- Commit and push after every meaningful change, so a workspace reset never loses work again.
- Never commit game files (swat.exe, swat_original.exe, .gsa/.gsm/.res/.dat assets) or build outputs.
- Tests run under Wine are simulations, not the real game: always say so to Marvin.
- Marvin runs the ORIGINAL swat.exe (named swat_original.exe) with Last Resort mod data in the folder.

## Build
On Marvin's PC: `renderer/build.bat` (Visual Studio) makes `renderer/build/msvc/ddraw.dll`.
`renderer/src/testrig.cpp` is a test helper, asleep unless the environment has SWAT3D11_TEST=1: it runs
the real game off-screen and plays commands and a simulated controller from `swat3d11_test.txt`.
Cross-compiled with llvm-mingw (i686 for the game DLLs, which must be 32-bit; x86_64 for the launcher).
Launcher: windres launcher.rc -> res, then clang++ -O2 -mwindows launcher.cpp + res
-lcomctl32 -lshell32 -luser32 -lgdi32 (add -DLAUNCHER_TEST for the -tab/-flip/-save test switches).
