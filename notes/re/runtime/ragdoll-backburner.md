# Ragdoll: backburner notes (2026-12-21)

Parked after the native-bone rework (see `ragdoll-native-bones.md`,
`ragdoll-rigid-joints-plan.md`, `ragdoll-solver-baseline.md`,
`ragdoll-references.md`, `skin-update-skinning.md`).

## Where it stands

Working: hierarchy classification, extra bone points, animation-sampled
limits, rigid-joint model with elliptical cone-twist limits and PD motors
(pose layer), per-point joint budget, inside-solid depenetration, reliable
minidumps, an offline harness with visual output (`tools/rag_view.py`), and
the twist acceptance test (`ragdoll/tests/twist.sh`: rigid joints stay within
limits; the point solver mostly does now too).

Not fixed: proxy-point axial roll still reaches 145-180 deg in bad cases,
occasional in-game crashes with the ASI ragdoll active, bodies rising to the
ceiling (twice, 2026-12-20), a body glitching into the floor, and general
twitching/snapping in the settling phase (worst one-frame jumps ~20 units
after all caps).

## Tests to write / run

- **Old-vs-new A/B in the harness**: the pre-rework 0.6.5 rag.cpp is in git
  (`aee87df^:ragdoll/src/rag.cpp`). Add weak stubs for the new debug exports
  in harness.cpp so it links, then compare snaps / penetration / jitter /
  roll with the current build. Answers "is the rework actually worse?".
- **Ceiling-climb repro**: the harness has no ceiling; add a ceiling plane to
  a scenario and try to make a body rise into it. The `[RAGDBG]
  depenetration` log lines are the first thing to check in the next in-game
  occurrence.
- **Floor-glitch repro**: deep-embed scenario (start a limb below the floor)
  and assert it exits upward.
- **Crash repro (ASI ragdoll)**: the 40 s mission runs crashed 5/6 before the
  guards and 0/2 after; repeat N times, and use `dumps/` (the dump path is
  fixed) to symbolize `crash_*_c0000096.dmp`.
- **Rest-jitter stress**: multiple bodies piled (harness has inter-body);
  rest jitter is 0 for one body but not measured for piles.

## Decompilations that would still help

- The skinning blend loop in SKIN_UPDATE: exact weight layout and whether
  weights are normalized (we only confirmed vertices are transformed by the
  12-float bone matrices).
- The model bone index table `[model+0x6c]`: can indices exceed the
  skeleton's bone count? We never validate it.
- SKELETON_FK's temp matrix array: confirm the 100-entry cap (a garbage bone
  count could overflow it - a candidate for the wild-jump crash).
- The cell/BSP structures for proper inside-solid queries (cells.cpp has the
  loader; a real "which cell is this point in" test would beat axis probes).

## qol_trace / in-game instrumentation ideas

- Arm `SKIN_UPDATE` callers with the trace (the entry itself is detoured, so
  arm the call sites / the loader at 0x5744xx).
- Trace `DTOR_574200` and `MODEL_RELEASE_ALL` on a crash run (zero hits before
  the crash last time - try other teardown entries).
- Log `[RAGDBG]` depenetration pushes (already in), pelvis height over time,
  and per-body state transitions to correlate with what is seen.
- Watch `senar_roni`/`osman_s`-style rising bodies: log pelvis y at activation
  and per second.

## Design directions

- **Articulated solver (c)**: rigid bodies for bones with real joint
  constraints in the dynamics (references: Bullet cone-twist, Rapier/PhysX
  joint drives, DigitalRune ragdoll). The pose layer alone cannot control a
  solver that moves the points under it.
- If staying point-based: derive the ball-joint swing axes per joint from the
  rest pose and clamp roll in the solve with a per-step budget (in progress),
  and consider solving contacts before limits so limits do not fight walls.
- Wall handling: prefer the engine's own BSP/cell lookup over axis probes.

## Settings as of parking

Shipped defaults: `RigidJoints=0`, `ExtraBones=0`, `SampledLimits=1`,
`TwistClamp=1`, `FinalLimits=1`, `InterBody=1`. In-game best found so far:
`ExtraBones=0`, `TwistClamp=1`, `FinalLimits=0`.

## REA decompile round (2026-12-21): animations/skeletons

swat.exe sha256 038bb1ee (REA/Ghidra 12.2). Pseudocode plus assembly for
SKIN_UPDATE (0x5744C0); pseudocode for SKELETON_FK (0x573BB0) and helpers.

### Skinning blend weights (resolved)

- Influence entry = 6 bytes: u16 index, float weight (asm `ADD ECX,0x6` per
  influence; the second pass reads the weight at `[ECX+2]`).
- Group header = u16 influence count; groups at `[model+0x48]`, group count
  at `[model+0x40]`; the destination vertex base `[model+0x38]` increments
  per group.
- Per group the loop computes avg = (1/n) sum p_i, acc = sum w_i (p_i - avg),
  divides acc by sum w_i (0x57473D, 1.0f at 0x65E290), then stores avg + acc.
  Algebraically this is sum(w_i p_i)/sum(w_i): weights ARE normalized.
- Edge cases: n == 0 gives 1/0 and 0*inf -> a NaN write; sum w == 0 falls
  back to the plain average.

### Bone index table [model+0x6C] (resolved: unchecked)

- Entry = 8 bytes: u16 marker (+0), u16 vertex index (+2), s16 count (+4);
  marker 0xEEEE = unused.
- For each entry, `count` vertices are transformed with the matrix at
  boneArray + (marker + base) * 0x94 + 0x18 (bone stride 0x94; see
  0x5745A2-0x5745A8). `base` is a 16-bit model field (likely [model+0x38]).
- SKIN_UPDATE never reads [skeleton+0x54] (bone count) and has no bound
  check: a bad marker/base indexes past the bone array. The ragdoll validates
  nb <= 64 for its own bones, but nothing validates this table.

### SKELETON_FK temp matrix array (confirmed)

- Exactly 100 entries of 0x30 are cleared in a fixed 100-iteration loop;
  stack 0x1368 = 0x12C0 (100*0x30) + 0xA8 locals.
- The temp index is pushed/popped along the parent chain with no clamp. It
  overflows when bone count [this+0x54] > 100, or when a malformed parent
  chain (word at bone+0xA8 pointing forward/cyclic) grows the pending-parent
  stack past 100. The wild-jump crash candidate is plausible.
- End of FK resets [this+0x98] (index list, [this+0x9C] entries) to 0xFFFE
  and stamps [this+0x90] = [PTR_DAT_006b0448+0x4C].

### Cell/BSP inside-solid (state)

- cells.cpp already has the BSP structures and a real point-in-cell walk:
  BspNode is 16 bytes (plane +0, cell +0xC; plane -1 = leaf); CurrentCell()
  descends each solid (front -> node1, back -> node2); CellByBounds() has the
  inside flag.
- rag.cpp PushOutOfSolids still uses the 6-axis trace probe (from p+d*40
  back to p, side = dot(p-hit,n) < -0.5, shortest exit). Replacing it is
  wiring, not RE: expose a cells::PointInSolid/CurrentCell from cells.h and
  use it there.
- Engine side: the AI containment test is GRID_CONTAINS_ID(cell+0x30,
  handle) via CONTAINS_LOOP_4D1200; runtime AI cell stride 0x3A0 with the BSP
  root at +0x30.
