# SwatLastResortASI — the game-side plugin (formerly the QoL half of ddraw.dll)

All game patches and QoL/gameplay features live here now (gamefix, hooks,
command menu, nametags, quick restrain, console, movie proxy; ragdoll and
the SWAT3Enhanced features join in later phases). The graphics renderer
stays `ddraw.dll` in the game folder; this ASI talks to it through its
exported API (`renderer/src/qolapi.h`).

## Install layout (game folder)

```
winmm.dll                      Ultimate ASI Loader (below)
plugins\SwatLastResortASI.asi  this plugin
plugins\global.ini             loader settings (DebugLog=0 default)
plugins\SwatLastResortASI.log  this plugin's log (per run)
ddraw.dll                      the D3D11 renderer (separate package)
swat3d11.ini                   shared settings (renderer + ASI read the same file)
```

Removing `winmm.dll` (or the `.asi`) disables this plugin; the renderer
still runs the game graphics-only. Removing the renderer makes the ASI
log "renderer API not found" and run patches-only.

## The loader binary (`loader/winmm.dll`, not in git)

Ship **Ultimate ASI Loader v10.1.2**, not 10.1.3: 10.1.3 (2026-12-14) is
flagged by Windows Defender as `Trojan:Win32/Tecabans.ST!cl` (verified
false positive — download SHA-256 matches GitHub's asset digest), while
10.1.2 scans clean by hash and has `UAL_EARLY` (both spike-verified;
see `asi/spike/README.md`). To fetch: download
`Ultimate-ASI-Loader.zip` from the v10.1.2 GitHub release, take its
`dinput8.dll` (union exports incl. winmm) and copy it to
`asi/loader/winmm.dll` (git-ignored). Re-scan the file's hash with
Defender before each release. Loader license: `loader/LICENSE.txt` (MIT).

## Ragdoll

The ragdoll physics (`rag.cpp`, hooks in `ragdoll.cpp`) lives in this ASI
since phase 3 — there is no `dsound.dll` anymore (delete any leftover copy
from the game folder; the ASI detects it, stays inactive, and tells you).
Settings remain in `swat3ragdoll.ini` in the game folder (shipped in the
package zip); ragdoll log lines now go to `SwatLastResortASI.log` (prefixed
`ragdoll:`) instead of `swat3ragdoll.log`. The bullet-hit hook is merged
with the blood-wall splatter into one cave (`PatchHitHooks` in gamefix.cpp).
Offline physics tests: `ragdoll/tests/run.sh` (simulation, not the game).

## Build

`./build.sh` in WSL (llvm-mingw toolchain from `../tools/setup-toolchain.sh`),
like the other modules. `./package.sh <version>` zips the layout above.
