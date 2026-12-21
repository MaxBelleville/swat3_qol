# TeamYield overhaul prep: native officer movement / commands

Written 2026-12-21. Current implementation to replace: `QolTeamYieldFrame` in
`asi/src/qol.cpp` - it nudges officer positions directly
(`Char+0x1c`/`+0x24`, at most 2.5 units per frame) and leans on the engine's
collision resolve. Settings: `[Gameplay.TeamYield] Enabled/Doorways/Npcs`,
console `qol_teamyield`.

## Why move to native orders

Direct position writes bypass the AI: no pathing, no animation state, no
collision authority, and they can fight the officer's own movement every
frame. A native order lets the officer himself step aside, with his own
movement code, animation and collision.

## The native command chain (from the officer notes)

```
wheel button -> case -> builder (0x4E13xx-0x4E30xx family, or 0x4E3940/70/A0/D0)
  -> BIG_4E3A10 (submit)
  -> SET_OFFICER_COMMAND_STATE_512ED0 (0x512ED0)
  -> officer command state (record +0x14 = state code, +0x24 = command id)
  -> AI
```

- Officer collection: `DAT_006c9888 + 0x770 + index*0x688` (primary, 6
  officers, index guarded 0..5). Other collections use strides 0x5E8 / 0x54C.
- Public per-officer wrappers: `0x516410 -> 0x513010`, `0x516450 -> 0x513570`,
  `0x516620 -> 0x514080`, `0x516870 -> 0x514c10`, `0x5168a0 -> 0x514ce0`,
  `0x5168d0 -> 0x514de0`, and friends.
- State codes are the `+0x14` field (1 Move To Clear, 2 Clear, 4 Follow,
  6 Move To Open, 7 Move To Cover, 15 In Position, 16 Move to Position, ...),
  reported as text by `0x5161E0`.
- Known builders (from wheel presses): `4E2C30` = check door / pick lock
  (case 19). Most cases are still unmapped.

## Two possible levels of overhaul

1. **Movement target fields (smaller).** Write the officer's Move destination
   instead of his position: the fields the pathing reads. Needs the officer
   movement/AI structures mapped (where the current move target lives, how
   the path is rebuilt). The officer walks there himself; we keep deciding
   *where*.
2. **Post a real command (bigger, closest to native).** Call the Move
   builder through the same chain the wheel uses, with a target position.
   The AI then owns the order, including animation and completion. Needs the
   builder argument layout and a way to restore the previous order after the
   player passes.

Recommendation: start with 1 (less intrusive, keeps our yield logic), and use
2 only if the AI ignores target writes.

## What must be decompiled first

- `BIG_4E3A10`: argument layout (what a builder hands it) and which command
  ids it posts.
- The Move builder in the `0x4E13xx-0x4E30xx` family: find it by issuing a
  Move through the wheel under trace (button -> case -> builder), then read
  its `CMD_SET_*` targets.
- `SET_OFFICER_COMMAND_STATE_512ED0`: complete field writes (we have +0x14,
  +0x24, actor bytes +0x4ab/+0x478 for non-0x19 states).
- The officer movement state: where the current move destination and path
  live, and how the AI consumes them (follow `0x4FD510`).
- Host/authority handling: multiplayer commands go through different paths
  (server vs world); TeamYield must not desync a client.

## qol_trace plan

Arm, in one mission run each:
- the builder family `0x4E13xx-0x4E30xx` + `BIG_4E3A10` + `0x512ED0`
  (21 targets) while pressing Move on the wheel -> maps button to builder to
  command id;
- `0x4FD510` and the officer collection reads, to see what the AI does with
  the state;
- our own `QolTeamYieldFrame` writes (char pointer + old/new positions) so the
  native order can be compared with the position push.

## Test plan

- Offline: none of this is in the harness (it is a game AI feature) - test in
  game.
- In game A/B: current push vs target-field write vs full command, on the
  same hallway scenario, measuring: does the officer actually clear the path,
  does he return afterwards, does he get stuck, does the player still pass.
- Log: officer state code (+0x14) and command id (+0x24) per officer before
  and after the yield, so we can see whether the AI accepted the order.
- Multiplayer: host and client runs (authority).

## Trace run ASITrace-104205 (2026-12-21, 18 armed, 52 hits)

Only 4 targets ever fired: `4E2950` x1, `4E2C30` x3, `4E3A10` x4,
`512ED0` x44. The other 14 armed builders never fired, so no plain Move
press was captured: all three wheel dispatches are `4E2C30` (check
door/pick lock, sel SI 0x1C/0x1D/0x1D via WHEEL_ACTION_DISPATCH+0x235).

Sequence per wheel dispatch (dt from first hit):

```
4E2C30 -> CMD_SET_50D950: state 6 (Move To Open), then state 8 (Open)
       -> BIG_4E3A10 submit
            -> 512ED0 x2 at +0x4B5/+0x4C8, both state 0
       -> PROCESS_50E2E0: state 9
       -> PROCESS_514C10 / CMD_SET_50D300: state 12 (Cover Exits), reasserted
          x23 over ~12 s while at the door (A1 = increasing float time)
```

New facts:

- `BIG_4E3A10` does not post the move order. Its own two `512ED0` calls
  post state 0 to ECX records `...CEFC` and `...D034` (0x138 apart, the
  known officer sub-array stride) - neither is the executing officer
  (`...D16C`, where all executor states land). The order states are posted
  by the builder's `CMD_SET_*` wrappers *before* the submit:
  `CMD_SET_50D950` -> 6 then 8, `CMD_SET_50D900` -> 16 (Move to Position).
- The one `4E2950` hit was AI-internal (`BIG_4DB360+0x9AC`, not the wheel).
  It posts state 16 via `CMD_SET_50D900`, submits, and ~1.9 s later
  `PROCESS_50BD70` advances 16 -> 15 (In Position) on the executing
  officer - matches the static executor table in
  `officer-ai-cover-choice.md`. So `50D900` (state 16) is the native
  "move to position" primitive to reuse for TeamYield.
- Executor callers (`PROCESS_50BD70`, `PROCESS_50E2E0`, `CMD_SET_50D300`,
  `PROCESS_514C10`) drive all subsequent state posts; states 6->8 on the
  third dispatch came from `PROCESS_50BD70` (+0.14 s) instead of
  `50D950+0x41` as on the first two.

User narration for this run (confirmed 2026-12-21, matches the trace 1:1):
AI moved on its own first (the internal `4E2950` hit at dt=0, state 16 ->
15 by dt=1.92), then check door (dt=3.64, SI 0x1C) and waited for the
officer to stop (Cover Exits reasserts run to dt=17.38), then pick lock
(dt=17.78, SI 0x1D), then pick lock again (dt=35.77, SI 0x1D; user was
confused in the sample mission). After that the officers saw a suspect AI,
moved a little to shoot, then went stationary - the silent window
dt=35.97..44.81 (state 9 executing, no state posts) ending in state 15
(In Position) from `PROCESS_50EB20`. So no Move press was attempted in
this run; the state-16 primitive above is the captured native move.

Fall In run ASITrace-104918 (2026-12-21, 25 armed incl. dispatch +
CMD_SET wrappers + target search; 16 hits):

- No standalone Move exists on the officer HUD (user-confirmed); Fall In
  was pressed instead - officer moves toward the player.
- dt=20.83: `WHEEL_ACTION_DISPATCH` entry -> builder `4E1500` (SI=0x12,
  sel 18 -> case 9, matches earlier mapping). Inside the builder,
  `PROCESS_50C6C0+0x74` posts state **4 (Follow)** on the executing
  officer (`...51F4` = builder-this `...4F64` + 0x290, i.e. 0x138-array
  entry 2 - same index as the previous run). Then `BIG_4E3A10` submit
  posts state 0 to entries 0/1 (`this+0x20`, `this+0x158`) as before.
- `PROCESS_50C6C0` reasserts state 4 every ~3.0 s (dt 23.84, 26.86,
  29.88; A1 time 22.81/25.83/28.84) for as long as the officer follows.
  No arrival/In-Position post - Follow is continuous, target = player.
- `FIND_NEAREST_515EB0` and `OFC_COVER_CHOICE_WORLD_TARGET_4E4C10` never
  fired: no world-target search is involved in Fall In (or in the
  AI-internal stack move below).
- The run re-captured the AI-internal `4E2950` -> `CMD_SET_50D900`
  (state 16) chain, this time with the `50D900` *entry* traced:
  ECX = officer (entry 2), stack slots A0=0x21DF0002 (packed-looking),
  A1=stack ptr, A2=0x3C23D70A (0.01f - the float time forwarded into
  `512ED0`), A3=1. Decomp targets now: `50D900` itself and `4E2950`
  around +0x136 (what destination fields are set before the call).

Conclusion for TeamYield: Follow (4) is the wrong primitive (it glues the
officer to the player). Move to Position (16, via `CMD_SET_50D900` from
the `4E2950` template) remains the side-step primitive to reuse.

Decomp (Rizin, swat-named197.rzdb, 2026-12-21): 0x50D900 and the
0x4E2950+0x136 call site (rz-ghidra not needed; disassembly is clear).

`CMD_SET_50D900` (80 bytes, ret 0x10 = 4 stack args, thiscall):
`50D900(officer, arg1, structPtr, timeFloat, 1)`:
1. `512ED0(16, timeFloat)` on the officer (Move to Position).
2. Clear officer bytes +0x18/+0xFE/+0xFF; store low byte of the structPtr
   stack slot at +0xF9 (quirk - replicates if we call it the same way).
3. `PROCESS_50DD80(officer, arg1, structPtr, timeFloat)`; if it returns
   AL=0, post state 15 (In Position) via `512ED0`.

Call site in `4E2950` (builder template), just before the call:
- `push 1`; `push ecx` (slot then overwritten by `fstp` with the time
  float = builder float arg + `[this+0x278F4]`);
- `push &var_64h` (destination struct, see below);
- `push [var_88h]` (arg1, traced value 0x21DF0002 - low word 2 looks like
  the officer index; cf. `word [officer+0x38]` compare in 50DD80);
- `mov ecx, esi+0x20` (officer record = builder-this + index*0x138 + 0x20);
  call `50D900`.

Where the destination lives (three places):
1. **Source (caller context)**: float XYZ at `context+0x3C` (context =
   builder arg2). The builder zeroes officer+0x28 with sentinel 9999999
   (0x98967F) first, then `SENTINEL_CHECK_4E6F80(context+0x3C, &dest)`
   converts float XYZ -> int XYZ into the stack struct
   `{int X, Y, Z, scratch}` (fills XYZ with 9999999 if source X ==
   0x4CBEBCC20, the invalid marker).
2. **Stack struct** passed to `50D900`/`50DD80` as `ebx`: XYZ ints at
   +0/+4/+8, squared-distance scratch written at +0xC.
3. **Officer record**: destination int XYZ at **+0x28/+0x2C/+0x30**
   (second triple +0x3C/+0x40/+0x44, word id at +0x38). `PROCESS_50DD80`
   main path computes distances between the stack struct and officer+0x28,
   then sets up the path via `PROCESS_511090`, `PROCESS_BIG_511710`
   (officer, officer+0x3C, officer+0x28) and `PROCESS_4E7780`. It also
   re-enters from `PROCESS_50BD70` case 15 with the officer+0x28 triple
   itself as the struct - same layout.
   (Quirk: main path stores the struct pointer at officer+0x24; branch A
   later treats +0x24 as a float time. Unresolved, likely harmless.)

Arrival: `PROCESS_50BD70` cases 5/16 call `PROCESS_512230(officer)`;
AL=0 keeps moving, AL!=0 advances 16 -> 15 (In Position). So posting
state 16 alone does nothing useful - the movement is set up by the
`50DD80` main path from `50D900`.

Implementation consequence: the faithful, smallest native yield is to
call `CMD_SET_50D900` directly on the officer record with a fabricated
`{int X, Y, Z, 0}` destination struct (and arg1/time as the builder
passes them), which posts 16, runs the full path setup, and lets the
executor finish at 15. Still to pin down if we call it directly:
arg1's high word (0x21DF in the trace - cell/area id?) and
`PROCESS_511090`/`PROCESS_512230` interiors. Calling the whole
`4E2950` builder instead would need a fabricated caller context
(context+0x3C float XYZ, officer index byte, grid/contain state) -
more faithful but much more fragile.

Decomp round 2 (Rizin, 2026-12-21): arg1, `PROCESS_511090`,
`PROCESS_512230`.

**arg1 resolved.** `50D900`'s arg1 is the `CONTAINS_LOOP` (0x4D1200)
result. Raw ESP offsets prove it: the builder stores the result at
`[esp+0x14]` (entry-0x80) at 0x4E29A4 and reads `[esp+0x18]` at the
`50D900` call site after two more pushes - same physical slot (rizin's
`var_88h`/`var_84h` naming differs only due to the mid-function
`push ebp`). `CONTAINS_LOOP` loops the grid cells (global `[0x6C988C]`,
stride 928) calling `GRID_CONTAINS_ID(cell+0x30, handle)` where handle =
`WHEEL_HANDLE_RESOLVE_SERVER(context+0x14)`; on a hit it does
`mov ax, si` and returns - **low word = destination cell index, high
word = eax residue from inside `GRID_CONTAINS_ID`** (only AX is set).
Traced 0x21DF0002 = cell 2 + residue. Consumers only use the low word
(compare vs `word [officer+0x38]` in `50DD80`; stored to officer+0x38
by `511090`) plus full-dword invalid compares (9999999, `[0x6C9F14]`).
For a direct call: arg1 low word = destination cell index (get it via
`GRID_FN_4D1040(cells, destXYZ)` as `511090` does), high word arbitrary
(0 is fine; it is never interpreted).

**`PROCESS_511090` (1656 bytes, thiscall officer)** - the path setup
called from `50DD80`'s main path:
- copies the XYZ struct (first arg) into **officer+0x28** destination
- stores arg1 low word -> **officer+0x38** (destination cell word)
- start cell: `GRID_FN_4D1040(cells, currentPos)` where currentPos =
  officer+4 float triple (via `SENTINEL_CHECK_4E6EF0`) -> **officer+0x4C**
- destination cell likewise via the slot-pointer triple; if start ==
  dest cell, copies officer+4 triple -> **officer+0x3C** and finishes
- else `SCORE_SPATIAL_ROUTE_CANDIDATES_4F2090` builds a route:
  route-start XYZ (`[route+0x18]`) -> officer+0x3C, destination XYZ ->
  officer+0x28, then grid queries/normalizes the triples and sets
  **byte officer+0x64 = 1** (path ready)

**`PROCESS_512230` (702 bytes, thiscall officer)** - arrival/proceed
predicate used by `50BD70` cases 5/16 and `50DD80` branch A:
- result byte starts 1, cleared if `ROSTER_MODE_IS_2` at entry
- loops linked officers (count byte +0x1D, index bytes +0x19[i]):
  global entry XYZ (+0x7C/+0x80/+0x84) vs **own officer+0x3C triple**,
  squared distance stored at entry+0x788; within
  `[0x6A76F0]^2` (or entry mode +0xD04 in {3,5,7,8,0xC,0xF,0x10,0x11})
  -> `MODE_CMP_4FD510(entry, 5, byte[officer])` + roster-mode gates ->
  return 1; gate failures return 0; loop end returns the initial byte
- i.e. 16 -> 15 fires when the formation is at the route/destination
  area per these checks. Nothing extra needed from us: posting via
  `50D900` and letting the executor run is sufficient.

Direct-call recipe for TeamYield (level 1.5, no builder context):
1. Build `{int X, Y, Z, 0}` destination struct (int coords as in
   `SENTINEL_CHECK_4E6F80` output; game units are ints here).
2. arg1 = `GRID_FN_4D1040([0x6C988C] cells, destXYZ)` cell index
   (low word; high word 0).
3. Call `CMD_SET_50D900(officerRecord, arg1, &destStruct, timeFloat, 1)`
   - timeFloat = builder-style `[this+0x278F4]` base + small offset.
4. Engine posts 16, `50DD80`/`511090` set up path (officer+0x28 dest,
   +0x38 cell, +0x3C route start, +0x64 ready), executor advances to
   15 on arrival. To cancel/restore, re-post the previous state via
   `512ED0` (state/command id still to map for restore).

Restore design (decomp round 3, 2026-12-21).

Correction: `512ED0` stores the **float time** at officer+0x24, not a
command id (signature `(state, timeFloat)`, ret 8). It writes
+0x14=state, +0x24=time, early-outs if state unchanged, clears linked
actors' bytes +0x4AB/+0x478 (via vtable+0x10 getter), refreshes HUD
text. There is no command-id field in this record - an "order" is:
state (+0x14) + timestamp (+0x24) + destination triple (+0x28) + cell
word (+0x38) + route-start triple (+0x3C) + start-cell word (+0x4C) +
ready byte (+0x64) + moving flag (+0xF8).

The engine's own resume for a stored destination is `PROCESS_50BD70`
case 28: post 16 via `512ED0`, clear +0x18/+0xFE/+0xFF, set +0xF9=1,
call `PROCESS_50DD80(this, word+0x38, &dest+0x28, time)`; stay 16 if
it returns nonzero, else post 15. (`50D900` is the same sequence with
the destination taken from a caller struct instead of officer+0x28;
its +0xF9 byte comes from the low byte of the struct-pointer stack
slot - residue in practice, but nonzero/truthy is all consumers use.)

Restore plan (snapshot, then re-post):
- Before yielding, snapshot per officer: +0x14, +0x24, +0x28..0x30,
  +0x38, +0x3C..0x44, +0x4C, +0x64, +0xF8, +0xF9.
- Yield via `50D900` recipe above (posts 16, path setup overwrites
  the destination fields - hence the snapshot).
- On arrival (executor posts 15 for our officer; also on timeout):
  - saved 0/15 (idle/holding): leave at 15 at the yield spot, clear
    snapshot - nothing to restore.
  - saved 4 (Follow/Fall In): repost 4 via `512ED0(4, time)` - resolved
    below, no extra setup needed.
  - saved active order (1,2,3,5,6,7,8,10,11,12,14,16,17,18,...): **do
    not yield in v1** (skip + log). Multi-phase orders (Clear/Breach)
    live in the Element system, not this record; restoring state +
    fields would not reliably resume them. v2 option: restore fields
    and re-call `50D900` with the saved destination/cell (re-paths to
    the original destination, arriving as 16 -> 15 - still imperfect
    for sequenced orders).

Follow fields (decomp round 4, 2026-12-21): `PROCESS_50C6C0` (1266
bytes, Fall In setup, thiscall officer) and `PROCESS_50CBC0` (1056
bytes, case-4 executor).

`50C6C0` writes beyond state 4/time:
- linked officers: `PROCESS_4EDB40` reset + byte +0x63C clear + vcall
- **+0x124 triple** = `OFC_SLOT_PTR_A(mode>2)` XYZ (follow anchor A)
- **+0x110 triple** = `OFC_SLOT_PTR_B(mode>2)` XYZ (anchor B)
- **+0x120** via `OFC_SLOT_SET` (direction byte struct; DIR_COMPARE/MOD8
  in the executor)
- `PROCESS_511E30(officer, +0x110, +0x124)` - path setup to the anchor
- per linked officer: formation slot from ARRAY30 free/used lists ->
  `SET_CMD_STATE_B_4FBDA0(entry, &officer+0x68+i*4, &slotXYZ, mode)`
- +0x104 (in the FALL_IN_REPLY branch), `PROCESS_5070E0(..., 0x13, ...)`
- clears **+0xF8 = 0** and **+0x134 = 0**

`50CBC0` (case 4, per tick) makes restore trivial:
- recomputes distSq(officer+0x124, slotA) -> officer+0x130
- **refreshes +0x124/+0x110 from the live slot pointers every tick**
  (far path), so stale triples self-heal
- timer: `fld [+0x24] + [0x661A48]` vs now; on expiry sets +0x134=1,
  and the +0x134 branch **re-calls full `50C6C0` setup** (this is the
  ~3 s state-4 repost seen in ASITrace-104918), then +0x108=1
- near path: if +0x108=1 and dist(officer pos +4, slotA) within
  `[0x6C9914]^2` and +0x104 timer expired -> `PROCESS_5126E0` toward
  the anchors + FALL_IN_REMIND voice

Conclusion: after a yield, plain `512ED0(4, now)` resumes Follow -
`50CBC0` refreshes anchors itself and re-runs `50C6C0` on its timer.
For belt-and-braces, add +0x104, +0x108, +0x110..0x118, +0x120..0x12C,
+0x130, +0x134 to the snapshot for state-4 officers.

Element action model (user explanation, 2026-12-21):

- **Single-officer actions** (check door, pick lock, mirror, deploy):
  one officer is picked to try the door / do the action. Applies to
  both red and blue ordering.
- **Breach and clear**: typically **two** officers are picked - one to
  try the door, one to deploy something (flashbang etc.). The other
  officers provide cover if not already assigned an order.
- **Team commands** (search this area, clear, fall in, cover, ...):
  affect the whole element / red team / blue team depending on what is
  selected.

Consequence for yield eligibility: a state-15 (In Position) officer is
not necessarily idle - he may be *covering* for a teammate's door or
deploy action. v1 gate (in addition to the candidate's own state being
0/4/15): if any teammate element (same index half: 0-2 red, 3-5 blue)
has an active action state (anything other than 0/4/15), the whole
team is busy - yield nobody this frame (no push either).

Still needed before implementing:

- There is no standalone Move press to capture (no such HUD command;
  Fall In = Follow captured instead). The state-16 path is only seen via
  the AI-internal `4E2950` template call.
- `GRID_FN_4D1040` argument layout (stack XYZ struct trick in `511090`)
  if we compute the destination cell ourselves instead of reusing
  `CONTAINS_LOOP` with a fabricated handle.
- Element-system orders (Clear/Breach sequences): how/within what they
  can be suspended - only needed if v2 should yield active orders.
  Probe 2026-12-21: NOT easy. `ELEMENT_UPDATE_4BB8A0` (1596 bytes, 73
  BBs) reads `[reg+0x14]` at 0x4BB9CB/0x4BBAD2/0x4BBBF3 inside its
  decision paths, and the system spans `ELEMENT_CMD_4BBF00`, the
  `OfcCoverChoice` Act1-6 handlers, and `Idle`/`Think`. Changing +0x14
  mid-element-order would perturb execution, not cleanly pause it.
  `ELEMENT_RESET_4BB220` clears a small element object (+4/+8/+0x38/
  +0x3A) - that is the element's own state, separate from the officer
  0x138 record. v1 therefore skips officers with active element
  orders (see restore design).
- What `BIG_4E3A10`'s two state-0 posts to CEFC/D034 mean (reset of the
  non-selected records?).

## Implementation v1 (2026-12-21, in `asi/src/qol.cpp`)

Element-system suspension probed first and judged not easy (see Risks
probe note in Still-needed): `ELEMENT_UPDATE_4BB8A0` reads +0x14 inside
its decision paths; full semantics need 4BB8A0+4BBF00+Act handlers.
Implemented v1 native yield instead:

- `[Gameplay.TeamYield] Native` (default 1, console `qol_yieldnative`):
  player-path and doorway yields use native orders; NPC-vs-NPC keeps
  position pushes for now.
- Char->element match: element+0x60 actor-pointer == Char, else nearest
  element+4 float position within 4 units.
- Eligibility: element state (+0x14) in {0, 4, 15} only; active orders
  fall back to position pushes.
- Destination: officer pos + pushDir*40 (int XYZ); cell via
  `GRID_FN_4D1040(cells, x, y, z)` (0xFFFF aborts to push fallback);
  snapshot order fields, then `CMD_SET_50D900(elem, cell, &dest4,
  worldNow+0.01, 1)`.
- Restore pump: on executor posting 15 (or 15 s timeout): saved 4 ->
  restore follow fields + `512ED0(4, now)`; saved 0/15 -> stay. Player
  override (state neither 16 nor 15) cancels silently. 1.5 s cooldown
  after restore before re-yielding the same officer.
- Logs: `teamyield native: element N stepping aside/resumed Follow/done`.

Still to test in game (A/B with `qol_yieldnative off`): does the officer
actually walk aside and clear the path; does a follower resume following;
does an idle officer stay In Position afterwards; doorway case.

Yield rethink v2 (2026-12-21, after sample-mission doorway testing):

Problem: BRONSKY auto-takes the door cover stance at mission start on a
tiny landing. Perpendicular 55u destinations are wall/railing, arrival
(512230) never fires, cover logic pulls him back while the player is
still squeezing past - 7 timeout cycles in ASITrace-era log 112959.

- Cover-point hook (2026-12-21): Idle re-picks the cover record every
  tick (TRY_GRID_A_4EF070 -> +0x608), so a written cover point won't
  stick; instead we patch Idle's TRY_GRID_A call site (0x4F9093) to swap
  in a copy of the original record with our yield point at +0xC while a
  yield is pending for that actor (OfcCoverChoice+0x04 = Char*). The
  engine then treats the yield point as the officer's cover point.
  Startup lineup = spawn points + Idle Taking_Cover, no orders needed.
- Destination probing: 8 directions x {35,55,80}u candidates, valid
  grid cell required, scored by distance from the blocked point (door
  centre / player) with a push-side bonus; must clear 28u from block.
- Arrival also accepted by proximity to the yield point (element+4
  grid ints within 6 units), not only executor state 15. (Later widened:
  measure against the engine route endpoint at officer+0x3C stored by
  the 50D900 setup, tolerance 10 grid units, plus stuck detection -
  moved >=17 grid units from start then stationary 2 s - since exact
  destinations can be mesh-unreachable past railings/walls while the
  route endpoint is reachable by construction.)
- Hold: after arrival, hold up to 12 s while the player is within 70u;
  restore only when the player clears (follow/idle rules as before).
- Refight: if cover logic steals the officer back (state neither 15
  nor 16) while the player is near, re-post the yield via 50D900 up to
  3 times, then give up. Overall pending cap 20 s.
- Timeout backoff + side flip from v1.1 retained (destination probing
  now usually finds a reachable side first try).

## How the game handles AI movement / stationary positions (synthesis, 2026-12-21)

### Two cooperating systems

1. **OfcCoverChoice** (per-actor behaviour brain, `this` = cover-choice
   object, `+0x04` = actor/Char*): `Think` (0x4F45B0, replaced by the
   Enhanced manual-mode hook) dispatches per tick:
   - no team order on the leader element -> `Idle` (0x4F8FF0)
   - otherwise -> target/room checks -> `Act1-6` handlers (Fall In,
     Search, Disable, Clear/Stack, Restrain, Restrain-Dynamic),
     case stored at `+0x598`
2. **Officer command elements** (0x138-byte records in the cover-choice
   world at +0x20): state at +0x14, entry timestamp (float) at +0x24,
   destination triple +0x28, cell word +0x38, route-start triple +0x3C,
   start-cell word +0x4C, ready byte +0x64, follow anchors +0x110/+0x124.
   Team orders address the **leader element** (2 red / 5 blue per the
   Enhanced Think reimplementation); wheel builders address the selected
   officer's slot element. Inactive slots are dummies (sentinel
   9999999 position, count 0) - in sample only elements 0,1,2 are live.

### Movement primitives (all funnel through the same setup)

- Wheel order: dispatch -> builder template -> `CMD_SET_*` wrapper posts
  state via `512ED0(state, time)` -> `PROCESS_50DD80` -> `PROCESS_511090`
  path setup -> executor `PROCESS_50BD70` advances states on arrival
  (`PROCESS_512230` predicate: formation/linked-officer distance checks).
- Move-to-position = state 16 via `CMD_SET_50D900` (the 4E2950 stack
  template / AI-internal moves use exactly this).
- Follow (Fall In, state 4): `PROCESS_50C6C0` setup + `PROCESS_50CBC0`
  executor refreshing slot anchors (+0x110/+0x124) every tick, re-running
  full setup on a ~3 s timer.
- Taking Cover (Idle case 1): `ELEMENT_CMD_4BBF00(this, &coverTriple,
  time, coverRecord, 0, 1)` - the engine's own "go stand at this cover
  point" command.

### Cover / stationary points

- Cells (large, ~room-sized areas; stride 928 in the cells array) hold
  cover candidate records (0x30 bytes; point triple at +0xC).
- `TRY_GRID_A_4EF070` picks a record scored from the officer's position;
  Idle copies its triple to `+0x608` **every tick**, then a weighted
  random pick chooses Taking_Cover / Wandering / Firing_Blind / Hunting /
  Handling_Civilian. So the "cover point" is recomputed from position
  constantly - writing a point field does not stick, but *moving the
  officer* changes subsequent picks.
- Mission-start lineup = scenario spawn points, then Idle Taking_Cover
  at the best record near spawn (e.g. Bronsky at the sample door).
  Executor case 15 (In Position) maintains the door stance
  (`50DD80` + Door check at +0xFC).
- Grid lookup (`GRID_FN_4D1040`) is traceray + cell-contains on float
  points; grid ints = world/1.5. `511090` route scoring snaps endpoints
  to candidate points, but a same-cell destination short-circuits to the
  current position (endpoint = own pos, ready flag path skipped).

### Element orders (user model, matches traces)

- Single-officer: check door / pick lock / mirror / deploy - one officer
  works the door (states 6 -> 8 -> 9 -> 12 Cover Exits...), others cover.
- Breach: door officer + deploy officer assigned; rest provide cover.
- Team orders (search area, clear, fall in, cover): whole element/team
  via the leader element record.

### Why naive yields fight the engine

- Idle/Think reassign cover from *position* every tick; any yield that
  doesn't actually relocate the officer is undone within seconds.
- Executor arrival (`512230`) is formation-based, not just distance to
  our destination - grouped officers may never "arrive" at an exact point.
- Grid-cell validity != mesh reachability (railings/walls inside a cell).
- Three index spaces (global collection / element slots / team leader)
  are easy to confuse; only leader elements 2/5 carry team orders.

### Rethink options

- **A. Cover-hook yield (recommended)**: don't post move orders at all.
  On yield: call `ELEMENT_CMD_4BBF00` directly (Idle case-1 signature)
  with a fabricated cover record (copy of a real record, triple = yield
  point), and hook `TRY_GRID_A` so Idle keeps re-issuing Taking_Cover to
  that same point until restore. The point becomes his cover point in
  the engine's own terms; arrival = distance to the triple. Best yield
  points are real cover triples from nearby cells (engine-validated
  reachable) rather than probed arbitrary points.
- **B. Builder-faithful yield**: call builder 4E2950 with a fabricated
  caller context (context+0x3C float destination, officer index byte).
  Most faithful (AI-internal stack moves complete in ~2 s in traces) but
  the context layout is not yet decompiled (`BIG_4DB360` caller).
- **C. Keep 50D900 + different-cell destinations** (current path, larger
  candidate ring): simple, but destinations may be through-door points
  and arrival remains formation-gated.
- **D. Hybrid**: native (A) for doorways/passages, original pushes for
  open-area passing (small sidesteps worked fine there).

Cover-command yield (option A, implemented 2026-12-21 after decompiling
`ELEMENT_CMD_4BBF00` 0x4BBF00, `PROCESS_4EF3C0`/`4EF5D0`, `PROCESS_4E90B0`,
`TRY_GRID_A_4EF070`, `GRID_ITER_4CF980`):

- `4BBF00(self, tripleInts, time, record, 0, 1)` is Idle's Taking_Cover:
  gates on `[self+0x558] < 6` and vcall+0x48; copies triple to
  `self+0x560`, record ptr to `self+0x55C`; record path ->
  `PROCESS_4EF3C0` -> `PROCESS_4EFA40` (move setup; sets `self+0x3C0`
  cover state 1/2/0 from the last arg sign). No-record path ->
  `PROCESS_4EF5D0` -> `PROCESS_4EF7E0`.
- Record = `OfcCoverChoiceTarget` (~0x488 bytes): triple at +0xC, cell
  word at +0x50, flag byte at +0x3BC, actor Char* at +4. Fabrication:
  copy a real record (from calling `TRY_GRID_A` on the officer's
  OfcCoverChoice, captured via the existing callsite hook's actor map),
  overwrite +0xC triple and +0x50 cell word.
- Candidate enumeration (for future point selection): officer's own list
  at `self+0x428` (array of record*, stride 8), count = byte at
  `world+0x48C0`; `PROCESS_4E90B0` scores by distance from self+0xC pos
  with penalties for record-actor states (+0x278 active, +0xDF0 state).
- Yield now posts via 4BBF00 (50D900 only as fallback when no
  OfcCoverChoice is known for the actor yet); the TRY_GRID_A hook keeps
  returning the fabricated record while pending, so Idle re-issues
  Taking_Cover to the same point. Arrival measures against the yield
  triple (routeDest = yieldDest on this path).

Blunt v3 (2026-12-21, user direction: "scrap most of the yield system
for native... just directly update the point where its cover/idle is,
no matter what; add conditions once that works"):

- Deleted: snapshot/restore pump, 50D900 move orders, destination
  probing, refights, cycle damping, element/global dumps, actor map.
- Kept: force table (actor -> point, 300 ms TTL, filled per frame for
  every officer within 90u of the player, point = 60u away from the
  player rotated until a valid grid cell), fabricated cover records,
  TRY_GRID_A callsite hook (Idle), Think idle-branch override
  (4BBF00 Taking_Cover every tick while forced).
- The engine's own Taking_Cover now does all movement; no order states
  are posted by us. When the player leaves, forces expire and the AI
  resumes from wherever it is (restore is automatic, no snapshot).
- Original push system stays under Sliding; forced officers are skipped
  by it.
- Logs: `teamyield force: actor <p> -> point <x,y,z> cell <c>
  gate558=<n>` (first 30).

REA/Ghidra scan of UPDATE_OFFICER_AI_STATE (0x4F39D0, 2026-12-21):

- REA dossier (swat.exe sha256 038bb1ee..., Ghidra): 18,809 pseudocode
  code units, 941 asm lines, 158 basic blocks, 39 callees, 229
  referenced names, 397 memory effects; 5 unresolved calls. It is the
  monolithic officer AI state machine - not a positioning function.
- Runtime trace (ASITrace-125958): 2,841 entries, all from
  TICK_PRIMARY_OFFICER_AI+0x165; within it neither Think, Idle,
  TRY_GRID_A, 4BBF00 nor the move setup ever executed. Per the
  disassembly, Idle is gated on MODE_SELECTABLE()==0 (0x4F3D2E) and
  Think on team byte +0xB1C being 0/5 (0x4F3DA8) - the cover brain is
  dormant in normal play, so deeper scanning of this function has
  low yield for positioning unless a specific branch is targeted.
- Field probe (SwatLastResortASI-130646): element records for the pushed
  officer are empty (state 0, dest/route/cover sentinels) - the element
  layer is not what holds him at the door.
- Probe bug found in that run: the +0x558/+0x608/+0x61C/+0x3C0 fields
  were read at element base (w+0x20+i*0x138) but they are OfcCoverChoice
  fields (object = w+0x770+i*0x688). Next probe must read
  world+0x770+idx*0x688 + {0x14,0x24,0x28,0x38,0x3C,0x50,0x558,0x55C,
  0x560,0x5BC,0x608,0x61C,0x672,0x674,0x3C0} for the nearest officer.

UPDATE_OFFICER_AI_STATE callees (REA callees facet, 39; resolved via
our registry): 405940 NOOP_B, 41D360 WORLD_TICK+0x550, 42E340
OFC_COVER_CHOICE_MULTIPLAYER, 48FFF0 VALID_CHECK, 4BB500
MODE_LEADER_CAN_HEAR, 4BB540 ELEMENT_MODE_CHECK, 4BB570 ELEMENT_UPDATE,
4BB8A0 ELEMENT_UPDATE, 4BBF00 ELEMENT_CMD, 4BE170 ELEMENT_DECIDE,
4D6680 PLAN_FN, 4D6CF0 ANGLE_TO_OCTANT, 4D6EF0 DIR_COMPARE, 4E8F80
GET_GRID_CELL, 4E8FD0 GET, 4E9030 WRAP_4E90B0, 4EA4E0 PROCESS_4EA4E0,
4EAA10 SET, 4EAB50 FTOL_CMP, 4EAE60 GATED_CALL_5E56B0, 4EB0B0 BIG,
4EBC60 GET, 4EC820 SCALE, 4EF070 TRY_GRID_A, 4EF0C0 GET_CHAR, 4F4580
MODE_CHECK, 4F45B0 THINK, 4F8330 BIG_4F8330, 4F8FF0 IDLE, 4F9720
PROCESS_BIG, 4FA170 PROCESS_BIG, 4FE120 LOG_CMD_CHANGE, 501EA0
STATE_DISPATCH, 503CA0 RELEASE_CMD_VIEW_LIST, 507680 MANAGER_SCARED,
516870 WRAP_514C10, 516BF0 GET_OFFICER_COMMAND_STATE, 585560 NULLSUB,
6229C0 VCALL2C. 5 call references unresolved.

Next-step focus for positioning: PLAN_FN_4D6680 (plan choice - likely
sets the per-frame navigation goal), ELEMENT_UPDATE_4BB570/4BB8A0,
STATE_DISPATCH_501EA0, PROCESS_BIG_4F9720/4FA170. The corrected probe
(real OfcCoverChoice fields) is deployed and should run first.

## Risks

- Overriding the player's orders (an officer sent to clear a room should not
  be yanked aside by the player walking by). Mitigation: only yield when the
  officer is idle/holding, never during an explicit order, and restore the
  previous state after.
- Command ids are not fully understood; a wrong id can put an officer in a
  bad state.
- Host authority: on a client the order may be ignored or desync.

## REA round 5 (2026-12-21): 4BB570, 4EF100/4EFBD0, +0x440/+0x441

Target: swat.exe sha256 038bb1ee... (REA/Ghidra 12.2). Caller/callee edges are
direct-reference only; unresolved indirect calls remain unknown.

### 4BB570 ELEMENT_UPDATE (4753 code units, 239 asm, 49 BB)

`this` is the OfcCoverChoice object (world+0x770+i*0x688), not the 0x138
element record. It embeds a deploy-item object at +0x514.

Asm-verified behaviour:

- Gate: actor (+4) valid, actor+0xA68 == 0, +0x364 (state) outside 4..6, and
  +0x58A == 0; otherwise exit.
- If actor is active (actor+0x278 != 0) and actor+0xDF0 == 0: call
  FUN_4BA210(this, +0x586) - the embedded deploy-item update (switch on item
  type at +0x518: 1 chemlite, 2 flashbang, 3 semtex, 5 CS gas, 6 handcuffs,
  7 toolkit, 8 optiwand, 9/10/11/12 other).
- Else if cover phase +0x558 != 0: vcall +0x14 (cancel/teardown).
- If +0x518 (item type) is 0/0xB/0xD, switch +0x558 (jump table 0x4BB880,
  byte table 0x4BB890, cases 0..0xE):
  - case 0: if 4EF0C0(0) == 0 && vcall+0x84() == 0 -> 4BEA30(1) (idle action
    chooser); then +0x586 = 0.
  - case 6: if cover target +0x560 is valid, weighted distance^2 from own
    +0xC..+0x14 to +0x560..+0x568 into +0x18 (metric below); exit if
    >= (2*[0x6A7714])^2. If the target actor (4727B0/434780 "actor") is
    active and the vcall+0x48 / +8==3 gates pass, fire 5E84E0(5, stackObj, 0)
    with words +0x544/+0x546; else reset +0x51C/+0x518/+0x54C/+0x54E,
    +0x558=0, +0x582=1.
  - cases 7..0xE: if arg2 != 0 -> +0x558 = 0.
- It never writes position +0xC..+0x14 nor destination/path fields
  (+0x28/+0x38/+0x3C/+0x4C/+0x64). Cover-phase/item bookkeeping, not a mover.
  Callers: 4BB410, 4F39D0 (UPDATE_OFFICER_AI_STATE), 507A20.

Shared weighted distance metric (also inlined in 4EF100, 4BEA30):

```
if |d(+0x10)| < 0x24: d0C^2 + d14^2
else:                d0C^2 + 10*d(+0x10)^2 + d14^2
```

The 10x-weighted +0x10 component is the height/floor axis (4F0200 adjusts it
by floor offsets and [0x6A7708]/[0x6A770C]).

### 4EF100 (bool; this = OfcCoverChoice; arg = actor record; only caller 4E8600)

4E8600 is the per-collection candidate refresh (0x688 officers @ world+0x770,
0x5E8 @ +0x151A0, 0x54C @ +0x48C4); it calls 4EF100 per actor and fills the
per-actor score arrays. 4EF100 is the candidate validity/score predicate:

- cell word arg+0x50 == 0xFFFF -> resolve cell from arg+0xC via 4E6EF0/4D1040;
  0xFFFF after that -> 5E56B0(0) if actor+0xA68 == 0 and return false.
- weighted distance^2 (above) -> arg+0x18; reject if > [0x6A76EC]^2.
- if > (2*[0x6C9924])^2: PLAN_FN_4D6680(this+0xC, arg+0xC, 0, 0);
  ANGLE_TO_OCTANT(actor+0x704); 42E320 mode check; cell record +0x1A8 == 1;
  vcall arg+0x1C/arg+0x68, vcall this+0x68; DIR_COMPARE_4D6EF0; if octant < 8
  rotate 4D69E0(4); accept only when arg+8 == 3, this+8 != 3, DIR_COMPARE
  passes and GET_GRID_CELL_4E8F80(this+0x420, this, 1) != 0.
- fallback: 4EF480(arg, ...) which probes around via 4EFBD0.

Practical: a fabricated cover record must carry a matching +0x50 cell (or
0xFFFF) and a point inside the [0x6A76EC] radius for this path to accept it.

### 4EFBD0 (approach search; callers 4EF480, 4EFA40, 501180)

- 4F0200 fills grid-int triple A from (point arg1, cell arg2, flag arg4) and
  triple B from (point arg5, cell arg6, 1); it snaps to grid and adjusts the
  height component (+4 of the triple) by floor offsets from the cell record
  +0x1D0 and [0x6A7708]/[0x6A770C].
- 4EFDC0(A, arg3, B, ...) tests the line (trace via 46F550/46F710 with flags
  0x1310080/0x210080/0x10080, 41D360, 434780 actor lookup).
- Retry ladder: base probe; if arg8 == 0 shift B height by
  ([0x6A7708]-[0x6A770C]) and re-probe; then PLAN_FN_4D6680(arg1, arg5, 0, 0),
  4D6A20(2), rotate angle 4E6280 by [0x6C9954] and re-probe; rotate again
  (4D69E0(4) if angle < 8) and final probe.
- 4EFA40 retries the whole 4EFBD0 ladder with rotated angles and reports the
  side result 0/0xFF/1; 4EF3C0 stores it as cover+0x3C0 = 0/1/2 (cover side).

Chain for "move to cover point": 4BBF00 -> 4EF3C0 -> 4EFA40 -> 4EFBD0 ->
4EFDC0 (trace) + PLAN_FN. The chosen triple lands at cover+0x560; 4BB570
case 6 only tracks arrival. This is the real positioning layer; 4BB570 is
downstream bookkeeping.

### +0x440/+0x441 (+0x443/+0x444) on OfcCoverChoice

- Constructor 4D99A0 zeroes bytes +0x43C..+0x43F and +0x440..+0x444, and sets
  +0x448 = -1000.0f.
- Accessor 4EF0C0(char which): 0 -> (signed char)+0x441 + (signed char)+0x440;
  1 -> (signed char)+0x444 + (signed char)+0x443. Not a vtable slot; 22 direct
  callers across the AI and command-view code.
- Complete instruction search over all loaded code: the only accesses to these
  byte offsets are the constructor's zero stores and 4EF0C0's reads (also
  checked overlapping 0x43D-0x43F/0x442/0x445). No writer exists in the
  binary, so both sums are 0 at runtime and they do NOT gate the cover path:
  4BB570 case 0's 4EF0C0(0)==0 test is always true, 4BEA30's 4EF0C0(1)!=0
  early-out never fires.
- The real cover gates found so far: 4BBF00 needs +0x558 < 6 and vcall+0x48;
  4BB570 case 0 additionally needs vcall+0x84 == 0; Think/Idle dormancy is
  actor+0xB1C (earlier notes).
- Unknown: writes through computed pointers or script data cannot be excluded.

### Callee map additions

- 4BB570 -> 434780, 471250, 472670, 4727B0, 48FFF0, 4BA210, 4BEA30,
  4EF0C0, 5E84E0 (+3 unresolved call refs).
- 4EF100 -> 4EF480, 4D6680, 4D6CF0, 4D6EF0, 4D69E0, 4E8F80, 42E320, 48FFF0,
  4D1040, 4E6EF0, 5E56B0.
- 4EFBD0 -> 4F0200, 4EFDC0, 4D6680, 4D6A20, 4D69E0, 4E6280.
- 4EF0C0 <- 22 direct callers (4BB570, 4BEA30, 4BFFF0, 4C0D50, 4C1150,
  4C1990, 4C1BC0, 4C2260, 4C2EC0, 4F39D0, 4FA870, 507A20, 507F40, 508590,
  508970, 508A60, 508B50, 508CD0, 5094A0, 509D70, 50A710 + 1 unresolved).

### Still open

- 5E84E0(5,...) event meaning (voice/HUD?) in 4BB570 case 6.
- What 4BEA30 really is (it reads cover/room/cell state and calls
  4BF4D0/4BF210; likely the "try door action / idle action" chooser).
- Who posts cover phases 7..0xE (+0x558) that 4BB570 cases 7..0xE clear.

## REA round 6 (2026-12-21): 5E84E0, 4BEA30, +0x558 phase table

Correction to round 5: +0x558 is a shared action-phase field, not cover-only,
and it IS written - the round-5 search was limited to 0x4D0000-0x520000 and
missed the 4Bxxxx writers. Whole-binary register-based search:

- reset/teardown to 0: 4D9FC0, 4DA0F0, 4DAA30, 4DABC0, 4F37E0, 4BBF00,
  4BB570 (both cancel paths)
- 1: 4BB8A0 (ELEMENT_UPDATE_4BB8A0)
- 2: 4BBF00 (ELEMENT_CMD - Taking_Cover itself)
- 3: 4BCD10 (compares 6 first)
- 6: 4BF210 (AI_CMD_4BF210) - starts a use action
- 7: semtex (4BD940 primary, 4BDB20 alternate)
- 8: chemlite (4BDC10)
- 9: flashbang (4BD670)
- 0xA: CS gas (4BD7C0)
- 0xB: handcuffs/restraint (4BDE50; resolves two actor handles via 624680)
- 0xC: optiwand (4BDCE0)
- 0xD: toolkit (4BDDB0)

Each 4BDxxx handler stores the target triple -> +0x560, a flag/actor byte ->
+0x586, sets +0x58A = 1, and calls 4BAC50 (or 4BAFB0) with the item name
string. Taking_Cover (4BBF00) requires +0x558 < 6, so the cover path is gated
off while any use action is active - that is the real "cover path gated"
mechanism (not +0x440/+0x441).

### 5E84E0 = actor event dispatch ("genericuse")

- Stores event id (arg1) at this+0x87C, target position fields at +0x8E4..
  and +0x8EC.., resolves the event name "genericuse" (46CCB0) and dispatches
  via 5EAF00. In 4BB570 case 6 it is called with id 5 on the actor when within
  range of the +0x560 action target - the use animation/event at the target.
- vcall+0x48 (vtable index 0x12) = 5B9AD0, which is literally `return 0`
  (on-the-fly decompile; Ghidra has no function there). So vcall+0x48 is
  always false and 4BEA30's second (door/room) branch is dead in this build.

### 4BEA30 = per-tick element use-action driver

Called from 4BB570 case 0 (phase 0 = idle). Since vcall+0x48 == 0 it takes
the first branch:

- 4BF9E0(force): reconciles the actor's use/equipment handles
  (actor+0x8A8/+0x8BC, weapon-ish +0x928/+0x914, mode +0x9A8) with the cover
  object's item fields +0x518/+0x51C/+0x54C/+0x54E/+0x582; may post 5E2D50
  and 622B80.
- bails when 4BBEE0 (mode at +0x300 in 1..3) is active while +0x558 == 6.
- 4BF4D0(this+0xC, &triple, &struct, 0, 0) produces the use target, then
  4BF210(triple, struct) issues the AI command (sets +0x558 = 6).

So it is the idle -> use-action starter, not the cover chooser.

## REA round 7 (2026-12-21): 4BF4D0 / 4BF210 interiors

### 4BF4D0 - target selection (this = OfcCoverChoice)

Args: arg1 = point triple, arg2 = out triple, arg3 = out text/object holder,
arg4 = skip-busy flag, arg5 = match mode.

- Computes the grid cell of arg1 (4E6EF0 -> 4D1040; -1 when invalid).
- Iterates the world object list via 4307E0 (next object 472920/472880, name
  match 434780 against the string at 0x69D040 = "gun").
- Per active entry (entry+0x278):
  - mode 1: entry position cell == arg1 cell.
  - mode 0: entry+0x5D8 type resolved by 622AB0, requires entry+0x604 or
    +0x618, and (arg4 == 0 or 4450E0(entry+0x5F0) == 0).
- Scores the shared weighted distance metric (10x height) against arg1 and,
  when below the __ftol() limit squared, writes the entry triple to arg2,
  releases the old [arg3+4] text (471250), stores the entry (472640), returns 1.

So it is nearest-matching-object selection around a point; the default object
class is "gun" (weapon entities), filtered by type/flags in mode 0.

### 4BF210 - command issue (this = OfcCoverChoice)

- If +0x558 == 6 and +0x560 target is valid:
  - +0x56C = weighted distance(+0x560, arg1); when it is > [0x6A7714]^2 and
    +0x364 is not in 1..3, fall through; otherwise
  - +0x18 = weighted distance(own pos, +0x560); return when <= [0x6A7714]^2
    or +0x364 is in 1..3.
- Commit: +0x558 = 6, +0x560 = arg1 triple, +0x518 = 0xD, release +0x538
  text, set text from arg2+0x10/+0x12, 41D360(arg1), 4E65B0(0x14),
  4EAEC0(+0x560, [0x6C9888+0x278F4], +0x560, ...), then 4E66C0().
- 4EAEC0 is the path/move setup: vcall+0x38, 4D1C60, 4E9560 path find, and it
  writes "No Path" / "No Move" / "New Move Order" into this+0x4E1.

So: 4BF4D0 picks the target, 4BF210 commits it and hands the point to the
move/path setup. +0x558 = 6 means "moving to use target"; 4BB570 case 6 fires
the genericuse event on arrival.

Callers: 4BF4D0 <- 4BB8A0, 4BBF00, 4BEA30, 500B20; 4BF210 <- 4BB8A0, 4BBF00,
4BEA30, 4FFCA0, 500B20.

## REA round 8 (2026-12-21): 4BB8A0/4BBF00 call sites; vtable correction

### Correction: vcall+0x48 is not a stub on the primary cover-choice object

4D9410 (world/manager init) registers the pools via 62A5A5:

- world+0x8: stride 0x138 x6 - officer element records
- world+0x1DC dwords (=+0x770): stride 0x688 x10, ctor 4D9820
- world+0x1231 (=+0x48C4): stride 0x54C x0x32, ctor 4DA570
- world+0x5468 (=+0x151A0): stride 0x5E8 x0x32, ctor 4DAA30

Final vtables: 4D9820 -> 0x662B4C (0x688), 4DA570 -> 0x662C70 (0x54C),
4DAA30 -> 0x662D98 (0x5E8). Slot +0x48:

- 0x662B4C (0x688 primary): 4BF910
- 0x662D98 (0x5E8): 4BF910
- 0x662C70 (0x54C): 5B9AD0 (return 0)

So round 6's "vcall+0x48 always 0" held only for the 0x54C objects and the
base-class vtables, not the primary objects.

4BF910: reads actor+0x9A8/+0x928/+0x914, current officer via 624650/624680,
vcall+0xF8 count, and +0x4A6 vs [0x6A7774]; returns 1 unless the count
exceeds a room value and +0x4A6 >= the threshold. A crowding/timer predicate.

### 4BB8A0/4BBF00 use of the pair

- 4BB8A0: only in the `vcall+8() == 0` branch: 4BF9E0(0) -> 4BBEE0 if
  +0x558 == 6 -> 4BF4D0(this+0xC, &triple, &struct, 0, 0) ->
  4BF210(&triple, &struct).
- 4BBF00: only in the `vcall+0x48() == 0` branch: same sequence with (0, 0).
- 4BEA30: first branch (vcall+0x48 == 0) uses (0, 0); second branch
  (vcall+0x48 != 0) uses (1, 0) - skip-busy 1, still match mode 0.

No call site in these three uses match mode 1 (param_5). Only the skip-busy
flag differs (param_4 = 1 in 4BEA30's second branch). All three just start a
use action: 4BF4D0 selects, 4BF210 commits (+0x558 = 6, target +0x560, type
+0x518 = 0xD, move order via 4EAEC0), caller returns.

## REA round 9 (2026-12-21): 4EAEC0 -> move/path code

- vcall+0x38 on the primary cover object = 4DA120: stores the origin triple
  at +0x524/+0x528/+0x52C.
- 4D1C60(start, end): resolves both points to cells (4E6EF0 -> 4D1040); no
  start cell -> logs "Cube Cell not found for point at ..." (rate-limited);
  no end cell -> copies start to end and returns 0; else 4CC190/4CC4A0
  adjust the endpoint.
- 4E9560: move-order starter. +0x358/+0x359 = flags; if +0x300 != 0 and
  503AB0 says the same order is active (origin/dest/cells/params within
  +/-0x12), return true. If +0x300 == 2, 502FF0 reads the current path point
  and uses it when within (2*[0x6C9924])^2. Flushes 3 lists (503CA0), sets
  +0x300 = 0, rejects an invalid destination ([0x6C995C]/9999999), sets the
  moving flag *this = 1, +4/+8 = 0, +0xC = order id, GetTickCount(),
  distance -> arg[3]; if distance < [0x6A7710]^2 return true; else 501A20.
- 501A20: stores origin at +0x2F4..+0x2FC, destination at +0x304..+0x30C,
  two more triples at +0x318.. and +0x328.., +0x338 = 0/2/3 validity code;
  resolves start cell -> +0x314 (logs "Invalid Start Point %d, %d, %d"),
  end cell -> +0x316 ("Invalid End Point ..."), bounds-checks both ("Start
  point ... out of bounds" / "End Point ... out of bounds"); same cell ->
  +0x2F0 = 3, flush, 502560(start, 1); else 501EF0(0, 1) (path search).
- Movement chain: 4BF210 -> 4EAEC0 -> 4DA120 (origin) + 4D1C60 (dest cell) +
  4E9560 (order start, dedupe) -> 501A20 (endpoint validation + cells) ->
  501EF0 (route search) or 502560 (same cell).

Symbols/project (2026-12-21): registry updated (37 entries renamed or
commented across ai.h/generic.h/misc.h/ui.h), trace_symbols.gen.h regenerated
(6876 symbols), known_hashes.json re-recorded (6859 total), delta applied to a
copy of swat-named197 and saved as swat-named198.rzdb in the game folder.
