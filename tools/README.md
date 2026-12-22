# tools

Everything here either builds the mods, maintains the address registry
(`shared/symbols/`), or helps analyze the game exe and its runtime logs.

## Build

| File | What |
|---|---|
| `setup-toolchain.sh` | Rebuilds the WSL build environment (sysroot + `wcc` wrapper) from system clang/lld and mingw-w64 headers. Run automatically by the build scripts when missing. |
| `rt.c`, `cxx.cpp` | Minimal compiler runtime and C++ support for the `-nostdlib` DLL builds. |

## Registry and symbol exports

| File | What |
|---|---|
| `swat_syms.py` | The single loader for `shared/symbols/*.h`. All other tools import it, so the registry layout lives in one place. |
| `rizin_import_symbols.py` | Generates the Rizin/Cutter command script; can apply it (or a delta) to a project. Output `rizin_import_symbols.rz` is generated, not committed. |
| `export_map.py` | Generates debugger symbol files from the registry: `swat.map` (Ghidra/x64dbg), `swat_symbols.txt`, `swat.windbg`. All generated, not committed. |
| `gen_trace_symbols.py` | Generates `asi/src/trace_symbols.gen.h` for the in-game trace overlay (run by `asi/build.sh`). |

## Patch verification

| File | What |
|---|---|
| `gen_patch_manifest.py` | Regenerates `patch_manifest.json` from a reference `swat_original.exe`. |
| `verify_hooks.py` | Checks every byte-checked patch site against game exe(s) and audits sources for unregistered addresses / undefined symbols. |
| `patch_manifest.json` | Checked-in data: address, length and expected bytes per patch site. |

## RE workflow

| File | What |
|---|---|
| `sweep_plan.py` | Fast-pass planner for an address sweep: classifies trivial stubs, skips byte-hash duplicates, lists what needs decompiling. |
| `known_hashes.json` | Checked-in data: function byte hashes used by `sweep_plan.py`. |
| `batch_emit.py` | Emits (or writes) the notes section and registry entries for a batch; inserts symbols into the right family file. |
| `debug_score0.rz` | Rizin session script for the score-0 probe (see `notes/re/runtime/debug-pack-score0.md`). |
| `analyze_dump.py` | Static minidump analyzer with symbolized backtrace. |
| `trace_report.py` | Summarizes an ASITrace log per target (hit counts, callers, first hit). |
| `soak.py` | Soak-test harness: boots the real game N times, reports crashes, restores the folder afterwards. |

## Regenerating deleted artifacts

```sh
python3 tools/rizin_import_symbols.py          # tools/rizin_import_symbols.rz
python3 tools/export_map.py --exe swat.exe      # swat.map, swat_symbols.txt, swat.windbg
```
