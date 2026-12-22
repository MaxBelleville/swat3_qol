# Glossary

Terms used across swat_qol notes, plans and batch reports.

## Naming quality

- **Tier 1 - address only**: the name carries nothing but the address
  (`SWAT_FN_FN_522310`). Unacceptable anywhere.
- **Tier 1.5 - shape name (debt)**: the name describes only the body's shape
  or a structural role (`PROCESS_522310`, `CTOR_666520_5A7660`,
  `DTOR_...`, `WRAP_...`). A temporary state; for game-logic functions it is
  debt to be paid.
- **Tier 2 - family/role name**: the name identifies the template, family or
  role (`MAP_FIND_56A910`, `CREATE_OBJ_188_5726C0`). Permanently accepted for
  boilerplate (CRT, thunks, deleting dtors, pure getters).
- **Tier 3 - semantic name**: the name states the game-level role, backed by
  an evidence note (`OFC_COVER_CHOICE_ACT1_FALL_IN_4F51D0`). Required for
  game-logic functions.

## Runtime structures

- **Hub**: the per-frame broadcast dispatcher (`BROADCAST_VT4C`) that walks
  the subscriber container at `ENGINE+0x488` and calls vtable slot `0x4c`.
- **Subscriber**: an object registered in the hub's container.
- **Tick**: the slot-`0x4c` method a subscriber implements.
- **Trace target**: an address armed in `[Trace]` whose entries are logged
  with registers and container fields.

## Analysis artifacts

- **Score-0 function**: a function with no static incoming code or data
  references; usually dispatched only through vtables.
- **Vtable-only function**: referenced exclusively from data vtables, so
  static xref analysis cannot find its callers.
- **Merged blob**: a Rizin function spanning several Ghidra functions
  (`BIG_` markers); its interiors are separate functions.
- **Interior-only function**: a Ghidra function that lies inside another
  Rizin function; it can only be flagged, not named as its own function.
- **Named project**: the `swat-namedNNN.rzdb` Rizin project chain.
- **Registry**: `shared/symbols/` (umbrella `shared/swat_symbols.h`), the
  single source of truth for every symbol.
