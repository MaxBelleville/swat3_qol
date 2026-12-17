# Spatial hubs and coordinate-node list

Static analysis of `swat_original.exe` with Ghidra 12.2 pseudocode, incoming
references, and targeted Rizin disassembly. The analysis is static; it does not
observe runtime values. Four selected hubs are now named in batch 3C-3.

## Shared coordinate conventions

- The three-word coordinate tuple is read as X/Y/Z at offsets `+0/+4/+8`.
  `9999999` is the invalid-coordinate sentinel throughout these functions.
- Some paths also reject the separate global `DAT_006c9a88` (the second invalid
  coordinate value used by the route list), or `DAT_006c9860` in the officer
  target scan.
- `0x4e6ef0` converts a valid integer triple to three floats using the global
  scale `DAT_00662e2c` and bias `DAT_0065fd08`; invalid triples become
  `(1e8, 1e8, 1e8)`. `0x4e7050` caches endpoints and interpolates between their
  integer triples. `0x4efdc0` feeds these results to engine trace/query helpers.
- The `0x503d20` list node is `0x20` bytes: XYZ dwords at `+0/+4/+8`, zeroed
  dword `+0xc`, short tag/index at `+0x10`, forward link `+0x14`, backward link
  `+0x18`, and caller payload at `+0x1c`. The list header has head/tail pointers
  at `+0/+4`; `+8` is an additional node pointer used by the adjacent iterator
  helpers. `0x503d20` appends to the tail and maintains both link directions.
  It is reached from route candidate builder `0x4f2580` and its node-copy helper
  `0x4f2f60`, and from spatial/path routines around `0x4d43b0`/`0x4d46c0`/
  `0x4d5930`.

## Selected functions

### `0x4e0bf0` — `SWAT_FN_PROCESS_OFFICER_TARGET_POSITIONS_4E0BF0`

This scans two officer collections using their distinct strides (`0x688` and
`0x5e8`), rejects records whose three coordinates contain `9999999` or
`DAT_006c9860`, and checks officer/character state before scoring candidate
positions. It calls `0x4e1200` to compute the candidate score and
`0x4eabe0` to update target-position state; in the dynamic-event branch it also
uses the `DYNAMIC_EVENT` string at `0x6a7504` and dispatches through an object
vtable. `0x4f0200` prepares the incoming coordinate triple. Main callers are
`0x4df520`, `0x4dffa0`, `0x4e03f0`, `0x4e0540`, `0x4e06b0`, `0x4e3450`,
`0x4eb0b0`, `0x4ee130`, and `0x4eef60` (plus two non-function call sites).

The exact product-level meaning of the event/target selector is not established;
the name describes the observed officer scan and coordinate update behavior.

### `0x4efdc0` — `SWAT_FN_TRACE_SPATIAL_SEGMENT_4EFDC0`

Takes two integer coordinate triples, converts them to world-space floats via
`0x4e6ef0`, calls `0x4e7050` to interpolate/cache the segment, then selects
among engine spatial query routines `0x46f500`, `0x46f550`, and `0x46f710` using
mode bytes and flag masks. It examines returned result fields at `+0x10`,
`+0x1c`, `+0x28`, and `+0x2c`; the result at `+0x28` is further checked against
object metadata. Invalid points propagate as the `1e8` sentinel. The apparent
predicate is not a plain bool: some paths return `1` for the sentinel/equal
case, while a filtered-hit path sets the caller's output byte and leaves zero
in the low return byte. Callers include `0x4be9b0` and the cover-choice family
`0x4ef670`, `0x4ef7e0`, `0x4ef9d0`, and `0x4efbd0`; those callers branch on the
low byte and then compare candidate-point distances.

The "trace segment" name captures the confirmed geometry queries without
claiming a specific collision policy or making the return a simple hit/miss.

### `0x4f2090` — `SWAT_FN_SCORE_SPATIAL_ROUTE_CANDIDATES_4F2090`

Rejects source/target indices `-1` or equal, then validates both endpoint XYZ
triples against `9999999` and `DAT_006c9a88`. It resets route/list state, builds
a per-slot byte map, walks the indexed `0x3a0` records at `DAT_006c988c`,
compares candidate-node coordinates to the supplied endpoints, and accumulates
squared-distance weights (with a factor of three in one mode). It removes or
reorders entries through the `0x4f1470`/`0x4f17a0` dynamic-list helpers, tracks
best score at `this+0x48`, and calls `0x4f2580` for the follow-up route-choice
pass. A timer guard uses `GetTickCount` and `DAT_006c988c[6]`. Direct callers:
`0x4bbf00`, `0x4bcd10`, `0x4bd310`, `0x4c2530`, `0x4d1fb0`, `0x4f17c0`,
`0x501ef0`, `0x5098f0`, `0x511090`, and `0x511710`.

This is route-candidate scoring/selection; its relation to the separately
observed `0x503d20` coordinate-node queue is indirect through the nearby route
helpers, so the name does not claim that it directly allocates those nodes.

### `0x503d20` — `SWAT_FN_APPEND_SPATIAL_NODE_503D20`

Allocates a `0x20`-byte node, initializes the coordinate fields to
`9999999` before copying in the caller's XYZ, stores a 16-bit tag/index and a
payload dword, and appends it to a doubly-linked list. First insertion sets
head, tail, and the auxiliary node pointer; subsequent insertions connect
`tail+0x14` forward and `node+0x18` backward, then advance the tail. Allocation
uses `0x555a50(0x20)`. It has sixteen direct call sites, chiefly in
`0x4d43b0`, `0x4d46c0`, and `0x4d5930`, plus route helpers `0x4f2580`/
`0x4f2f60` and list walk `0x5040e0`.

## Relationship map

```text
0x4e0bf0 -> 0x4f0200, 0x4e1200 -> 0x4eabe0
0x4efdc0 -> 0x4e7050 -> 0x4e6ef0 + engine trace/query helpers
0x4f2090 -> 0x4f1470 / 0x4f17a0 -> 0x4f2580
0x4f2580 -> 0x503d20; 0x4f2f60 -> 0x503d20
0x4d43b0 / 0x4d46c0 / 0x4d5930 -> 0x503d20
```

The four chosen functions are related by the coordinate sentinel and route
subsystem. Only the latter two route helper paths directly establish the shared
`0x20` doubly-linked coordinate-node layout.
