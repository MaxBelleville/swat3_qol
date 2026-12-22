# Ragdoll references for the joint rework

Collected 2026-12-20 for milestone 4 (rigid joints in the dynamics) and 5 (motors).
What each source is, and what to take from it for our implementation.

## Bullet btConeTwistConstraint (`btConeTwistConstraint.h`, fetched)

The classic ragdoll joint: fixed translation, 3 rotational DOF split into
**swing** (inside a cone) and **twist** (about the bone axis). Swing is split
into `swingSpan1`/`swingSpan2` so the cone's base can be elliptical.

Take:
- The decomposition we already mirror (`swing = rel * twist^-1`, twist about
  the joint x axis), plus the **elliptical** swing limit (our `swingCone` is a
  circular cone today; `kHipRange`/`kShoulderRange` are 4-directional).
- Limit tuning knobs: `limitSoftness` (fraction of the limit that is free,
  then gradual enforcement), `biasFactor` (how hard a positional violation is
  pushed), `relaxationFactor` (how much it fights violating velocities).
- Motor target is **clamped to the joint limits** before use: "if q violates
  the joint limits, the internal target is clamped to avoid conflicting
  impulses (very bad for stability)". We should do the same in our motors.
- Max motor impulse / normalized motor strength: a motor without a force
  budget can explode the ragdoll.

## Rapier joints docs (fetched)

Joint taxonomy (fixed/spherical/revolute/prismatic/generic), and motors as a
**PD controller**: target position and target velocity, `stiffness`,
`damping`, and a maximum impulse. Impulse joints vs multibody joints.

Take:
- Motor = PD on the joint's free DOF: `targetPos, targetVel, stiffness,
  damping, maxImpulse`. This is the model for milestone 5 in the rigid layer
  (our current "motor" is a pose lerp).
- GenericJoint covers per-axis limits and motors.

## DigitalRune `Ragdoll` class (fetched)

A ragdoll container: `Bodies`, `Joints`, `Limits`, `Motors`, plus
`BodyOffsets` (bodies map to bones by order, and may be fewer than bones).
Key methods and the modes they enable:
- `UpdateBodiesFromSkeleton` - teleport bodies to the animated pose (init).
- `UpdateSkeletonFromBodies` - the physics drives the visible skeleton.
- `DriveToPose` - motors move the bodies toward a target pose; used to
  blend animation with physics.

Take:
- This is exactly the architecture we are converging on: our `RigidStart` is
  `UpdateBodiesFromSkeleton`, `WritePose` is `UpdateSkeletonFromBodies`, and
  `RigidProjectPose`'s motors are a first `DriveToPose`.
- Bodies may be fewer than bones - we already simulate a subset (22 of 52).

## ActiveRagdoll (ashleve, Unity) (fetched README)

A PID controller applies forces to the ragdoll to follow a static animator's
skeleton; a master controller keeps the animator near the ragdoll and a
slave controller weakens the following when the ragdoll collides.

Take:
- PID (stiffness + damping + integral) is the practical motor for "follow
  the death animation" - our muscle timer can drive the stiffness down over
  time instead of our current pose lerp.
- "Lose strength when colliding" is a nice touch for hit reactions.

## GLRagdollDemo (livinamuk) (file tree fetched)

A C++/OpenGL biped ragdoll demo. Structure worth mining:
`src/Physics/Ragdoll.cpp` + `Ragdoll.h` build the ragdoll, and a large
`ragdoll.json` profile carries the per-body data (bodies, shapes, joints).
Also `src/Animation/Skeleton*.cpp` for skeleton/joint handling.

Take:
- The profile-driven approach: ragdoll parameters as data (JSON) rather than
  hardcoded. Our joint table could dump/load the same way for tuning.
- `Ragdoll.cpp` is the concrete joint-construction reference (not fetched;
  fetch `raw.githubusercontent.com/livinamuk/GLRagdollDemo/main/GLRagdollDemo/
  src/Physics/Ragdoll.cpp` when implementing).

## PhoriaSandbox / Delirium (lucsss86) (fetched README)

A Euphoria-style active-ragdoll sandbox on a native Rust solver ("Delirium").
21-body physical rig, muscles, balance/stepping/bracing/recovery behaviours,
animator with "muscular keys" that make the body try to reach a pose while
gravity and contacts still act.

Take:
- The "muscular key" idea = motor target with a strength envelope, which is
  what our stumble/muscle timer approximates.
- It shows how far active ragdolls can go; out of scope for us, but useful
  vocabulary for the motor design.

## ODE manual (not fetched - huge page)

Joint parameter API: `dParamLoStop` / `dParamHiStop` for limits, `FMax`,
`bounce`, `CFM`, `ERP`, plus hinge/ball/slider joint types. Take:
- The simplest limit parameterization (hard stops + error reduction) if we
  want something simpler than Bullet's soft cone.

## PhysX joints guide (not fetched)

The D6 joint: per-axis (twist, swing1, swing2, linear xyz) limits and drives,
each drive with stiffness, damping and max force. Take:
- The most general reference: swing and twist as separate limit/drive
  channels, which is exactly how our `RigidJoint` is shaped (cone, twist,
  hinge).

## bevy-ragdoll (README reviewed earlier)

Backend-neutral ragdoll runtime: one body per bone from the skeleton, joints
from the hierarchy, active control with muscles/pins, hit reactions that
weaken muscles, partial ragdolls.

## Practical plan for our milestone 4

1. Cone-twist limit with elliptical swing (Bullet math) on `BoneBody.q`.
2. Anchor coupling: bone origin distance constraints (we already keep the
   skeleton connected through parent-relative local matrices).
3. Motor: PD with stiffness/damping/max angle per step (Rapier/PhysX style),
   target clamped to limits (Bullet), strength faded by the muscle timer
   (ActiveRagdoll PID, DigitalRune DriveToPose).
4. Keep DigitalRune's split: bodies from skeleton on activation, skeleton
   from bodies while simulating, drive-to-pose while the muscles last.
