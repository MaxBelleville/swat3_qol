# Ragdoll v2: rigid-body joints with swing/twist limits and motors

Started 2026-12-20. Goal: replace the point-based limb joints of `rag.cpp` with
explicit bone rigid bodies and proper joints (ball with swing/twist limits,
hinge with range, motors), the architecture real ragdoll systems use
(DigitalRune's ragdoll constraints, bevy-ragdoll + Rapier/Avian joints).

Why: the point solver can only constrain where points are, not how a limb is
oriented around its own axis. The [RAGTWIST] in-game log showed limbs rolling
100-180 deg with nothing to stop it; the current `ClampTwist` only bounds the
drawn pose. Joints fix it at the source.

## What stays

- The native-skeleton bridge: `Classify` (hierarchy mapping), bone records,
  `RootB`, `SKELETON_FK` call, `WritePose` output path (rewritten internals).
- The world collision (`Trace`/`KeepOut`/`FindContacts`), self-collision ideas
  and the inter-body pass - they operate on positions and stay useful.
- The hit plumbing (`RagOnHit`, hit queue) and the stumble/muscle concept.
- The offline harness (`ragdoll/tests`) and the visual viewer
  (`tools/rag_view.py`) as the regression loop.

## Data model

```
struct BoneBody {
    int bone;              // native bone index
    Q   q;                 // world orientation (starts at the skeleton's)
    V3  pos;               // world position of the bone origin
    float invMass;
    V3  invInertia;        // diagonal in the bone's local frame (rod approx.)
};
struct Joint {
    int parent, child;     // Body indices (bone bodies only)
    Q   restRel;           // parent^-1 * child at activation
    float swingCone;       // radians, from the anatomical range
    float twistMin, twistMax; // radians, from the roll clamp
    bool  hinge;           // knee/elbow
    float hingeMin, hingeMax;
    V3    hingeAxis;       // in the parent frame, from the rest pose
};
struct Motor {             // per joint, optional
    float toRest;          // drive towards the rest/anim pose, 0..1
    float maxAngle;        // per-substep cap
};
```

Only bones the model simulates get bodies (the 22 semantic bones + extras);
finger/toe tips and everything else ride along as before (`role 0`).

## Solver (per substep)

1. Integrate: gravity + damping on velocities; `pos += v*h`, `q += 0.5*w*q*h`.
2. Positional pass (a few iterations):
   - joint point constraint keeps `child.pos` at the joint anchor of the
     parent (length from the rest skeleton),
   - world collision for the bone segment (reuse `Trace`),
   - self/inter-body spheres at bone origins (reuse the point passes).
3. Angular pass per joint, parent to child:
   - `qrel = q_parent^-1 * q_child`;
   - swing-twist decomposition about the child's rest axis:
     `qrel = q_swing * q_twist`;
   - clamp `q_swing` to the cone and `q_twist` to [twistMin, twistMax]
     (hinge: project onto the hinge axis and clamp the angle);
   - correction `dq = q_clamped * qrel^-1`; distribute by inverse inertia:
     `q_child = dq^a * q_child`, `q_parent = dq^-b * q_parent`, a+b=1,
     a = I_child/(I_parent+I_child).
4. Velocity update from positional/orientation changes; friction on contacts.
5. Motors (while the muscle timer lasts): after the angular pass, rotate the
   child towards the rest pose by `min(maxAngle, toRest * error)`.

Substepping stays as today (120 Hz simulated with up to 6 substeps per frame).
Limits in radians come from the existing anatomical constants (they are the
best information we have); `SampledLimits` can widen `swingCone`/hinge range
from the animation samples exactly as it does now.

## Pose output

`WritePose` becomes direct: for each simulated bone, `local = q_parent^-1 *
q_child` with translation from `pos`; write `bone+0x48`. No more
`qBone`-from-points reconstruction. Non-simulated bones keep their animation
local matrices (as today).

## References and techniques

- 2026-12-20: elliptical cone-twist limit implemented in `ProjectJoint`
  (Bullet's swingSpan1/2 idea): each joint has two swing spans aligned with
  the body's front/side basis captured at the start (`RigidJoint::e1`), and
  the swing is clamped against the ellipse, not a circle. Hip/shoulder use
  their anatomical 4-directional ranges for the two spans. Unit-tested in the
  harness: 120 deg injected twist -> 25 deg residual, 120 deg injected swing
  -> 35 deg residual (both at the joint's configured limits).

## Milestones (each verified before the next)

1. **Scaffold behind a switch.** `RigidJoints=1` in `swat3ragdoll.ini`.
   Keep the point solver intact and selectable (0) so in-game A/B stays
   possible. Harness must build both.
   *DONE 2026-12-20: `RagConfig::rigidJoints`, ini `RigidJoints`, default 0.*
2. **Bone bodies + joint limits from the rest pose.** Build bodies/joints
   from the mapped skeleton; log the joint table (parent, child, cone, twist,
   hinge) with `RAG_DUMP_SKEL`. No simulation yet; assert every mapped bone
   has a sane joint.
   *DONE 2026-12-20: `BuildRigid` + `QFromBasis`, 19 bodies / 18 joints on a
   live character (one root + one joint per other simulated bone); limits
   reuse the anatomical constants per chain role (hip 115 deg / twist 45,
   knee hinge 150, ankle 35 / twist 20, spine 35 / 25, neck 55 / 45). Verified
   by the in-game dump. Note: bin-level A/B across builds is not reliable in
   the harness (FP codegen shifts change a chaotic sim); use aggregate
   metrics or the visual strips instead.*
3. **Angular-only whisk test.** One rigid pelvis (fixed) and free limbs with
   swing/twist limits; harness scenario checks that a limb cannot roll past
   its twist limit (this is the bug we are fixing - the test must go red on
   the current solver and green after).
   *DONE 2026-12-20 (red): `ragdoll/tests/twist.sh` runs scenarios 0/1/5 with
   the harness `R` mode; rag.cpp exposes the proxy-point roll via
   `RagDebugRoll` (harness only). Current result: max limb roll 164-180 deg
   against a 90 deg limit -> exit 1. It must turn green when milestone 4's
   joint limits hold.*
4. **Full integration (split 2026-12-20).**
   - **4a - rigid joint core.** Initialize bone bodies from the rest pose
     (orientation from the world matrix, position from the bone origin,
     rest-relative joint rotations, joint axes), and implement the limit
     projection: swing/twist decomposition, cone and twist clamps, hinge
     clamps, correction distributed by inverse inertia. Unit-tested in the
     harness (twist a joint past its limit, project, residual must be inside
     the limit). No gravity, no collision, no game integration yet.
     *DONE 2026-12-20 (core): `RigidStart` + `ProjectJoint` +
     `RagDebugJointProject`, run from `twist.sh`'s R mode. 120 deg injected
     twist -> 25 deg residual (the spine joint's twist limit). Two bugs found
     on the way: limits stored in radians but compared in degrees, and the
     correction was applied in the world frame to a parent-relative rotation
     (it must compose the clamped relative rotation onto the parent). The
     inertia-weighted split between parent and child is left for 4b - it
     needs the correction expressed in the joint frame.*
   - **4b - dynamics and integration.** Gravity, joint anchor coupling,
     reuse of world/self/inter-body collision, contacts and friction, the
     `RigidJoints=1` path in RagOnSkin, and the in-game A/B against `0`.
     *IN PROGRESS 2026-12-20:* pose-path integration exists - `RigidProjectPose`
     runs the joint projection on the drawn rotations from `WritePose` when
     `RigidJoints=1`, with bodies seeded at activation (`RigidStart`), and the
     drawn cluster bones now take the projected `qBone` in that mode. The
     twist acceptance test (`ragdoll/tests/twist.sh`) is red on the point
     solver as intended, but not yet green with `J` (rigid joints): the hip
     twist still reads ~180 deg. Fixed so far: unit mix-ups, the correction
     frame, world-vs-since-start orientations, and a degenerate vector-based
     twist measure (now quaternion swing-twist). Open: the projection
     decomposes about the *rest* joint axis while the measured twist is about
     the *current* bone axis - the swing/twist conventions must match - and
     the inertia-weighted parent/child split is still to do. `RigidJoints=0`
     remains the default, so shipped behaviour is unchanged.*
   Compare harness strips (`rag_view.py`) against the current build for
   scenario 0/1/3: collapse must stay plausible, no NaN, no abandonment.
5. **Motors.** Drive towards the death pose while muscles last; compare the
   1.0-1.5 s window visually.
5b. **Joint-twist debugging (added 2026-12-20).** Before the in-game A/B,
   add debugging output/systematics for the hip twist that still reads
   ~180 deg in the J mode: per-joint swing/twist before and after the
   projection, the raw vs clamped relative rotation, and the rest axis vs
   current axis disagreement. The conventions of `ProjectJoint` and the
   harness twist measure must be reconciled with this data.
   *DONE 2026-12-20:* root cause found and fixed. Two conversion bugs in
   `RigidProjectPose`: (1) the joint's twist axis was the vector between body
   origins instead of the child bone's own long axis; (2) the orientation
   composition order was wrong - `XRotate` applies `qBone` *after* the bone
   matrix, so the drawn world orientation is `qBone * q0`, and the conversion
   had `q0 * qBone`. With both fixed, `twist.sh` is green in the intended
   sense: RED on the point solver (joint twist up to 180 deg) and GREEN with
   rigid joints (max 27 deg, limit 60) for scenarios 0/1/5. Per-joint excess
   logs and the rest-state exports stay as debugging aids.*
6. **In-game A/B.** `RigidJoints=1` vs `0` in a mission; use [RAGTWIST] logs
   (roll should now stay inside the twist limits) plus screenshots.

## Performance

52 bones per character, but only ~25 simulated. Angular pass is O(joints) per
iteration (cheap). Keep 3-6 iterations as today. Bodies stay capped at
`kMaxBodies` (48).

## Risks / open questions

- **Limit values**: anatomical cones map directly, but twist limits need
  sensible defaults (hip ~40 deg, shoulder ~70 deg, neck ~45 deg). The
  animation sampler can widen them.
- **Interactions**: the shape-matching clusters have no equivalent; the torso
  becomes a chain of joints (pelvis-spine-spine1-spine2-neck) with limits -
  expected to look better, but it is a behaviour change to validate.
- **Hinges**: the rest-pose hinge axis can be degenerate when the limb is
  straight; fall back to the parent-frame axis as today's `bend0` does.
- **Failure mode**: if the angular solver diverges, the body must fall back
  to the current point solver or be left to the game (existing `Sane` path).

## Relation to the in-game crash investigation

The rigid solver changes the same entry hook, so re-run the crash matrix
(`notes/re/runtime/ragdoll-native-bones.md`) after milestone 4.
