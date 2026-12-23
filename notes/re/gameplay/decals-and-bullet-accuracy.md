# Bullet decals and aim accuracy - findings and hypotheses

Status: RESOLVED 2026-12-22 - root cause is QoL's `ShootDistance` TraceAndFire
replacement (not the bullet); fixed with a DECAL_SPAWN anchor detour. See
"Resolution" at the end; the sections above are the pre-resolution record.
Reference: user screenshot - shot fired at the glass door; the impact crack
appeared at the door's top-left glass pane while the crosshair was near the
middle of the door.

## What we already know

- **Decal spawn**: `SWAT_FN_DECAL_SPAWN` (0x517120),
  `DECAL_SPAWN("decal", pos, into, params)` cdecl. Forwards to the effect
  builder `FUN_0041D400(name, pos, into, params)` when a mission session exists
  (`*(engine+0x4d4) != 0`). `params` is key=value, e.g.
  `"sprite=splatter_sm, depth=24"`.
  - `pos` is read as an int/float triple and copied into the effect record.
  - `into` is the surface normal: its squared length is compared against
    `[0x65E280]`; near-zero falls back to a default. It is used for the decal
    orientation/projection.
- **World trace**: `FUN_0046F8B0(result, from, to, ignore, mask, 1)` cdecl;
  result +0 = hit point, +0x10 = distance (1e8 = nothing), +0x1C = normal,
  +0x28 = entity. Masks used: 0x10088 (line of sight), 0x21009A (ragdoll vs
  level).
- **Bullet hit handler**: `FUN_0061CBB0` (0x61CBB0), thiscall with the bullet
  record in ecx (`+0 from xyz`, `+0xC to xyz`), stack: character, flag, wound
  offset x/y/z relative to the character. Its wall-splatter block traces along
  the shot and spawns a decal at the hit with `into = -normal`, but only when
  the victim is not an officer; QoL's `[Misc.Blood]` officer splatter replicates
  it for officers.
- The decal limit is engine+0x7A0 (default 100, `-modem <n>`, `qol_modem`).

## Ranked hypotheses for the visible offset

1. **Collision surface != visual surface.** The trace hits the door's
   collision brush (often one box or the closed-door plane), while the visible
   door is a separate mesh that can be rotated/offset. The decal is spawned at
   the collision hit, so it lands on a corner/edge of the visible door. The
   glass may also be non-solid: the ray passes through it and hits the frame or
   a box behind, and the sprite is then drawn clipped against the glass.
2. **Wrong `into` normal / decal projection.** The sprite is projected from
   `pos` + `into`; if the normal comes from a different plane than the visible
   face, the quad is skewed and its centre shifts, and `depth=` pushes it along
   the wrong axis.
3. **Muzzle vs camera origin.** Bullets may start at the weapon muzzle
   (right/below the eye) and converge on the crosshair only at a fixed
   distance. At point-blank range that parallax becomes large. (The observed
   offset is up-left, so this needs the muzzle above-left of the eye - less
   likely, but worth ruling out.)
4. **Crosshair vs projection centre.** The HUD is rendered in the 800x600
   virtual space and scaled separately from the 3D world; a small aspect/offset
   error would move the crosshair, not the decal. Test by comparing the
   crosshair's screen position with the projection centre `g_proj.z/w`.
5. **Spread/recoil.** Angular spread at a few metres is only a few pixels, not
   the large offset seen; low priority unless the shot was a later burst round.
6. **The decal is from another shot** (earlier burst or an officer's shot).
   Check by looking around without firing.
7. **Glass-specific clipping.** The pane is a transparent surface; the decal may
   be spawned on the first solid hit behind it but depth-tested against the
   glass, ending up at the pane edge.

## Static review of the bullet/raycast system (rizin, swat-named200.rzdb)

- `BULLET_PROJ_INIT_61AB90`: copies the origin into both `startPos +0xC` and
  `curPos +0`, the direction into `+0x18`, range into energy/threshold, etc.
- `TraceAndFire` (0x61AC10) traces `curPos + dir * 7200` through
  `TraceRayEx` (0x46F710, mask 0x31009A) and uses `hit.m_pos` directly as the
  impact point. There is no crosshair snapping, no curve and no spread inside
  the trace - a shot is a straight segment from the origin along `dir`.
- `Penetrate` (0x61B170) traces ahead from `curPos + dir*12`; on a hit it
  continues from `hitpoint + dir*2` - still the same direction (no ricochet).
- The fire routine 0x61E150 calls `61AB90` twice (single projectile at
  0x61ECAE and the 9-pellet loop at 0x61EFB5), each followed by
  `TraceAndFire`. The origin/direction are stack locals computed earlier in
  0x61E150 from the shooter state; mapping those locals to "eye" vs "muzzle"
  is the remaining static step.

Conclusion so far: nothing in the bullet's flight can produce a large offset.
The decal is placed where the ray hit. So the offset is either in the
origin/direction fed to `61AB90`, or in how the decal/effect is drawn from that
hit point. Enemy hits landing under the cursor show the ray is accurate at
normal ranges; the close-range door case isolates the former.

## Ruled out: the shoot-distance hook

`[Misc] ShootDistance` (enhanced_shoot.cpp) only gates whether the first
unobstructed contact beyond the stock 3600 cutoff is accepted
(`AllowExtendedContact`). It does not change the ray origin/direction, the
trace end (always `m_dir * 7200`), or the impact position (`hit.m_pos`). It
cannot shift a decal sideways.

Observation from testing: hits on enemies land where the cursor is, and the
door decal stays at the same world point when backing away (decals are
world-anchored; a parallax/convergence error would change with distance). This
weakens the origin/convergence hypotheses and points at the decal's surface or
projection (hypotheses 1/2), or at a decal texture whose visible crack pattern is
offset from its anchor.

## Could the whole bullet be offset, not just spread?

Yes. Spread is random and small; a systematic offset has its own causes:

1. **Origin offset** (muzzle vs eye): the ray starts at the weapon muzzle and is
   parallel to (or converges with) the camera ray. Offset stays roughly constant
   in world units at short range and shrinks relative to the target as distance
   grows.
2. **Angular offset** (weapon bone forward, not camera forward): the whole ray is
   rotated. The miss grows linearly with distance.
3. **Convergence offset**: the ray is aimed at a fixed convergence distance.
   The miss is largest close up, crosses zero at the convergence point and
   grows again beyond it.
4. **Crosshair vs projection centre**: the world is rendered with the game's
   projection centre (`g_proj.z/w`) but the crosshair is a HUD element in the
   virtual 800x600 space, scaled separately. If they disagree, every shot looks
   offset by the same screen amount regardless of world distance.
5. **One-frame camera lag**: the shot uses last frame's orientation; worst while
   turning fast, but small.
6. **Recoil/punch**: the camera pitches between the shot and the frame that
   draws the crosshair.

The distance-scaling test separates these: put decals on a flat wall at 1x,
2x and 4x distance.
- constant world offset -> origin offset (1);
- offset proportional to distance -> angular (2) or crosshair (4);
- offset shrinking then growing -> convergence (3).

Crosshair vs projection centre is checked independently by logging the
crosshair HUD position and `g_proj.z/w` on the same frame - no shooting needed.

## How to discriminate (instrumentation to add later)

- Hook `DECAL_SPAWN` and log: `pos`, `into`, `params`, camera position/forward,
  and the centre-screen trace hit (`0x46F8B0` from the camera through the
  projection centre) in the same frame.
  - decal pos == centre ray hit -> the offset is in the sprite projection.
  - decal pos != centre ray hit -> the offset is in the bullet origin/aim or the
    collision surface.
- Log the bullet record (`0x61CBB0` ecx: from/to) and the trace normal/entity.
- A/B tests: flat wall at close range (isolates origin parallax), door fully
  closed vs open (collision vs visual), glass vs solid panel.

## Resolution (2026-12-22)

### What the measurements showed

Per-shot logs (QoL TraceAndFire trace segment + DECAL_SPAWN deref) while
backpedalling from a door:

- The bullet hit is exact and stable: `hitpos ~ (1098, -182, 493)` on every
  shot while the distance tripled (46 -> 151 units) - no origin/convergence
  error.
- The decal `pos` sat on a different ray from the shot origin, 23-27 degrees
  off the bullet direction, and `into` was exactly that ray's direction. The
  miss grew with distance (22 -> 61 units) - matching the reported "further
  away the worse".
- A/B with `[Misc] ShootDistance=0` (stock TraceAndFire): decals landed exactly
  on the hit `(1100, -182, 492)`, `into = -normal`, at every distance.

### Root cause

Only when QoL's `ShootTraceAndFire` replacement runs, wall decals/effects come
from the downstream event handler (`NotifyWorldHit 0x42F710` ->
`PROCESS_4DFFA0`), which rebuilds the flight record from gun-forward state
(`443CA0`) instead of the bullet ray. `PROCESS_61C790` then spawns decals at
`pos = A - 2*B`, `into = B` (B = that direction). Stock `TraceAndFire` drives a
different consumer: `PROCESS_VEC_61C190` - the stock flight processor, record
`from +0`, `to +0xC`, ammo s16 `+0x18`, hits `+0x1C + 4*ammo`, built by
`61BDD0` from shooter vtable fields - which traces and spawns with the true
direction. The bullet itself was always correct.

### Fix (asi/src/gamefix.cpp + enhanced_shoot.cpp)

DECAL_SPAWN entry detour (`mov ecx,[esp+4]; lea eax,[esp+4]`, 8-byte E9 steal).
Bullet-path spawns (return address near `BULLET_HIT_HANDLER`) are anchored to
the true trace hits recorded by the reimplementation, by spawn order:
- entry pair -> segment-1 hit; through a victim, the wall `decal` spawn ->
  segment-2 wall hit;
- later pairs -> segment-2 wall hit (or reprojection along the true ray at the
  same depth along the entry normal when no exit hit was recorded).
Victim blood splatter (own trace, `splatter` params) is left alone.

### Related findings (blood)

- `splatter_sm` is the only wall-splat sprite the exe references; bare
  `splatter` is a fullscreen overlay texture (do not use).
- Decal params support `sprite/depth/bank/locked/target` only - no size/scale.
- QoL wall blood must be spawned with `depth=8` at `hit - 2*dir`; `depth=24`
  at the bare hit point was effectively invisible.
- Extra splats are anchored at the bullet's post-victim wall hit (segment 2 of
  the reimplementation's trace), not blind re-traces from the wound (those miss
  doorways or start embedded when the victim is near a wall).

## Addendum 2026-12-23 - decal documents, sizes, blood sprite inventory

Two documents govern decals, both inside the res zips (`Swatdata.res` is a zip):

- `SWATDATA/Data/Global/EFFECTS.DAT` - effect definitions. Decals:
  generic `decal` (DecalEffect, `(up=0 1 0)`, "caller supplies decal name,
  depth, etc."), `bullet_splatter_sm` (`sprite=splatter_sm,up=0 1 0,depth=24`),
  `blood_drop_sm0-2` / `blood_drop_lg0-2` (`dir=0 -1 0, life=240, up=..., sprite=...`),
  sneaker liquid/mud (floor), `flashbang_blastmark`, `sem_blast`.
- `SWATDATA/Data/Global/Sprites.dat` - per-sprite definitions; decal section
  columns: name, source texture, frames, type, freq, repeat, **width, height
  (inches)**, radius, alpha, alpha mode. `splatter_sm` is only **2x2in**; the
  blood family: `bleed_sm` (2x2, blood tex, 5 frames), `bleed_lg` (3x3, 6f),
  `bleed_preplaced` (**6x6, 1 frame, blood5** - the big static splat),
  `blood_drop_sm0/1/2` (2x2/3x3/4x4), `blood_drop_lg0/1/2` (4x4/6x5/6x6).
  Textures live in `Textures/GlobalDecals/`: splatter(.tga), splatter_sm,
  blood0-5, bleed0-4, blooddecal.bmp, Blooddrop0-3, sneaker_*_blood*.

Param vocabulary (DecalEffect mesh init `0x516e60`, the function registered
just before DECAL_SPAWN): `depth` (float, default 16), `up` (vec3, default
0 1 0), `bank`, `locked`, `auto_delete`, `mat`, `target`, `sprite` (string,
forwarded to the sprite subobject), `life` (float). There is **no size/scale
key anywhere** - decal size is the sprite entry's width/height, so "bigger"
means a bigger sprite (bleed_preplaced 6in), and rotation about the surface
normal is the `up=` vector. The bullet-hit handler builds its own spawns with
format strings `bullet_splat_%s`, `sprite=%s,bank=%d,depth=8`,
`sprite=%s, depth=24`, `,mat=%d,auto_delete=1`, `splatshot_%s_%s` (lg/med/sm) -
so the engine's wall splat is one of a size family chosen by material.

Correction to the earlier bullet above: `splatter_sm` is the only sprite the
*engine's wall-splatter block* uses, but the blood inventory above is all
spawnable via `sprite=<name>` on the generic `decal` effect (same bank).
QoL `[Misc.Blood] BigSplat` (Dec 2026) adds one rotated `bleed_preplaced`
per hit (with `life=100000` insurance) and rotates/mixes the anchored extras
among splatter_sm/bleed_sm/bleed_lg via a random `up=` in the wall plane.
