# Element and AI command state: `0x4bb000`–`0x4c3000`

## Reading scope

This pass follows the common element command object through its target setters,
resetters, action helpers, and large state handlers. I decompiled the 60
registered functions in the two adjacent sweep ranges with Ghidra 12.2 and
recorded incoming calls/data refs. The shared target and sentinel fields are
cross-checked in callers. The REA Cutter bridge had no live session and its
Ghidra provider was unavailable; local Ghidra/Rizin were used after that
failure, without retrying the bridge.

## Field map

Offsets below are byte offsets from the command/state object passed as
`this`. They describe the common element/AI state layout seen by
`0x4bb8a0`, `0x4bbf00`, `0x4be170`, `0x4be550`, and the `0x4cxxxx` update
functions. Some object bases differ between helpers; confirm the receiver
before transferring a field interpretation to another class.

| Offset | Observed use | Confidence |
|---|---|---|
| `+0x0c..+0x14` | Current/origin XYZ triple; used as the start point in distance and path calls. | High |
| `+0x18` | Cached squared distance, recalculated by several helpers. | High |
| `+0x46c` | Pending/timed-action active byte. `0x4c1830` and selector `0x4c1bc0` test it. | High |
| `+0x464`, `+0x468` | Pending-action age/threshold bookkeeping: short gate at `+0x464`, float duration at `+0x468`. | High |
| `+0x46e` | Pending action currently installed byte. `0x4c1020` sets it; `0x4c0d50` clears it on expiry/invalid target. | High |
| `+0x470` | Pending action target/object pointer. | High |
| `+0x474` | Pending action start time/duration value used with global tick base. | High |
| `+0x518..+0x520` | Three-int destination/selection triple. `0x4c2260` checks sentinels here; other routines copy or invalidate it. Exact semantic distinction from target nodes varies by path. | Medium |
| `+0x51c` | Also used as a cached command/target ID by `0x4bb410`; overlaps the triple interpretation above in other receivers. Treat the field by object subtype/context, not as a universal coordinate. | Medium |
| `+0x528..+0x530` | Secondary XYZ triple selected from an active target, stored command location, or current actor; passed to path/approach helpers. | High |
| `+0x54e` | Small state/validity byte cleared when target/action state resets. | Medium |
| `+0x558` | Command/action code in the equipment-command view (`0x4bccd0`, `0x4bf210`); it is also the element state index in the `0x4bb8a0`/`0x4bbf00` view (`param[0x156]`). These uses belong to overlapping receiver layouts and must not be merged into one enum. | High |
| `+0x55c` | Target object pointer paired with command/action fields. `0x4c0200` chooses target-aware vs coordinate-only movement based on nullness. | High |
| `+0x560..+0x568` | Target XYZ triple paired with `+0x55c`. `0x4bf210` and `0x4c0200` validate/use it. | High |
| `+0x56c` | Cached weighted squared distance to `+0x560..+0x568`; `0x4bf210` compares it with a radius threshold. | High |
| `+0x570..+0x578` | Copied target/tracked XYZ in the large movement decision (`0x4bb8a0`). | Medium |
| `+0x586` | Caller-supplied mode/flag stored by command setters. Exact enum not resolved. | Medium |
| `+0x58a` | Action/task active marker; set by equipment/action paths and cleared by reset paths. | Medium |
| `+0x58b` | Per-update handled/blocked indicator set by movement/action handlers. Not the same field as `+0x58a`. | High |
| `+0x589` | Local transition marker toggled by target action helper `0x4be170`. | Medium |
### Decision-field map

| Offset | Observed use | Confidence |
|---|---|---|
| `+0x514` | Current decision state index `0..7`; `0x4c1150` weights and dispatches it. Also set to 1 by flee handling. | High |
| `+0x518..+0x520` | Three-int location/selection triple in `0x4c2260`; may be a distinct command form from the `+0x560` target triple. | Medium |
| `+0x528..+0x530` | Secondary XYZ destination chosen from current actor/target/remembered location. | High |
| `+0x538`, `+0x53c` | Per-state random/cooldown adjustments in selectors. | Medium |
The Ghidra `int *` view makes `param[0x145]` byte offset `+0x514`;
`param[0x14e]` is `+0x538`, `param[0x14f]` is `+0x53c`, and `param[0x150]` is
`+0x540`. The related `0x4bb8a0` object uses a different but overlapping
command representation; do not conflate its indexed offsets with the
`0x4c1150` activity-state map.

## Sentinel and reset behavior

- Coordinate triples are usually invalid when any component equals `9999999`
  or `DAT_006c96c4`/`DAT_006c96ec`. The exact global differs by helper and
  should remain symbolic until its data definition is identified.
- `0x4c10c0` accepts an XYZ triple, leaves its output distance untouched if
  any component is sentinel, and otherwise writes squared 3D distance in the
  fourth integer slot. `0x4c1020` uses it while installing pending-action
  fields.
- `0x4bb220` clears element indices/state and calls physics/task reset
  helpers `0x471250` and `0x472670`. It is called from `0x4bc9c0` before the
  handcuff action is installed.
- `0x4c0a50` is a generic reset wrapper: when an actor exists it invokes
  `0x471250`, then delegates task reset to `0x472670` with its arguments.
- `0x4bdb20`, `0x4bdc10`, `0x4bdce0`, and `0x4bddb0` clear selected command
  and equipment state before writing action codes and target data. Their
  action identifiers are grounded by their corresponding item strings:
  `semtex`, `chemlite`, `optiwand`, `toolkit`; keep the codes contextual.
- `0x4c0d50` clears pending-action active/target fields when its time window
  expires or the target becomes invalid. `0x4bbf00` and `0x4be170` reset the
  movement state when a target fails alive/mode checks.

## Caller-to-callee groups

### Element target/state group

- `0x4bb410` validates target indices, checks command mode/state, then calls
  `0x4bb570` or `0x4ec350`. Its incoming call is from `0x4dd4b0`.
- `0x4bb570` is called by `0x4bb410`, `0x4f39d0`, and `0x507a20`. It can
  dispatch equipment state through `0x4ba210`; it advances the state-6
  action using weighted distance and clears action state after completion.
- `0x4bb8a0` is called by `0x4f39d0`, `0x4f8ff0`, `0x4f9720`, `0x4fa170`,
  `0x4ffca0`, and multiple `0x50xxxx` command handlers. It records target
  object/XYZ, updates path/movement state, and reaches `0x4be170` (object
  target) or `0x4be550` (coordinate target), plus `0x4bea30`.
- `0x4bbf00` shares callers with `0x4bb8a0` and makes a separate multi-state
  decision, using `0x4c0200`, `0x4be170`, or `0x4be550` as appropriate.
- `0x4be170` validates/records a live target object, whereas `0x4be550`
  records a coordinate target. Both use virtual movement slots and can reset
  or activate task state; `0x4bea30` is a shared movement/path update called
  from both and from `0x4bb570`/`0x4bb8a0`.
- `0x4bc9c0` is the concrete handcuff action path: on range/target checks it
  resets the element state, stores action code `0xe`, creates the action
  object, then invokes the `handcuffs` equipment helper. Otherwise it chooses
  a nearby movement target.

### Actor decision and interrupt group

- `0x4df520` calls `0x4c1020` to set pending-action object/target/time fields.
  `0x4c0d50` is called from `0x4dd190` and processes mode-specific command
  updates and expiry. `0x4c1150` is called from `0x4c0d50` for the actor mode
  that runs the decision selector.
- `0x4c1150` computes eight weights, chooses an index with `_rand() % total`,
  and dispatches handlers `0x4c1d90`, `0x4c2260`, `0x4c2530`, `0x4c2af0`,
  `0x4c2d80`, `0x4c2ec0`, `0x4c3320`, and `0x4c35e0` for states `0..7`.
  The weight helpers `0x4c1880`, `0x4c1990`, `0x4c1af0`, `0x4c1bc0`, and
  `0x4c1c80` return integer contributions. Their thresholds depend on actor
  mode, timers, pending-action state, health/morale-like short fields, and
  existing state, so they remain generically named.
- State `1` handler `0x4c2260` updates a flee destination and writes the
  `Fleeing` status. State `3` handler `0x4c2af0` writes `Waiting`, may issue
  `DO_NOTHING`, and sets state index 3. State `5` handler `0x4c2ec0` checks or
  searches cover and writes `In_Cover`. State `2` (`0x4c2530`) contains
  destination/path work but needs more caller-led reading before a semantic
  name. States `0`, `4`, `6`, and `7` remain open.
- `0x4c0200` performs movement/path selection toward the stored `+0x560`
  target. It chooses target-aware `0x4efa40` when `+0x55c` is non-null and
  coordinate-only `0x4ef7e0` otherwise, then passes successful movement to
  `0x4eaec0`.

## Names applied in 3C-7

Named only roles with direct transition/status evidence:

- `0x4c0d50` → `SWAT_FN_AI_UPDATE_COMMAND_MODE_4C0D50`
- `0x4c1150` → `SWAT_FN_AI_SELECT_WEIGHTED_STATE_4C1150`
- `0x4c2260` → `SWAT_FN_AI_UPDATE_FLEE_STATE_4C2260`
- `0x4c2af0` → `SWAT_FN_AI_UPDATE_WAITING_STATE_4C2AF0`
- `0x4c2ec0` → `SWAT_FN_AI_UPDATE_COVER_STATE_4C2EC0`

The larger movement functions and selector helpers retain conservative names.
The state index at `+0x514` is distinct from action code `+0x558` and target
pointer/XYZ fields `+0x55c..+0x568`.

## Remaining reads

1. Read state handlers `0x4c1d90`, `0x4c2530`, `0x4c2d80`, `0x4c3320`, and
   `0x4c35e0` with caller/callee context to resolve state meanings.
2. Trace the uses of `+0x518..+0x530` by receiver subtype to separate stored
   location, last known location, and path candidate fields.
3. Inspect `0x4c1020` caller `0x4df520` and the pending-action clear paths in
   assembly to confirm the `+0x464..+0x474` timing units and calling
   convention.
4. Keep `0x4bb8a0`, `0x4bbf00`, `0x4bea30`, and `0x4c2530` conservative until
   their state transition meanings are tied to caller-visible actions.
