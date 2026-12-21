# Officer AI and cover choice (0x4d7000–0x4f7000)

Static review of `swat_original.exe` using Ghidra 12.2 headless pseudocode,
incoming references, and existing Rizin symbol metadata. The first full sweep
found 276 functions in the interval. REA's Cutter bridge returned an unreadable
command result with unknown completion on the attempted open; that request was
closed, not replayed. The findings below use the local, read-only Ghidra
project. Static evidence does not establish runtime scheduling or behavior.

## Storage, timers, and paths are separate layers

### Officer and member collections

The shared manager at `DAT_006c9888` contains three indexed collections:

| Collection | Base of records | Count | Record stride | Observed use |
|---|---:|---:|---:|---|
| Primary officer entries | `+0x770` | `+0x48c0` | `0x688` | officer records and primary per-officer processing |
| Secondary/support entries | `+0x151a0` | `+0x278f0` | `0x5e8` | secondary actor processing |
| Auxiliary entries | `+0x48c4` | `+0x1519c` | `0x54c` | additional actor/member processing |

`0x4dc5e0` walks all three, tests the actor pointer at entry `+4` for
non-null/active (`actor+0x278`), and calls `0x4e8510` once per collection.
`0x4e8510` allocates a parallel `count*8` scratch array for each collection;
each entry is `{record pointer, score/time float}` and is initialized to
`{0, DAT_00662e84}`. This is selection scratch storage, not the actual officer
record array.

`0x4dda30(manager, actor)` searches the primary and secondary collections by
actor pointer, then searches the auxiliary collection. It returns the matching
entry only when the attached actor is active; otherwise it returns null. This
confirms one actor pointer can be looked up across all three collections.

### Time-budgeted passes

These routines share the manager counts and strides, but they are distinct
passes with different cursors, time budgets, and work:

- `0x4dc9b0` advances the primary-officer cursor `DAT_006c9896`, bounded by
  `DAT_006a76a0` milliseconds per pass. For eligible actors it refreshes
  candidate modes 2, 1, and 3 through `0x4e8600`, invokes `0x4e8dd0`, then
  updates two officer-related selections. Its collection is the `0x688` one.
- `0x4dce00` advances `DAT_006c9898` over the `0x5e8` collection and then
  auxiliary entries at `0x54c` stride. Its time allowance is based on the
  collection count divided by eight plus `DAT_006a769c`; it refreshes mode 3
  and conditionally modes 2/1. The second collection and eligibility branch
  differ from `0x4dc9b0`.
- `0x4dcff0` advances `DAT_006c989c` over the primary collection plus six
  special slots. It stores a deadline at `DAT_006c988c+0x18`; normal officer
  slots call `0x4f39d0`, while special/out-of-range slots call `0x0050bd70`.
- `0x4dd190` advances `DAT_006c989e` over secondary entries and then auxiliary
  entries. Its deadline is scaled from manager count by one eighth plus
  `DAT_006a769c`; the two collection branches call different command/update
  paths (`0x00507a20` versus `0x4c0d50`).

All four use `GetTickCount`, but they should not be collapsed into a single
"officer timer" helper. Their cursors and per-entry dispatch targets differ.
The immediate `0x4dc8xx` callers are timer/vtable callback sites outside
Ghidra's containing function model, so the exact timer registration intervals
are not established here.

### Waypoint and threat data

`0x4d7540` is a setup/validation routine. It calls `0x4d76b0` to build a
waypoint-node table and `0x4d7d20` to build a threat-node table, then invokes
`0x4d08d0` to load the cube-cell map. The waypoint table allocates `0x48`-byte
records and copies waypoint coordinates/flags; names and diagnostics include
`WaypointNode`, ignored/viewed waypoint warnings. The threat table processes
`ThreatNode` entities. On failed setup, `0x4d7540` frees the `0x3a0`-stride
cell-map entries and clears its owner pointer. The function is setup, not a
per-frame AI decision routine.

`0x4e5b70` compares two valid XYZ triples against configured squared-distance
bands. When the first comparison misses a close threshold, it can return true
only if both values also fit a maximum-range threshold (`DAT_006c9914`), with
an optional clearance offset from `DAT_006c9924`. This supports a conservative
distance-band helper name; it does not alone identify a particular path policy.

`0x4e5ce0` obtains an actor coordinate pair, resolves both positions through
`0x4d1040`, and returns true only when both resolve to different valid cells.
`0x4e5ed0` walks `trigger` entities, repairs their vertical coordinate when a
probe fails, checks their entity ID through `0x4c8a20`, then returns the
trigger coordinate. These are path/space support routines, kept apart from
the state-machine logic below.

## Candidate-array helper family

The helpers at `0x4e65b0–0x4e6e60` operate on a bounded array of `0x30`-byte
records. The array object stores a data pointer at `+0`, current count byte at
`+4`, capacity byte at `+5`, and an ordering-mode byte at `+6`. A record has
XYZ at `+0/+4/+8`, an integer measure at `+0xc`, a second coordinate triple
at `+0x10/+0x14/+0x18`, ordering values at `+0x20/+0x28`, and state bytes at
`+0x2c/+0x2d` (the meaning of the last byte is not fully settled).

- `0x4e65b0` allocates and initializes `count*0x30`; `0x4e6630` replaces the
  allocation at a new capacity; `0x4e66c0` frees and resets the count.
- `0x4e66e0` inserts a record in order using the ordering-mode byte and the
  values at `+0x20/+0x28`; it copies the displaced record through the shared
  record-copy helper. It refuses insertion at capacity.
- `0x4e69b0` copies entries from another candidate array, clamping the result
  to the destination capacity.
- `0x4e6a40`, `0x4e6a80`, and `0x4e6ac0` mark the first unused entry, test for
  an unused entry, and return the first unused index respectively.
- `0x4e6af0` searches for matching X/Z with Y within `±0x12`.
- `0x4e6b50` finds the first candidate inside a distance bound that passes
  `0x4e72c0`; it returns the candidate index or `-1`.
- `0x4e6d10` marks unused entries whose weighted squared distance is below the
  requested radius. `0x4e6e60` compares arrays by XYZ with the same Y tolerance.

This is a sorted candidate array, not the separate doubly linked `0x20` route
node list at `0x503d20` in [`spatial-hubs.md`](../runtime/spatial-hubs.md). The distinction
is important because both families carry coordinates and invalid sentinels.

### Near-duplicate comparisons

- `0x4e7570` and `0x4e7680` have the same loop and both call `0x4e7780`; the
  first supplies `DAT_006c98e8-4` to both `0x4e6140` calls, while the second
  supplies literal `5`. They test different direction offsets, so retain two
  names only after the direction encoding at that call site is understood.
- `0x4ec6c0`, `0x4ec780`, `0x4ec820`, and `0x4ec8b0` share the integer ladder
  (`<10000 => 10`, `<40000 => 8`, otherwise a 3–6 bucket). Their actual
  effects differ: `0x4ec6c0` charges an 8x bucket-scaled penalty and can
  trigger a name-command callback; `0x4ec780` uses 4x and updates only when
  its input is larger than the stored value; `0x4ec820` uses 2x and compares
  against stored float `+0x498` with a global epsilon; `0x4ec8b0` scales by
  the actor byte at `+0x47a` and calls vtable slot `+0x74` rather than `+0x6c`.
  These are related scoring/action helpers, not interchangeable aliases.

## Team/officer state machine

`0x4e7bc0` reads the named AI configuration values, including path depth and
iterations, speech delays, dynamic/gas/flashbang/stress/state-change delays,
cover/view/clear radii, proximity/clearance, and tactical interaction weights.
Several values are converted by the global time scale `DAT_00662e78`; spatial
limits are stored in globals around `DAT_006c9910–DAT_006c9928`. Its strings
make this a configuration loader rather than an officer decision function.

`0x4e8600` refreshes selection candidates for one of three modes. Mode 1 walks
the `0x54c` auxiliary collection, mode 2 the `0x5e8` secondary collection,
and mode 3 the `0x688` primary officers. For each mode it rebuilds the
parallel pointer/score array, checks active/state bytes (`actor+0x278`,
`actor+0xdf0`), evaluates timing and relationship/behavior gates, and records
distances/scores. In mode 2 it may also set the manager byte at `+0x12a`.
Because its selection policy mixes state and time gates, the conservative
working description is "refresh officer candidate caches".

`0x4f39d0` is called by the time-sliced primary pass (`0x4dcff0`), with another
call from `0x4f94c0`. It checks the current actor/order and coordinate state,
then processes command/relationship branches. Its observed state includes:

- manager `+0x19a` and byte `+0x66b` are reset/set as per-update state flags;
- manager offsets `+0x4af` (text label), `+0x598` (last selected order
  handler), `+0x670/+0x672/+0x674` (current/temporary map or cell indices),
  and `+0x680` (time guard) are used in the order and cover paths;
- actor `+0x278` gates activity; actor `+0xdf0` is checked against states
  0/1 and several additional values; `+0xa68` gates whether some current
  targets/orders can be displaced;
- group mode/profile uses actor `+0xb1c`, stealth/dynamic flag `+0xd6c`, and
  per-mode command entries at `DAT_006c9888 + 0x34 + mode*0x138`;
- `+0x46e` is a relationship/covering branch flag and `+0x11c` retains a
  selected actor entry; their precise public meaning remains open.

The routine writes observed display/state strings including `Covering
Shooter`, `Handling Suspect`, `Handling Civilian`, `Target Shooting`,
`Hunting Gunfire`, `Hunting Rogue`, and `Hunting`. These literals describe
branches, while calls such as `0x4bbf00`, `0x4bb8a0`, `0x4f9720`, and
`0x4fa170` carry out state/path work. The broad name `UPDATE_OFFICER_AI_STATE`
is supported; a finer product-level label would exceed the evidence.

At the end of an update, when no override/relationship state is active,
`0x4f39d0` calls `0x4f45b0` for the primary modes and `0x4f8330` for an
additional handler. When an override is active, it sets the update flag,
optionally calls `0x4f45b0`, and maintains an elapsed-time guard. This is the
main bridge from state update to order dispatch.

## Order selection and cover tests

### Order selector and action handlers

The existing registry also carries an independent cross-reference from
`SWAT3Enhancedv1/source/game.json` (the mangled names are retained in
`shared/swat_symbols.h`). Those names identify a class boundary and methods:
`0x4f45b0` is `Think@OfcCoverChoice`; `0x4f4a60/0x4f4b30/0x4f4cd0/0x4f4e20`
are `ClearCover/HoldRoom/TakeRoom/FindCover`; `0x4f51d0–0x4f5a60` are
`Act1–Act4`; `0x4f7900/0x4f7df0` are `Act5/Act6`; and `0x4f8ff0` is `Idle`.
The class/method names corroborate the local pseudocode and string evidence,
but behavior claims below come from binary analysis, not from the external
name map.

`0x4f45b0` (`OfcCoverChoice::Think`) is reached twice from `0x4f39d0`. It
first applies actor-mode and cooldown gates, then checks candidate/command
selectors `0x4f4cd0`, `0x4f4b30`, `0x4f4e20`, and `0x4f4a60`. The selected
case is stored at manager `+0x598` and dispatches to handlers `0x4f51d0`,
`0x4f54d0`, `0x4f5810`, `0x4f5a60`, or two handlers beyond this range. The
first four handlers visibly use `FALL_IN`, `SEARCH`/`SEARCH_CONT`, `DISABLE`,
and clear/stack strings. Keep the selector priority conservative; cases 5/6
and some internal eligibility branches remain only partly resolved.

- `0x4f4a60` checks stored cover cell `+0x672` and side-specific cell flags
  (`+0x114` or `+0x128`), then asks the grid selection helpers for another
  candidate. It can fall back to current cell `+0x50`.
- `0x4f4b30` handles a dynamic-mode branch, validating a stored previous cell
  `+0x674`; depending on command mode and candidate validity it swaps
  `+0x670/+0x674` or clears a cell flag.
- `0x4f4cd0` starts from previous cell `+0x674`, asks `0x4e5ed0` for a trigger
  point, stores direction/offset bytes `+0x684/+0x686`, and only accepts the
  fallback under mission/actor gates. The visible `MissionB` and `MissionF`
  strings are guards, not proof of a particular gameplay rule.
- `0x4f4e20` checks global cell data, actor mode, and candidate flags; more
  branch work is needed before assigning it a specific cover policy.
- `0x4f51d0` has an explicit `FALL_IN` path and calls `0x4e1500` to schedule
  the resulting action. `0x4f54d0` builds `SEARCH` and `SEARCH_CONT` actions;
  `0x4f5810` builds `DISABLE` and resets pending action state.
- `0x4f5a60` contains strings for `CLR_1/2`, `BANG_CLR`, interior/exterior
  clear, and breach-clear orders. It calls `0x4f6b60` for stack/door order
  variants. `0x4f6b60` contains `STK_INT/EXT`, clear, try-door, and pick-lock
  action strings; this is a command/action builder, not the cover-cell chooser.

### Geometry/cover-probe wrappers

The functions `0x4ef3c0`, `0x4ef480`, `0x4ef5d0`, `0x4ef670`,
`0x4ef7e0`, `0x4ef9d0`, `0x4efa40`, and `0x4efbd0` compose direction changes,
candidate positions, and segment tests through `0x4f0200`/`0x4efdc0`.
They are best described as geometry/visibility probes until their selectors'
caller policies are fully read:

- `0x4ef670` computes one candidate point and performs one segment test; it
  does not try the rotation fallback itself.
- `0x4ef7e0` first tests the direct point, then tries adjacent directions,
  returning a signed side marker through its output pointer.
- `0x4ef9d0` is a thin `0x4f0200` + `0x4efdc0` wrapper.
- `0x4efa40` delegates to `0x4efbd0`, then tries the original direction and
  rotated alternatives; it reports whether a fallback side succeeded.
- `0x4efbd0` constructs the first endpoint pair, tests a raised-Y alternative
  (`DAT_006a7708-DAT_006a770c`), then rotates direction and retries. Its
  return is success/failure; the chosen endpoint is written through `param_9`.
- `0x4ef3c0` and `0x4ef5d0` translate the signed side output into manager
  `+0x3c0` values 0/1/2. Their wrapper destinations differ (`0x4efa40` versus
  `0x4ef7e0`), so they are not aliases.

`0x4efdc0` remains the segment-query helper already recorded in
[`spatial-hubs.md`](../runtime/spatial-hubs.md). Its return convention is not a plain
line-of-sight boolean, so callers' output bytes and return tests must stay
separate in future naming.

## Relationship sketch

```text
0x4d7540 setup
  -> 0x4d76b0 waypoint table; 0x4d7d20 threat table; 0x4d08d0 cell map
0x4d9410 init -> 0x4dc5e0 scratch arrays -> 0x4e8510 per-collection buffers
timer callbacks
  -> 0x4dc9b0 primary candidate refresh (0x688)
  -> 0x4dce00 secondary/aux candidate refresh (0x5e8/0x54c)
  -> 0x4dcff0 primary AI tick -> 0x4f39d0 state update
  -> 0x4dd190 secondary/aux AI/command ticks
0x4f39d0 state update -> 0x4f45b0 order dispatch
  -> cover/order selectors -> Fall In / Search / Disable / clear-stack handlers
cover geometry wrappers -> 0x4f0200 -> 0x4efdc0 -> engine spatial query
```

## Runtime observation (2026-12-19, ASITrace-164914.log)

Armed `0x4F39D0,0x4F45B0,0x4F4A60,0x4F4B30,0x4F4CD0,0x4F4E20,0x4E4BE0,0x4E4C10`
for a played mission (manual mode on, both teams): `UPDATE_OFFICER_AI_STATE`
x7,839 (7,829 <- `TICK_PRIMARY_OFFICER_AI+0x165`, 10 <- `SET_VPTR_65D56C_4DA340+0x6A`),
**zero hits on Think and all selectors**. So the cover-choice order-selection path is
dormant while the player's manual orders override it; the per-frame state update runs
regardless. To capture Think/selectors, run without manual mode or with queued
multi-step orders (clear/stack/breach), where autonomous dispatch is active.

## Why Think stays dormant (static gate, 2026-12-19)

Both calls to Think in `0x4F39D0` are guarded identically (0x4F3D90 and 0x4F43C1):

```text
call MODE_SELECTABLE          ; 0x42E340
test al,al ; je skip
al = actor[0xB1C]             ; group mode
if al != 0 && al != 5: skip
call OfcCoverChoice::Think
```

`MODE_SELECTABLE` (32 B, formerly labelled OfcCoverChoice::Multiplayer) tests
`[engine+0x4DC]` session object then `[session+0x44] == 0 or 2`. So Think runs
only when that mode value is 0/2 AND actor+0xB1C is 0 or 5.

fn_dumps while issuing commands (SwatLastResortASI-170621.log) show the cover
command flowing through the tactical command wheel UI
(`WHEEL_ACTION_DISPATCH`, `CMD_REFRESH_TACTICAL_LOADOUT_ITEM`,
`RM_OPTIONS_SET_MAP/SELECT`, `WHEEL_GAME_WHEEL_DOWN`,
`PARSE_WIDGET_PROPERTY_RECORD`, `SKIN_UPDATE`) - player orders set officer
command state directly, and `AI_UPDATE_WAITING_STATE_4C2AF0` /
`PROCESS_4F94C0` (the second UPDATE caller) were active instead.

Next probe: arm `0x42E340,0x4F39D0,0x4F45B0` - if MODE_SELECTABLE fires but
Think does not, the `actor+0xB1C` gate is the blocker; if it never fires,
the session mode `[+0x44]` is. Reading `[+0x44]`'s writers statically is the
follow-up either way.

Probe result (ASITrace-172308.log, `qol_trace 0x42E34E,0x4F3DA6`):
- `0x42E34E` (cmp eax,2) x39,291, AX always 0 -> `[session+0x44]` == 0,
  MODE_SELECTABLE always TRUE in this SP mission.
- `0x4F3DA6` (test al,al after the gate) x26, AX = 3 (x11), 4 (x11),
  1 (x2), 2 (x2) -> `actor+0xB1C` was never 0 or 5.
**Gate resolved: Think is skipped only by the `actor+0xB1C` group-mode
byte.** Next: find who writes `actor+0xB1C` and what modes 0/5 mean
(officer record field; likely command/group state).

## Command window -> AI hand-off (static, 2026-12-19)

- `WHEEL_STATE_UPDATE` (0x4918D0, 240 B): UI state only - calls
  IS_VALID_30 x2, BIG_4770F0, WHEEL_SOUND_STOP. Not the hand-off.
- `UPDATE_OFFICER_COMMAND_ROW_XYZ` (0x516C20, 115 B): leaf math, no calls -
  positions the HUD command row, does not command anyone.
- The hand-off is `WHEEL_ACTION_DISPATCH` (0x4C5F90):
  calls `OFC_ACTION_4E39D0` (+0x80/+0x91/+0xE5/+0xF6),
  `OFC_ACTION_A/B/C` (+0xBA/C7/D4), and `OFC_FN_4E1500` (+0x144,
  schedule element action - also called by cover-choice Act1
  `HANDLE_FALL_IN_ORDER_4F51D0+0x261`).
- Upward chain: `WRAP_TEXT_SET_5E1330+0x932` -> `BIG_QUERY_42F560+0x156` ->
  `WHEEL_ACTION_DISPATCH`. (Family names are coarse here; the top caller
  name is from the nearest-symbol resolver.)
- `AI_SET_PENDING_ACTION` (0x4C1020) has a single caller:
  `BIG_4DF520+0x9A1` - a separate path into pending AI actions.

So the command window tells the AI what to do through
WHEEL_ACTION_DISPATCH -> OFC_ACTION builders -> OFC_FN_4E1500, while the
autonomous cover-choice path reaches the same scheduler via Act1.

Structure of WHEEL_ACTION_DISPATCH (690 B, 48 bbs): a 36-case switch -
command id indexes a selector table at `0x4C62D4`, the selector indexes a
jump table at `0x4C6244` (36 dwords), and each case calls one officer
action builder from the `0x4E13xx-0x4E30xx` family or `0x4E3940/3970/39A0/39D0`
(case labels from rizin are offset by one from the raw table index - verify
before trusting a single case number). Case for `OFC_FN_4E1500` is the one
at code 0x4C60CD; case for `OFC_FN_4E1390` at 0x4C60BD.

Trace `0x4C5F90,0x4E1500` (ASITrace-173534.log): dispatch x6, all from
`BIG_QUERY_42F560+0x15B`, with only a boolean param varying (DX/A2 = 0/1);
`OFC_FN_4E1500` never fired -> the six pressed actions were other cases.
Next: arm the whole builder family
`0x4E1390,0x4E1500,0x4E16E0,0x4E1840,0x4E19D0,0x4E1B20,0x4E1CA0,0x4E1DF0,0x4E1F40,0x4E20C0,0x4E2410,0x4E26B0,0x4E2950,0x4E2C30,0x4E2E40,0x4E3000,0x4E3940,0x4E3970,0x4E39A0,0x4E39D0`
together with `0x4C5F90` (21 targets) to map each command button to its builder in one run.

First 21-target run (ASITrace-190727.log, sample, not all buttons pressed):
- case 11 -> `OFC_FN_4E19D0` x1
- case 19 -> `OFC_FN_4E2C30` x2
- case 21 -> `OFC_FN_4E3000` x1
- `OFC_FN_4E2950` x1 <- `BIG_4DB360+0x9AC` (NOT the wheel): the same builder
  family is shared between player commands and AI-internal paths.
Case->builder pairs accumulate across runs; unpressed cases stay unknown.
Still to identify: what each builder actually orders (read each builder's
action string/Element push), and which command id maps to which wheel label
(selector table 0x4C62D4 + button id source).

Builder interiors (static, 2026-12-19) - no identity found:
- All five read as one template: SEH prologue (the pushed data.006488xx/48Axx
  values are EH scope tables, NOT action descriptors), officer index
  (movsx arg byte -> entry at this + index*0x278 + 0x20), float param added
  to [this+0x278F4], RESET_5124F0, optional WHEEL_HANDLE_RESOLVE_SERVER +
  CONTAINS_LOOP, SENTINEL_CHECK_4E6F80/6EF0, GRID_ITER_APPLY_4C9500
  (selected-officer grid), WHEEL_ITERATOR_INIT, cmd setters
  (CMD_SET_50D950 / SET_50D520 / CMD_SET_50D900 - arguments are dynamic, no
  constant command ids), PROCESS_506E00 / PROCESS_5070E0, submit via
  BIG_4E3A10.
- No strings, no constants distinguish the cases statically -> semantics
  must come from the button mapping (which wheel button dispatches to
  which builder), i.e. pressing buttons with the 21-target list armed.

Button->builder map from user-ordered presses (ASITrace-191448.log):
- check door -> 4E2C30 (case 19)
- pick lock -> 4E2C30 (case 19; same builder as check door)
- red mirror -> 4E2E40 (case 20)
- blue clear (no CS gas) -> 4E3000 (case 21)
- stack up -> 4E2950 (case 18)
- search (right) -> 4E26B0 (case 17)
- fall in -> 4E1500 (case 10)
- cover -> 4E1390 (case 9)
Three dispatch-only events between fall-in and cover (+120.0/+125.6/+127.6 s)
took the default cases (0/35, no builder) - consistent with the middle-mouse
compliance shout being a sound-only command (2 of 3 per the user); the
third is a repeat/other non-action click, undifferentiated so far.
Caveat: mapping assumes presses occurred in the stated order and each
action produced one dispatch.

## HUD command labels and ids (static, 2026-12-19)

The game's command-label table is at `0x695020`, 12-byte records
`{default string ptr (0x6C0D28), u32 id, label string ptr}`. Decoded ids
(0x2F..0x55): NoCmd 2F, ClearCmd 30, BreachCmd 31, BangCCmd 32,
BreachBangCmd 33, BreachGasCmd 34, GasCmd 35, FallInCmd 36, CoverCmd 37,
DeployCmd 38, DeployChemCmd 39, DeployGasCmd 3A, DeployBangCmd 3B,
DeployC2Cmd 3C, DeploySlugCmd 3D, RestrainCmd 3E, DisableCmd 3F,
TryDoorCmd 40, MirrorCmd 41, PickLockCmd 42, StackCmd 43, AbortOrder 44,
CompleteOrder 45, EnterYes 46, ...CmdNo variants 47-4E, DeployNo* 50-54,
EnterNo 55. Labels are also at 0x695xxx as plain strings (TryDoor, PickLock,
Mirror, Stack, FallIn, Cover, SearchLeft/Right, Clear, Breach*).

Jump-table cases (raw table at 0x4C6244, case N = entry N; rizin's case
labels are offset by one) call: case 7 -> 4E26B0 (search),
case 8 -> 4E1390 (cover), case 9 -> 4E1500 (fall in),
case 17 -> 4E2950 (stack), case 18 -> 4E2C30 (door/lock),
case 19 -> 4E2E40 (mirror), case 20 -> 4E3000 (clear).

**Resolved (ASITrace-193349.log):** the switch key is the wheel
**selection id**, read as `SI` at 0x4C5FFA; selector = byte[0x4C62D4 + sel]
and the jump table uses that directly. The command-table ids (0x2F..0x55)
are a separate order-id space (HUD labels), not the switch index.
Confirmed sel -> case -> builder: 0x1C -> 18 -> 4E2C30 (check door),
0x1D -> 18 -> 4E2C30 (pick lock), 0x1E -> 19 -> 4E2E40 (mirror),
0x1F -> 20 -> 4E3000 (clear), 0x1B -> 17 -> 4E2950 (stack up),
0x0E -> 6 -> 4E2410 (search), 0x06 -> 2 -> PROCESS_4E3450 (shout),
0x12 -> 9 -> 4E1500 (fall in), 0x11 -> 8 -> 4E1390 (cover).

Dynamic-mode run (ASITrace-194316.log; breach, move&clean, deploy flashbang,
stack in): sel 0x07 -> case 3 (4E20xx), 0x0B -> case 4 (4E20xx),
0x1B -> case 17 -> 4E2950 (deploy flashbang!), 0x16 -> case 12 (4E1Dxx).
Selection ids are positions in the *current* wheel list: 0x1B was "stack up"
in element mode and "deploy flashbang" in dynamic mode, both landing on case
17 -> 4E2950. Builders are shared templates; the specific order comes from
the arguments, and per-context wheel lists shift positions. So case->builder
is fully static, but exact button labels per context still need presses or
a trace of the wheel list build.

## M4 remainder

- What each builder orders: read the CMD_SET_* targets and BIG_4E3A10.
  *(Prep done: BIG_4E3A10 is the submit routine; it funnels into
  SET_OFFICER_COMMAND_STATE_512ED0 (0x512ED0) repeatedly, alongside
  WHEEL_HANDLE_FROM_ENTITY / WHEEL_NET_FIELD_DIRTY / U16PAIR_SET /
  SWITCH_GET_* getters. CMD_SET_50D950 / SET_50D520 / CMD_SET_50D900 are
  wheel-local setters with no calls. Full chain: wheel button -> case ->
  builder template -> BIG_4E3A10 -> SET_OFFICER_COMMAND_STATE_512ED0 ->
  officer command state -> AI. Next interior read: 0x512ED0 field writes.)

Command-state enum (from REPORT_OFFICER_COMMAND_STATE_TEXT_5161E0, 28-case
switch on officer+0x14, jump table 0x516398):
0 None, 1 Move To Clear, 2 Clear, 3 Clearing, 4 Follow, 5 Move,
6 Move To Open, 7 Move To Cover, 8 Open, 10 Open To Clear,
11 Opening To Clear, 12 Cover Exits, 13 Looking, 14 Banging,
15 In Position, 16 Move to Position, 17 Pieing, 18 Moving to Pie,
20 Unknown(%d), 27 Securing Weapons (cases 9/19/21-26 share code).
SET_OFFICER_ACTION_STATE_512ED0 stores the action state at officer+0x14
and the command id at +0x24 (they are NOT mirrors - the command is the
standing order, the action state evolves during execution; user observed
HUD text gray when idle, white when moving), reads mode byte +0x1D,
consults MODE_CMP_4FD510 via [engine+0xD04], clears +0x4AB/+0x478, then
refreshes HUD text via REPORT_OFFICER_ACTION_TEXT_5161E0. Consumer search in
UPDATE_OFFICER_AI_STATE by offset was inconclusive (offsets too common);
the state is consumed via the action/mode branches, field identity not
pinned.

Downstream check (2026-12-19): UPDATE_OFFICER_AI_STATE contains NO read of
[+0x14] on any of its actor/officer bases (arg_4h, arg_8h, arg_ch, ebp,
esi, edi, ebx) - so the action state is not consumed by the AI state
machine directly. It is read by the HUD text path (5161E0) and by the
Element/action execution code. Consumer identity beyond the HUD remains
open; useful next anchors are callers of 5161E0 and the Element update/cmd
functions (4BB8A0/4BBF00).

Action-state consumer identity (2026-12-19): SET_OFFICER_ACTION_STATE has
48 call sites - wheel builders (BIG_4E3A10 x8), action executors
(PROCESS_50BD70 x6, SET_50C440, PROCESS_50C6C0, PROCESS_50CFE0,
CMD_SET_50D300, SET_50D520, ...) and PROCESS_4E4850. REPORT_OFFICER_ACTION_TEXT
has exactly ONE caller: the setter. So +0x14 is written ~48 places and read
by the HUD only - a status mirror of the executing action, not an input
the behaviour logic reads back. Behaviour is driven by the executors and
the command id (+0x24); +0x14 is display state.

Method note for the remaining field questions (+0x11C/+0x19A/+0x2D):
plain offset scanning is exhausted (false-positive dominated). Options:
(a) static provenance filtering (only accesses whose base came from
[0x6C9888] in the same block) + per-function data-flow reading - correct
but expensive; (b) tracing the access instruction and reading the logged
registers (X/CL/DL) - cheap for values, not for meaning; (c) decompiler
output. Recommend (b) for values, then (a) only where meaning matters.
Provenance attempt (same day) on the four raw sites (50BC16 +0x11C; 4BF252,
4DB6EF, 510A11 +0x19A): AI_CMD_4BF210's own disassembly contains no +0x19A
access, so at least that site is a mid-instruction false positive; the
others need full-function disassembly to confirm. Field identity not
established statically.

Runtime probe values (ASITrace-202643.log, check door/pick lock/clear):
- SET_OFFICER_ACTION_STATE x45: state id in stack arg A0 = {0,6,8,9,C,F,10}
  (all valid enum entries - the 28-value enum is the real state space),
  A1 = float param (0.01..12.63, time/position, not the state),
  ECX = officer object.
- REPORT_OFFICER_ACTION_TEXT x15: SI = 0x1DC7615C (the officer whose text is
  refreshed; reads its state at +0x14).
- Insert state bytes x3,148: +0x2C always 0 at insert (becomes 1 when
  FIRST_USED claims), +0x2D = CL in {0:2745, 1:321, 0xFF:82} - a tri-state
  caller-supplied code (0xFF likely invalid/blocked, unverified).
  PATH_MOVE_4CC6D0 caller read: sets its template +0x2C=0 and +0x2D=0
  right before insert (0x4CCB79/0x4CCB81), so path candidates are always
  state 0. The 1 / 0xFF values come from other producers via their local
  record templates; raw byte scans for direct [rec+0x2D] setters only found
  stack-write false positives (0x47E5FD etc.). Meaning still open - the
  next cheap probe is tracing the insert callers that yield CL=1/FF.

Ghidra decompile (REA, swat_original.exe SHA 038bb1ee..., 2026-12-19):
- Record layout confirmed: +0x00/04/08 XYZ, +0x10/14/18 second triple,
  +0x20 **double** (score/distance), +0x28 int (tiebreak), +0x2C/+0x2D bytes.
  Insert is a sorted insert comparing (+0x20 double, +0x28 int) with the
  order-mode byte at array+6.
- OFFICER_FN_4DDB50 iterates the 3 collections (0x688 @ +0x770, 0x5E8 @
  +0x151A0, 0x54C @ +0x48C4) and inserts candidate records; both its inserts
  pass state bytes 0/0. PATH_MOVE also passes 0/0. So producers setting
  +0x2D to 1 / 0xFF are still unidentified.
- Bonus: +0xB1C group-mode gate reconfirmed in OFFICER_FN: cover candidate
  only if actor[0xB1C] is 0 or 5, and `side = 4 < actor[0xB1C]` is passed as
  the side selector into the cover-probe/get-or-create path (E5A20/E5B20).
- PATH_MOVE uses the side-marker probe (4EF9D0) and adds +1000 to the
  ordering score when the requested side conditions differ (param_6/param_7),
  i.e. the side marker is a soft preference, not a hard filter.

Field identity follow-up (REA/Ghidra, 2026-12-19, ev_c4be8bb0...):
- UPDATE_OFFICER_AI_STATE's pseudocode contains NO +0x46E/+0x11C/+0x19A
  accesses: the earlier "manager field" attributions there were stack
  arguments ([arg_46eh] is a stack param). +0x46E is real only on the
  cover-choice object read by AI_UPDATE_COVER_STATE_4C2EC0 (cover candidate
  flag, +0x470 record pointer).
- +0x11C: one real read in PROCESS_BIG_50B4D0 -
  FUN_004be170(this[0x11C], this[0x11C]+0xC, arg) - a pointer to an object
  with a field at +0xC; not a manager global field.
- +0x19A: no real access found anywhere; the three raw hits (4BF210,
  4DB360, 5109E0) are all mid-instruction false positives.
- +0x2D: all insert callers read so far pass 0/0 (PATH_MOVE, PATH_4CD430,
  4CD880, 4CE360, 4CE760, OFFICER_4DDB50, 4CDDB0, 4DDF40, 4DE340, 4EC950).
  21 callers total; the runtime 1/0xFF values have no identified source.
  FIND_VISIBLE_CANDIDATE (4E6B50) does not read +0x2D.
  Additional facts: the insert shifts displaced records, so +0x2D values are
  re-written from entries mutated after insertion; a record-fill helper
  COPY_6DWORDS_BYTE_4CEDC0 (sole caller PATH_FN_4CE760+0x60A) also writes
  +0x2D from caller args; COPY_5149E0+0x43 and a false-positive site in
  FIND_FREE complete the writer list in the AI range. No reader of +0x2D is
  identified in the array family - it is a carried tag byte, meaning open.
- 0x4C2EEA (+0x46E read) did not execute this run.
- Officer manager/actor fields +0x46E/+0x11C/+0x19A meaning.
- Timer registration 0x4DC8xx intervals.
- Cases 5/6 (4F7900/4F7DF0) + Idle 4F8FF0 read.
- Side marker meaning in 4EF7E0/4EFBD0.
- 0x30-byte candidate array ownership + state bytes.

## Cases 5/6 and Idle (static, 2026-12-19)

- `OFC_COVER_CHOICE_ACT5` (0x4F7900) and `ACT6` (0x4F7DF0) share one template:
  three identical wheel blocks (ITERATOR_INIT x2, NET_FIELD_DIRTY,
  U16PAIR_SET, HANDLE_FROM_ENTITY, SENTINEL_CHECK_4E6EF0, SET_FIELD_489A50 x2,
  PROCESS_4E32E0), then MODE_SELECTABLE, a command string built from
  "ELEMENT" + "RESTRAIN" (ACT5) or "ELEMENT" + "RESTRAIN" + "DYNAMIC" (ACT6)
  via OFC_COVER_CHOICE_RANDOM, TIMER_SET, and OFC_FN_4E16E0 dispatch.
  => cases 5/6 = restrain orders (static / dynamic variant), not unknown.
- `OFC_COVER_CHOICE_IDLE` (0x4F8FF0) is the behavior state machine: strings
  Taking_Cover / Wandering / Firing_Blind / Hunting / Handling_Civilian, with
  PROCESS_4F9360, NORMALIZE_IDX_TRIPLE_4CCBC0, GET_CHAR_4EF0C0,
  TRY_GRID_A_4EF070, rand x5, ELEMENT_CMD_4BBF00, ELEMENT_QUERY_4BC870,
  ELEMENT_UPDATE_4BB8A0 x2, ELEMENT_CMD_4BC9C0, and SPRINTF status text.

## Manager field pass (2026-12-19)

Byte-scan for `[reg+0x46E]` / `[reg+0x11C]` / `[reg+0x19A]` filtered by
manager-global (0x6C9888) references in the same function. Caveat: many
hits are stack-frame accesses (`[ebp+0x46E]` etc.), so only per-function
reads count as evidence.

- **+0x46E RESOLVED (with +0x470):** `AI_UPDATE_COVER_STATE_4C2EC0` reads
  `byte [manager+0x46E]`; when set it dereferences `[manager+0x470]` and
  uses record fields `+0xC`/`+0x10`. `UPDATE_OFFICER_AI_STATE` clears both
  (`[0x46E]=0`, `[0x470]=0` at 0x4F4547/0x4F454E) and reads the flag at
  0x4F4010. So +0x46E = "cover candidate present" flag, +0x470 = pointer
  to the chosen cover record (score/position fields at +0xC/+0x10).
- **+0x11C:** 1 manager-context site (`PROCESS_BIG_50B4D0+0x744`); the
  other sites are stack frames. Unresolved.
- **+0x19A:** 3 manager-context raw hits (AI_CMD_4BF210, BIG_4DB360,
  PROCESS_5109E0) but none verified as the manager field yet.
  Unresolved.
Next method for +0x11C/+0x19A: data-flow targeting (only accesses whose
base register was loaded from [0x6C9888] in the same block), or runtime
field observation.

## Timer registration (resolved, 2026-12-19)

There are no timer intervals: `AI_FRAME_DRIVER_4DC860` (0x4DC860, callback,
no direct callers) runs per frame. It copies the time scale [0x6B044C] to
manager+0x278F4, returns unless the enable flag manager+0x27918 is set
(toggled by 0x4DC840/0x4DC850) and the frame delta passes [0x65D430], calls
MODE_WORLD_REFRESH, then alternates passes on 2-frame cycles: [0x6C9894]
gates the candidate-refresh passes (4DC9B0/4DCE00), [0x6C989A] gates
primary tick (4DCFF0) vs secondary/aux tick (4DD190); both bytes toggle
every call. Work per pass is bounded by millisecond budgets
(DAT_006A76A0 / DAT_006A769C), not by intervals.

## Action-state progression + executors (builder interiors, 2026-12-20)

`PROCESS_50BD70` is a switch on the current action state `[this+0x14]` that
ADVANCES it by calling SET_OFFICER_ACTION_STATE with the NEXT state:
- 1 (Move To Clear) -> 0xA (Open To Clear)
- 0x10 (Move to Position) -> 0xF (In Position)
- 6 (Move To Open) -> 8 (Open)
- anything else -> 0 (None)
- case 28: if state != 0x19 -> 0x10 (Move to Position), then PROCESS_50DD80
  may set 0xF (In Position).

Executor posts (constant pushed = new state):
- `SET_50D520` (from builder case 21, "clear") -> 1 (Move To Clear).
- `CMD_SET_50D300` -> 0xC (Cover Exits).
Implication for TeamYield: an officer told to move gets state 1/0x10 and the
engine drives pathing; a yield integrated with the AI should post a Move
order (position target) rather than nudging coordinates.

## World-target path (static, 2026-12-20)

- `FIND_OFC_LOOP_4E4B70` (0x4E4B70): loops the primary officer collection
  ([manager+0x48C0] count), skips inactive ([actor+0x278] == 0), reads
  group mode [actor+0xB1C].
- `OFC_COVER_CHOICE_WORLD_HAS_TARGET` (0x4E4BE0): calls PROCESS_515E10
  (validity check).
- `OFC_COVER_CHOICE_WORLD_TARGET` (0x4E4C10): calls FIND_NEAREST_515EB0 -
  the nearest-target search in the 0x515xxx command/target cluster (same
  cluster as REPORT_OFFICER_ACTION_TEXT 0x5161E0 and the command row
  0x516C20).

So an order's world target = whichever candidate FIND_NEAREST_515EB0 picks
for the selected officers; the position attaches via that search result, not
via a direct coordinate parameter.

## Remaining questions

1. Resolve the manager and actor object types around `0x4f39d0`, especially
   `+0x46e`, `+0x11c`, and `+0x19a`, with constructor and outside-caller data.
2. Read the timer callback registration at `0x4dc8xx` to identify actual
   scheduling intervals; `GetTickCount` guards alone do not prove intervals.
3. Read `0x4f7900` and `0x4f7df0` to understand cases 5/6 in `0x4f45b0`.
4. Compare all callsites of `0x4ef7e0`/`0x4efbd0` to determine what the side
   marker means in each caller; do not promote it to a cover direction enum yet.
   *(Resolved 2026-12-19: the marker is a signed fallback indicator. 4EF3C0
   accepts only [-2..2]: negative -> manager+0x3C0 = 1, positive -> 2,
   zero -> 0 (none). 4EF7E0 writes 0xFF (-1) on the first failed probe and 1
   on success; the ±2 magnitudes come from the rotated / raised-Y retries
   (DIR_MOD8 rotation + CLAMP_WRAP_4E6280). So +0x3C0 is a cover-side
   selector: 0 none, 1 one side, 2 the other - not yet a named direction.)*
5. Inspect constructor/cleanup owners of the `0x30` candidate array and its
   two state bytes before naming their semantics more narrowly.
   *(Partly resolved 2026-12-19: the array is a generic sorted container
   class, not officer-owned - alloc/free callers span HUD draw, renderer
   (48F510/48FBE0), Element update/cmd (4BB8A0/4BBF00), path functions
   (4CCC90-4CE760) and officer code (4DDB50), each embedding its own
   instance. Header {data ptr +0, count byte +4, cap byte +5, order byte
   +6}. Insert (4E66E0) writes order values +0x20/+0x24/+0x28 and state
   bytes: +0x2C = dl, +0x2D = cl from its arguments. FIRST_USED/NEXT_FREE/
   FIRST_FREE scan [rec+0x2C] == 0; FIRST_USED claims by setting it to 1.
   So +0x2C = in-use flag. +0x2D is a second per-entry byte, initialized at
   insert, not touched by these scanners - meaning still open.)*

## UPDATE_OFFICER_AI_STATE 4F39D0 recheck (2026-12-21, REA)

- `procedure_info`: one range `0x4F39D0-0x4F4572`, 2,979 bytes, 158 basic
  blocks, 941 asm lines, 18.8k pseudocode units, 2 callers, 39 callees,
  18 referenced strings.
- Interior markers: 5 RET total (`0x4F3B06`, `0x4F3B75`, `0x4F3CD2`,
  `0x4F3D2B` and the final `0x4F4570`) and no `MOV EBP,ESP` prologue - most
  consistent with one real (very branchy) function rather than a merged blob.
  A merge of frameless functions is not strictly excluded.
- Opening: clears `+0x58A`/`+0x66B`; `4EBC60` mode check; when state `+0x364`
  is 4..6 it requires a valid point, `4BB500`/`4BB540`, actor `+0xA68 == 0`,
  then calls `501EA0` (state dispatch) and, when `4EF0C0(1) != 0`, targets
  `4E9030(this, this+3, 3)` or `TRY_GRID_A`, plans via `4D6680`, compares
  direction `4D6EF0` and hands off to `4BE170`.

### 4F39D0 case map (full body read, 18,809 units)

Every branch ends by setting the action label at `+0x4AF` and the handled flag
`+0x19A`, then falls into the shared tail.

1. Entry: clear `+0x58A`/`+0x66B`; `4EBC60` mode check; state `+0x364` in 4..6
   -> `501EA0` state dispatch, target/`PLAN_FN`/`DIR_COMPARE`, `4BE170`
   handoff.
2. Actor gate: invalid actor or condition not 0/1 -> `4EAE60(time)`; early out
   when time < `+0x128` and `actor+0xA68 == 0`.
3. No actor or `+0xA68` set: `TRY_GRID_A` / `4E9030` target distance scoring.
4. `42E340 == 0` -> Idle `4F8FF0`.
5. Covering: `+0x46E` cover record -> `4BBF00(record+0xC, time, record,
   +0x12A, 1)` "Covering_Shooter".
6. `+0x594` (`+0x165`) in {0xB, 0x12, 0x11, 0xE} -> clear handled.
7. Else: `4EF0C0(1)` -> `4F9720` -> "Handling_Suspect" / "Handling_Civilian"
   / "Hunting_Gunfire" / "Hunting" / "Target_Shooting"; hunting moves via
   `4BB8A0(0, in_ECX+0x115, ...)`, i.e. the best-contact triple `+0x454`.
8. Other-actor branch: `4BB8A0` against `[0x27910]`, SHOT_OFFICER message,
   clear `+0x594`, `4FE120`/`4F4580`, `516870(state)`, per-group stamp
   `507680`.
9. Tail (every path): `4BB570(time, 0)`; if unhandled and `42E340`: Think
   `4F45B0` when group mode 0/5, then `4F8330`; if handled: `+0x66B = 1`,
   `405940(state, time, +0x158)`, Think when group 0/5.
10. Cell/timer: cell record `+0x1A8`/`+0x1BC` -> `+0x168 = 1`,
    `+0x169 = time+5`; crossing the timer -> `6229C0` (sound cue).
11. Cover record lifetime: `+0x46C + +0x474 < time` -> clear `+0x46E`/`+0x470`.
12. `4EAB50(time)` contact-record aging, `585560(0)`, return.
