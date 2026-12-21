# Entity vtable dispatch (started 2026-12-21)

Target swat.exe sha256 038bb1ee (REA/Ghidra 12.2). Goal: which methods run per
frame per entity type. Status: first static pass done; dispatch is runtime
computed, so the per-frame map needs a trace.

## Entity base

- Shared base init `FUN_004711E0` (id from an interned string, member from
  `DAT_006c3880`); every ctor starts with vptr `0x65D56C`, then installs its
  class vptr.
- `FUN_00471330` = GameEntity ctor: vptr `0x65F5F0`, `+8` word 0xFFFF,
  `+0xA` word 0xFFF, `+0xC` 0xFFF, AABB sentinels +/-1e8 at `+0x10..+0x3C`.
- `0x65F5F0` slot table (dwords; code up to ~0xE0, then float data):

```
0x0  476110  0x4  4713A0  0x8  4713E0  0xC  471420  0x10 471450  0x14 5CB1B0
0x18 409810  0x1C 585940  0x20 471550  0x24 4715E0  0x28 5A4770  0x2C 471670
0x30 5A4770  0x34 4714A0  0x38 5F0810  0x3C 4717D0  0x40 471810  0x44 471850
0x48 4716F0  0x4C 5A4770  0x50 409810  0x54 585940  0x58 471710  0x5C 471760
0x60 5A4770  0x64 471900  0x68 5A4770  0x6C 471910  0x70 476110  0x74 4717D0
0x78 471810  0x7C 471850  0x80 4716F0  0x84 5C9C10  0x88 409810  0x8C 585940
```

## Family ctors (Batch 51)

- `4716A0` -> vptr `0x65F628` (adds bytes `+0x10`/`+0x11`)
- `471780` -> vptr `0x65F660` (adds bytes `+0x10`/`+0x11`)
- `471930` -> vptr `0x65F698` (`+0x10`=0, `+0x14`=-1, `+0x18`=0, `+0x1C`=-1.0f,
  `+0x20`=now, `+0x24`=1, `+0x28`=0)
- `472A70` -> vptr `0x65E238` (`+0x10`=0, `+0x14`=0)
- `472BE0` -> `0x65F6D8`, `472CE0` -> `0x65F714`, `472EC0` -> `0x65F74C`
  (not read yet)

They are flat variants over `4711E0`, not a deep inheritance chain: best
vtable-vs-base alignments are shift -0x38 (48 shared slots) for `0x65F628`
(note `0x65F628 = 0x65F5F0 + 0x38`), but +3/+1/-14-with-13 for the others.
Each family vtable must be mapped on its own.

## Dispatch is runtime-computed

- The four entity-list iterators (`472830`/`472880`/`4728D0`/`472920`) have no
  direct call sites and no stored-pointer references in the binary.
- The light class methods (`0x6659FC`) likewise have zero direct callers.
- `57A2D0` (scene update) is only a mode reset plus an indirect call.

=> The per-frame per-type dispatch goes through computed pointers, so static
xrefs cannot name the methods that run. Next step: arm the vtable entries (and
the four iterators) in an ASI trace run; the entity lists and the wrapper
`+0x34` game object give the runtime object to log.

## Actor/Char field readers in the AI range (0x4D0000-0x530000)

Whole-program instruction search, grouped by containing function
(accesses / distinct functions):

| field | acc | fns | top readers |
|---|---|---|---|
| +0x278 active | 305 | 98 | 4FA170 13, 4E0BF0 11, 4E8600 11, 4DD4B0 9, 4F9720 9, 4DD190 8, 4DDF40 8, 507A20 7, 50B4D0 7 |
| +0xDF0 condition | 295 | 95 | same set - read together with active |
| +0xB1C group mode | 85 | 34 | 4F45B0 13, 4F5A60 8, 4F4E20 6, 4F6B60 5, 4F39D0 4, 4F54D0 4 |
| +0xA68 | 76 | 47 | 4DF520 6, 50E2E0 5, 4E4F00 4, 4F39D0 4 |
| +0xB30 kind | 24 | 13 | 4E4F00 3, 4FA170 3, 4FA940 3 |
| +0xB08 role | 20 | 16 | 4DC2E0 3, 4F9720 3 |
| +0x9A8 | 5 | 1 | 50EC30 |

- +0x278/+0xDF0 form one combined "active and in condition X" gate: the same
  functions read both with matching counts.
- +0xB1C is the cover-choice brain's field: Think 4F45B0 (13), Act4 4F5A60
  (8), 4F4E20 (6), 4F6B60 (5), UPDATE_OFFICER_AI_STATE 4F39D0 (4), Act2
  4F54D0 (4).
- AI reachability: 4FA170 (13 reads of each of active/condition) is called
  directly from UPDATE_OFFICER_AI_STATE 4F39D0; 4E0BF0 (11) has 9 callers
  (4DF520, 4DFFA0, 4E03F0, 4E0540, 4E06B0, 4E3450, 4EB0B0, 4EE130, 4EEF60).
  4DD4B0/4DD190 have no direct callers (indirect dispatch).
- Entity -> AI connection: world actor list -> actor object -> the
  active/condition gate (+0x278/+0xDF0) in shared predicates -> officer AI
  state machine; cover decisions additionally key on +0xB1C.

Caveat: these offsets are not unique to actors, so some matches may belong to
other classes - the search is per-offset, not per-type.

## The two shared predicates (REA, 2026-12-21)

### 4FA170 - officer/target interaction tick (called from 4F39D0)

- `this` = cover object; target actor = 4E9030(this, this+3, 1).
- Command state = 516BF0(byte [this+0x590]). State 7 has its own branch;
  otherwise the target cell (+0x50) must match ours (+0x50) or
  516B60(state).
- Gates on target +0x278 active / +0xDF0 condition, then dispatches contact
  text through vcall+0x64: HOST_CONTACT/CIVI_CONTACT, HOST_COMPLIED/
  CIVI_COMPLIED, HOST_/CIVI_ SECURED/DOWN/NEUT, MULTI_DOWN, DYNAMIC_EVENT.
- Calls 4BB8A0(target, target+0xC, time, 0, flag) to step the element action,
  plus 4FA940, 4FF070, 4FFCA0, 4EAA10, 4EDB40, 5E51B0, 4FA870, 500EE0.
- It is the actor-to-officer interaction state machine, not a pure predicate.

### 4E0BF0 - proximity/contact event scan over the three collections

- `this` = world manager (DAT_006c9888); param_1 = point triple, param_2 =
  actor record, param_3 = mode, param_4 = time.
- 4F0200 snaps the point against the actor cell; bVar9 = actor+0xD6C == 1.
- mode 1..2: loop i < byte [world+0x48C0] over the 0x688 objects at
  world+0x770: skip sentinel positions +0x77C..+0x784 (object+0xC);
  actor = +0x774 (object+4); accept active with condition 0 or 5 (or
  4DD3E0); 4E1200(point, actorRec, object, time) -> cell/id, 4EAAE0 time
  gate, 4EABE0 registers. When param_4 == [0x6A7748]: 507680(groupMode>4),
  stamp world+0x14/+0x18 per group and set the flag at world+0x10/+0x11.
- then, when the actor is not in team mode, the same over the 0x5E8 array
  (world+0x151A0, count byte +0x278F0) requiring actor+0xD6C == 1.
- mode 3: the same registration over 0x5E8 and the 0x54C array
  (world+0x48C4, count +0x1519C) without the team-mode filter.
- So this is the per-frame "which actors are near this point" scan that
  feeds the AI event system; it reads the entity collections directly.

### 4E1200 - proximity score (arg: point, actorRec, object, base score)

- Plain distance^2 from the point to object+0xC -> point[3]; `iVar4` =
  ftol(distance-ish).
- Cell validity (4E8F80) for object and actor. Without an actor, 4D2F50(point,
  object+0xC, 0) decides; with one, 4D3090(actor cell, object cell, 0). On
  failure the score halves; invalid cells halve it again.
- Score = base - ftol(distance/[0x6A7764]), then clamped to 0 when it falls
  below the cell record's byte +0x194. Returns the short score.

### 4EABE0 - per-object "best contact" record

- this+0x450 = 1 on every call. If the new score < stored +0x464 and the
  stored point +0x454..+0x45C is valid, distance^2 to it goes to +0x460; when
  that exceeds [0x6C9920]^2, +0x451 = 1 (record replaced).
- Stores point +0x454/+0x458/+0x45C, score +0x464, word +0x466, time +0x468,
  bytes +0x46C/+0x46D.

Together: 4E0BF0 scans the collections, 4E1200 scores each candidate, and
4EABE0 keeps the best contact per cover object at +0x454..+0x46D.

### 4EAB50 - contact-record aging

- `ftol(arg)` clamped to at least `[0x6A776A]`; when the clamped value exceeds
  the window only `+0x451 = 0`; otherwise it fully invalidates the record:
  `+0x450 = 0`, `+0x464 = 0`, `+0x46D = 0`, `+0x454..+0x45C = 9999999`,
  `+0x451 = 0`.

### 4F8FF0 Idle - the best-contact consumer

Weighted chooser over five actions (weights are `local_14[0..3]` + `local_4`):

- `[0]` = 0
- `[1]` = 1000 when `4EF0C0(0) != 0` and `TRY_GRID_A_4EF070()` returned a
  record (its triple is copied to `+0x608`..`+0x610`, record ptr to `+0x5BC`)
- `[2]` = 100 when the previous action (`+0x59C`) was 0 or 2
- `[3]` = `800 - ftol(distance)` when `+0x450 != 0` and `+0x59C != 1`
- `[4]` = `4F9360()` score

A weighted random pick chooses the index, then:

- 1: `4BBF00(+0x608, time, +0x5BC, 0, 1)` - "Taking_Cover"
- 2: if `+0x364` not in 1..3: `4BC870(+0x61C, time, 1)` - "Wandering"
- 3: copy the best contact `+0x454..+0x45C` to `+0x61C..+0x624`; if distance^2
  < 40000 and the score is > 0x14 and `rand()%5 == 0`: jitter the point and
  `4BB8A0(..., 1, 0)` - "Firing_Blind"; else `4BB8A0(0, +0x454, time, 0, 1)`
  - "Hunting"
- 4: `4BC9C0(+0x5BC, time)` - "Handling_Civilian"

Finally `62AB18(+0x4AF, actionName)` sets the action text and `+0x59C` stores
the chosen index. So the best-contact record is the Hunting target and the
proximity weight's source; UPDATE_OFFICER_AI_STATE (`4F39D0`) and the
508xxx/509xxx command-view functions read the same record.

### 4F9360 - Idle weight source

- Returns 0 when the previous action (`+0x59C`) is 1 or 3, or when
  `4E8FD0(1,1) == 0` (and resets `+0x59C` from 4 to 0).
- Otherwise target = `4E9030(this, this+0xC, 1)` -> `+0x5BC`; if the target
  actor is active and condition == 1 (complying), it scores the weighted
  distance to the target (`+0x18`) and returns `max(0, 400 - distance)`.

=> the `[4]` Idle weight is a "complying suspect nearby" bonus
(`400 - distance`).

### 4EAAE0 - contact time gate

- If `+0x450 != 0`: `ftol(arg)` clamped to at least `[0x6A776A]`; returns 1
  when the candidate score is below the clamp.
- Otherwise returns `vcall+0x1C != 0`.

### Suspect census (+0xB30 compared to 3)

Only three functions compare the kind byte with 3: `4D9410` (world init, 1),
`4EC950` (1) and `4FA940` (2) - and `4FA940` is called from `4FA170`, the
officer-target tick. The suspect-specific branch is concentrated in
`4FA940`, not spread across the AI.

### Behavior handlers and the contact record

The 508xxx/509xxx group is officer behavior, not UI:

- `508B50` patience score: when `+0x451 != 0` and `+0x450 != 0` it adds 0x14;
  `+0x464` (score), `+0x468` (time) and `+0x46C` (flag) feed the time-window
  check. Returns a wait/priority value (halved for `+0x590 == 6`, plus a
  state bonus for `+0x590 == 5`).
- `509170` compliance/surrender: near or complying actors get COMPLY_1/2/3
  text and timer `+0x120`; far from the actor, when `4E8FD0(3,1) == 0` and
  `+0x450 != 0`, it moves to the best contact `+0x454..+0x45C` via `4EAEC0`,
  otherwise to the slot point `4E5A60`. Texts: "Surrendering", "Waiting to
  Escape", "Complying".
- `5098F0` hiding place: with `+0x46C/+0x468/+0x464` valid and the time in
  range the target is `+0x454..+0x45C`, else the slot point; routes through
  `4F2090` into `+0x5C4..`. Texts: "Seeking Hiding Place" (`+0x590 = 2`),
  "In Hiding Place".
- `509D70` hostage/patrol/guard: reads `+0x450/+0x451` in the drop-contact
  branch. Texts: "Handling Hostage", "Shooting a Hostage" (`+0x590 = 7`),
  "Patrolling", "Guarding", "Walking", "Waiting".
- `5280A0`: false positive - every hit in the 48 KB blob (0x5280A0-0x533E33)
  is `LEA reg,[ESP+0x45x]`, a stack local, not the cover object. No split is
  needed for this question.

=> The best-contact record is the officer's last/best-known suspect position,
with validity (`+0x450`), replacement flag (`+0x451`), score (`+0x464`),
timestamp (`+0x468`) and flags (`+0x46C/+0x46D`), consumed by the surrender,
hiding and hostage/patrol handlers.

### 507680 - per-group teardown (called from 4E0BF0)

- `this` = world manager; arg = group (0 or 1, chosen by `actor+0xB1C > 4`).
- Group 0 records: `+0x328..+0x360` (releases `+0x328/+0x33C/+0x350/+0x534`,
  sets `+0x540 = 1`). Group 1: `+0x364..+0x398` (releases
  `+0x364/+0x378/+0x38C/+0x55C`, sets `+0x568 = 1`).
- String ids in `{0x1C..0x1F}` are released and reset to 1; each record's
  `+0x10` byte is set to 1 (refresh/disable).

=> `4E0BF0` stamps `world+0x14/+0x18` (time) and `world+0x10/+0x11` (flag) per
group, and `507680` clears that group's previous contact display first.
