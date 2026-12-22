# Officer command state and HUD panel (`0x4f7000`–`0x516c20`)

## Evidence and scope

This pass covers the prior sweep notes for the officer-command tail, command-view state/list helpers, and the panel/accessor block. The local Ghidra 12.2 project was used for pseudocode and incoming-reference analysis because the REA Cutter bridge returned the previously observed unresolved `cleanup_incomplete` result (`cutter.python-plugin`, UTF-8 decode failure). No Cutter command was repeated. The range script decompiled 228 functions in `[0x4f7000,0x516c20)`; a focused follow-up included the endpoint function `0x516c20` and its incoming callers. Calls below are static references; they do not establish runtime execution.

## Command-view state and storage layers

There are three related but distinct layouts in this range. Keep them separate when interpreting the repeated sentinel values.

### Mode-selected command-view object

The command-view state switches use a dword at object `+0x2f0`, with modes 1, 2, and 3 handled and other values rejected. `0x502ff0` returns the selected head XYZ through its output pointer. `0x503050` returns a mode-dependent current/next target XYZ, falling back through the `9999999` sentinel checks. `0x5037a0` selects a mode-specific list pointer (`+0x8`, `+0x158`, or `+0x1a8`) and advances the selected cursor. The state dispatch and its records are not the six `0x138` officer records described below.

### Linked list and indexed array

The linked-list node used by the `0x503ca0`–`0x504120` helpers is `0x20` bytes. Observed fields are XYZ at `+0x0..+0x8`, a 16-bit value at `+0x10`, next link at `+0x14`, a second link at `+0x18`, and a dword at `+0x1c`. `0x503ca0` releases the list head and clears three list/cursor pointers; `0x503ce0` clears node links and fields and optionally frees it. `0x503fb0` reads head XYZ; `0x503ff0` reads the successor node's XYZ; `0x504030` advances the cursor before reading XYZ; `0x504080` advances without reading. `0x504090` reads node `+0x10`, `0x5040b0` reads `+0x1c`, and `0x5040c0` follows the `+0x18` link. `0x504120` copies the first node and linked endpoint XYZ when the expected links exist. `0x5040e0` rebuilds node values while walking the list; its exact application-level meaning remains unclear.

The separate indexed array has `0x0c`-byte rows, a count at `+0x12c`, and a current index at `+0x12e`. `0x504250` resets the index to `-1`; `0x504270` finds the next non-null row; `0x5042e0` releases one row and trims empty trailing slots; `0x504360` releases all populated rows. These helpers must not be conflated with either the linked list or the `0x138` officer records.

### Six officer command records

The records start at `DAT_006c9888 + 0x20`, advance by `0x138`, and have six accepted indices (`0..5`). The external SWAT3Enhanced map independently labels the related 0x138-byte type as an `OfcCoverChoiceElement`; that corroborates the class boundary, while the field behavior below comes from local pseudocode and callers.

Offsets below are relative to each record start (`DAT_006c9888 + 0x20 + officerIndex*0x138`):

| Offset | Observed use | Conservative field label |
|---|---|---|
| `+0x14` | Read/written as the current state code; `0x5161e0` maps it to team status text | `state/status code` |
| `+0x19..+0x1c` | Up to four byte-sized officer-entry indices | `linked officer indices` |
| `+0x1d` | Count used to bound those indices | `linked officer count` |
| `+0x24` | Set by `0x512ed0` alongside the state change | `command id` (meaning not fully resolved) |
| `+0x38` | Read as a 16-bit value by command routines | `u16 selector` |
| `+0x4c` | Read as a 16-bit value by command routines | `u16 selector` |
| `+0x60` | Returned by the record getter at `0x516bc0` | `dword field` (semantics unknown) |
| `+0x68 + rowIndex*0x14` | Per-linked-officer cached row written by `0x516c20` | `officer XYZ cache row` |

Each `0x14`-byte row begins with three dwords (XYZ). The trailing eight bytes are not fully characterized. `0x516800` searches the linked officer indices and returns the matching row pointer; its no-match result is the record's `+0x4` fallback field, so callers need to account for that case.

The index bytes link into the primary officer collection: an index selects an entry at `DAT_006c9888 + 0x770 + entryIndex*0x688`; the associated actor byte used by the match is at collection offset `+0x9` (absolute expression `DAT_006c9888 + 0x779 + entryIndex*0x688`). The collection entry and the command record remain different objects.

## State setter, display text, and update routines

`0x512ed0` stores the state code at record `+0x14` and the command id at `+0x24`. When the state changes, it walks the linked officer indices, calls `0x4fd510` with the per-entry command and officer value, clears actor bytes `+0x4ab` and `+0x478` for the applicable non-`0x19` state path, then calls `0x5161e0` to report the state text.

`0x5161e0` maps state codes to strings and formats `Team %d changed to action %s`. Observed mappings include `1` Move To Clear, `2` Clear, `3` Clearing, `4` Follow, `6` Move To Open, `7` Move To Cover, `9` Opening, `10` Open To Clear, `11` Opening To Clear, `12` Cover Exits, `13` Looking, `14` Banging, `15` In Position, `16` Move to Position, `17` Pieing, `18` Moving to Pie, and `27` Securing Weapons. Code `0` and some codes `5`/`8` use data/string addresses whose user-facing text is not established here; other codes format as Unknown. Treat this as the text for the `+0x14` state field, not as a complete definition of every command ID at `+0x24`.

The `0x50f900`, `0x50fc30`, `0x50ffd0`, `0x510310`, and `0x510640` routines are related item-deployment/update paths. They set command states `0x17`, `0x16`, `0x15`, `0x14`, and `0x18` respectively, test command availability, and use strings such as `DEPLOY_NO_CHEM`, `DEPLOY_NO_C2`, `DEPLOY_NO_GAS`, `DEPLOY_NO_BANG`, and `DEPLOY_NO_1OZ` on failure. They also update position fields on the command object and invoke `0x512ed0`. This provides caller context for those codes, but does not justify collapsing the state code and command id into one enum.

The panel row helpers are narrow: `0x513fd0` initializes byte `+0` to `0xff`, dword `+4` to `9999999`, dword `+8` and byte `+0xc` to zero; `0x513ff0` copies those selected fields within a `0x10`-byte row. `0x513a00` reorders rows from `+0xb8` in `0x10`-byte steps. Its branches depend on two selector parameters and compare row fields including `+4`, `+8`, `+0xc`, and the trailing byte; preserve it as a parameterized row sorter until the caller’s selector values are fully mapped.

## Guards and getters

The public per-officer guards consistently check the signed index against `0..5` before forwarding. The main wrappers include `0x516410 → 0x513010`, `0x516450 → 0x513570`, `0x516620 → 0x514080`, `0x516870 → 0x514c10`, `0x5168a0 → 0x514ce0`, and `0x5168d0 → 0x514de0`. The `0x516910`/`0x516990` wrappers forward to `0x5153c0`; `0x516a30`/`0x516a70` forward to `0x515a40`/`0x515b20`. `0x5165e0` additionally requires record field `+0x14` (absolute `+0x34`) to be 8 or 9 before calling `0x514c10`.

Getters return `0xffff` for an invalid index when reading `u16` at record-relative `+0x38` and `+0x4c` (`0x516b60`, `0x516b90`); they return zero for invalid indices when reading dwords at `+0x60` (`0x516bc0`) and `+0x14` (`0x516bf0`). These are six-record indexed getters, not direct accessors on the command-view linked list.

`0x5167d0` sets a byte at record-relative `+0x114` (absolute expression `DAT_006c9888 + 0x154 + i*0x138`). The adjacent `0x516480` and `0x516660` loops visit primary officer entries and test their sentinel triples/actor status before choosing follow-up updates. Keep these as a separate manager-level pass rather than part of the row lookup itself.

## `0x516c20` in caller context

`0x516c20` accepts an XYZ pointer, a byte selector, and a record index. It validates the record index `0..5`, scans that record's linked officer indices (at most four), and compares the byte selector with the associated primary-collection actor byte at `+0x9`. On a match, it copies the three XYZ dwords into that officer's row at record `+0x68 + rowIndex*0x14`; it returns without writing when no link matches. This is a cache update for one linked officer row, not a general panel redraw.

The only incoming callers in this analysis are `0x4fb220` and `0x4fb6a0`, each with two callsites. Both pass their command object's coordinate triple at byte offset `+0x378`, the owner/index byte at `+0x9`, and a selected record byte (`+0x590` in `0x4fb220`; `+0x164` in `0x4fb6a0`). The surrounding paths first compute or select a valid target location, update command state, and then refresh this per-officer XYZ row. The index is therefore the selected command record; the second argument selects which linked officer row is updated.

## Naming and remaining unknowns

The new registry names use the observed operation and field offsets where semantics are incomplete. The names deliberately keep the command-view linked list, its `0x0c` indexed array, the six `0x138` records, and the primary `0x688` officer collection distinct. Remaining questions: the semantic type of record `+0x60`, the trailing eight bytes of each `+0x68` row, the meaning of command id `+0x24`, and the exact role of the second node link `+0x18` beyond its observed traversal use. The `0x5040e0` node rebuild and full selector semantics in `0x513a00` also need caller-specific values before receiving stronger product names.
