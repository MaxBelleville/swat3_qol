# Unknown-systems map and triage

Phase 1 of the plan: inventory what is mapped, what is generic, and what is
still unknown; phase 2 traces the selected system; phase 3 reads the logs
and folds the result back into the registry.

Registry snapshot 2026-12-18: 6,997 symbols (4,469 semantic names, 2,528
generic-family names), 0 `FN_FN_` placeholders, 0 unresolved addresses.

## Confirmed systems (evidence-backed)

| System | Evidence |
|---|---|
| Engine/app object | primary vtable `0x65d468`; frame tick = slot 0x4c (`ENGINE_FRAME_UPDATE`); subscriber container at `ENGINE+0x488`; broadcasts slots 0x48/0x4c/0x60 |
| Per-frame subscriber classes | 7 vtable bases identified via slot 0x4c (engine, datatable, world/net, console, text/timed-entry, actor/HUD, input/UI) - see `vt4c-broadcast-hub.md` |
| Officer AI / command | officer array `DAT_006c9888` stride 0x688; command state `[0x594]`/`[0x590]`; `512ed0` dispatch codes |
| UI control/menu | `536350` base ctor; vtables `6642d0`/`6644d8`/`65d784`...; HEAP containers |
| Renderer / 3D pipeline | transforms `0x56c880`-`0x56d980`, `5756d0`, `576580`; `ddraw.dll` renderer |
| Crypto / bitstream | `MD5_TRANSFORM_5DAF40`; AES-style T-tables `0x5d75xx`-`0x5d7dxx`; `BIT_WRITE_5DAC20`; bigint/bitset `0x5d48f0`-`0x5d6f40` |
| Networking | socket layer `0x5afxxx`-`0x5b06xx`; client/server processes `0x41c3xx`-`0x41f4xx` |
| Resource system | `.res` archives, Last Resort mounts, datatable classes |
| CRT | `0x62axxx`-`0x63fxxx` (heap, stdio, locale, time, EH) |

Permanently excluded: EH landing-pad region `>= 0x639c60`.

## Generic families (counts from the registry)

| Prefix | Count | Meaning | Probe |
|---|---|---|---|
| `PROCESS_` | 650 | body shape only (head features) | static deep read or trace |
| `DELETE_` | 503 | deleting-dtor thunks | low value, skip |
| `DTOR_` | 384 | destructors (vptr-named) | low value |
| `GATED_` | 223 | null/flag-gated call wrappers | skip |
| `CTOR_` | 221 | constructors (vptr/alloc-named) | low value |
| `SET_`/`GET_` | 374 | field setters/getters | skip unless in a system |
| `WRAP_` | 197 | thunks to a named target | low value |
| `CRT_`/`EH_` | 295 | C runtime | skip |
| `INIT_` | 119 | initializers | medium |
| `RELEASE_`/`CLEAR_`/`COPY_` | 276 | refcount/cleanup helpers | low value |
| `FIND_`/`INSERT_`/`ERASE_` | ~300 | container templates | clarify as families |

## Known unknown areas and their status

| Area | Status | Next probe |
|---|---|---|
| vt4c hub subscriber insert | container mapped, insert site unpinned | tracer deref extension at the hub |
| `KEY_FILTER_499730` hot dispatcher | caller known, body not read | static deep read (rzdb) |
| get-or-create `0x55a520` family | **differentiated**: same generic get-or-create map template; variants differ in map offset inside the owner (`+0x1c4`, `+0x134`, `+0x104`, `+0xa4`, `+0xd4`...), stored value size (`0x4c`, `0x98`, `0x54`, `0x40`, `0x1c8`...) and value ctor (`CTOR_665770_5597E0`, `CTOR_665B18_5775A0`, `CTOR_665BC4_57BC50`, `CTOR_665BE4_57C730`...); `0x55db90` is a structural outlier (ratio 0.57) | inspect `0x55db90` separately |
| ensure-prologue family (`0x566520`..., `0x5684e0/40`, `0x56b9c0`) | **resolved**: methods of the texture/surface manager class (`SWAT_VT_TEXTURE_SURFACE = 0x665868`); `VCALLC_566520` is its clear/teardown, hit 12x from the resource-table clear at `0x59AD37` | done |
| transform/render pipeline (`0x56c880`-`0x56d980`) | shape-named | trace with args |
| stream object `0x56e1f0` | family-named, field roles unknown | trace field accesses |
| BST map family (`0x5699e0`, `0x56a910`) | family-named | static read of node layout |
| sum-template collections | 7 instantiations `SUM_VCALL1C_*` (slots 0x30/0x60/0x90/0xC0/0xF0/0x180/0x1B0); all have zero static callers - runtime-only tables | trace `0x55dfe0` (added to Addrs), read `X0` vtable |
| `0x53c800` marker | `BIG_53C800` merged blob (20,707 units); cannot be split without persistent Ghidra boundaries | runtime trace of its outer entry only |
| huge init bodies (`0x5ece40`/`0x5dca00`) | partial registration order | trace inits |
| score-0 functions | understood: vtable-only refs | vtable scan (proven) |

## Phase-2 priority queue

1. vt4c hub: pin the insert site, enumerate subscribers (tracer deref).
2. `KEY_FILTER_499730`: deep read the hot dispatcher.
3. get-or-create family: static tail comparison.
4. ensure-prologue family: trace.
5. stream object: trace field roles.
6. sum-template collections: locate statically first.
