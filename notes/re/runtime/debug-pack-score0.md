# Debug pack: score-0 callers

## Results (chain-enabled trace run, ASITrace-215330, 2026-12-18)

25,046 hits; stack-scan chains (`S1..S2`) gave usable caller chains:

- `ACTOR_STATE_RENDER` ← `KEY_FILTER_499730+0x234` ← `BROADCAST_VT4C+0x1C`
  ← `ENGINE_FRAME_UPDATE+0xCA` (18,690) - hot per-frame broadcast path.
- `ENGINE_FRAME_UPDATE` ← `FRAMEWORK_FRAME+0x12` ← `FRAMEWORK_RUN+0x41D`
  ← `FRAMEWORK_WNDPROC` (3,185).
- `WORLD_BLOB_ATTACH` ← `BROADCAST_VT4C+0x1C` ← `ENGINE_FRAME_UPDATE+0xCA`
  ← `SWAT_VT_ENGINE` (3,116) - same broadcast hub.
- `KEY_SWITCH` ← `KEY_FILTER_499730+0x67` ← `CHANNEL_SET_FLAG+0x20`
  ← `PROCESS_CMD_423600+0xBF` (49) - input command path.
- `ANIMATION_SECTION_LOAD` ← `DATATABLE_FIND_EX+0x118` ←
  `TABLE_CREATE_OR_FIND+0xB2` (3) - datatable cache load.
- `PROCESS_HUGE_425AC0` ← `BIGLIST_DTOR+0x198` (2, various frames).

Conclusion: score-0 meant vtable-only dispatch, not dead code. `BROADCAST_VT4C`
is a per-frame dispatch hub worth a deep read; `S3 00400000` is module-base
noise on the stack.

## Results (first trace run, single-frame `R` only, 2026-12-18)

7 of 8 targets hit; callers identified for every one (78,024 hits total):

- `SWAT_FN_ACTOR_STATE_RENDER` (`0x487940`): 54,762 hits, all from
  `SWAT_FN_KEY_FILTER_499730+0x234` (`0x499964`) - the hot dispatcher.
- `SWAT_FN_ENGINE_FRAME_UPDATE` (`0x4059d0`): 13,143 hits, all from
  `SWAT_FN_FRAMEWORK_FRAME+0x12` (`0x5571b2`) - once per frame.
- `SWAT_FN_WORLD_BLOB_ATTACH` (`0x41b950`): 9,129 hits, all from
  `SWAT_FN_BROADCAST_VT4C+0x1C` (`0x424f4c`) - a broadcast dispatcher.
- `SWAT_FN_KEY_SWITCH` (`0x48c0f0`): 281 hits, 280 from
  `SWAT_FN_KEY_FILTER_499730+0x67`, 1 from `KEY_SWITCH+0x21D` (re-entry).
- `PROCESS_HUGE_425AC0` (`0x425ac0`): 14 hits, from
  `SWAT_FN_BIGLIST_DTOR+0x198` (`0x425a98`).
- `SWAT_FN_ANIMATION_SECTION_LOAD` (`0x402610`): 6 hits, from
  `SWAT_FN_DATATABLE_FIND_EX+0x118` (`0x4025e8`).
- `SWAT_FN_BIG_47CD30` (`0x47cd30`): not hit - candidate dead code.
- `0x566284` (mid-function texture check probe): 689 hits; its `R` field is
  not a return address (not function entry), ignore for caller analysis.

Goal: find out whether score-0 functions (no static incoming CALL/DATA refs)
ever run, and who calls them at runtime. A breakpoint with a backtrace is the
right primitive; no stepping.

Preferred method since 2026-12-18: the in-plugin tracer
(`asi/src/trace.cpp`, `[Trace]` in `swat3d11.ini`, see `asi/README.md`). It
needs no debugger at all: set `Enabled=1` and `Addrs` to the breakpoint set
below, play a mission, quit, and the hits (target, return address, tid, tick,
registers, stack args) land in `plugins\ASITrace-HHMMSS.log` (one file per
launch).
The debugger options below remain for interactive sessions.

## Breakpoint set

| Address | Size | Name |
|---|---|---|
| `0x402610` | 942 | `SWAT_FN_ANIMATION_SECTION_LOAD` |
| `0x4059d0` | 574 | `SWAT_FN_ENGINE_FRAME_UPDATE` |
| `0x41b950` | 1435 | `SWAT_FN_WORLD_BLOB_ATTACH` |
| `0x425ac0` | 2891 | `PROCESS_HUGE_425AC0` |
| `0x47cd30` | 4927 | `SWAT_FN_BIG_47CD30` |
| `0x487940` | 329 | `SWAT_FN_ACTOR_STATE_RENDER` |
| `0x48c0f0` | 549 | `SWAT_FN_KEY_SWITCH` |
| `0x492a80` | 539 | `SWAT_FN_CURSOR_UPDATE` |

Chosen from the 234 size>=0x80 score-0 candidates: animation, engine frame,
mission load, huge game body, merged blob, renderer, input, UI cursor.

## Option A: rizin CLI (scripted, recommended)

Run from the game directory:

```
rizin -d swat.exe -i "C:\Users\maxbe\Documents\swat3_qol\tools\debug_score0.rz"
```

- The script prints the memory maps, arms 8 module-relative breakpoints
  (`dbm swat.exe <offset>`, robust against a non-0x400000 image base), each
  with a `dbc` command that prints a HIT marker + backtrace, then continues.
- Play as normal. Every hit writes `==== HIT <addr> <name>` followed by the
  call stack.
- Quit the game to end the session.
- If the game is unplayable under the debugger (timing), note which
  breakpoints hit before it became unplayable.

## Option B: Cutter GUI (beta debugger)

1. Open `swat.exe` in Cutter (the patched, playable exe).
2. Debug -> Start (F9), pick the native debugger.
3. Check the Maps panel: the swat.exe image base should be 0x400000. If it
   differs, add the difference to every address below.
4. Breakpoints panel -> add each address from the table.
5. Continue (F5) and play. When a breakpoint hits, read the Stack widget:
   each frame shows a return address; note the nearest registry function
   for each.
6. Note which addresses hit, in what order, and repeat-hits-per-second
   (a per-frame hit means we should make it conditional next round).

## Option C: Cutter bridge (agent-assisted, verified 2026-12-18)

REA can talk to a running Cutter through the local Cutter bridge plugin, so
an agent can execute Rizin commands inside the live Cutter session:

- Verified working: Cutter 2.4.1 (packaged bridge plugin), sessions found
  via `list_cutter_sessions`, and commands run via `cutter_command`
  (e.g. `%v 6*7` -> `0x2a`).
- What the agent can do quickly: arm/remove breakpoints (`dbm swat.exe
  <offset>`, `db-*`), read state while paused (`drj`, `dbt`, `px`),
  disassemble, query the project.
- What it should not do through the bridge: `dc` for a long free-run.
  Continue blocks until the next stop and each bridge request has a 25 s
  deadline; a timeout leaves an unknown-execution state that blocks new
  commands.
- The debuggee continues to be started/stopped/resumed from Cutter's GUI.
  The agent queries the paused state.

Workflow:
1. You start debug in Cutter and continue.
2. At a hit (or pause), tell the agent; it reads `dbt`/`drj` and maps the
   return addresses to registry names.
3. Agent can arm the next round of breakpoints before you continue.

## Option D: Ghidra debugger (user-driven, chosen 2026-12-18)
Ghidra 12.2 is installed at
`C:\Users\maxbe\AppData\Local\ghidra_12.2_PUBLIC`. Run Ghidra as
administrator (swat.exe needs admin; attach requires the same).

1. Open the Debugger tool in Ghidra and attach to the running `swat.exe`
   (Debugger -> Configure and Run / Attach; on Windows the native dbgeng
   connector is the usual choice).
2. In the program's listing (image base 0x400000), set breakpoints on:
   `0x402610`, `0x4059d0`, `0x41b950`, `0x425ac0`, `0x47cd30`, `0x487940`,
   `0x48c0f0`, `0x492a80`.
3. Resume, then load MissionA (or the sample mission) and play.
4. At each breakpoint hit, paste back:
   - the hit address
   - the full stack/backtrace (each frame's address is enough; module
     + offset or absolute address)
   - registers eip/esp/ecx/edx/eax
   - one line of game context (loading? aiming? command map? firing?)
5. I map every return address to its registry function and design the
   next breakpoint round.

Notes:
- If Ghidra cannot attach, first check that both Ghidra and swat.exe run
  at the same elevation.
- If a breakpoint fires extremely often, note the rate and I will make it
  conditional next round.
- The image base should be 0x400000; if the Debugger shows a different
  module base, paste it and I will rebase the addresses.


## What to record per hit

- address + hit marker
- full backtrace (return addresses)
- what was happening in the game (menu? mission start? combat? debrief?)

Paste the log back and I map each return address to its registry function
and decide the next breakpoint set (e.g. make hot ones conditional, add
callers of callers, or conclude a function is genuinely dead).

## What a miss means

If a breakpoint never fires across a whole mission + menu + debrief cycle,
the function is likely dead code, an error path, or called only from a
feature we didn't exercise. That is itself a useful result; we then either
drop it from the vtable-walk list or try a different scenario.
