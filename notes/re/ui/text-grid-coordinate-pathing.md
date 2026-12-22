# Text input, grid, coordinates, and pathing (0x4c3000–0x4d7000)

Static review of `swat_original.exe` using Ghidra 12.2 pseudocode, incoming
references, and targeted callers. This range contains several different
systems; the range boundary alone does not imply one subsystem.

## Explicit clean-room reference takeaways

The reviewed clean-room port is documented separately in
[`swat3-port-reference-takeaways.md`](../../design/swat3-port-reference-takeaways.md). Its
useful process lessons here are to record confidence and unknowns, keep data
layout observations separate from semantic claims, and use controlled probes
to validate hypotheses. The port is not an address map or behavioral oracle
for this executable, so no port implementation detail was used as evidence
for the names below.

## Range split

- `0x4c3000`–about `0x4c5f00`: continuation of the AI command/state family.
  For example, `0x4c3320` and `0x4c35e0` are reached from `0x4c1150`; the
  latter also calls AI command routines and uses strings such as
  `Moving_To_Hostage_Taker`. Keep these with the AI state notes.
- `0x4c5f20`–`0x4c87e0`: UI/widget input and text handling. The small
  `0x4c5f20`/`0x4c5f60` helpers are used by the `0x4c55c0` UI event handler.
  Character classification and bit tests (`0x4c72f0`, `0x4c7310`) support
  editable text. Text layout and input handlers in this band are distinct
  from the cell-map parsers below.
- `0x4c89e0`–`0x4cbe80`: cell-grid setup, map parsing, waypoint assignment,
  dimensions, and world/grid coordinate conversion.
- `0x4cc6d0`–`0x4ce760`: path and candidate traversal over the grid. Function
  names remain broad where caller evidence does not yet establish a precise
  action.
- `0x4cf0a0`–`0x4d6f60`: cell occupancy, iteration, path/planning support,
  logging, and direction/octant helpers. Some larger routines here remain
  unresolved.

`0x4c9c80` and `0x4ca200` call text/character helpers, but their callers and
data flow place them in movement-transition/cell-map parsing. They parse
spatial configuration data, not text entered in the UI.

## Grid and cell-map evidence

### `0x4d08d0` — load cube-cell map

`0x4d7540` is the incoming caller. Its setup path invokes `0x4d08d0`; on a
successful result it initializes debug logging when enabled, iterates the
controller's cell count, calls `0x4f0ec0` per entry, then calls `0x4f17c0`.
On failure it releases the `0x3a0`-stride map-entry allocation, clears the
controller pointer, and unwinds setup state. The loader itself references
diagnostic strings saying the `Cube_Cell_Map` is missing or out of sync,
enumerates the map's associated cell entities, and constructs map records.
The confirmed map allocation/entry stride is `0x3a0`; the map record and the
per-cell grid record described next are different structures.

### `0x4c8c20` — build cell grid

Called by `0x4d08d0`. It rejects more than 99 map cells (the error text says
the maximum is 100), derives grid dimensions and world bounds through
`0x4c9930`, allocates/initializes per-cell records with a `0x68` stride, parses
movement transitions, assigns waypoint/point membership through `0x4c9100`,
and validates cover through `0x4c95e0`. It accumulates cell bounds and reports
maps with no usable cells. This is a grid builder, not a generic selector.

### `0x4c9930` — derive cell-grid dimensions

Called both from `0x4c8c20` and directly from `0x4d08d0`. It finds spatial
child entities by the cell/map identifier, stores up to five related entity
pointers from the grid object at `+0x30`, accumulates float min/max bounds,
and quantizes the extents using cell steps `0x18` (X), `0x24` (Y), and `0x18`
(Z). Each dimension is incremented to include its endpoint; when no vertical
geometry exists, Y is forced to one. It then computes total grid volume.

### `0x4c9100` — assign waypoints to cells

Called by `0x4c8c20`. It walks waypoint records with `0x48` stride and a
second point collection with `0x14` stride, matches their cell/world IDs
against the grid's child list, converts coordinates using `0x4cbd10` and
`0x4cbc70`, then stores cell membership/index data. It reports duplicate
waypoint membership. The evidence supports waypoint/point assignment, not a
general grid initializer.

The construction relationship is:

```text
0x4d7540 (controller/setup) -> 0x4d08d0 (load map)
0x4d08d0 -> 0x4c9930 (derive dimensions), 0x4c8c20 (build cell grid)
0x4c8c20 -> 0x4c9930, 0x4c9c80/0x4ca200 (transitions),
             0x4c9100 (assign waypoints), 0x4c95e0 (validate cover)
```

## Coordinate representations and record anchors

- A grid coordinate is a triple of signed 16-bit values `(x,y,z)`; the
  coordinate helpers also read/write wider world-coordinate triples. Do not
  conflate those representations.
- `0x4cbc70` linearizes a cell triple in row-major order:
  `((z * dimY + y) * dimX + x)`. It returns `-1` on its overflow/invalid
  path. The separate `0x4ca2e0` helper checks a triple against dimensions.
- `0x4cbe80` subtracts the world-space origin, divides by the X/Z step `0x18`
  and Y step `0x24`, then clamps each result to `[0, dim-1]`. This is
  world-to-cell conversion; the old `COORD_COMPOSE` label was misleading.
- `0x4cbcb0` combines world-to-grid conversion/validation with linearization.
- `0x4cbd10` is a more involved coordinate resolver that also considers
  direction/vertical state; retain a conservative name until its callers and
  all branches are resolved.
- Per-cell records created by `0x4c8c20` have stride `0x68`.
- A separate cell collection accessed by `0x4cf4b0` and `0x4cf600` uses an
  outer record at `map + 0x370 + index*0x18`; an inner occupancy area is
  `0x30` bytes. Do not merge this layout with the `0x68` grid record.
- The path node established at `0x503d20` in
  [`spatial-hubs.md`](../runtime/spatial-hubs.md) is a third layout: `0x20` bytes, with
  XYZ at `+0/+4/+8`, short tag at `+0x10`, and links at `+0x14/+0x18`.

`9999999` is used as an invalid coordinate in multiple functions here, but
that alone does not prove the routines share a structure or semantic role.
The surrounding dimension arithmetic, caller graph, and record strides are
the stronger anchors. This subsystem also references `DAT_006c976c`; other
spatial clusters use different invalid-value globals (see
[`spatial-hubs.md`](../runtime/spatial-hubs.md)).

## Path callers and conservative labels

- `0x4d1040` is called by `0x4d1370`, `0x4d1fb0`, `0x4ce760`, and other
  grid/path helpers. It resolves a world entity/cell map, converts the input
  position to a grid index, checks the cell's `+0x1d8` count, and returns a
  cell index or `-1`. It is a cell lookup for a position; exact edge-case
  semantics are still open.
- `0x4d1370` has callers in the command family (`0x4bbf00`, `0x4bcd10`,
  `0x4c2530`, `0x4c2ec0`) and spatial caller `0x4fb220`. It obtains cell IDs
  through `0x4d1040`, invokes `0x4cc6d0`, then examines nearby candidates and
  distance thresholds. Keep its name generic until the full action is clear.
- `0x4d1fb0` is called from `0x4bb8a0`, `0x4fb6a0`, and `0x500d20`. It
  resolves endpoint cells through `0x4d1040`, calls `0x4ce760`, and uses
  `0x4f2090` when the route crosses cells. This strongly places it in route
  selection, but does not yet establish its precise policy or return meaning.
- `0x4cc6d0` is called by `0x4d1370` and `0x4fb220`; `0x4ce760` is called by
  `0x4d1fb0`. Both traverse cell data and validate candidate paths. Their
  current broad names are intentional pending full branch-by-branch review.
- `0x4d43b0`, `0x4d46c0`, and `0x4d5930` call coordinate/list helpers and
  reach the `0x503d20` node layout. They belong to adjacent planning/path
  logic, but their specific semantics are not renamed in this batch.

Other helpers whose names can be made more specific from direct structure and
caller evidence are listed in batch 3C-8 in `swat-exe-functions.md`. No names
are inferred solely from the repeated sentinel.

## Open work

1. Read all branches and callers for `0x4cbd10`, `0x4ca4e0`, `0x4cc6d0`, and
   `0x4ce760` before assigning narrower action names.
2. Identify the distinct cell/map structures at `+0x370` and `+0x1d8` by
   following allocation, initialization, and teardown callers.
3. Continue separating UI text APIs from spatial-data parsing at individual
   call sites; shared character helpers do not make their callers UI code.
4. Use runtime probes or clean-room tests only as corroboration after static
   hypotheses are recorded; they do not establish original-executable parity
   by themselves.
