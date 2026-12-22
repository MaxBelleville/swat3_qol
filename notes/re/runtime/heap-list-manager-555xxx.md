# 0x555xxx heap/list manager — pull-forward decision and family (Batch 3C-15)

Refreshed 2026-12-17 on a disposable copy of `swat-named139.rzdb`
(`aflj; aaa; axlj`, 112,745 xrefs). Decision: **pull forward, narrowly** —
the core was already named in pass 1 (`EM_ALLOC`/`EM_FREE`, `HEAP_INIT`,
`HEAP_DTOR`, `HEAP_RESET`), but one generic-named member has extreme fan-out,
and resolving the family layout clarifies the list classes that call it.

## Reference counts (distinct containing caller functions)

| Function | Name before | CALL sites | Distinct callers |
|---|---|---|---|
| `0x555aa0` | `SWAT_FN_EM_FREE` | 3,401 | 1,220 (818 placeholder-named) |
| `0x555a50` | `SWAT_FN_EM_ALLOC` | 1,803 | 755 (395 placeholder) |
| `0x555c80` | `SWAT_FN_HEAP_FN_555C80` | 522 | **370** |
| `0x555c50` | `SWAT_FN_HEAP_DTOR` | 443 (+879 refs) | 332 |
| `0x555d10` | `SWAT_FN_VEC_PUSH_BACK` | 372 | 192 |
| `0x555bd0` | `SWAT_FN_HEAP_INIT` | 206 | 142 |
| `0x555f90` | `SWAT_FN_HEAP_FN_555F90` | 23 | 17 |
| `0x555ce0` | `SWAT_FN_HEAP_RESET` | 20 | 17 |

## Object layout (vptr `0x665690` container)

- `+0x0` vptr `0x665690`; `+0x4` buffer (`[1]`); `+0x8` count (`[2]`);
  `+0xc` capacity (`[3]`); `+0x10` elem-size/chunk (`[4]`, clamped ≥1 by
  `HEAP_INIT 0x555bd0`, which zeroes buffer/count/capacity/`[5]`).
- `EM_ALLOC 0x555a50`: `malloc(n+4)`, stores `n` in header dword, returns
  `ptr+4`, adds `n` to global total `DAT_006ca808`; on malloc failure calls
  the global handler vcall `+100` if set, then `0x62acf9(1)`.
- `EM_FREE 0x555aa0`: if ptr non-null, total -= header dword, frees `ptr-4`
  via `0x62a813`. `HEAP_GET_GLOBAL 0x555bc0` returns that total directly.

## Member evidence (REA heads + tail pages)

- `0x555c80` clear: per element `(**this+4)(elem)` virtual cleanup, count=0;
  if arg, `EM_FREE` buffer and capacity=0. Distinct from `HEAP_RESET`
  (`0x555ce0`: count=0, optional free, no element callbacks) and
  `HEAP_DTOR` (`0x555c50`: count=0, free buffer, no arg).
- `0x555c00` scalar deleting dtor: same body as `HEAP_DTOR` inline + free
  this if flag&1.
- `0x555dc0` append-N: capacity += param2, alloc new×4, zero-fill gap, copy
  old count, free old, copy param2 dwords from param1, count += param2.
- `0x555e50` insert-at (tentative): grows by chunk field `+0x10` (threshold
  `0x80`, ×4 growth), memmoves from param2 right by one, stores param1.
- `0x555fd0` resize: shrink → count=param; within capacity → zero-fill to
  param; beyond → alloc(param×4), zero-fill, copy old, free old.
- `0x555f90` remove-at: `_memmove`(62b510) elem i+1 over i, count--.
- Ctor/dtor pairs by final vptr: `0x555310`/`0x555380` (vptr `0x665580`;
  deleting wrapper `0x555360`) and `0x5556c0` YesNoPrompt ctor / `0x555770`
  dtor (vptr `0x665618`; deleting wrapper `0x555750`). `0x555770` was
  misnamed `CTOR_555770`; it sets the vptr then chains to base dtor
  `0x54bd10` (`DTOR_6649C8`) — corrected to `DTOR_665618`.

## Deferred (not manager core; owner context needed)

- `0x555390`: attaches via `0x536bc0`, compares `param1+0x8c` string to
  `"txtPassword"` (strcmp `0x6389e0`), stores param1 on match — password
  text-field setter, class unresolved.
- `0x5553d0`: allocs 0x1c node (vptr `0x65d568`, field `20000`, flag 1) and
  `PUSH_PTR_55FE30` — prompt/timer node creation, owner unresolved.
- `0x555ad0`: sums virtual `+0x1c` results over a param1 array vs budget —
  footprint/eviction helper, only 3 call sites; needs caller context.

## Outcome

12 names in Batch 3C-15 from 18 manager-scope decompiles (0.67/read;
including the 3 deferred reads, 12/18). Allocation/ownership rules above
are the reference for the remaining generic list-class members in earlier
ranges and for `0x557000–0x577000` wrapper grouping.
