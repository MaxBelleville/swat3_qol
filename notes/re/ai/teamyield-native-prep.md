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

## Yield rework v4 plan (2026-12-21, after 4F39D0 case map)

Native facts the plan rests on (officer-ai-cover-choice.md 2026-12-21
recheck + our traces):
- Per-frame driver is UPDATE_OFFICER_AI_STATE; every path ends in
  `4BB570(time, 0)`. Idle runs only when 42E340==0.
- The engine's own per-frame cover move is case 5: manager cover
  record present (`+0x46E` flag, `+0x470` record ptr) ->
  `4BBF00(record+0xC, time, record, +0x12A, 1)` "Covering_Shooter".
- Case 11: record lifetime `+0x46C + +0x474 < time` clears
  +0x46E/+0x470 (so a fabricated record needs a lifetime).
- Idle's cover pick is gated by `4EF0C0` = sum of bytes
  +0x440/+0x441 (0 for our officers in normal play).
- Element records are empty in normal play; cover-brain fields
  (+0x608 etc.) are never set. Position is engine-owned.

Design (use the engine's cover-record path, choose points with the
cell parser):

1. Point selection via `cells::` (.scn BSP): resolve the officer's and
   player's cells; candidate ring 30-70u around the officer, require
   valid cell, same or portal-adjacent cell, inside the cell bbox, not
   solid, >=45u from the door centre (doorway trigger) / >=35u from the
   player path, and maximal clearance from other officers.
2. Apply: fabricate an OfcCoverChoiceTarget (copy of a real record,
   triple = chosen point, cell word), snapshot manager +0x46E/+0x470,
   set +0x46E=1 +0x470=&record with lifetime (+0x46C/+0x474) while
   the player stays near. The engine then runs case 5 every frame -
   no state posts, no element writes.
3. Restore: player >200u from the door / 70u from the officer, or 20s
   cap -> restore +0x46E/+0x470 and clear. Idle/Follow resume from
   position as before (Follow needs the 512ED0(4) repost if it was 4).
4. Eligibility: element state 0/15/4 only; skip if a teammate has an
   active action state (team-busy rule); skip active element orders.
5. Instrumentation: counters for case-5 hits (our record vs engine's),
   distance officer->yield point per second, and restore reason. One
   run per verdict.
6. Keep Sliding pushes as a separate toggle; default off once case 5
   proves it moves officers.

v4 implemented 2026-12-21 in `asi/src/qol.cpp` (`YieldFrame`): hold
table (8), record fabricated from `TRY_GRID_A(co)`, triple/cell
overwritten, install sets `+0x46C=now`, `+0x474=30` (units TBD from the
log), `+0x46E=1`, `+0x470=&rec`; restore on player >200u / 20 s puts the
saved fields back. The 1 s field probe is kept. `QolYieldCoverOverride`
is now a no-op false and the TRY_GRID_A callsite hook is retired.
First test pending: look for `teamyield v4: element N record installed
(was 46E=.. 470=..)` and whether the officer walks to the point.

v4 install now works (184130): `element 1 record installed ... (was
46E=0 470=00000000 46C=0 474=0)` - the fabricated record is accepted
and the officer is pushable, but he returns to his base position.
Officer<->element mapping is position-only (identity has no pointer
bridge: global entry `+4` is neither the Char nor its `+0x34` content;
`content` is the same constant for every entry). Install gate: position
within 3 grid units, element state 0/4/15, lowest index wins ties, skip
on ambiguous co-located states.

Hold probe added 2026-12-21 (1 s per active hold): `teamyield hold:
elem N at gx,gy,gz point px,py,pz d=D | 46E= owns= 46C= 474= t= exp=
st= rec=`. `owns` = manager `+0x470` still equals our record, `st` =
officer `+0x14`, `t`/`exp` = game time vs `46C+474` lifetime, `rec` =
record triple read back.

184659 verdict (probe works): the fabricated record MOVES the officer -
d 40 -> 29 -> 22 with owns=1 over 4 s - then the engine cleared it
(46E=0 470=0) and he walked back. No restore line (player stayed near,
hold expired by world reset or log end).

Decompiled 4F39D0 case 11 (Rizin project swat-named200.rzdb, asm
0x4F44F4):
- `[0x6a76cc]` = 4.0f. Clear if `4.0 + (float)+0x474 < time`
  (`fld/fadd [this+0x474]/fcomp [var_ch]`).
- Also clears if `+0x470 == 0`, `rec+4 == 0`, or actor inactive
  (`actor+0x278 == 0` or `actor+0xDF0 != 0`).
- `+0x46C` is a BYTE flag, not a timestamp: 4F39D0 reads it as char
  (`in_ECX + 0x11b`), and line 414 gates on it. Our 32-bit write at
  0x46C overlapped 46E: the probe readback `65536 = 0x10000` was exactly
  bytes `46C..46F = 00 00 01 00`. Never write 46C.
- The t≈4 s clear matches 474=30 if the case-11 clock is ~10 units/s
  (4.0+30=34). Hence v4 now sets `+0x474 = 100000` (engine expiry off;
  our 20 s/leave restore tears down) and leaves 46C untouched. The probe
  now logs `raw46C` (hex), `t` (float @0x278f4), `t27910` (int @0x27910)
  and actor activity `a278`/`adf0` to confirm the clock and which clear
  branch fires next run.

Verdict from one push run:
- officer reaches the point (d small) and returns with owns=1 -> he
  arrived and his own Think/Idle re-took him; hold point or gate him.
- owns=0 soon after install -> engine cleared the record; `raw46C`,
  `474`, `t`, `t27910`, `a278`, `adf0` at the clear tick say which branch.
- d never shrinks with owns=1 -> case 5 runs but `4BBF00` refuses; log
  `+0x558` and the 4BBF00 gates next.
Restore line prints `near=` and `owned=` values.

185435: 474=100000 still cleared at t~4 s, with a278=1 adf0=0 and
rec+4 non-null at every 1 s sample. EBP = this for the whole function
(start `mov ebp, ecx`; the fadd is `d8 85 74 04 00 00` = [ebp+0x474]),
so the lifetime operand really is co+0x474 - the clear is either a
one-frame actor-inactive transient or another code path. Byte-pattern
search for disp 0x46E/0x470 writers across .text: the cover-related
functions are 4C2EC0 (no field refs), 4F39D0, 4F9720 (reads 46E only),
4F94C0/507A20/507DB0 (false positives). Unresolved.

v4 now self-heals: while held, near and <20 s, if `+0x470` no longer
equals our record it rewrites `46E=1 470=&rec 474=100000` every frame
and logs `teamyield reassert: elem N t=.. a278=.. adf0=..` (first 3) +
`ra=` count in the 1 s probe. If the officer then reaches the point the
clear was the only problem; if he stalls at the same d with owns=1 it
is the point/path choice (use cells:: BSP clearance next).

192617 (reassert run): the clear repeats EVERY frame (ra ~15/s), yet
owns=1 at each sample because we rewrite it. The officer walked 40->20
by t=3.2 then stalled at d~30 and never reached the point; a278=1
adf0=0 throughout. [esp+0x2c] (the lifetime compare operand) has no
write anywhere in 4F39D0 - it is an input/spill we cannot pin
statically. Next run tests `474=INT_MAX` (0x7FFFFFFF): if the clear
stops it was the lifetime branch with a large int-cast time; if it
persists it is another writer (possibly a wide zero store at +0x460,
which the disp32 byte search would not catch). The first 3 reasserts
also log the full cover state (f558/f55C/t560/rec5BC/f3C0/c608/c61C/
cell672/cell674).

Risks: record layout must be exact (0x488 copy of a live record
mitigates); lifetime fields unknown in units (probe +0x46C/+0x474);
cover-record consumers beyond case 5 (AI_UPDATE_COVER_STATE reads
+0x46E/+0x470 too) may react - log and gate.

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

## Rework prep: move-order path verification (2026-12-21, Rizin swat-named200.rzdb)

Verified directly from disassembly in `swat-named200.rzdb` (scoop `rizin` has no
`rz-ghidra` plugin loaded; raw `pdf` used with `asm.sub.var=false`):

- **v4 verdict confirmed** (`SwatLastResortASI-194508.log`): cover-record path is
  dead. `idx1` held `46E=1 owns=1 474=2147483647` for 19 s with `d=33` constant
  and `ra` ~15/s (`f558=0`, `t560` sentinel, `rec5BC=0`). Also note the mapping
  observation in that log: `idx0` (`st=0`) and `idx2` (`st=16` -> `15`) shared
  Bronsky's position (`606,-171,738`), while `idx1` (`st=0`) was at Horton's
  (`633,-171,738`).
- **Correction — `CMD_SET_50D900` (0x50D900) arg4 -> `elem+0xF9`**:
  `thiscall`, `ret 0x10`: `(elem, cellArg, dest4*, timeFloat, flag)`. After
  `push esi; push edi; push edi` (+12), `mov al, [esp+0x1c]` reads original
  `arg4` (`flag`), **not** the low byte of `dest4*`. Passing `flag=1` sets
  `elem+0xF9 = 1`, matching `PROCESS_50BD70` case 28 (`0x50c1c0`).
- **Correction — `PROCESS_50DD80` (0x50DD80) `elem+0x24` is float time**:
  `0x50dee3` stores `timeFloat` (`[esp+0x50]`) into `[esi+0x24]`; no pointer
  quirk. `thiscall`, `ret 0x0C`: `(elem, cellArg, dest4*, timeFloat)`.
  - Branch A (early-out returning `AL=0` -> `50D900` posts 15) requires
    `elem+0xF8 != 0`, `elem+0x24 + 2.0 <= timeFloat`, valid `elem+0x28`,
    matching `(uint16_t)cellArg == elem+0x38`, weighted dist^2 <=
    `(2*[0x6C9924])^2`, and `512230(elem) != 0`.
  - Main path skips `511090`/`511710` when `elem+0x28` and `elem+0x3C` are valid
    and `distSq(elem+0x28, dest4) <= (2*[0x6C9924])^2`. (`4E2950` avoids this
    by calling `RESET_5124F0` and resetting `elem+0x28..0x30` to `9999999`
    before calling `50D900`.)
  - Drives linked officers `k = 0..byte[elem+0x1d]-1` via
    `co = world + 0x770 + byte[elem+0x19+k] * 0x688`, calling
    `SET_CMD_STATE_4FAE70` (sets `co+0x594=9`, `co+0x590=elem[0]`, copies
    target to `co+0x5c4`, slot at `elem+0x68+k*0x14`) or falling back to
    `MODE_CMP_4FD510(5, elem[0])`.
- **Correction — `4BB8A0` does not read element state `+0x14`**:
  All three `+0x14` reads (`0x4bb9cb`, `0x4bbad2`, `0x4bbbf3`) are Z components
  of position triples (`rec+0xC..0x14` and `OfcCoverChoice+0xC..0x14`).
- **Verified `SWAT_FN_GRID_FN_4D1040`**: `thiscall`, `ret 0x0C`:
  `(cells, float x, float y, float z)`. Returns cell index in `ax` (`0xFFFF` if
  invalid; mask `& 0xFFFF`).
- **Verified `SWAT_FN_SENTINEL_CHECK_4E6F80`**: divides float world XYZ by
  `[0x662e2c]` (`1.5f`) and rounds to int grid XYZ (matching `YieldScale()`).
- **Verified `PROCESS_511090` (0x511090)**: when `startCell == destCell`, first
  substitutes `OFC_SLOT_PTR_A(team)` (leader position/cell) before deciding
  whether to skip `4F2090` and leave `elem+0x64 = 0`. `PROCESS_BIG_511710`
  still runs afterward in `50DD80`.
- **Verified `PROCESS_512ED0` (0x512ED0)**: `thiscall`, `ret 8`: `(state,
  timeFloat)`. Always writes `elem+0x24 = timeFloat`; early-outs if
  `elem+0x14 == state`. On change, updates linked officers via `4FD510`, clears
  actor bytes `+0x4AB`/`+0x478` (for state != `0x19`), and calls `5161E0`.
- **Verified constants (from `.rdata`/`.data` on disk)**:
  `0x661a78 = 2.0` (double, `50DD80` branch-A delay),
  `0x661a48 = 3.0` (double, `50CBC0` Follow re-setup timer),
  `0x662228 = 30.0` (double, `50CBC0` `FALL_IN_REMIND` cooldown),
  `0x6a76f0 = 200` (int, `512230` arrival radius in grid units),
  `0x662e2c = 1.5f` (world-to-grid scale). `0x6c9924`, `0x6c9f10`, `0x6c9914`,
  `0x6c9f14` are runtime-initialized (0 on disk).
- **Element<->officer linkage gap to trace**: `idx0..idx5` must be inspected
  for `elem[0x00]`, `elem[0x1d]` (linked count), `elem[0x19..0x1c]` (officer
  indices), and `elem+0xF8` so we pick the element that actually drives the
  officer we want to move (and avoid yanking the whole team via a shared
  leader element).
- **`cells::` readiness**: `cells.cpp` already has internal `CurrentCell`,
  `CellByBounds`, `g_cells` (`solid`, `bb`), and `g_portals` (`cell`,
  `nextCell`), but does not yet export `CellAt`/`PortalAdjacent` in `qol.h`,
  and `cells::RequestAuto()` is currently only called from `qol_cells`.
- **Manual-mode safety**: `enhanced_manual_cover.cpp:191` calls
  `QolYieldCoverOverride`; keep it as a `return false` stub.

## Trace ASITrace-200315 + rebuild on `CMD_SET_50D900` (2026-12-21)

Trace `ASITrace-200315.log` (3,015 hits across 6 targets; matching run
`SwatLastResortASI-200311.log`):

- Hit 0: `50D900` called from `4E2A86` on `CX=1EF64344` (**element 2**, `id=2`)
  at `606,-171`, `cell=2`, `t=0.01f`, `flag=1`.
- Hit 1: `512ED0(16, 0.01f)` on element 2; Hit 3: `511090(cell=2, dest4*)`.
- Hits 5-6: `BIG_4E3A10` posts state `0` on elements 0 (`1EF640D4`) and 1
  (`1EF6420C`).
- `50BD70` runs every frame on all 6 elements (3-5 are inactive `id=0xFF`
  dummies). After 26 calls to `512230` (`50BED4`), hit 209 posts state `15`
  (`0x0F`, `t=2.041f`) on element 2 — officer moved 26 grid units (`606,-171`
  -> `582,-161`).
- Hits 217..3007: `50BD70` case 15 calls `50DD80` (`50BF4F`) x244, of which
  x236 call `512230` (`50DEC6`), keeping element 2 in state `15` for the rest
  of the run while elements 0 and 1 stay at `0`. `50C6C0`/`50CBC0` never fired
  (no Follow order).
- **Bug caught for element selection**: old `YieldFrame` set `ambiguous=true`
  when Bronsky matched both `idx0` (`st=0`) and `idx2` (`st=15`), skipping him.

Implementation rebuilt in `asi/src/qol.cpp` (with `cells::` helpers in
`asi/src/qol.h` and `asi/src/cells.cpp`):

- **Deleted v4 cover-record code outright** (no `rec[0x488]`, no
  `+0x46E/+0x470/+0x474` writes, no reassert/cover probes). `QolYieldCoverOverride`
  kept as a `return false` stub for `enhanced_manual_cover.cpp`.
- **Exported `cells::` helpers**: `RequestAutoSilent()`, `CellAt(pos)`,
  `IsSolid(cell)`, `InCellBounds(cell, pos)`, `PortalAdjacent(a, b)` —
  silent auto-load does not enable the portal wireframe overlay.
- **Rebuilt native yield on `CMD_SET_50D900`**:
  - `YieldSelectElem`: position match <=3 grid units, requires `e[0x1d] > 0`,
    prefers smallest `e[0x1d]` then lowest index, gates on state `{0,4,15}` and
    team-busy rule (same half `0..2` / `3..5`).
  - `YieldPickPoint`: `{40,55,70}` x 8 directions from push vector; requires
    valid `4D1040` cell; when `cells::Loaded()` also requires valid non-solid
    portal-adjacent cell inside root bbox; clears door (`>=45u`) / player
    (`>=35u`, `>=30u` perp) / other officers (`>=24u` preferred).
  - `YieldPostMove`: snapshots order + Follow fields, follows `4E2950` template
    (`RESET_5124F0` + sentinel `elem+0x28..0x30 = 9999999` +
    `CMD_SET_50D900(elem, cell, dest4, worldNow+0.01f, 1)`).
  - `YieldPump`: arrival on `st==15` or <=10 grid units from `yieldDest` or
    `elem+0x3C`; holds while near (20 s cap); stuck (>2.5 s without >=3 grid
    unit progress) flips side once then restores; unrelated active order cancels
    silently; drop to `0/4` before arrival re-posts once.
  - `YieldRestore`: saved `4` restores Follow fields and calls `512ED0(4, now)`;
    saved `0/15` stops cleanly if still `16`, or stays at `15` if arrived;
    1.5 s cooldown.
  - `YieldMapDump` now logs `id`, `n` (`+0x1d`), `[+0x19..+0x1c]`, `fF8`, `fF9`.
- Kept `Enabled/Doorways/Npcs/Native/Sliding`, all console commands, and
  NPC-vs-NPC + Sliding fallback unchanged.

## Log review 201829/201925 + same-cell retarget fix (2026-12-21)

Two runs, `SwatLastResortASI-201829.log` and `-201925.log`, showed the yield
"arriving" 17-90 ms after the post with `moved=0`, then the officer walking
back toward the team position:

- Push elem 1 (Horton) -> 646,-171,731 cell 3: `arrived st=16 dDest=47 dRoute=0`.
  `dRoute=0` = route endpoint equals own position: the 511090 same-cell branch.
- Push elem 0 (Bronsky) -> 569,-161,696 cell 2: `arrived st=15 dDest=46 dRoute=44`,
  then the 2 s map shows idx0 `dest=536,-147,714` (the value idx2, the red
  leader element, carried from mission start) and the officer walking toward it
  over the next 30 s (565,-148 -> 550,-145).
- idx2 is the leader element (`n=4 [1,2,3,4]`); `OFC_SLOT_PTR_A` (0x4e5a60)
  returns the team slot triple at `world+0x770+idx*0x688+0x0C`.

Decompilation of `PROCESS_511090` (swat-named200.rzdb) shows the exact branch.
After writing dest -> elem+0x28 and start cell -> elem+0x4C:

- `0x5111a9 cmp bp, [esp+0xc0]` (start cell vs destination cell): if different,
  normal route scoring (`4F2090`).
- If equal: `OFC_SLOT_PTR_A(elem[0] > 2)`, and if the slot is valid:
  - slot cell == destination cell -> `elem+0x3C` = own position, return (no move);
  - slot cell != destination cell -> route to the SLOT position and return -
    this is the walk-back.

So any move order whose destination lands in the officer's current cell is
silently converted into "return to your team slot". That is why the officer
went back immediately.

Fix (asi/src/qol.cpp):

- `YieldPickPoint` now computes the start cell exactly as 511090 does (element
  position int grid * `SWAT_G_WORLD_TO_GRID_SCALE`, `GRID_FN_4D1040`) and
  rejects any candidate whose destination cell matches, on top of the existing
  BSP checks.
- `YieldPostMove` reads back `elem+0x28`; if 511090 retargeted it (> 20 grid
  units from the requested point) the post counts as failed and the officer is
  left Idle with a cooldown, so the sliding fallback can take over.
- On arrival (`dDest <= 10`, or state 15 with our destination intact) the
  officer is now PARKED: state 0 (Idle) is posted at the yield spot. Holding in
  state 15 was what let 50DD80 re-run the same-cell branch every frame.
- While parked the hold only waits; if the engine gives the element a real
  order (`st != 0`) the hold is released without fighting it. When the player
  leaves, saved state 15/4 is restored so the officer returns to his post.
- The map probe now also logs player grid position, dest/start cells, route,
  ready byte, element time and the team slot triple.
- Registered `SWAT_G_WORLD_TO_GRID_SCALE` (0x662e2c) in
  `shared/symbols/enhanced.h`.

Expected next-run evidence: `teamyield move ... cell=X` where X differs from
the start cell (`sC=`) in the map line, no `post-retarget`/`pulled-to-slot`
right after, one `teamyield parked` once `dDest <= 10`, and the officer staying
near the yield point while the player is near.

## Log review 211417/211619: formation re-homing -> team-level yield (2026-12-21)

Finding: in both runs only elements 0/1/2 are live (3-5 are `id=255` dummies).
Element 2 (`n=4 [1,2,3,4]`) tracks the pushed officer (Bronsky) and carries the
persistent order `dest=536,-147,714 dC=2 sC=3 route=538,-151,741`, state 15/16,
re-pathed every tick (`t` keeps increasing). The "return to start" is the red
formation executing its stack order (the user heard "Red team stacked"), not
the officer's spawn point.

- The `slot=` probe equals the player position at dump times (OFC_SLOT_PTR_A(0)
  tracks the player), but the point the officer is pulled to is the leader
  element's order destination, re-applied through `PROCESS_50DD80` ->
  `PROCESS_511090` / `PROCESS_BIG_511710` (the formation layout snaps the
  requested destination back onto the formation).
- Individual posts confirmed the cycle: `move` -> `refight: dropped to st=15`
  -> `restore`; or `post-retarget: wanted=... got=536,-147,714`.
- `cells=0` in every pick-fail: the BSP was not loaded, only the engine grid
  check ran.

Design (user chose team-level yield): when the leader element (2 red / 5 blue)
is executing a formation order (state 15/16 with valid dest + route), redirect
the leader's order to the yield point instead of posting on the subordinate
element. Snapshot its dest/cell, re-assert when the engine re-homes the
destination (> 20 grid units off, throttled 400 ms, max 10), and on release
re-post the original order via `50D900(savedDest, savedCell)`. Falls back to
the individual move path when the leader has no active formation order. If the
element takes a different order, the redirect is dropped without a fight.
`YieldSelectElem` now also accepts state 16 and does not treat a teammate's
move state as "busy" (the redirect handles it).

Expected next-run evidence: `teamyield team-move: elem 2 ...`, optional
`teamyield re-assert: ...`, and `teamyield restore: elem 2 team order
resumed/not-resumed` when the player leaves. If `re-assert` hits `n=10` or
`stuck`, the formation cannot be redirected this way and the redirect should be
reconsidered.

### Run 213711: redirect re-homed, switch to pausing the formation

`SwatLastResortASI-213711.log` showed every team-level move order re-homed within
the same call: `team-move: elem 2 -> 545,-158,708` then the map still shows
`dest=536,-147,714 dC=2 sC=3 route=538,-151,741`. The user also reported
"element stacked"/"good to go" callouts every 1-2 s while pushing - the repeated
16 -> 15 posts on the leader element re-trigger the stack confirmations. The
redirect was restored after ~3 s by the stuck check each time.

Decompilation of `PROCESS_BIG_511710` (0x511710, formation layout) confirms the
team-correlation hypothesis:

- It copies the requested destination into a formation candidate, loops the
  linked officers (`[ebx+0x19+k]`, count `[ebx+0x1d]`), validates each officer's
  slot-A triple at `+0x0C` and runs mode/leader checks (`MODE_LEADER_LIVE_TEAM1`,
  `ELEMENT_MODE_CHECK`).
- It allocates/uses ARRAY30 slot lists, inserts scored candidates
  (`4E66E0`), applies them (`ARRAY30_APPLY` at 0x511c2e / 0x511c66 - the latter
  writes into `officer+0x77C`, the slot-A fallback), and scores route
  candidates with `4F2090`.
- On a successful score it copies the chosen route triple into the destination
  struct (`[esp+0x30..0x38]` at 0x5118fb), which is why our requested point is
  replaced by the formation's point.

So the officers are linked through a shared formation: the leader element's
order is distributed as slots to every linked officer, and the element
destination is snapped onto that formation.

New approach (deployed): **pause** the formation instead of redirecting it.
When the leader element has an active formation order, snapshot the element
(state, time, dest, cell, route, start cell, ready, fF8/fF9) and post state 0
via `512ED0`. The hold keeps it at 0 (re-posting 0 up to 6 times, 500 ms apart,
if the team logic restores 15/16) and releases without fighting if something
else takes the element. Sliding is allowed to run for the pushed officer while
the formation is paused. On player-left/timeout the snapshot fields and state
are restored directly (no new `50D900` post, which is what re-triggered the
stack callouts). The individual move path is unchanged for elements with no
active formation order.

### Run 215503: pause holds, but the formation re-homes independently

- `team-pause: elem 2 st=16 -> 0` and the map shows `idx2 st=0` while paused;
  the stack callouts stopped.
- Posts on elem 0 were still retargeted to the formation point even with elem 2
  at 0: `post-retarget ... got=536,-147,714`, later `got=487,-147,548` with
  `idx0 dC=0 sC=2 route=520,-147,546`. The formation anchor is global state, not
  elem 2's executor.
- Decision (user): suppress `PROCESS_BIG_511710` while elements are stationary
  (state 0/4/15) or owned by a yield, keep it for moving/active elements, so the
  cover/idle spot system can place stationary officers. Implemented as an entry
  trampoline (`teamyield.formation_layout` manifest site, expect
  `55 8b ec 83 e4`): replay the prologue, call `QolFormationSkip(elem)` and
  either return (`ret 8`) or re-enter just past the patched bytes. The hook is
  inert unless TeamYield+Native are enabled.
- Next: verify in the log that the retarget disappears while yielding and that
  normal movement/stacking still works while moving.

### Run 220836: hook fires, but retargets persisted

- `formation layout suppressed while stationary/held (511710)` installed and
  the team pause held (`idx2 st=0`), yet `post-retarget: elem 0 ... got=536,-147,714`
  kept appearing and the stack callouts repeated.
- Two holes: (1) our own individual post sets the element to state 16, so the
  "moving" exception let 511710 run for exactly the element we were yielding;
  (2) pausing the leader made `teamOrder` false on later frames, so the
  individual move path kept running for the next pushes.
- Change: the team pause was removed entirely. While a formation order is
  active, YieldTryStart posts no individual move order and lets the sliding
  push move the officer. `QolFormationSkip` suppresses 511710 for held elements
  (checked via `YieldIdxHeld`) and for states 0/4/15, and now logs
  `formation layout skipped xN` / `ran xN (elem i st s)` every 1000 calls so the
  next run shows whether the hook is actually intercepting the AI ticks.

### Run 221401: the layout is not the mover

- The hook was hit only once in the whole run: `formation layout ran x1 (elem 2
  st 16)`. After that, elem 2 stayed at `st=15` (later `st=12`, Cover Exits)
  with `dest=536,-147,714 route=538,-151,741`, and Bronsky drifted back to that
  point. So the pull is an actor-level command that was already issued, not a
  per-frame layout pass; suppressing 511710 cannot cancel it.
- Decompiled `SET_CMD_STATE_4FAE70` (0x4FAE70): thiscall on the actor record,
  7 stack args, `ret 0x20`. It sets `actor+0x594 = 9`, `actor+0x590 = team`, and
  when `MODE_CHECK_4F4580` is true copies `actor+0x0C` into `actor+0x5C4` (the
  officer command target). `0x0C` is the same triple `OFC_SLOT_PTR_A` returns.
- Change: pin `actor+0x0C` to the yield point while the player is near
  (re-pinned every frame, restored on release). For an active formation order
  the hold is `pinOnly` (no move order is posted; sliding still runs); the
  individual move path pins the slot too. `QolFormationSkip` keeps the layout
  from refreshing the slot while the element is stationary.
- Expected log: `slot-pin: elem ... saved=... -> ...`, then
  `slot-restore: elem ... -> ...` when the player leaves.

### Run 222138: slot pin holds, command target does not follow

- `slot-pin: elem 2 arg=0 actor=0 saved=616,-171,755 -> 558,-161,701` and every
  map afterwards shows `slot=558,-161,701` - the pin sticks (511710
  suppression keeps it from being refreshed).
- Bronsky still walked to `536,-147,714` (`elem=543,-145,736` by the end).
  Cause: `SET_CMD_STATE_4FAE70` early-outs when `actor+0x594 == 9` and
  `actor+0x590` already matches the team, so it never re-copies the pinned slot
  into `actor+0x5C4`; the old command target keeps running.
- Change: pin `actor+0x5C4` (command target) alongside `actor+0x0C`, saved and
  restored with the slot. Log now prints `slot=` and `cmd=` saved and the new
  point.

### Run 222508: target pin alone does not redirect the path

- `slot-pin: ... slot=615,-171,759 cmd=660,-171,743 -> 571,-162,696`, and the
  slot stayed pinned in every map, but Bronsky still converged on
  `536,-147,714` (`elem=542,-145,736`). The actor already had a path built to
  the old target; rewriting `+0x5C4` does not rebuild it.
- Change: while held, also save `actor+0x594` (active command id, 9 = moving)
  and `actor+0x590` (team byte) and force `+0x594 = 0` every frame, restoring
  both on release. If the command re-issues it will copy the pinned slot into
  the target and rebuild toward the yield point; if it does not, the command is
  cancelled and the sliding push owns the officer.
- The 2 s map probe now also logs `teamyield slot: argN actor=.. pos=..
  cmdSt=.. team=.. tgt=..` for both team slots, so the next run shows whether
  the command state and target pins stick.

### Run 222922 (the 222923 renderer log): command target is not the mover

The renderer log has nothing yield-related; the matching ASI log is
`SwatLastResortASI-222922.log`.

- The slot probe showed `cmdSt=0 team=255` even before the pin, and after the
  pin `pos=558,-161,701 tgt=558,-161,701` stayed put for the rest of the run.
- Bronsky still walked to `536,-147,714` (`idx2 elem=541,-145,736`): the
  element executor follows `elem+0x28/+0x3C`, not the actor command target
  `+0x5C4`. `SET_CMD_STATE` is not the mover here.
- Change: while a pin-only hold is active, `elem+0x28..0x30` and `elem+0x38`
  are rewritten to the yield point every frame (the layout pass that would
  re-home them is suppressed), and the snapshot destination/cell is restored
  on release.

### Run 223317: destination pinned, route still drives

- `elem+0x28` held at `554,-161,704` (our write) and the slot/target stayed
  pinned, but the officer still converged on `536,-147,714`
  (`idx2 elem=543,-145,736`). `elem+0x3C` (route start) was never changed and
  stayed `538,-151,741` - exactly where he went.
- Change: the hold now also pins `elem+0x3C..0x44` (route start), `elem+0x4C`
  (start cell) and clears `elem+0x64` (ready), restoring all of them on release.
- Added an `anchor-probe` on pin creation: scans the slot actor record (0x688)
  and the leader element record (0x138) for exact copies of the saved
  destination and route triples and logs their offsets. This is the
  "waypoint" check - if the engine keeps path copies in those records we will
  see them.

### Run 223934: only the leader returns; invalid destination freezes him

- The officer that keeps returning is the team leader: `idx2` tracks Bronsky
  and carries the active order. Horton (`idx1`) has no active order and stays
  where he was moved - matching the user's observation that other AI yield.
- With `elem+0x28` and `elem+0x3C` pinned to `578,-158,697` he still walked to
  `536,-147,714` (`idx2 elem=540,-145,736`). Once the path is built, neither
  field is what the mover reads.
- After a restore wrote `0,0,0` (bug: the team path never called
  `YieldSnapshot`), elem 2's destination became `0,0,0` and Bronsky stopped
  moving for the rest of the run. So an **invalid destination stops the path**.
- Fixes: `YieldSnapshot` is now taken in the team path (restore returns the
  real order), and while pinned the destination/route are set to the sentinel,
  cells to `0xFFFF` and ready to 0 - the path stops and the sliding push moves
  the officer. On release the snapshot is restored.
- The anchor probe now skips zero triples, matches int grid and float world
  copies, and also scans the Char struct (0x1000) besides the actor (0x688)
  and element (0x138) records.

### Run 224609: it holds, then leash + time limit

- User confirms the push now sticks: with the destination invalidated, Bronsky
  stayed at `529,-145,743` for the whole hold and resumed after the restore.
- The anchor probe found the saved route/dest as ints in the element record
  itself (`elem+0x3C`, `elem+0x28`) and one unrelated float copy at
  `char+0x60C` - no inline waypoint copy of the path.
- The move is a slide (position writes) rather than a walk animation, which is
  expected while the element path is invalidated.
- Added a leash: `maxDist = 2x` the initial step-aside distance (min 60 grid
  units). Beyond it the hold restores and the formation takes the officer back.
- Added time limits: 10 s for a move/pin hold, 15 s parked, with a 4 s cooldown
  after a timeout/leash release so an officer cannot be herded indefinitely.
- Trigger ranges widened (user: had to be too close to push): path yield
  56 -> 72 world units from the player; doorway officer radius 50 -> 60
  (the 130-unit door approach range is unchanged).

## Plan: native walk to the yield point (2026-12-21)

Goal: let the engine path the officer to the yield point (so the walk animation
plays), then hold him there without the formation pulling him back.

### Confirmed by decompilation (swat-named200.rzdb)

`PROCESS_512230` (0x512230, the arrival predicate) loops the element's linked
officers and, for each, compares the formation position at
`actor+0x77C/+0x780/+0x784` against `elem+0x3C` with the threshold
`[0x6A76F0] = 200` grid units. 200 is huge, so arrival is almost always true on
the first call - that is why `50D900` posts 16 and the executor flips to 15
within a frame, ending the walk.

`PROCESS_50BD70` case 16 (0x50BEF7): `512230` true -> `512ED0(15)` and done;
false -> straight to the case end with no state change. So forcing `512230`
false is enough to keep the element in state 16 while the actor walks.

`PROCESS_BIG_511710` is what writes `actor+0x77C` (the formation position) via
`ARRAY30_APPLY` - i.e. the "waypoint" the arrival check reads.

### Proposed pipeline

1. On a push with an active formation order:
   - hold the leader element (2 red / 5 blue), snapshot its order;
   - also mark the pushed officer's own element in the hold;
   - post `50D900(officerElement, yieldCell, yieldDest, time, 1)`;
   - `QolFormationSkip` suppresses 511710 for both elements;
   - `QolArrivalSkip` (new hook on 512230) forces false for the held element
     while `dDest > 10`, so 16 does not collapse to 15.
2. Pump while walking: keep `elem+0x28/+0x38` at the yield point; on
   `dDest <= 10`, timeout or leash, fall back to the current working behavior
   (invalidate the destination, park, restore later).
3. Release: restore the leader snapshot, slot, command target/state.

### Unknowns

1. Does the actor follow the 511090-built route with animation when 511710 is
   skipped? The path executor is not identified yet; movement is clearly
   independent of the element state, but who animates it is unknown.
2. We currently force `actor+0x594 = 0` every frame. That may cancel the walk
   itself - the walk phase should probably leave the command state alone.
3. `50DD80` branch A also calls 512230; forcing false just skips the shortcut
   and takes the main path (acceptable, but verify).
4. `50D900`'s `50DD80` may early-out (branch A) when `fF8 != 0` and the time is
   old; a re-post while the element is already 16 may not rebuild the route.
5. Skipping 511710 for held elements leaves `actor+0x77C` stale - only matters
   for 512230, which we override for those elements.

### Next decompile / trace targets

- `PROCESS_4E7780` (path apply after 511090/511710) and `50DD80` branch A.
- The actor path follower / animation driver - trace `50BD70`, `512230`,
  `4FAE70` and the officer AI tick with `qol_trace` during a walk.

### Decompilation round (2026-12-21): planner/executor, not the mover

- `PLAN_FN_4D6680` (0x4D6680): "route planner between two points". Computes
  squared distance between two triples, divides by the distance, compares
  against doubles at `0x662A40/A48/A50/A58/A60` and writes a plan byte
  (`0x08`, `0x01`, `0x00`) through its output args. It reads
  `MODE_WORLD_POS`/`GRID_APPLY_ALL`/`SENTINEL_GUARD_4D2E00` but has no writes
  to the actor position fields. It is a helper, not the walk driver.
- `PROCESS_50F760` (0x50F760): per-state executor loop. Calls
  `PROCESS_4FC2E0`, `MODE_WORLD_POS`, `SENTINEL_GUARD_4D2E00(officer+0x28)`,
  `MODE_LEADER_LIVE_TEAM1`/`ELEMENT_MODE_CHECK`, and walks the linked officer
  list.
- `PROCESS_4FC2E0` (0x4FC2E0): actor command/AI update on the 0x688 officer
  record. Branches on `[officer+0x594]` (command state; value 4 has its own
  path), writes target sentinels at `+0x5D8..+0x5F0`, a mode byte at `+0x5C0`,
  calls `PROCESS_4EA4E0(officer+0x3EC, ...)` and finally a vtable dispatch
  `[edx+0x64]` with a formatted "DYNAMIC_ENTRY" string. The actual locomotion
  is behind that vtable/AI dispatch, not a single function we can cheaply
  reimplement.
- Conclusion: the walk animation lives in the actor command AI. The cheapest
  way to answer whether a native path animates is to implement step 1
  (post `50D900`, suppress 511710, force 512230 false until arrival, leave
  `+0x594` alone) and watch the officer in the next run.

### Step 1 implemented (2026-12-21)

- New hook `teamyield.arrival_gate` on `PROCESS_512230` (expect
  `83 ec 08 53 55`), trampoline `QolArrivalStub` -> `QolArrivalSkip`: returns 1
  (force false) for a held element that is walking and still > 10 grid units
  from the yield point.
- Team path now posts `50D900` on the leader element (`walk: elem 2 -> ...`)
  and sets `walking`; `511710` is suppressed for it via the held check.
- `actor+0x594` is no longer forced to 0 (it did not stop the path and may
  cancel the walk).
- Pump keeps `elem+0x28/+0x38` at the yield point while walking; on
  `dDest <= 10` or state 15 it stops walking and falls back to the working
  invalidate/park behavior; release restores the leader snapshot, slot and
  command target.
- Expected log: `arrival gate guarded while walking (512230)`,
  `walk: elem 2 -> ...`, then `walk-arrived` (or a leash/timeout restore).
  Watch whether the officer's feet animate or he still slides.

### Step 1 result: no walk - reverted (runs 231910/231953)

- The 512230 guard worked: while walking, elem 2 stayed at `st=16` and its
  timestamp froze.
- But the route was never rebuilt: `dest` became our point while `route`
  stayed `538,-151,741`, the officer stayed around `577,-158,743` instead of
  walking to the pin, and after the 10 s/player-left restore he returned to the
  anchor. The hold also ended early on `player-left` because the officer moving
  away from the player failed the proximity test.
- The walk post was reverted; pin + invalidate (the working behavior) is back.
  The 512230 hook stays installed but is inert (`QolArrivalSkip` requires
  `hd.walking`, which is never set now).
- Conclusion: `50D900` on the leader element does not rebuild the route while
  511710 is suppressed. A real walk needs the actor path follower, not the
  element-order path - that is a separate RE effort.
- Slide speed raised from 42 u/s (cap 2.5/frame) to 90 u/s (cap 5/frame):
  with the formation frozen the slide is the only thing that clears the
  officer, and the old rate felt slow.

### Renderer optimization pass (2026-12-22)

- The perf line now breaks a frame down: draws and draw-submission ms,
  texture uploads and ms, present ms (`frontend.cpp`).
- Added `DrawStateCache` (`backend_d3d11.cpp`): consecutive draws with the same
  blend/depth/raster state, samplers or texture resources no longer re-issue
  the D3D11 set calls. It is reset at `BeginScene` because the AO/present
  passes bind some states directly at the end of a frame.
- Constant-buffer updates were already de-duplicated (`g_cbValid`/`g_lastCB`).
- Next: run the perf line with the same camera spot to see whether draw
  submission or present dominates, then batch draws that share texture/state.

### Sliding removed (2026-12-21)

- `[Gameplay.TeamYield] Sliding` and `Npcs` are gone from `swat3d11.ini`, along
  with `teamYieldSlides`/`teamYieldNpcs`, the `qol_yieldslides`/`qol_yieldnpcs`
  console commands, the position-push fallbacks in the player/doorway loops and
  the NPC-vs-NPC push block (it was position-push only).
- Native is now the only yield implementation; `Enabled`, `Doorways` and
  `Native` remain.
- NPC-vs-NPC make-way would have to be reimplemented on the native path if it
  is wanted back.

Movement-control inventory (what has been ruled out for the walk-back):

| mechanism | evidence |
| --- | --- |
| element move order 50D900 / executor 50BD70 | officer returns in state 15 with no order posted (222922/223317) |
| formation layout 511710 | hook suppressed, it ran once in the whole run (222508/223317) |
| team slot actor+0x0C (OFC_SLOT_PTR_A) | pinned for the whole hold, officer still returned |
| command target actor+0x5C4 / SET_CMD_STATE 4FAE70 | pinned, cmdSt forced 0, officer still returned |
| element destination +0x28 | pinned to the yield point, officer still returned |
| Follow setup/executor 50C6C0/50CBC0 | never active (state 4 never observed) |
| Idle cover command 4BBF00 / TRY_GRID_A | v4 cover-record path never moved anyone; Idle picks cover near position |
| sliding position writes | ours; moves him but the engine pulls him back |
| physics/collision | not involved - he walks, not pushed |
| element route +0x3C and any actor path/waypoint copy | still open - now pinned and probed |
