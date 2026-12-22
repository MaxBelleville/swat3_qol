# Solver-issue baseline (ragdoll harness, 2026-12-20)

The harness is deterministic, so these numbers are a reproducible baseline for
the symptoms reported in game.

## Metrics (6 scenarios, default settings)

| scenario | worst bone stretch | worst jump (snap) | wall penetration | rest jitter |
|---|---|---|---|---|
| s0 dies | 4.16 | 42.1 u (L Toe0) | 0 | 0.00 u/frame |
| s1 shot in the chest | 4.32 | 22.1 u (R Toe0) | 0 | 0.00 |
| s2 near a wall | 5.36 | 50.7 u (R Toe0) | 6.0 u (5 frames >4u) | 0.00 |
| s3 near a box | 5.24 | 25.9 u (R Toe0) | 0 | 0.00 |
| s4 shot while lying | 5.40 | 7.0 u (R Forearm) | 0 | 0.00 |
| s5 in the air | 2.57 | 3.6 u (R Forearm) | 0 | 0.00 |

- **Snapping** = one-frame bone jumps of 20-50 units, worst on feet/toes.
- **Wall sticking** = penetration up to 6 units in the wall scenario.
- **Twitching at rest** does not reproduce here: rest jitter is exactly 0. In
  game it must come from the settling phase, re-activation by hits, or frame
  timing - not from a resting body being unstable.
- Limb roll reaches 164-180 degrees in every scenario.

## Attribution (box scenario, one solver pass disabled)

| disabled | worst jump |
|---|---|
| nothing | 50.7 |
| joint limits (dbg 1) | **6.3** |
| level collision (dbg 4) | 13.1 |
| shape matching (dbg 8) | 29.8 |
| self collision (dbg 2) | 32.1 |

**Joint-limit corrections are the dominant snap source**, wall collision is
second. A correction rotates far points (the toe is 20-38 units from its
pivot), so a full hinge snap moves the toe tens of units in one frame.

## Second mitigation: cumulative per-step cap

`TurnChainCapped` / `TurnPointCapped`: every joint correction spends from a
per-point budget (`kJointMaxMove = 8` units) that is reset once per step and
shared by the main iterations and the final limits pass.

Worst jumps after: s0 21.0, s1 11.4, s2 20.1, s3 24.7, s4 7.3, s5 3.6
(roughly halved, s0 and s2 from ~50 to ~20).

Trade-off measured: in the wall scenario the penetration now lingers
(5.0 units deep over 546 frames vs 5 frames before) - with less joint pull a
limb caught in a wall stays there longer. Wall handling, not joint force, is
the next thing to fix there (`KeepOut` cannot resolve a point that starts
inside a solid).

Next: cap cumulatively per step (or only in the last iteration), or lower
`kLimitK`; re-measure with this baseline.

## Inside-solid handling (the wall-sticking fix)

`PushOutOfSolids`: a point with no contact plane is probed by tracing from
40 units outside towards it along the six axis directions. When the hit face
has the point BEHIND it (`dot(p - hit, n) < 0`), the point is embedded; the
shortest exit is applied along that face's normal. One point per fourth step
(round robin) keeps the trace cost small.

Result: wall-scenario penetration 5-6 units over 546 frames -> **0.0** (no
penetration in any scenario), with the other metrics unchanged (jumps
21/13/26/25/7/4, rest jitter 0). This uses the engine trace's normal
semantics only - a trace that starts inside a solid is still unusable, so
the probe always starts outside.
