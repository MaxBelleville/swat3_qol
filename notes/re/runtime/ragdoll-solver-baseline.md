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

## Death-pose settle capture (2026-12-23)

Fixed-delay activation (0.15 s) captured bodies mid-death-animation: the
pose often violated solver joint limits, so the first steps snapped limbs
to legal angles (the dominant jump source above), and velocities from the
animation delta added energy. `SettleCapture` (swat3ragdoll.ini, default
on) instead watches the animated points during S_WAIT: activation happens
once movement stays under 0.35 u/frame for ~6 skin updates (death anim
finished), with Delay as the minimum wait and Delay+2.5 s as the cap.
Bodies whose fall was witnessed (pelvis drop >10 u or travel >20 u during
the wait) activate into SIM even when already lying (hips <12 check
bypassed); pre-placed static corpses keep the old S_LYING behaviour.
Settled capture gives ~zero initial velocities and an in-limits rest pose,
and WritePose reproduces the animated pose exactly at takeover.

Follow-up same day (in-game A/B): settle capture alone was not enough -
the per-step `PushOutOfSolids` probe kept shoving resting floor points
11-26 units *downward* (through the floor). Root cause: `FindContacts`
only probed straight down when the movement direction was not mostly
downward, but the near-still fallback direction *is* straight down, so
resting points never registered floor contact; `PushOutOfSolids` then
probed them from below the slab and took the any-exit fallback toward the
probe. Fixes: always downward-probe when the movement trace misses and
the point has no contact, and never take the any-exit fallback for points
that barely moved this step. The two Activate-time depenetration passes
are also skipped for settle-activated bodies (authored ground contact).

Verified in game (2026-12-23, settleCapture=1 vs 0): settled bodies rest in
1.6-2.7 s with 2-6 units displacement and stable rolls, vs settle=0's
26-56 units, depenetration storms and 8 s timeouts. Resting-body door
recheck is change-based (baseline captured on entering rest, 1 s grace):
a door closing through a settled body wakes it once, it re-settles wedged
without spinning or re-waking; a door opening away underneath wakes it via
two consecutive unsupported checks and it drops back to the floor. End
effectors (hand/foot) later dropped the aim swing in UpdateBoneRotations:
hinge transport only, since the aim swing on the short synthetic hand
segment injected wrist roll drift during settling.

Follow-up: a settle-activated body could still roll fully over
(face-up -> face-down in ~1 s, hips rising 12 units). Cause: the
shape-matching clusters (torso/upper/head) fit the best rotation to the
points each pass, and a near-planar point set can fit a flipped rotation
through degenerate configurations; the points are then reprojected onto
the flipped shape. Settle-activated clusters are now clamped to ~60 deg
total deviation from the captured orientation (ShapeMatch), and a fresh
bullet hit clears settleActivated so legitimate large motion is not
limited.

Diagnostics (2026-12-23 late): the rest log now appends the cluster
orientations (`| clusters lower X upper Y head Z deg, att N`). The chest
bone orientation is exactly the upper cluster's q (qBone for every
kUpperBones entry), so a reported upper angle far above the 40 deg cap -
or a large angle while the screenshot shows an even larger squash - tells
us whether the residual deformation comes from the cluster fit itself or
from skinning/joint projection on top of it. Extra bones only add attached
points (clavicles etc.); the three cluster point sets are identical with
ExtraBones 0 or 1, so a visible difference between those two settings
points at the attached-point/rigid-q path, not the clusters.
