# swat3_qol

SWAT 3 QoL / Last Resort enhancement project. Install layout in the game folder:

| File | What |
|---|---|
| `ddraw.dll` + `swat3d11.ini` | Direct3D 11 renderer (graphics only, exports the renderer API) |
| `winmm.dll` + `plugins\SwatLastResortASI.asi` (+ `plugins\global.ini`, `swat3ragdoll.ini`) | Ultimate ASI Loader + the SwatLastResortASI plugin: all game patches, QoL features, ragdoll, and the ported SWAT3Enhanced features |
| `SWAT3Launcher.exe` | Settings/launcher front-end for the above |

Folders: `renderer/` (ddraw.dll), `asi/` (SwatLastResortASI.asi),
`launcher/` (SWAT3Launcher.exe), `shared/` (SWAT exe address registry, split
by family under `shared/symbols/` — never hard-code a new hex address in
code), `tools/` (build toolchain, symbol exports + patch-site verifier),
`ragdoll/tests/` (offline physics tests), `notes/` (reverse-engineering notes
organized by purpose; see `notes/README.md`).

Builds are cross-compiled in WSL with llvm-mingw (see CLAUDE.md).
Set `SWAT_EXE=<path to swat.exe>` before building to run the patch-site
verifier (`tools/verify_hooks.py`) against your exe.
