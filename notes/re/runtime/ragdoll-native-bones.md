# Ragdoll on native bones (rework)

Goal: drive the ragdoll from the engine's real skeleton instead of our hand-built
22-bone/23-point model. Started 2026-12-20.

## What is already native

`rag.cpp` already reads the engine skeleton (`skel+0x50` bone array, `+0x54`
count, `+0x58` root), matches bones by 3ds Max Biped name, reads parent
indices (`bone+0x14`), world matrices (`bone+0x18`) and local matrices
(`bone+0x48`), calls the game's `SKELETON_FK`, and writes local matrices back.
The skeleton dump (RAG_DUMP_SKEL=1) shows **52 bones** per character: the
biped plus 24 finger bones, ponytails, toes.

## What is still ours

- the 23-point body model (`enum Pt`, `kMass/kSelfR/kWorldR/kGroup`),
- the hand-tuned anatomical joint ranges (`kHipRange`, `kKneeMax`, ...),
- the shape-matching clusters and the pose rebuild math.

The engine supplies the graph and the bone lengths but no joint limits or
collision shapes, so those stay ours by design.

## Stages

1. **Runtime point count, no behaviour change.** `Body` gets `int np` and its
   own `mass/selfR/worldR/group` arrays (max `kMaxPts`); every solver loop uses
   `b->np`; the builder still produces the same 23 points in the same order.
   Verified by byte-identical harness output (`tests/out/s0..s5.bin`).
2. **Generic builder.** Classify bones from the hierarchy (root = pelvis,
   spine chain from head's ancestors, arms from clavicle subtrees, legs from
   the root's other children, fingers attached to the hand) instead of the
   fixed name table; add one point per remaining non-finger bone (ponytails,
   clavicles, toes).
3. **Derived parameters.** Mass and radii from bone length; joint limits from
   the rest pose; fingers rigidly follow the hand.

## Verification loop

`ragdoll/tests/run.sh` builds the real `rag.cpp` against a fake game and writes
per-scenario frame dumps. `tools`-free check: compare `out/sN.bin` with the
saved baselines after every stage (byte-identical for stage 1; visually via
`plot.py` after stage 2+).

## Progress

- 2026-12-20 stage 1: `Body` has `np` + its own `mass/selfR/worldR/group`
  arrays; all solver loops use the live count. Harness output byte-identical
  for all six scenarios.
- 2026-12-20 stage 2a: bone matching is hierarchy-based (`Classify`):
  head anchor -> spine chain, neck's other children -> arms, pelvis's
  non-spine children -> legs, longest-child descent per limb. The name table
  is gone. Harness output still byte-identical. `RAG_DUMP_SKEL=1` also logs
  the classification for a live skeleton.
- 2026-12-20 stage 2b: every non-finger bone not covered by the semantic
  points (clavicles, ponytails, ...) becomes an extra point (`Body::nAtt`,
  `attParent/attPoint/attBone/attLen`), tied to its nearest mapped ancestor
  by a distance constraint solved in `Lengths`, with mass/radii from its
  bone length; `WritePose` role 5 drives the bone by swinging from its rest
  direction to the simulated one. Fingers stay attached to the hand. The
  harness model is now 29 points with 6 extra attachments (2 clavicles +
  4 ponytails); all six scenarios settle sanely (no NaN recoveries), with
  rest metrics comparable to before.
- 2026-12-20 stage 3: joint limits from the game's own animation. The bone
  records carry no limit data (their tail fields are per-frame transform
  state), so `SampleAnim` measures joint angles from the live skeleton in
  SKIN_UPDATE (20 Hz, skipped while our ragdoll owns the skeleton) and keeps
  the observed maxima per skeleton. At death, `Activate` widens the
  effective limits only where the animation exceeded the anatomical
  constants - bounded on purpose (ball joints at most +50%, hinges/cones at
  most +30%, +10 deg margin), never tightening. Animation is expected to be
  the outer bound a ragdoll may round slightly.
- 2026-12-20 twist fix: the [RAGTWIST] log (per-second per-limb axial roll)
  showed limbs rolling 100-180 deg about their own axes and never
  recovering - the hip/shoulder limits constrain direction only and the
  hinges constrain bend, so axial roll was unconstrained. Point-space roll
  corrections bounded it but stopped the body settling (the correction
  injects energy every iteration). Fix: `ClampTwist` on the bone rotation
  output (`UpdateBoneRotations`) - swing-twist decomposition about the
  bone's own axis, keeping the swing and clamping the twist to 45 deg at the
  chain root and 30 deg on hinge segments. The proxy points keep their
  solved positions, so settling is unchanged while the drawn pose cannot
  roll further than that.
- 2026-12-20 torso: the hips and chest clusters share only `P_SPINE1`, so the
  spine could fold or shear apart in the middle. `Lengths` now keeps the
  pelvis-to-chest chord from growing past its start length (max distance
  only: bending shortens it legitimately). Also added `tools/rag_view.py`:
  renders the harness frame dumps to a PNG strip with PIL, so poses can be
  compared visually without matplotlib.

## Open: in-game crash with the ASI ragdoll active

Bisect (2026-12-20, all runs with the old `dsound.dll` ragdoll moved away):

| Configuration | Result |
|---|---|
| ragdoll disabled (`Enabled=0`: no hooks installed) | no crash, 2 of 2 runs |
| hooks installed, Scan + inter-body off, no bodies | crash ~5-6 s after load, 2 of 2 |
| hooks installed, Scan on, no bodies | crash, 1 of 1 |
| hooks installed, ragdoll on (pre-refactor build) | no crash, 1 run (not conclusive) |

Crash shapes: wild jump into heap (c0000096), then c0000005 inside the game's
`SKIN_UPDATE` (0x5744DC reading `[ecx+0x88]` with skeleton=0; 0x5744CF writing
`[edi+0xb4]` with a dangling `this`). The calls come from the skin teardown
path (dtor), i.e. SKIN_UPDATE is invoked on a half-destroyed object.

No `[DEBUG-rag]` lifecycle lines appear before the crash: no ragdoll body is
ever created or simulated, so the physics is not involved. With the hooks
absent the game is stable, so the detour/entry interaction is the suspect.

Caller identified (2026-12-20): the entry stub now records SKIN_UPDATE's
return address (`g_ragCaller`); the null-skeleton call comes from
`0x5744A2` = object loader at `0x5744xx` (EM_COPY / VEC_PUSH_BACK of 0x20-byte
part records / C_TEXTURE_MARK_LOADED, then `SKIN_UPDATE(0)`), not from a
destructor. A `[Trace] Addrs=574200,475f20` run recorded zero hits before the
crash (the dtor never runs), confirming that. The loader call passes an object
whose `+0x78` skeleton is null while the original body dereferences it
unconditionally - a state the vanilla game never reaches (or a race the extra
stub latency exposes). The stub already skips the body for a null skeleton
(`ret 4`), which removed the first crash site; a wild jump follows ~40 ms
later, so a half-initialized part is likely.

Next steps: validate `this` (vtable inside the exe, skeleton readable) before
running anything; investigate whether skipping leaves the loader's part
vector inconsistent (and whether the loader expects SKIN_UPDATE to initialize
the part); compare with the old dsound ragdoll's entry logic (it tolerated
these calls).

Update 2026-12-20 (later): the minidump path was made reliable (log first,
write on a helper thread with a timeout, dump from both the first-chance and
last-chance filters) - it now produces readable dumps
(`crash_20261220_145839_7728_c0000096.dmp` analysed with
`tools/analyze_dump.py`). The wild-jump dump shows the loader return address
(0x5744A2) under heap garbage, with a stack chain through REFRESH_MODEL.
Guards added at the hook entry: skip the original body when the skeleton is
null or when the skin object's vtable is outside the exe image. After the
guards, two consecutive 40-45 s mission runs were clean - the failure is
intermittent, so this is not yet proven fixed; the dumps are now there if it
recurs.
