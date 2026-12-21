# Control menu and command family: `0x4b4360`–`0x4bb000`

## Scope and reading method

Rizin's range plan on `swat-named131.rzdb` contains 88 registered functions in `[0x4b4360, 0x4bb000)`. Every entry is already represented by a `SWAT_FN_*` name, but 31 use generic function, vptr, or template labels. I decompiled all 88 entries with local Ghidra 12.2, recorded call/data references and incoming references, then read menu parsers/callers outside the requested slice for the ambiguous constructors. Rizin disassembly and vtable reads corroborated the class relationships. REA could not be used in this turn: the configured Ghidra provider reports unavailable, and Cutter bridge discovery found 45 stale session records and no live session. No REA request was retried after its result reported unknown completion.

The range is mixed rather than a single command-object family: it contains command-menu dispatch, menu-data controls, menu-sprite helpers, and an equipment-action state switch near `0x4ba210`.

## High-confidence names from this batch

### Command-menu handler family

- `0x4b4360` compares the control name against `Show` and `Options`. The `Show` branch creates a 0x2c-byte entry carrying resource `DPlatoonHistoryText`; the `Options` branch loads `options.con`. Renamed to `SWAT_FN_CMD_MENU_HANDLE_SHOW_OPTIONS_4B4360`.
- `0x4b4510` and `0x4b4630` are reached by the `IncPrimary`/`DecPrimary` and `IncTactical`/`DecTactical` branches of command handlers `0x4b1150` and `0x4b1560`. Each rebuilds a menu entry and posts it to the current menu. These are separate from their handlers, not generic template clones.
- `0x4b4750` follows the same entry-rebuild pattern and selects the `Shoes` resource through helper `0x4ab0a0`.
- `0x4b4890` constructs a menu controller and references the `ControlDataTable` resource. Destructor `0x4b4a70` shares final vptr `0x6614c4` and releases its control table, dialog, resource, and manager state.
- `0x4b4e90` resolves an indexed entry, ensures its name/object is ready, stores the active index at `this+0x48`, then invokes entry virtual slot `+0x58`.
- `0x4b4ed0` lazily creates the indexed entry object through a factory when its table slot is empty; renamed to `SWAT_FN_CONTROL_MENU_ENSURE_ENTRY_4B4ED0`.
- `0x4b5000` invokes virtual slot `+0x40` on the selected entry if the controller is initialized and the selected index is valid.
- `0x4b50d0` handles a delayed `MenuDialog` re-open from `timeGetTime`, then invokes selected-entry virtual slot `+0x4c`.
- `0x4b5220` looks up an entry by three strings stored at offsets `+0x18/+0x1c/+0x20`, copies its result field into `this+0x90`, and updates a timer when a match is found. This replaces the misleading prior `TICK` label.

### Menu sprite and scroll controls

- `0x4b53a0` is a constructor, not a send method: it installs vptr `0x66152c`, loads the named sprite, obtains its dimensions, and logs `MenuSprite sprite '%s' width is incorrect` when the width is not divisible by the supplied unit. It pairs with destructor `0x4b5500` and deleting wrapper `0x4b54e0`.
- `0x4b5650` increments a bounded frame index when at least 200 ms elapsed; retained as an animation helper name, without assigning it to a particular class.
- `0x4b6980` and `0x4b77d0` create and position `Scroll_arrow_up` and `Scroll_arrow_down` controls, then add associated entries. Their different callers indicate distinct layout paths, so they were given separate build/layout names.

### Equipment state switch

`0x4ba210` dispatches equipment/tool state IDs to handlers. Confirmed cases include chemlite, flashbang, semtex, CS gas, handcuffs, toolkit and optiwand; other states enter a different path or call the larger state worker at `0x4ba450`. It is named for the dispatch/state role only. `0x4ba450`, `0x4bac50`, and `0x4bafb0` remain unnamed pending caller-led reads of their state transitions.

## Deliberately unresolved

Constructors at `0x4b5690`, `0x4b59e0`, `0x4b5d60`, `0x4b5fc0`, `0x4b6370`, and `0x4b6f90` each install a distinct menu-control vptr and have matching destructor entries. Their table-parser callers show separate record formats, but their user-facing class names are not established by direct strings or behavior yet. Likewise, many neighboring virtual methods are analyzed but retain generic or vptr-based names. Keep these queued until their vtable slots and parser records can be tied to control semantics.

## Follow-up order

1. Map all vtables rooted at `0x661594`, `0x6615fc`, `0x661664`, `0x6616cc`, `0x661734`, and `0x66179c` to their constructors and virtual methods.
2. Read parser record producers `0x49f1d0`, `0x49f320`, `0x49fa20`, `0x49fb40`, `0x49fcc0`, and `0x49fde0` with the corresponding methods to recover the control types.
3. Continue at `0x4bb000` only after this controller map is stable; the adjacent element/AI command helpers are a distinct cluster.
