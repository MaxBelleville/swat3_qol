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
plugins\SwatLastResortASI-HHMMSS.log  this plugin's log (one file per launch)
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
package zip); ragdoll log lines now go to the ASI log (prefixed
`ragdoll:`) instead of `swat3ragdoll.log`. The bullet-hit hook is merged
with the blood-wall splatter into one cave (`PatchHitHooks` in gamefix.cpp).
Offline physics tests: `ragdoll/tests/run.sh` (simulation, not the game).

## Build

`./build.sh` in WSL (llvm-mingw toolchain from `../tools/setup-toolchain.sh`),
like the other modules. `./package.sh <version>` zips the layout above.

## Trace logging (`[Trace]`, opt-in)

`trace.cpp` is a function-entry tracer for reverse-engineering sessions: it
replaces the first byte of each configured function with `INT3`, and a
vectored exception handler logs the hit and single-steps the original
instruction before re-arming. No debugger is involved, so it works with the
game running normally.

Configure in `swat3d11.ini` (or environment):

```
[Trace]
Enabled=1
Addrs=402610,4059d0,41b950   ; absolute VAs, hex, 0x optional; values below
                            ; 0x400000 are treated as RVAs from the exe base
MaxHits=100000
```

Environment overrides: `QOL_TRACE=1`, `QOL_TRACE_ADDRS=402610,4059d0`.

`Notify=1` mirrors each hit (throttled to one per target per second) into
the game console as `TRACE <target> <- <caller> (#count)`; the tracer only
queues it and the present callback prints it, never the exception handler.

Output goes to `plugins\ASITrace-HHMMSS.log` (one file per launch, like the
main log), one line per hit:

```
T <target> R <return-addr> S1..S3 <stack hints> X0..X2 <[ecx],[ecx+4],[ecx+8]> I <tid> K <tick> AX .. BX .. CX .. DX .. SI .. DI .. BP .. SP .. A0 .. A1 .. A2 .. A3 ..
```

`R` is the immediate caller (`[esp]` at entry); `S1..S3` are stack-scan
caller hints (heuristic: in-image words above the return address; EBP is not
a frame pointer in this binary). `X0..X2` are `[ecx]`, `[ecx+4]`, `[ecx+8]`
when readable - for container entry points that is (vtable, array, count);
`Y0..Y7` are the first eight array entries and `Z0..Z7` their vtable
pointers (class identity). `A0..A3` are the first four stack arguments. Disabled (a no-op) unless
`Enabled=1` or `QOL_TRACE` is set. Multi-threaded races can lose a hit
between a breakpoint and its re-arm; code is never modified incorrectly.

## Crash minidumps (`[Crash]`, opt-in)

`crashdump.cpp` writes a minidump from the unhandled-exception filter (the
same one that already logs registers and a stack walk to the ASI log):

```
[Crash]
MiniDump=1     ; 0 (default) = off
```

Dumps go to `<game>\dumps\crash_<date>_<time>_<pid>_<code>.dmp`
(`MiniDumpNormal | MiniDumpWithThreadInfo`: threads, stacks, module list and
the exception record). `dbghelp.dll` is loaded at crash time only, so the
plugin keeps no hard dependency on it. Open the dump in Rizin and map the
crashing stack against the named project.

Engine fatals (`SWAT_FN_FATAL_ERROR`, e.g. "Texture ... is an invalid size")
also write a dump now (code 00000000, tag FATAL in the log), so handled fatal
exits are dump-visible as well. Analyze them with `tools/analyze_dump.py`.


