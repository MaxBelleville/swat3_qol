# swat.exe function notes

Field notes from REA (Ghidra) decompilation cross-checked with Cutter/Rizin
on `swat_original.exe`. Addresses are VAs (image base 0x400000). Proposed
`SWAT_FN_*` registry names are listed but only added to
`shared/swat_symbols.h` on request.

## 0x004018b0 — AmmoVsBody section parser (proposed: SWAT_FN_AMMO_VS_BODY_PARSE)

Twin of 0x401a60. Reads a text data file section line by line
(`FUN_00559330` = line reader, 3000-char buffer) until EOF or a `}` line
(success, returns 0). Each line: first whitespace-delimited token is a key,
looked up in a BST keyed by string compare (`FUN_006389e0` ≈ strcmp):
nodes are 8-byte records `{u16 value_id, u16 ?, u16 less_child, u16
greater_child}` rooted at `*(u16*)(this+8)`, node array at `this+0x10`,
string table objects at `this+0x24` (name at object+0x2a0, `DAT_006c0d28`
is the shared empty string). The rest of the line must contain numeric
tokens tokenized by `FUN_0046e880` and validated by `FUN_00401120`;
expected count runs to 0x21 (33 values). Any failure sets
`*param_3 = "Unable to read section 'AmmoVsBody'"` (0x694bd0) and returns 1.
No direct callers in Ghidra xrefs — reached indirectly (data-loader object).

## 0x00401a60 — AmmoVsMaterials section parser (proposed: SWAT_FN_AMMO_VS_MATERIALS_PARSE)

Identical structure to 0x4018b0; differs only in error string
(`"Unable to read section 'AmmoVsMaterials'"`, 0x694bf4), validator
(`FUN_00401260`), and expected token count (0xc = 12 values). The pair are
copy-pasted variants for the two ammo-damage tables (per-body-part and
per-material damage multipliers).

## 0x004015a0 — AmmoDefs section loader (proposed: SWAT_FN_AMMO_DEFS_LOAD)

Same BST-lookup loader pattern (error string "...section 'AmmoDefs'",
0x694bac). After a successful key lookup it copies **33 entries** of
20 bytes (5 dwords) each from the parsed table object into a local buffer
using 0x401ef0, then registers the section object (`FUN_004340d0`,
`FUN_00402080`, cleanup `FUN_00401c30`/`FUN_00555aa0`). This is the caller
that pins down 0x401ef0's role.

## 0x00401ef0 — 20-byte entry copy-assign (proposed: SWAT_FN_TABLE_ENTRY_COPY)

`this` (ecx) receives 3 dwords verbatim from `param_1[0..2]`; then
`param_1[3]` and `param_1[4]` (string pointers, null → empty-string
sentinel `DAT_006c0d28`) are assigned into the object's two RMText members
via `FUN_00460fa0` = SWAT_FN_TEXT_SET (RMText::Assign). So the data-table
entry layout is: `{u32, u32, u32, RMText, RMText}` (20 bytes). Only caller:
0x4015a0 (AmmoDefs), 33 iterations stepping 5 dwords.

## 0x00401f40 — call-callback-N-times helper (proposed: SWAT_FN_CALL_N_TIMES)

Body is trivial: if `param_3 > 0`, call function pointer `param_4`
exactly `param_3` times. The first two parameters are unused in the body
(recovered from a call site: `FUN_00401f40(obj+0x78, 0xc, 10, callback)` in
0x45be10 — so the callback presumably consumes them via registers/stack
set up by the caller; Ghidra's no-arg rendering at other sites is wrong).
That call site allocates a 300-byte object, then initializes 10
sub-objects array-style — likely a "construct N elements in place" helper
for fixed arrays. 7 direct callers: 0x45be10, 0x45c2b0, 0x45ceb0, 0x45d210,
0x4c9020, 0x541350, 0x541dc0 (SWAT_FN_NET_FORWARD_BODY).

## Batch 2 — core container / utility classes (0x402xxx–0x40axxx)

The early 0x40xxxx region is the engine's core class library (the "RM"
classes): a growable array, refcounted objects, RMText helpers, and UI
capture accessors. Rizin names below are `fcn.*` in Cutter until
registered.

### 0x00402160 — vector push_back of 8-byte elements (proposed: SWAT_FN_VEC8_PUSH_BACK)

`this` layout: `[0]=vtable, [1]=data ptr, [2]=count, [3]=capacity(count),
[4]=alloc size`. If `count >= capacity`, grow: new size =
`max(count+growth, 4*count+4)` (floor via the 0x80 check), then call
vtable slot 1 (`*(vtbl+4)`, a realloc/resize method) with the new size.
Appends the 8-byte pair at `arg` (`{u32,u32}` — e.g. a Vec2 or key/value
pair) at `data + count*8`, increments count. 24 callers incl. AmmoDefs
loader 0x4015a0.

### 0x004021e0 / 0x00402200 — that vector's dtor / scalar deleting dtor (SWAT_FN_VEC8_DTOR / SWAT_FN_VEC8_SCALAR_DELETING_DTOR)

Vtable `0x65d3b4`: slot0 = 0x402200 (scalar deleting dtor: dtor, then if
flag&1 `EM_FREE(this)`), slot1 = resize (0x4021f0 region), slots 1–3 of
the table as read include the purecall stub 0x629ec7, slot4 = 0x4021f0,
slot5 = 0x402270, slot6 = 0x402220. 0x4021e0 sets vptr back to 0x65d3b4
and frees the data buffer (`[1]`). Dozens of callers in 0x639xxx–0x644xxx
are MSVC template instantiations of the same vector in the CRT region.

### 0x004022d0 — `*this = 0` (proposed: SWAT_FN_VEC8_RESET_VPTR?)

One-liner zeroing the first dword; no direct callers (vtable slot only).
Likely a detach/reset slot of the same vector class.

### 0x00403300 and 0x00405940 — empty no-op stubs (SWAT_FN_NOOP_A / SWAT_FN_NOOP_B)

Both are bare `ret`. 0x403300 has ~180 callers, 0x405940 ~70 — shared
empty callbacks/default virtuals across the exe. Two distinct stubs
(presumably different implicit-this conventions); treat as "do nothing"
markers when seen in vtables/call sites.

### 0x004037c0 — refcount Release (proposed: SWAT_FN_REF_RELEASE)

`if (--*(this+1) < 1 && this) (*(vtbl**))(*this)(1);` — classic COM-like
release: decrement refcount at +4, on zero call scalar-deleting-dtor(1).
Layout: `[0]=vtable, [1]=refcount`. ~55 callers (0x463xxx–0x5d1xxx —
UI/net object code).

### 0x00405c10 / 0x00405c70 — capture holder set/get (SWAT_FN_CAPTURE_SET / SWAT_FN_CAPTURE_GET)

Setter: if `[this+0x4b8]==0`, `SetCapture(*(HWND*)(this+0x10))`; then
store param into `[this+0x4b8]`. Getter returns `[this+0x4b8]` (caller:
0x40e2f0). Part of a large UI control class (fields past +0x4b8): the
slot holds the element currently owning mouse capture.

### 0x00406300 — return-0 stub (proposed: SWAT_FN_RETURN0_STUB)

`return 0;` default virtual (e.g. "has X = false"). Callers 0x53b630,
0x53b680 (two adjacent small methods).

### 0x00406e10 — derived-class ctor tail (proposed: SWAT_FN_DERIVED_CTOR_406E10)

Sets vptr to base vtable 0x65d51c, zeroes `[6]` (+0x18), then calls
0x44ebc0 (which installs final vtable 0x65ecdc per the Rizin disassembly —
base-ctor chaining). Only caller is 0x406df0 (slot 0 of vtable 0x65d51c).
Vtable 0x65d51c slots: 406df0, 406c40, 406cc0, 406cd0, 406db0, 406dc0,
406c50, 406c60 — a small virtual interface cluster worth its own batch.

### 0x004093c0 — RMText assign from C string (proposed: SWAT_FN_RMTEXT_ASSIGN_CSTR)

Zeroes `*this`, then `SWAT_FN_TEXT_SET(arg ? *arg : empty-sentinel)`.
15 callers in UI code (0x49xxxx–0x4bxxxx, 0x5280a0).

### 0x00409a90 / 0x00409ac0 — growable-buffer ctor/dtor pair (SWAT_FN_GROWBUF_CTOR / SWAT_FN_GROWBUF_DTOR)

Ctor (vtable 0x65d4ec): `[1]=[2]=[3]=0`, `[4]=max(param,1)` — param is an
initial allocation/chunk hint. Dtor: `[2]=0`; if deleting-flag != 0:
`EM_FREE([1])`, `[1]=[3]=0`. Both called only from 0x403dd0 (likely their
class's factory). Vtable 0x65d4ec: 409930, 40f620, 409960, 4468a0,
4098b0, 4468a0, 0, 0.

### 0x0040a040 — three-array name getter (proposed: SWAT_FN_NAME_TABLE_GET)

Selector param chooses one of three string arrays at `this+0x2c`,
`this+0xd4`, `this+0x17c` (stride 0xa8 = 42 pointers each); returns
`array[index]` or the empty sentinel; invalid selector → NULL. **Only
caller: the bullet-hit handler 0x61cbb0** — so this object (passed into
hit resolution) carries three 42-entry name tables, plausibly
material/body/sound name lists indexed by hit IDs.

### 0x00629ec7 — MSVC purecall stub (proposed: SWAT_FN_PURECALL_STUB)

`__amsg_exit(0x19)` — the pure-virtual-function trap. Vtable slots
pointing here (e.g. slots 1–3 of vtable 0x65d3b4) are pure virtuals.

## Batch 3 — the 0x65d51c vtable cluster + CRT helpers

### Vtable 0x65d51c — a small cloneable base class (proposed prefix SWAT_FN_CLONEABLE_*)

All eight slots, no direct callers (pure vtable dispatch):

| slot | addr | behavior |
|---|---|---|
| 0 | 0x406df0 | scalar deleting dtor (calls 0x406e10, frees if flag) |
| 1 | 0x406c40 | `[this+4] = 1` (set enabled) |
| 2 | 0x406cc0 | `[this+0x18] = 0` (clear field) |
| 3 | 0x406cd0 | if `vtable[6]()` (enabled) { `push(Clone())`; return 1 } return 0 |
| 4 | 0x406db0 | call `vtable[6]()` and discard (invoke/no-op wrapper) |
| 5 | 0x406dc0 | `return 1` (default-true predicate) |
| 6 | 0x406c50 | `return [this+4]` (get enabled) |
| 7 | 0x406c60 | `return &SWAT_STR_EMPTY` (default name "") |

Helpers: **0x406d00** = Clone factory — allocates 0x28 bytes
(`FUN_00555a50` = operator new), copies fields `[0..5]` (vtable, flag,
+8, +0xc u16 pair, +0x10, +0x14), zeroes +0x10/+0x14/+0x18, sets +0x1c =
0x80, constructs via 0x44e710. **0x555d10** = generic dword-vector
push_back (`{+4 data, +8 count, +0xc capacity, +0x10 grow}` — same
0x80-floor / ×4+4 growth as VEC8; ~200 callers). So slot 3 is
"if enabled, clone self and append clone to a list" — a spawnable/
command-object base. Derived vtable 0x65ecdc overrides slot0 (0x44eba0)
and slot2 (0x44eec0), inherits the rest.

### CRT batch (0x637xxx–0x638xxx) — MSVC runtime, statically linked

- **0x638965** `CRT_FPU_CTRL_WORD` — returns FPU control word
  (`fstcw`); caller 0x6371b8.
- **0x638948 / 0x638956** `CRT_FPU_STATUS_WORD_A/B` — both return FPU
  status word (`fnstsw`); twin accessors used by 0x638453.
- **0x637e30 / 0x637e02** `CRT_BIGNUM_SHR1/SHL1` — shift a 3-dword
  (96-bit) integer by 1 across limbs; long-double/bignum helpers
  (callers 0x637e5d, 0x637f24, 0x6381c0).
- **0x637d83** `CRT_ADD_CARRY` — overflow-checked unsigned add:
  stores sum, returns 1 on carry.
- **0x637d46** `CRT_TABLE_FIND` — linear search of 12-byte records
  (`{?, key@+4, ?}`) bounded by global count at 0x6c02a4; returns
  record ptr or 0.
- **0x637a8d** `CRT_ISCTYPE` — ctype predicate: bit test in table at
  0x742280, mask table at 0x6bda62.
- **0x6378bd** `CRT_FPCLASSIFY` — double classification by exponent/
  mantissa bits (0 finite, 1 +inf, 2 −inf, 3 NaN, 4 denormal-ish).
- **0x637894** `CRT_LDEXP_HELPER` — rebuilds a double with biased
  exponent `exp + 0x3fe` (ldexp/scalbn core).
- **0x637547** `CRT_UNLOCK_HELPER` — `LeaveCriticalSection` on the
  CRT lock table (`DAT_007423a0[(id>>5)] + 0xc + (id&0x1f)*0x24`).

## Batch 4 — CRT leaf helpers (0x631xxx–0x637xxx)

All MSVC CRT internals. Names registered with `SWAT_FN_CRT_*` prefix.

- **0x6370cd** `CRT_LOCK_HELD_QUERY` — returns lock-table byte
  `lock[id]+4 & 0x40` (held flag), 0 if id >= lock count (0x7424a0).
- **0x636100 / 0x6360f4 / 0x6360d9** — 96-bit (3×u32) trio:
  `CRT_INT96_IS_ZERO`, `CRT_INT96_ZERO`, `CRT_INT96_COPY`. Single caller
  0x6361a8 (long-double helpers).
- **0x635fae** `CRT_MASK_EMPTY_FROM` — 1 if no bits set at-or-after a
  bit position across a 3-word mask (caller 0x63604d).
- **0x635f7f / 0x635f63 / 0x635f47** — `CRT_IS_GOOD_CODE_PTR` /
  `CRT_IS_GOOD_WRITE_PTR` / `CRT_IS_GOOD_READ_PTR`: thin wrappers over
  IsBadCodePtr/IsBadWritePtr/IsBadReadPtr returning true when the
  pointer is *good* (debug-heap validation helpers).
- **0x6353de** `CRT_CTYPE_TABLE_CLEAR` — zeroes the 256-byte ctype
  table at 0x742280 plus six CRT globals (0x742164…0x742384); called
  from CRT init path 0x6351b4.
- **0x6353ab** `CRT_LOCK_MAP` (tentative) — maps four lock IDs
  (0x3a4→0x411, 0x3a8→0x804, 0x3b5→0x412, 0x3b6→0x404), else 0; called
  from the same CRT init path. Exact semantics unconfirmed.
- **0x634afa** `CRT_TABLE_FIND0` — sibling of 0x637d46: linear search
  of 12-byte records matching on field **+0** (vs +4), returns record
  ptr or NULL. Caller 0x6349bc.
- **0x634488** `CRT_GET_EXP_BITS` — double exponent-bits extractor
  (returns whole bits for inf/NaN). Callers in CRT printf region.
- **0x63442c** `CRT_FPU_STATUS_CLASSIFY` — maps FPU status bit 0x80000
  to 7, else 1 (part of `_statusfp`).
- **0x634279** `CRT_STRNLEN` — bounded strlen.
- **0x632079 / 0x632096** — stream-cursor readers (advance `*cursor`
  by 4, return the dword / a u16-packed value at the old cursor);
  only caller 0x63189a. 0x632096's exact packing is odd in decompile —
  verify in Cutter assembly if ever needed.
- **0x631767** `CRT_QUERY_HANDLER` — if global handler ptr at
  0x741ea4 is set, call it and return 1 on nonzero (new-handler query).

Fragments (noted, not registered): **0x6347c1** has no procedure in
Ghidra — it's an inlined fragment inside a larger CRT float routine
(round/scale classification). **0x632659** is mid-function inside
0x632646 (loads a 10-byte long-double global, sets a stack flag byte).

## Batch 5 — derived blob class behind the cloneable base (vtable 0x65ecdc)

The derived class is a 0x28-byte **blob object** with header fields plus an
embedded growable byte buffer:

```
+0x00 vptr            +0x10 data ptr
+0x04 flag (enabled)  +0x14 size (bytes)
+0x08 field           +0x18 capacity (bytes)
+0x0c u16 field       +0x1c growth chunk (clone sets 0x80)
                      +0x20 = -1 sentinel, +0x24 u16 = 0
```

- **0x44e710** `SWAT_FN_BLOB_APPEND` — init/append: stores header fields
  (vptr, +4, +8, u16@+0xc), grows the byte buffer at +0x10 (same
  0x80-floor/×4+4 growth issue as the vector classes — actually alloc
  `size + capacity + chunk`, copies old, frees, `memcpy` appends
  `param_5`/`param_6` bytes), stamps +0x20=-1/+0x24=0. Despite the name
  it is really "set header + append bytes"; the clone factory 0x406d00
  uses it to deep-copy (new chunk split: capacity fields zeroed,
  chunk=0x80, then append source buffer).
- **0x44ebc0** `SWAT_FN_BLOB_SET_VPTR` — one-liner `*this = &vtable
  0x65ecdc`. Called at the end of every derived ctor (callers 0x406e10
  base tail, 0x462110, 0x4625b0, 0x4633d0, 0x464050, 0x464230, 0x464950,
  0x483cf0 — RM/UI region).
- **0x44eba0** `SWAT_FN_BLOB_SCALAR_DELETING_DTOR` — derived slot0:
  `*this = &0x65ecdc; if (flag&1) EM_FREE(this)`. Note it does **not**
  free the +0x10 buffer or call the base dtor 0x406df0 — buffer lifetime
  is managed by the owning list/cleanup, not the dtor.
- **0x44eec0** `SWAT_FN_BLOB_CLEAR` — derived slot2 override: zeroes the
  enabled flag at +4 (base slot2 zeroes +0x18 instead).
- **0x462110** — see Batch 6 correction: this is the mid-class **dtor
  body**, not a ctor (early misread; members are released, not built).

## Batch 6 — correction + mid class (vtable 0x65eecc, paired members)

**Correction to Batch 5:** 0x462110 is a destructor body, and 0x44ebe0 is
a release, not a member ctor. The 0x462xxx functions that end with
0x44ebc0 (installing vptr 0x65ecdc) are teardown paths stepping the vptr
down the hierarchy.

- **0x44ebe0** `SWAT_FN_BLOB_MEMBER_RELEASE` — refcount release variant:
  `--[this+0x14]`; at zero `vtable[0](1)`. The refcounted members of the
  mid class carry their count at +0x14 (vs +4 in SWAT_FN_REF_RELEASE's
  class — different object layout, same idiom).
- **Mid class** (vtable 0x65eecc, 10 slots) holds two refcounted member
  pointers at +0x18 and +0x1c and forwards most virtuals to them:
  - slot0 **0x4620f0** `SWAT_FN_MID_SCALAR_DELETING_DTOR` — calls dtor
    body 0x462110, frees if flag.
  - **0x462110** `SWAT_FN_BLOB_MID_DTOR_BODY` — vptr=mid; release both
    members via 0x44ebe0; vptr=blob (0x44ebc0).
  - slot2 **0x464100** `SWAT_FN_MID_CLEAR` — forward slot2 to both
    members, then `[this+4]=0`.
  - slot3 = 0x406300 return-0 (activate disabled at this level).
  - slot4 **0x4621b0** `SWAT_FN_MID_ANY_PRED` — `memberA.slot4(x) +
    memberB.slot4(x) > 0`.
  - slot5 **0x462050** `SWAT_FN_MID_FWD_A5` — forward slot5 (+0x14) to
    +0x18 member only.
  - slot7 **0x462060** `SWAT_FN_MID_FWD_A7` — forward slot7 (+0x1c) to
    +0x18 member only.
  - slot8 **0x462070** `SWAT_FN_MID_FWD_B8` — if +0x1c member null
    return 0, else forward slot8 (+0x20) to it.
  - slot9 **0x462080** `SWAT_FN_MID_FWD_BOTH9` — forward slot9 (+0x24)
    with 4 params to both members.
  - Inherited: slot1 set-enabled, slot6 get-enabled.
- Sibling teardown **0x4625b0** (vptr 0x65ef18 → 0x65ef64 members,
  Winsock global refcount `DAT_006c4010` → `WSACleanup()` at zero) shows
  a further-derived class with network members — same dtor shape.
  Hierarchy so far: cloneable base (0x65d51c) → blob (0x65ecdc) → mid
  paired-member (0x65eecc) → net member class (0x65ef18).

## Startup chain: entry → WinMain → engine ctor → message loop

Mapped top-down from the PE entry point (0x62cb1d):

1. **entry (0x62cb1d, `SWAT_FN_CRT_ENTRY`)** — MSVC WinMainCRTStartup:
   OS version globals, heap/lock init, `_acmdln`, `GetStartupInfoA`
   (our ASI hooks here), then calls WinMain and the CRT exit path.
2. **WinMain (0x4034d0, `SWAT_FN_WINMAIN`)**:
   - Single-instance: `CreateMutexA("Swat3Window")`; if
     ERROR_ALREADY_EXISTS, `FindWindow` + raise existing window, exit.
   - Loop: CD-key preflight `0x4037e0`; on failure show dialog
     resource 237 (proc 0x4039c0 — 5-segment key entry; cancel exits).
   - Defaults into engine globals (`SWAT_G_PENGINE` fields: w/h at
     +0x6c/+0x70 from `DAT_006c0d68/6c`, fullscreen flag at +100 = 1).
   - Parses lpCmdLine tokens (delim `" ,\t"`): `-window` → +100=0,
     `-fullscreen` → +100=1, `-screensize W H` (atoi pair, sanity
     >319×>239) → `SWAT_G_SCREENSIZE_W/H` (0x6c0d60/64).
   - Calls framework `0x557a20(..., init=0x403d60, ..., titleRes=1000,
     0xdf, "Swat3Window")`, then shutdown `0x5578c0`.
3. **CD-key preflight 0x4037e0** (`SWAT_FN_CDKEY_PREFLIGHT`) — copies
   the cached key global (`DAT_006c0d50`, via RMString assign 0x5a3620),
   validates it against the registry (`0x5a42c0(2)`), checks the
   validity flag (`0x5a4490`); returns 0 ok / -1 invalid flag / -2
   registry inaccessible. **Correction:** an early misread called this
   a video/DirectDraw preflight — it is the CD-key check (see Batch 7).
4. **Framework run 0x557a20** (`SWAT_FN_FRAMEWORK_RUN`):
   - `RegisterClassA("Swat3Window", style=CS_HREDRAW|CS_VREDRAW,
     WndProc=0x557f80)` — note: the *default* proc, not WinMain's
     callback. Window sized fullscreen (WS_POPUP|WS_EX_TOPMOST) or
     centered windowed per engine+100; title from string resource 1000
     into engine+0x74.
   - Tokenizes lpCmdLine (delim `" \t"`) into argv[20], calls the app
     callback `0x403d60(argv, argc)` → stores result in
     `*SWAT_G_PENGINE` (the engine/app object).
   - **Message loop**: PeekMessage pump (accelerators, WM_QUIT 0x12);
     per iteration, if app+0x23c flag set and app+0x238 < 1:
     cursor update (`0x557ec0`), app **vtable+0x58** (mouse-move
     dispatch — Batch 9), then `0x5571a0` (calls app **vtable+0x70**
     frame update with `timeGetTime()`), frame counters
     engine+0x50/+0x4c++. Else `WaitMessage()`. On quit: app
     vtbl[0](1), free engine+8, return.
5. **App init 0x403d60** — `new(0x804)` → engine ctor `0x403dd0`.
6. **Engine ctor 0x403dd0** (`SWAT_FN_ENGINE_CTOR`, obj size 0x804,
   vtable 0x65d444 `SWAT_VT_ENGINE`, published to `SWAT_G_ENGINE`):
   - Members: two vptr objects (0x65d4e4 at +0x488/+0x4a0), growbuf at
     +0x500 (`0x409a90(0x14)`), `0x43f930` call, fields at +0x740 area
     (vtable 0x65d4dc, sizes), another member vptr 0x65d4d4 at +0x7d8.
   - Deletes old `swat.log`, `timeGetTime()` stamp at +0x4e8, float 1.0
     at +0x4e4, argv/argc stored at +0x4ec/+0x4f0.
   - Alloc 0x374 subsystem object via `0x436a10` → +0x4dc.
   - Winsock: dummy 1-byte alloc, global refcount `DAT_006c4010` →
     `WSAStartup(2.0)` on first.
   - Switch parse over argv: `-secondary`→adapter mode 1, `-software`→3,
     `-primary`→2 (global 0x6c0de4), `-nomultitex`→field+0x390=0,
     `-nointro` **and** `-map` → global 0x69525c=0, `-console`→
     +0x4e3... (field flags), `-noai`→clear flag.
   - If adapter mode still 0: read adapter name from config
     (`0x4043b0`) and apply via `0x441210(name, 1)`.
   - Final member: alloc 0xd8 → `0x5aeb80(1,1,0)` (WON.net client
     object — see Batch 8; **not** video, an early misread) at +0x800.
7. **Default WndProc 0x557f80** (`SWAT_FN_FRAMEWORK_WNDPROC`):
   WM_DESTROY→PostQuitMessage; fullscreen paint msgs swallowed via
   ValidateRect; every message first offered to app **vtable+0x74**
   (return 1 = handled); mouse messages 0x201–0x209 (except 0x200
   move, swallowed) forwarded to vtable slots +0x34/+0x38 (L), +0x68/
   +0x6c (R), +0x3c/+0x40 (M), wheel 0x20a → +0x5c (up, no args) /
   +0x60 (down), X-buttons 0x20b/0x20c → +0x44/+0x48 or +0x4c/+0x50;
   keys: 0x101→+0x24, syskey F10 special-cased to +0x20/+0x24, others
   +0x28/+0x2c/+0x30; WM_CHAR localized via `GetKeyboardLayout`
   (German/Spanish/French/Italian remaps) → +0x1c. Coordinates via
   `ClientToScreen` + `0x557ec0` when app+0x23c set.
8. **Shutdown 0x5578c0** (`SWAT_FN_FRAMEWORK_SHUTDOWN`) — fullscreen
   deactivate sub-object at app+0x41c (slot+0x28), app vtbl[0](1),
   DestroyWindow(app HWND at +0x10).

## Batch 7 — CD-key check chain (the WinMain "preflight")

- **0x4039c0** `SWAT_FN_CDKEY_DIALOG_PROC` — key-entry dialog (resource
  237): WM_COMMAND EN_CHANGE auto-advances across 5 edit controls
  (IDs 0x413/0x418/0x419/0x41a/0x41b) once a segment exceeds 3 chars;
  IDOK concatenates the 5 segments (`"%s%s%s%s%s"`), stores into the
  cached-key global via 0x5a3620, validates (0x5a3820), checks flag
  (0x5a4490), saves (0x5a4120); errors: "Invalid key value." /
  "Unable to access registry."; success path calls 0x403730.
- **0x5a42c0** `SWAT_FN_CDKEY_REGISTRY_CHECK` — opens registry path
  `SOFTWARE\WON\CDKeys` (string at 0x6b363c) through the reader object
  (ctor 0x5b91c0, fetch 0x5b9580), takes fetched fields [2]/[3] into
  validator 0x5a3f90; returns byte valid.
- **0x5a3f90** `SWAT_FN_CDKEY_VALIDATE` — key validator (per-segment
  check via 0x5a3720; exact checksum unconfirmed).
- **0x5a4490** `SWAT_FN_CDKEY_FLAG_GET` — validity-flag bit test on
  the fetched registry object (`**([this+0x10]+8) & 1`).
- **0x5b91c0** `SWAT_FN_REGISTRY_READER_CTOR` — registry reader object
  ctor (vtable 0x666820; opens via 0x5b9370).
- **0x5b9580** `SWAT_FN_REGISTRY_FETCH` — fetch named value into a
  smart object out-param (0 ok / 1 not-open / 2 error / 4 empty).
- **0x5a3620** `SWAT_FN_RMSTRING_ASSIGN` / **0x484a40**
  `SWAT_FN_RMSTRING_RELEASE` — the refcounted smart-string class used
  for the cached key (refcount byte at data[-1]; its empty sentinel is
  `DAT_0065f0b0`, distinct from RMText's `SWAT_STR_EMPTY`).

## Batch 8 — WON.net client object (engine+0x800, not video)

**Correction:** the 0xd8 object at engine+0x800 (`0x5aeb80`) is Sierra's
WON.net network client, not a video/DD object (the Batch 5/startup
wording inherited the same misread as the CD-key preflight).

- **0x5aeb80** `SWAT_FN_WON_CLIENT_CTOR` — ctor (params are feature
  bytes). Base ctors `0x5b6c50`/`0x5b77a0`/`0x5b9a90`, embedded sub-object
  vptr `0x666648` at +0xc0, main vptr `0x666638` (`SWAT_VT_WON_CLIENT`,
  slot1 = Initialize 0x5aef40), flag bytes at +0x9d/+0x9e. Backend at
  +0x98 chosen by param3: 0 → list backend (0x48 bytes, vtable 0x666608,
  self-linked 0x14-byte sentinel nodes, critical section at +0x18 via
  ctor 0x5b40f0); ≠0 → full backend (0xe0 bytes, ctor 0x5b4850: four
  container inits via 0x62a5a5, vtable 0x666794). Engine ctor passes
  (1,1,0) → list backend.
- **0x5aeaa0** `SWAT_FN_WON_CLIENT_SETUP` — copies global string
  `DAT_006b3b20` into member +0xa4 (smart-string assign), publishes
  `DAT_0073f768 = this` (`SWAT_G_WON_CLIENT`), sets flags, calls
  refcounted `WSAStartup`.
- **0x5aef40** `SWAT_FN_WON_CLIENT_INIT` (vtable slot1) — one-time init
  (byte +0x9c): version check, ensure backend, backend+0x30 =
  (flag+0x9d==0); flag-driven `0x5b9b20` once-invocations.
- **0x5aee70** `SWAT_FN_WON_VERSION_CHECK` — reads `wonapiversion.txt`
  (string at 0x6b3c10), compares markers (0x69b258 / 0x69b484), formats
  result into member +0xa4. One-time guarded by `DAT_0073f76c`.
- **0x5af960** `SWAT_FN_WSASTARTUP_REFCOUNTED` — `WSAStartup(0x101)`
  (Winsock 1.1) guarded by counter `DAT_0073f794`.
- **0x5b9b20** `SWAT_FN_ONCE_INVOKE_VT0` — if byte+5 clear: set flags,
  call `vtable[0]()` (lazy once-init thunk).

The actual DirectDraw/video initialization has **not** been located yet
— candidates: the `0x436a10` subsystem object (engine+0x4dc) or the
engine tick (vtable+0x58). The 0x5axxxx–0x5bxxxx region is the WON
network library (registry reader, CD-key, smart strings, Winsock).

## Batch 9 — engine vtable tick chain (0x65d444 slots)

- **+0x58 `0x405c90`** `SWAT_FN_ENGINE_MOUSE_TICK` — per-frame mouse
  dispatch (called by the framework loop with `&cursorPos`): copy the
  point; if capture holder `[this+0x4b8]` empty → broadcast via
  `0x425070(point, 0x409d60)`; else call `0x409d60(point)` directly
  (captured element), plus a second dispatch if `[this+0x4c4]` set.
- **0x425070** `SWAT_FN_UI_DISPATCH_POINT` — iterate element list
  (`this+4` array, `this+8` count), call callback on each until handled.
- **0x409d60** `SWAT_FN_UI_ELEMENT_MOUSEMOVE` — tail-call element's
  vtable+0x20 (slot 8).
- **+0x70 `0x4059d0`** `SWAT_FN_ENGINE_FRAME_UPDATE` — the real frame
  tick (via `0x5571a0` `SWAT_FN_FRAMEWORK_FRAME` with `timeGetTime()`):
  dt clamp 0.1s, timescale float at +0x4e4 (0 = frozen), accumulates
  `DAT_006b044c` game-time seconds (`SWAT_G_GAME_TIME`), stores random
  to +0x3c4, calls subticks `0x424f30`/`0x424f60`, optional TraceRay
  avg/peak stats overlay (counters 0x6c0d78…, 60 s reset, gated by
  +0x4cc), hitch recovery (>5 s frame → reset two timers).
- **+0x74 `0x405900`** `SWAT_FN_ENGINE_MESSAGE` — WndProc pre-dispatch:
  WM_COMMAND only, menu id 0x9c50 → PostQuitMessage; returns 1.
- **slot1 `0x407d10`** `SWAT_FN_ENGINE_COMMAND` — menu/command switch
  (1..0x22): display-mode sets (0x17/0x18 via vtbl+0x84 =
  `SWAT_FN_SET_MODE`), `run lanlobby_con` (0x14), `run wonhq_con`
  (0x16/0x20), `createcustom_con` (0x21), ControlDataTable unload
  (0x1f), case 2 = PostQuitMessage.
- **slot21 `0x557040`** `SWAT_FN_ENGINE_ERROR_POPUP` — MessageBox on
  engine HWND (+0x10) + frame-counter decrement with deferred cleanup
  at zero (0x559590, 0x566c40, vtbl+0x7c).

Engine vtable 0x65d444 slots of note: slot5/+0x14 = NOOP_B, slots
11–12 = RETURN0_STUB, slot33/+0x84 = `SWAT_FN_SET_MODE` (0x407c30),
slot36–38 = 0x409a10/0x409890/0x4099e0 (growbuf-adjacent, batch 2 class).

## Batch 10 — real DirectDraw init (0x55b6a0)

Found via `DirectDrawCreate` import xrefs (thunk at 0x639282; callers
0x55b6a0 and 0x55d690). This is the stock-engine video path our D3D11
renderer replaces.

- **0x55b6a0** `SWAT_FN_VIDEO_INIT` — mode select + DD create. Mode
  resolution from param/fields (+0x3ec, +0x3e8, current +0x244): modes
  1/2/3. `DirectDrawCreate(guid, &dd, 0)` with driver GUID buffer at
  0x6cae18 (BSS, filled by enumeration; used only when flag 0x6cae38
  set and mode==1, else NULL=default driver). On success QI's the
  object for **IID_IDirectDraw4** (GUID at 0x66b900 =
  9C59509A-39BD-11D1-8C4A-00C04FD930C5, verified against Wine's
  ddraw.h) into `this+0x41c`. Then destroys the old renderer at
  engine+0xc and allocates a new one: mode 3 → 0x240ee8 bytes via
  `0x57ab10` (`SWAT_FN_RENDERER_MODE3_CTOR`); modes 1/2 → 0x11fefc via
  `0x57a3e0` (`SWAT_FN_RENDERER_STD_CTOR`). Callers: 0x4049a0
  (engine method), 0x440af0.
- **0x55d690** `SWAT_FN_VIDEO_ENUM_MODES` — sets mode (+0x244,
  DAT_6cae3c), creates DD again, calls vtbl+0x20 =
  `EnumDisplayModes(desc@+0x3cc, flags=0, ctx, callback 0x55cfa0)`
  collecting modes into the list at +0x3d0/+0x3d4, then tests each
  mode with `0x55b890(w, h, ...)` surface probes (cleanup via
  `0x555f30` on failure), finalizes via `0x55ba20`. Only caller:
  0x55b4b0.
- **0x436a10** `SWAT_FN_SUBSYSTEM_CTOR` — the 0x374-byte composite
  subsystem from the engine ctor (engine+0x4dc): four embedded members
  (`0x555bd0(0x14)` ctors, vptrs 0x65e750/0x65d78c/0x65e748/0x65e440),
  a 13-entry × 0x24-byte array at +0x120 with cleanup callbacks
  (0x436bc0 / thunk 0x460f90), assorted flags, seeded from
  engine+0x558. Also constructed at 0x43eec0 / 0x43f660. Not video —
  role still open (session/world-scale object).

## Batch 11 — mode-3 (software) vs standard (hardware) renderer ctors

Both objects share their header layout: an array of 100 × 64-byte
elements constructed at +0x1da78 (`0x62a5a5(..., 0x40, 100, ctor
0x57a9e0, dtor 0x403300)`), a self-pointer at +0x1020, and two buffer
capacity fields. They differ in vtable, buffer sizes, and tail work:

- **0x57ab10** `SWAT_FN_RENDERER_MODE3_CTOR` (vtable 0x665b78,
  `SWAT_VT_RENDERER_SW`) — the **software renderer**. Capacities
  0x200000 (2 MB). After the common header it builds the pixel-format
  conversion tables: a 65536-entry loop translating RGB values through
  the current mode's masks/shifts (engine fields +0x14…+0x48) into
  tables at 0x71e3c0 / 0x6fe3c0, plus 64×64 dither tables at
  0x6fc3c0 / 0x6fa3c0 / 0x6f83c0, finishing with float 1.0 stamps near
  the object tail (+0x240ed8). This matches adapter mode 3 =
  `-software` (engine ctor switch: secondary=1, primary=2, software=3).
- **0x57a3e0** `SWAT_FN_RENDERER_STD_CTOR` (vtable 0x665b40,
  `SWAT_VT_RENDERER_HW`) — the **hardware renderer** (modes 1/2:
  primary/secondary DD). Capacities 0x100000 (1 MB); tail zeroes 8
  dwords and stamps -1 ×8 near +0x11fec0. No conversion tables —
  hardware blits do the work.

Vtables: HW `0x665b40` has 16 slots read (slot0 0x57ad30 shared with
SW, slots 10–13 = purecall stub → abstract tail). SW `0x665b78`
appears to have only 7 method slots (0x57ad30, 0x57ad70, 0x57ae80,
0x57b760, 0x57b780, 0x57b1b0, 0x57afa0) followed by non-code data
(zeros / float 1.25 bits) — i.e. a shorter interface than HW.

## Batch 12 — renderer dtor (surface ownership answer)

- **0x57ad30** `SWAT_FN_RENDERER_SCALAR_DELETING_DTOR` (shared slot0 of
  both renderer vtables) — calls body 0x57ad50, frees self if flag&1.
- **0x57ad50** `SWAT_FN_RENDERER_DTOR_BODY` — sets vptr to base vtable
  **0x665b5c** (`SWAT_VT_RENDERER_BASE`, = HW vtable +7 slots, i.e. the
  shared base sub-interface starting at 0x57a9f0), then destroys the
  100-element array member at +0x1da78 via `0x62a4c7` (dtor-loop helper,
  counterpart of construct helper `0x62a5a5`).
- Element ctor `0x57a9e0` and dtor `SWAT_FN_NOOP_A` are both empty —
  the 100×64-byte elements are POD; the helpers only do lifecycle
  bookkeeping.
- **Surface/DD ownership:** the renderer dtors release *nothing*
  graphical — no surfaces, no IDirectDraw. Lifetime of the DD object
  (+0x41c) and any surfaces lives in the video subsystem object behind
  `SWAT_FN_VIDEO_INIT` (0x55b6a0), which destroys/replaces the renderer
  at engine+0xc on mode change. Renderer objects are stateless
  converters (color tables / HW blit dispatch) plus the element array.

## Batch 13 — "who picks 1/2/3": engine video start (0x4049a0)

`FUN_004049a0` opens with the mode decision, verbatim:

```c
iVar5 = DAT_006c0de4;                 // adapter-mode global
if (DAT_006c0de4 == 0) iVar5 = in_ECX[0x199];   // engine+0x664 (config-derived)
FUN_0055b6a0(iVar5);                  // SWAT_FN_VIDEO_INIT(mode)
```

So the mode comes from exactly two places, both set in the engine ctor
(0x403dd0): the cmdline switches `-secondary` (1) / `-primary` (2) /
`-software` (3) write global `0x6c0de4`; when that stays 0, the config
adapter-name apply (`0x441210(name, 1)`) seeds engine field +0x664.
No probing/heuristic at video-start time — the choice is made in the
ctor, the start merely consumes it.

Immediately after `VIDEO_INIT`, `0x4049a0` calls vtable+0x84
(`SWAT_FN_SET_MODE`) with the configured resolution
(`DAT_006c0d68/6c`) — or **640×480 fallback when the nointro/map
global `DAT_0069525c` is set** — then creates dialog resource 242
(proc `0x405810`, `SWAT_FN_SPLASH_DIALOG_PROC` tentative) on the
engine window: the "Loading Game Files.." splash. It loads string
1001 into it (`0x557010`) and allocates a small `0x55ada0` object
before the bulk of startup (the remaining ~24k units of decompile:
data/menu loading).

## Batch 14 — rest of 0x4049a0 startup (after the splash)

Ordered sequence after `VIDEO_INIT` + `SET_MODE` + splash creation:

1. **File managers from Swat.ini**: small object via `0x55ada0`
   (0x20 alloc), then `0x55aeb0("swat.ini", callback 0x4057e0, 3,
   pathbuf, 1)` builds the file-manager chain. Failure is fatal:
   log `"No file managers found. Check SW..."` + `exit(0)`
   (`0x62acf9`). Success hands the object to the framework
   (`0x5574e0`).
2. **Subsystem constructions** (each `new` + ctor, stored into engine
   fields): `0x446190` (0x34) → +0x734, `0x446530` (0x34) → +0x738,
   `0x421040` (0x107c, console), alloc → `0x447320`, `0x427190`,
   `0x427390`, ini readers `0x45b740`/`0x45bb50` (second swat.ini
   pass), `0x46eb00`, alloc → `0x54bfa0`, alloc → `0x4511a0`,
   `0x410d30`+`0x410e40` pair. Console banner printed:
   `"Welcome to SWAT3 EE build %s"` / `"Nov 12 2001"` (via
   `SWAT_FN_CONSOLE_PRINT` 0x421e50). Three vector registrations
   (`0x556070` + push_back `0x555d10` + `0x5560a0`).
3. **Adapter re-apply + console script**: config adapter re-read
   (`0x4043b0` → `0x441210`), then console-execute `0x4218d0` runs
   `"run console_con"`.
4. **Second argv pass** (stricmp `0x6389e0`): `-start_single %s` /
   `-script` → console `"run %s"`; `-ptfile %s` → `"ptfile %s"`;
   texture forcing (`-lowrestex`/`-hirestex` log lines), `-lineskip`,
   `-nomirrors`, `-join`/`-host`, `-monolmaps`, `-deathmatch`,
   `-paintball`, `-modem N`, `-seed N` (atoi), `-verifyanims`,
   `-nointro`, `-nomultitex`, adapter re-apply, `-window`/
   `-fullscreen`, `-screensize W H` (invalid →
   `"Error: invalid size specified..."`), `-primarygun`/`-skinname`/
   `-officername`/`-camoname` (next arg via TEXT_SET), `-wonunreliable`,
   `-udpreliable`, `-nop2p`, `-editprompts`, `-nosysmsg`, `-handsup`;
   anything else → `"Invalid command line parameter '%s'"`.
5. **Memory limits from ini** (`0x42d8b0` = ini int getter with
   default): `LightmapCacheSize` (tier-scaled ×1/×2/×4, clamped),
   `SpriteMemLimit2D` (24 MB), `SpriteMemLimit3D` (4 MB),
   `SkelAnimMemLimit` (4 MB) → engine fields.
6. **Finish**: `0x5377e0("Heat_Cue", …)`, dismiss splash
   (`SendMessageA(splash, WM_COMMAND, 2)`), enter initial state via
   `0x4082e0(1)` — or state 8 when nointro/map global set (skipped
   entirely for join/host), `0x4420e0()`, and seed:
   `srand((subsystem+0xa8 == -1) ? timeGetTime() & 0x7fff : stored)`
   via `SWAT_FN_SRAND`.

**Noop-stub insight:** `SWAT_FN_NOOP_A/B` are called all over this
function with printf-style arguments (`"Forcing low res textures"`,
error formats) despite having empty bodies — in the retail build
they are debug-log macros compiled to no-op calls (arguments are
literals, so nothing observable happens). In a debug build the same
call sites presumably printed. Either way: treat NOOP_A/B call sites
as log statements when reading decompiles.

## Batch 15 — 0x436a10 is a JoinRoster entry (not a generic subsystem)

The 0x374-byte object at engine+0x4dc is a **JoinRoster entry**
(per-player/server roster slot; renamed from the placeholder
`SWAT_FN_SUBSYSTEM_CTOR`, kept as alias):

- Ctor `0x436a10`: embedded members (vptrs 0x65e750 @+0x28,
  0x65d78c @+0x54, 0x65e748 @+0x310, 0x65e440 @+0x340/+0x358),
  a 13-entry × 0x24-byte sub-array at +0x120, flags at
  +0x3c/+0x98/+0x9c/+0x324/+0x354/+0x36c, field +0x48 seeded from
  engine+0x558, +0xa8 = -1.
- Sub-entry init **0x436bc0** `SWAT_FN_JOIN_ROSTER_SUBENTRY_CTOR`:
  zeroes the 0x24-byte entry, `[6]=-1`, RMText field := empty.
- **Field cross-check:** `SWAT_FN_ENGINE_COMMAND` case 0x12 writes
  entry+0x84=1, +0x88=0, +0x8c=value — the same fields
  `SWAT_FN_JOIN_ROSTER_READ_MISSION` (0x436fc0) manages (+0x84=0,
  +0x88=1 on mission read). The engine holds one entry directly at
  +0x4dc (local roster slot); remote entries live in the manager's
  pointer-list.
- **0x43eec0** `SWAT_FN_ROSTER_FIND_OR_CREATE` — packet handler on
  the roster manager (list at +0xc3c, count +0xc40): message type
  must be 0xc (else log "Ignoring invalid game version %r…");
  searches entries by name (+0x40) / id (+0x78) / second name
  (+0x50); on miss allocates 0x374 → ctor 0x436a10 → push_back
  (`0x555d10`) → register (`0x483fe0`); then applies
  (`0x4377e0(...,1)`), sets +0x84=0/+0x88=1, and stamps
  +0xac = timeGetTime() + manager timeout (+0x40).

Vtable-adjacent data: the floats between the member tables
(0x3c888889 ≈ 1/60, 0x478ca000) are embedded constants, not slots —
those "vtables" are short (2–3 methods) with data following.

## Batch 16 — address-order sweep 0x401120–0x402080 (AmmoDefs internals)

- **0x401120** `SWAT_FN_AMMOVSBODY_TOKEN_PARSE` (only caller 0x4018b0):
  parses a parenthesized token `"(a, b, SIZE)"` — strips parens,
  strtok on `","` then `")"`; stores `atof(a)*0.01` → [0],
  `atof(b)*0.01` → [2], and size word → [1] as raw bits
  (`"LTL"`→0, `"small"`→1, `"large"`→2). So an AmmoVsBody value is
  (pct, size-class, pct).
- **0x401260** `SWAT_FN_AMMOVSMATERIALS_TOKEN_PARSE` (only caller
  0x401a60): same `(a, b, c)` shape; stores `atof(a)*0.01` → [0] and
  TEXT_SETs the other two parts (material names, empty if `"0"`).
- **0x401350** `SWAT_FN_DATATABLE_FIND` — standalone BST key lookup
  (same 8-byte node walk as the parsers) returning the object ptr or
  0. Only caller 0x444e70.
- **0x401c30** `SWAT_FN_AMMODEFS_CLEANUP` (caller 0x4015a0) — destroys
  the 33-entry (0x21) × 0x14 array at this+4 (`0x62a4c7` with elem
  dtor 0x401c10) plus two smart-string releases.
- **0x401ca0** `SWAT_FN_AMMODEFS_LINE_PARSE` (caller 0x4015a0) — tokenizes
  an AmmoDefs line into 9 tokens: name (TEXT_SET; `"_throw_"` prefix →
  flag at +700), then float/int fields at +0x298…+0x2b8 (atof/atoi,
  one ×0.01), final computed/group token via `0x42d830` if `$`-prefixed
  else literal, TEXT_SET.
- **0x402020** `SWAT_FN_VEC8_BASE_DTOR` (caller 0x402000) — base-class
  dtor for VEC8's parent: vptr=`0x65d3a4` (`SWAT_VT_VEC8_BASE`:
  [0x402000, 0x401f90, 0x401fd0, 0x40f620, then derived slot0...]),
  conditional `0x555c80(1)` free, `0x555c50()`. Derived VEC8 vtable
  0x65d3b4 = base+0x10.
- **0x402080** `SWAT_FN_BST_INSERT` (caller 0x4015a0) — inserts a u16
  node index into the loader's BST (root at +0, nodes +8-byte stride,
  names via object table at +0x1c/+0x2a0), linking parent/child
  (`[2]`/`[3]` slots) — the builder counterpart to DATATABLE_FIND.

## Batch 17 — sweep 0x402310–0x4043b0 (animation loader + vec8 subclasses)

- **0x402610** `SWAT_FN_ANIMATION_SECTION_LOAD` — reads lines until the
  `Animation` section header (fatal `"Section [Animation] not found"`
  / `"Error reading animation data line %d"` via `0x556e70`), then per
  line: alloc → entry ctor `0x4029c0` → line parse `0x402b00` →
  BST-register (`0x4340b0`) + `SWAT_FN_VEC8_PUSH_BACK`. Cleanup via
  entry dtor `0x402a40` + `0x555aa0`.
- **0x4029c0** `SWAT_FN_ANIMATION_ENTRY_CTOR` — zeroes fields, member
  `0x555bd0(2)`, sub-vptr `0x65d3fc` at +0x18, `[0xb]=1`.
- **0x402a40** `SWAT_FN_ANIMATION_ENTRY_DTOR` — releases members
  (`0x460f90` ×5), sub-vptr reset, conditional frees.
- **0x402b00** `SWAT_FN_ANIMATION_LINE_PARSE` — sscanf
  `"%s %s %s %s %d %s %s %s %s %s %s %s"` (expects 11 conversions):
  name fields (TEXT_SET, `"0"` skipped), equality flag at +0x1c,
  **region** enum at +8 (`full`=0, `lower`=1, `upper`=2; else
  `"invalid animation region"`), **type** enum at +0xc
  (`0`=0, `run`=1, `walk`=2, `aim`=3, `abs`=4, `rel`=5; else
  `"invalid animation type"`), remaining fields follow in the tail.
- **0x4024d0** `SWAT_FN_DATATABLE_FIND_EX` — BST find variant:
  names via object-first-dword (vs +0x2a0 in 0x401350), optional
  node-index out-param. Callers: 0x42d630, 0x5e2650, 0x5eaa30,
  0x61a1f0, 0x622dc0.
- **VEC8 subclass dtors** (all step vptrs down to 0x65d3b4 and call
  `0x460f90`): `0x402310` (vptrs 0x65d390/0x65d3ac, frees [4]),
  `0x4031a0` (0x65d3d8/0x65d3f4), plus sub-object dtors `0x402fe0`
  (0x65d3fc) and `0x4030f0` (0x65d3ec) — paired-member classes around
  the animation entries.
- **0x403730** `SWAT_FN_SMARTOBJ_RESET` — release refcounted object at
  +0x10 (InterlockedDecrement → vtbl[0](1)) and smart-string at +4,
  zero +4/+8/+0xc. Many CRT-template callers (0x639xxx–0x650xxx).
- **0x4043b0** `SWAT_FN_INI_GET_STRING` — ini string getter: TEXT_SET
  key name, `0x461010` reads the value, returns the string object.
  Callers incl. engine ctor, 0x4049a0, keymap apply/reset
  (0x4400a0/0x4401e0), 0x446190/0x446530.

## Batch 18 — sweep 0x404530–0x406ff0 (engine dtor, screens, mission start)

- **0x404630** `SWAT_FN_ENGINE_DTOR_BODY` (caller slot0 0x404510) —
  engine teardown: vptr=engine, destroy WON client (+0x800) first,
  `0x42ad40`, `0x4420e0`, then ~20 member objects each `vtbl[0](1)`
  (roster sub-objects at +0x4dc via `0x436e30`, +0x734/+0x738, …).
- **0x404530** `SWAT_FN_VEC8_SUBCLASS_DTOR_C` — another vec8-family
  dtor body (vptr 0x65d4fc).
- **0x405810** `SWAT_FN_SPLASH_DIALOG_PROC` **confirmed**: WM_INITDIALOG
  stores HWND to `SWAT_G_SPLASH_HWND`, sets progress-bar range
  (item 0x414: `PBM_SETRANGE` 0x401 with 0x640000 = 0..100, pos 0);
  WM_COMMAND id 2 clears global + EndDialog(1).
- **Pause counter** at engine+0x530: **0x405950** `SWAT_FN_PAUSE_ENTER`
  (++counter; on 0→1: if state==6 sound-pause `0x55dee0/0x55dae0`,
  disable 65 channels flagged at subsystem+0xc0d0 via `0x41d3d0(i,0)`);
  **0x4059b0** `SWAT_FN_PAUSE_LEAVE` (--counter; at 0 resume sounds).
- **0x405c50** `SWAT_FN_CAPTURE_RELEASE` — clear capture slot +0x4b8,
  `ReleaseCapture()`.
- **List slot helpers** (on engine lists via `0x556070` find-free /
  `0x5560a0` set-slot): **0x406310** `SWAT_FN_LIST_INSERT` (push_back
  via `0x555d10` when full), **0x406350** `SWAT_FN_LIST_REMOVE`
  (zero slot), **0x406380** `SWAT_FN_LIST_REMOVE_RELEASE` (zero +
  destroy object).
- **0x4063c0** `SWAT_FN_ENGINE_COND_FORWARD` — if `[this+0x4c4]`
  forwards param to `0x46ece0` (world-region helper).
- **0x406520 / 0x406550** `SWAT_FN_BRIGHTNESS_UP/DOWN` (tentative) —
  field +0x778 ±10 clamped 0..100, apply via `0x55acd0(0,1,1)`, then
  `SWAT_FN_VIEW_UPDATE_VIEWPORT`.
- **0x406580** `SWAT_FN_STRING_INTERN` — BST insert-or-find over the
  engine string table (+0x740 root, +0x748 nodes, +0x75c objects):
  hit → return object; miss → alloc 8-byte string object
  (`0x431e70`), push_back, append BST node, register (`0x4a8550`).
- **Screen stack** (object at engine+0x73c: array +0x34, count +0x38):
  **0x406720** `SWAT_FN_SCREEN_STACK_OP` (push/activate transition:
  pause-enter block, drain +0x4c4 queue, software-mode branch
  `0x41ce00/0x424f60/0x41cdf0`, screen vtbl+0x58/+0x60/+0x54 calls,
  `0x54c140`), **0x4068f0** `SWAT_FN_SCREEN_POP` (deactivate top via
  vtbl+0x6c, resume previous, pause-leave at zero), **0x4069d0**
  `SWAT_FN_SCREEN_STACK_CLEAR` (pop until empty).
- **0x406a00** `SWAT_FN_START_SINGLE_PLAYER` — mission launch:
  `STATE_ENTER(0)`, path check (`[engine+4]` vtbl+0xc + mods
  registered `0x42abc0`), roster entry fields (+0x88=0/+0x84=1),
  `"player0"` object setup (`0x435b10(...,4,...)`), world init
  `0x406ff0`, then two 0x1c-byte **cloneable-base** objects
  (vptr 0x65d51c, `0x44eb80` ctor) bound to engine+0x4d8/+0x4d4 via
  vtbl+0x48 and registered (`0x4368b0`/`0x436910`).
- **0x406e30** `SWAT_FN_START_FROM_PARAMS` — param-struct variant of
  the same launch (roster fields from param[2], same two cloneables).
- **0x406ff0** `SWAT_FN_WORLD_INIT` — seed (`0x42dc90` config seed →
  `srand`, logged `"Application seed is %d"`), roster flags
  (+0xec/+0xdc), game-time reset to 0.01f, `STATE_ENTER(7)`, allocs:
  0xc14c → `0x41b4e0` (engine+0x4d4), 0x140dc → `0x45ed70`
  (engine+0x4d8, when roster active), 0x60 → `0x4491e0`
  (engine+0x770, vtbl+0x58 called, list-registered, +0x38=6).

## Batch 19 — sweep 0x4071d0–0x4093f0 (lazy data tables, stop/mission flow)

**Lazy data-table getters** on the engine object — two patterns:

- Pattern A (`0x459a30(1, "<X>DataTable", 0)` + TEXT_SET(filename) +
  vtbl+0x10(1)/vtbl+4 load): `0x4076a0` StringDataTable
  ("strings.dat", +0x7dc), `0x407750` MenuStrings ("menustrings.dat",
  +0x7e0), `0x4077c0` ConfigDataTable ("config.dat", +0x7f4),
  `0x407830` DialogDataTable ("Dialog.dat", +0x7c8), `0x4078f0`
  MapLoadDataTable ("Maps.dat", +0x7e8), `0x407950` OfficerDataTable
  ("Officers.dat", +0x7ec), `0x407ba0` CharDataTable
  ("characters.dat", +0x7f0). Optional post-load hooks gated by flag
  at +0x7f8 (`0x42a4a0`/`0x42a680`/`0x42a7f0`).
- Pattern B (`0x433c30("<X>DataTable", "<file>")` + loader call):
  `0x4079b0` Ammo ("ammodefs.dat", +0x7c0), `0x4079f0` Gun
  ("guns.dat", +0x7cc), `0x407a30` Armor ("default", +0x7d0),
  `0x407a60` Skin ("skins.dat", +0x7b8), `0x407aa0` Effect
  ("effects.dat", +0x7c4), `0x407ae0` Sprite ("sprites.dat", +0x7bc),
  `0x407b20` Camo ("camo.dat", +0x7d4), `0x407b60` MPModel
  ("mpmodels.dat", +0x7d8).
- Trivial getters: `0x407c00` → [this+0x7f8], `0x407c10` → [+0x7fc],
  `0x407c20` → [+0x7ac]. Destroy pair: `0x407710` releases the
  String + Config tables.

**Stop/mission flow:**

- `0x4071d0` `SWAT_FN_STOP_GAME` — log "Stopping game", destroy the
  +0x4d8/+0x4d4 world objects (list-remove + destroy + zero), roster
  cleanup (0x4368b0/0x436910/0x45f0e0). Callers: STATE_ENTER,
  DISCONNECT, 0x44a780.
- `0x407430` `SWAT_FN_STOP_GAME_CLEANUP` / `0x4075a0`
  `SWAT_FN_MENU_TEARDOWN` — release +0x4f8 pair, destroy +0x4c8 menu
  object (ControlDataTable unload via `0x433d80("menu.dat")`), zero
  the table fields +0x7b0…+0x7d8 (the lazy-table slots above).
- `0x407410` — tail-thunk forwarding 3 args to `0x449a90`.
- `0x4081a0` `SWAT_FN_ENSURE_MENU_SCREEN` — create Menu.dat screen
  (0x98 via `0x4b4890("Menu.dat")`) if absent, register, activate;
  push a `prompt_nosound` prompt screen once (flag +0x1e2).
- `0x408a30`/`0x408ad0` — two-string entry ctor (type=5)/dtor pair.
- `0x408b50` `SWAT_FN_DISCONNECT_TO_MENU` — STOP_GAME → STATE_ENTER(0)
  → drain screens → SET_MODE → roster reset; LAN drop →
  `"run lanlobby_con"`; shows BOOTED / LostServerConn /
  LostGameConn prompt (0x78 alloc → `0x5474c0` → screen push).
- `0x408c90` `SWAT_FN_RETURN_TO_MENU` — drain screens, SET_MODE,
  state resolution by roster/mission probes → STATE_ENTER(2/3/13/14)
  or mission reload path (`0x4548f0`, name check at 0x696558).
- `0x409070` `SWAT_FN_BUILD_DEBRIEF_SCREEN` — mission-end probes
  (`0x42e1f0/230/250`); picks CareerDebrief / CareerDead /
  CareerLoseDebrief screens by casualty state checks.
- `0x4093f0` `SWAT_FN_POST_MISSION_DISPATCH` (tentative) — probes
  mission state; world byte 3/4 → queues a 0x1c command object
  (vptr 0x65d568) via `0x55fe30`, else 0x74 alloc path `0x54c6c0`.

## Batch 20 — sweep 0x409680–0x40bee0 (smart-string core, name tables, font loader)

- **0x409680** `SWAT_FN_POSTMISSION_ACTOR_MARK` (tentative; only caller
  0x4093f0) — iterates actors via `0x430fe0`, matches byte+0xb1c
  against a 0x28-stride table at 0x6952bc, sets +0xa90 flags.
- **Vec8-subobject dtors** (one-liners, vptr step-down + conditional
  free): `0x4098d0` (0x65d4fc), `0x409980` (0x65d4f4), `0x409a30`
  (0x65d4d4), `0x40a9d0` (0x65d5bc); list dtor `0x40a120` (destroys
  ptr-list at [9]/count[0xa], special [0xe] entry, buffer [4]).
- **0x409af0** `SWAT_FN_GROWBUF_SUBCTOR` — growbuf member ctor
  (`0x555bd0(param)`, vptr 0x65d4f4); engine ctor calls both
  0x409a90 and this for its two growbuf members.
- **Smart-string core**: **0x409b10** `SWAT_FN_RMSTRING_RESERVE` —
  ensure/assign buffer (refcount byte at data[-1], small-string
  ≤0x20 inline fast path, mode byte semantics); **0x409c30**
  `SWAT_FN_RMSTRING_ALLOC` — rounded-up allocation ((n|0x1f)+2) via
  `0x555a50` + registry `0x409cb0`.
- **0x409d40–0x409e00** — block of thirteen 5-byte **forwarder
  thunks** (sample 0x409d40 tail-jumps `vtable+0x3c`): UI element
  action forwarders, one per slot. Not individually registered.
- **0x40a0a0** `SWAT_FN_NAME_TABLE_GET2` — sibling of 0x40a040 with
  arrays at +0x80/+0x128/+0x1d0; *only caller is again the bullet-hit
  handler* — the handler consults two such three-array tables.
- **0x40aa70** `SWAT_FN_NAMETABLE_DTOR` — destroys six 21-entry
  string arrays (offsets +0x17…+0x80 dwords) via `0x62a4c7`.
- **0x40a280** `SWAT_FN_ARMOR_FIND_OR_LOAD` — BST find in
  ArmorDataTable; on miss, checks `"%s\\armor.dat"` exists (engine+4
  vtbl+0xc), inserts via slot1, re-finds; fallback = default entry
  [0xe]. Caller 0x42dac0.
- **0x40ad20** `SWAT_FN_FONT_TABLE_LOAD` (tentative) — huge, poor
  decompile: interns strings, loads font descriptions
  (`"Arial 15pt WHITE Vest"`, `"Hel 11pt Tan inventory"`), calls the
  8.4 KB **0x40bee0** (not decompiled; only caller is 0x40ad20 —
  likely the font-table parser body). Font-loader pair, low priority.

## Batch 21 — sweep 0x40e000–0x40ffd0 (dualobj family, Camos parsers, nested lists)

A family of paired-member classes (vtables 0x65d5f0–0x65d734) plus more
section parsers:

- **Dual-object ctor/dtor**: `0x40e000` `SWAT_FN_DUALOBJ_CTOR`
  (vptr chain 0x65d6cc→0x65d65c→0x65d5f0, member `0x555bd0(0x14)`,
  radii max via `0x55f4b0` into +0x40/+0x44); dtors `0x40e140`
  (full), `0x40e3b0` (tail), twins `0x40e5c0`/`0x40e670`, and
  `0x40fdf0` (vptr 0x65d734, frees [0] + [6]). All end with
  `0x55fe10(this)` unregister when engine+8 exists.
- **Clone variant** `0x40e420` `SWAT_FN_CLONEABLE_CLONE2` — 0x1c-byte
  clone (vptr 0x65d568) with deep-copied buffer; caller 0x40e2f0.
- **Sub-object dtors** (one-liners): `0x40e4f0` (0x65d6c4),
  `0x40f7c0` (0x65d704), `0x40f870` (0x65d6f4); multi-member dtor
  `0x40e960` (vptrs 0x65d6e0/0x65d6f4/0x65d6fc/0x65d704/0x65d70c →
  VEC8 base). Buffer release helper `0x40e570`
  (`EM_FREE([+0x10])`, zero +0x10/14/18).
- **Section parsers**: `0x40ebc0` `SWAT_FN_CAMOS_SECTION_PARSE`
  ("Unable to read section 'Camos'": alloc entry → tokenize
  `0x46e880` → validate `0x40f3b0` → push_back `0x555d10` +
  `SWAT_FN_VEC8_PUSH_BACK` node + `0x40f920` BST insert);
  `0x40ee90` `SWAT_FN_CAMOTEX_SECTION_PARSE` (twin, validator
  `0x46dd40`, inline BST insert-or-find).
- **0x40f1a0** `SWAT_FN_WILDCARD_MATCH` (tentative) — `*`-wildcard
  matcher expanding a pattern over an entry array, writing match
  indices into objects (+0x20 fields). Caller 0x475700.
- **0x40f330** `SWAT_FN_PICK_RANDOM_BY_BYTE` — collect ≤100 indices
  whose entry byte+4 equals the key byte, return `rand() % count`
  pick. Caller 0x4396a0 (JoinRoster region — random server/player
  pick?).
- **0x40f3b0** `SWAT_FN_BST_REMOVE` — BST node removal with child
  transplant (used by Camos parser).
- **0x40f920** `SWAT_FN_BST_INSERT2` — BST insert flavor #2 (names
  at object+0; callers incl. animation loader 0x402610).
- **Nested-list helpers** over the +0x7fc table
  (`SWAT_FN_GET_FIELD_7FC`): `0x40fc70` find by name string,
  `0x40fed0` find by this+0 key, `0x40fd00` apply-on-match
  (`0x452a20`/`0x45bfe0`/`0x43a4e0`/`0x437f00`/`0x45c060`),
  `0x40fe80` first-match scan returning entry[1] via vtbl[0]
  predicate, `0x40ff60` has-space predicate (count vs capacity),
  `0x40ff80` select-by-id (+0x2c short tag, then apply),
  `0x40ffd0` cycle-to-next-selection (predicate `0x411d10`, apply
  on change).

## Batch 22 — sweep 0x410120–0x413470 (campaigns loader, dualobj subclasses)

- **Campaigns**: `0x410e40` `SWAT_FN_CAMPAIGNS_SCAN` (startup caller
  0x4049a0) — `_findfirst(".\\campaigns\\*.dat")` loop building the
  campaign list (string objects + push_back), loading each via
  `0x411450`. `0x411110` load-by-index, `0x411140`/`0x4118b0`
  open/load variants (path `".\\campaigns\\" + name + suffix`,
  open `0x55ff40`, construct vptr 0x65d7b4/0x65d7d8 objects),
  `0x410120` `SWAT_FN_CAMPAIGNS_FILE_LOAD` (per-file line parser,
  128-byte token buffers, push_back entries), `0x411720` select +
  nested apply (`0x40fd00`) + "PlayerInfoCustomCareer" string.
  Sub-dtors: triplet `0x410b30/b80/bd0` (vptr 0x65d77c),
  `0x411090` (0x65d78c list class), `0x4112f0` (0x65d7b4),
  `0x4116a0` (0x65d7d8), `0x411d00` vptr setter.
- **Engine member**: ctor `0x410d30` (startup) / dtor `0x410d60`
  (engine dtor) — member with vptr 0x65d784, sub-object chain
  0x65d73c.
- **0x410c20** `SWAT_FN_NESTEDLIST_APPLY2` (tentative) — nested-list
  match + alloc/push of matching entries.
- **0x411d10** `SWAT_FN_ENTRY_PREDICATE` — flag-inverted
  `vtable[0]()` boolean (used by CYCLE_SELECTION).
- **0x411d50** `SWAT_FN_STRING_ASSIGN_OR_EMPTY` — TEXT_SET(param or
  empty) + release helper.
- **0x411db0** `SWAT_FN_SMARTOBJ_DESTROY` — destroy *this via
  slot+4(1) + string release.
- **0x412340** `SWAT_FN_PICK_RANDOM_FILTERED` — collect ≤100 entries
  passing two predicate helpers (`0x430080`/`0x430010` on +0x1c),
  excluding a given index list, return `rand() % count` pick.
- **0x412480** `SWAT_FN_WEAPON_LINE_PARSE` (tentative) — sscanf
  `"%s %s %d %d %d %d %d %s %s %c…"` with bounds (<12, <11, <11,
  <0x29), `"0"`→empty normalization, `$`-resolve; error
  `"Invalid parameter"`. Caller 0x411ff0.
- **Dualobj subclasses**: ctor2 `0x4127e0` (vptr 0x65d828, sscanf line
  into +0x40… fields, STRING_INTERN name), ctor3 `0x413470`
  (0x65d9f0); subclass ctors `0x412f70` (0x65d898), `0x4131f0`
  (0x65d910), `0x413310` (0x65d980) all tail-call ctor2; dtors
  `0x412740`, `0x413020`, and twins `0x4129a0`/`0x413230`/`0x413350`;
  sub-dtors `0x411b20` (0x65d784), `0x411ba0` (0x65d734),
  `0x411c20` (0x65d73c), `0x412690` (0x65d818).
- **0x412de0** `SWAT_FN_SCROLL_CLAMP_ADJUST` (tentative) — clamped
  counter += param against `[vtbl+0x68() − base]` range.
- **0x4130f0** `SWAT_FN_TIMED_ENTRY_STAMP` — find-or-create entry by
  id (+0x24), stamp name (strncpy 0x20) + `timeGetTime()`; if the
  stamp slot is already set, destroy the entry instead (toggle).

## Batch 23 — sweep 0x413910–0x416f40 (chat/font widgets, dualobj variants)

- **Font singletons ×2**: `0x414790`/`0x414910` lazily create (0xa4
  alloc → ctor `0x414a90`) and refresh two global font objects
  (`DAT_006c0fd0`/`DAT_6c0fd4`); reuse path copies metrics from
  param+0x60..0x6c and sscanf-refreshes when param2 set.
  `0x414a90` `SWAT_FN_FONT_CTOR` registers seven fonts via
  `0x431e70` ("Hel 11pt blue general text", "Hel 11pt gold",
  "Hel 11pt gray general text", "Hel 11pt red ge…", …) over member
  base `0x414c80` (vptr 0x65d6cc + `0x55fdb0`). Dtor `0x414cd0`
  clears both globals and releases the font registrations.
  Member ctor helper `0x416d40` (555bd0 + vptr 0x65d6c4), also used
  by the console ctor 0x421040.
- **Chat**: `0x415860` `SWAT_FN_CHAT_APPEND` (tentative) — capacity-
  gated line append/tokenize/render into the chat list;
  `0x415ea0` formats `"NET_ME_ENTER_ROOM"` via string resolve +
  append; `0x4168f0` chat refresh/redraw (scroll reset, per-line
  font ensure `0x414a90`, append, cloneable queue `0x55fe30`).
  `0x414540` `SWAT_FN_RING_PUSH` (tentative) — 50-slot ring buffer
  push with memmove shift and string release.
- **List layout**: `0x414000` `SWAT_FN_LIST_LAYOUT_DRAW` (tentative)
  — iterates 0x128-byte entries at +0xb4 (count +0xc24), SetRect per
  entry, calls entry fn ptrs with color by state flag.
- **Scroll clamps**: `0x4144f0` (field +0x34), `0x415ef0` (field
  +0x6c) — same clamp idiom as batch 22's 0x412de0.
- **Dualobj variants**: ctor `0x414270` (vptr 0x65da58, sscanf
  `"%s %d %d %d %d %s"`, STRING_INTERN), dtor `0x414410` (string
  array release); ctor `0x415f30` (vptr 0x65db30, gold font member,
  `"%d %d %d %d %d"` sscanf, 0x101 buffer), dtor `0x4160a0`;
  ctor `0x416f40` (vptr 0x65db98, `0x4778e0` + `0x55f110` init).
  Dtor/sub-dtors: `0x413910` (twin), `0x416d60` (0x65db28),
  `0x416e00` (0x65d908), two-string dtors `0x416e80`.
- **0x4154c0** `SWAT_FN_INI_GET_STRING2` — ini getter variant used by
  the Pattern-A post-load hooks (0x42a4a0/0x42a680).

## Batch 24 — sweep 0x417000–0x41b000 (factory thunks + dualobj6 dtor)

Rizin's analysis missed most functions in 0x417450–0x41aab0; Ghidra
walk (containing-procedure probes) recovered them. The range is
dominated by **object factories** at 0x540 stride — each is
`alloc(size); return Ctor(ptr)` for a large RM class in
0x5fxxxx–0x61xxxx (products have member ctors and static-init-guarded
named members like `mTimer` / `mSelection`):

| factory | alloc | product ctor |
|---|---|---|
| 0x417850 | 0x8c | 0x5f08b0 (vptr 0x668168, "mTimer") |
| 0x417d90 | 0xf0 | 0x5f5200 |
| 0x4182d0 | 0x48 | 0x5f9890 (vptrs 0x6687f8…) |
| 0x418810 | 0x5b4 | 0x601b40 (vptr 0x668d28, "mSelection") |
| 0x418d50 | 0x9c | 0x605a50 |
| 0x419290 | 0x694 | 0x60a280 |
| 0x4197d0 | 0xa0 | 0x60e440 |
| 0x419d10 | 0x514 | 0x615420 |
| 0x41a250 | 0xfdc | 0x6178f0 |
| 0x41a4f0 | 0xfdc | 0x617b00 |
| 0x41a790 | 0xfdc | 0x617d10 |
| 0x41a8d0 | 0xbc | 0x6182d0 |
| 0x41af10 | 0x60 | 0x619aa0 (vptr 0x66a7d4) |
| 0x41aff0 | 0x60 | 0x619bb0 |

Registered as `SWAT_FN_FACTORY_<addr>`. Product-class identities are
a future dig (sampled: "mTimer"/"mSelection" named members).

Other functions in range: `0x4170e0` `SWAT_FN_DUALOBJ6_DTOR`
(dualobj6 teardown: 0x65db98 → … → 0x65d6cc + unregister),
`0x417400` `SWAT_FN_TWOSTRING_DTOR6` (460f90 ×2 + vptr 0x65d56c),
`0x41aab0` `SWAT_FN_MULTI_VPTR_RESET` (sets seven sub-vptrs to
0x65d56c, main vptr 0x65dcdc).

## Batch 25 — sweep 0x41b0f0–0x41ec80 (world/session, actors, vec helpers)

This range is live game logic (world object at engine+0x4d4):

- **World object**: ctor `0x41b4e0` `SWAT_FN_WORLD_CTOR` (0xc14c,
  vptrs 0x65e140/0x65e22c, `+0x88` u16 = 0x721 — port/flags seed),
  dtor `0x41b640`, cleanup parts `0x41b730` (called by STOP_GAME and
  mission-start paths), `0x41b780` `SWAT_FN_MISSION_START_SEQUENCE`
  ("swt_start"/"char_start" loops over string tables), blob attach
  `0x41b950` and join step `0x41bf40` (both UndefinedFunction-named
  gap finds; blob append + list register), blob init wrapper
  `0x41c2b0` (zero buffer fields, chunk 0x80, `SWAT_FN_BLOB_APPEND`).
- **Entity spawn**: twins `0x41ca60`/`0x41cb80` + by-name
  `0x41cca0` — alloc 0x88 (`0x4310a0` ctor), create-by-type
  `0x459a30`, unknown type → log "Ignoring unknown entity type %u",
  GameEventSender registration (`0x434780` IS_KIND_OF check,
  `0x42c0a0`, 1000 ms stamp `0x4347c0`). Roster unlink `0x41c9d0`.
- **World tick** `0x41ce10` `SWAT_FN_WORLD_TICK` (tentative) — screen
  clear + list release + actor iteration (`0x430fe0`) + vec math.
- **Vec helpers**: `0x41d380` add-scalar, `0x41e950` sub,
  `0x41e980` length (empty decompile — ST0 return lost),
  `0x41e9c0` assign w/ dirty-check, `0x41e9f0` u16-pair copy,
  `0x41d890` 10-byte copy. Channel flag setter `0x41d3d0`
  (byte at +0xc0d0+idx + world notify `0x499730`).
- **Actor queries**: predicate filter `0x41dd10` (kind byte+0xaf4
  gate, per-type tests), find-by-name+id `0x41df20`, find-by-kind
  `0x41df90`; movement step `0x41e240`, integrate `0x41e500`
  (type-switch with predicate `0x411d10` gate), LOS segment cache
  `0x41e890` (bidirectional segment match in global table
  0x6c2f96/0x6c3390).
- **Table finds**: twins `0x41b1b0`/`0x41b240` (0x10-stride entries,
  parent-chain fallback `0x41b2d0` recursive), upsert `0x41b0f0`
  (5-dword entries keyed by string), apply-all `0x41b340`,
  entry5 ctor `0x41b390`, vtbl+0x24 forwarder `0x41b3c0`.
- **Actor object**: ctor `0x41ea10` (vptr 0x65e2a0, TEXT_SET name,
  `0x44eed0` alloc), dtor `0x41eb90`; timed action `0x41ec40`
  (`0x433810` schedule), periodic updater `0x41ec80` (throttled by
  +0xb4 interval, `0x44f7d0`/`0x44f170` work calls).
- Wheel-net thunks `0x41b900` (code 0x2d) / `0x41d670` (code 0x11)
  forward to `SWAT_FN_WHEEL_CLIENT_SEND`; world forwarders
  `0x41cdf0`/`0x41ce00` (vtbl+0x54/+0x58 on [this+0xc0b0]);
  sub-dtors `0x41bef0` (0x65e234), `0x41e0b0` (0x65e288),
  `0x41e140` (0x65e22c); `0x41e1a0` forward to `0x472530`.
- `0x41d5d0` `SWAT_FN_GATHER_STRINGS` — concatenates list strings
  into global buffers (0x6c1f54/0x6c1754) and publishes via `0x55e690`.
- `0x41d400` `SWAT_FN_MESH_RESOLVE` (tentative) — string→mesh lookup
  (`0x42d810`) + member ctors + create/push.

## Coverage caveat — analyzer gaps

Rizin project analysis misses whole regions (notably most of
0x417450–0x41aab0 in Batch 24, plus 0x41b950/0x41bf40 in Batch 25);
Ghidra also misses unreferenced entry-adjacent functions. Gap finds
by containing-procedure walk:

- **0x401000** `SWAT_FN_VEC8_SUBCLASS_CTOR` — first function in
  `.text` (SEH frame, alloc 0x38, vptr chain 0x65d3b4 → sub-objects
  0x65d3ac/0x65d3a4 → 0x65d390, root index 0xffff, +0x34=1). The ctor
  for the class whose dtor is `SWAT_FN_VEC8_SUBCLASS_DTOR_A`
  (0x402310). No callers — likely a static/global initializer
  referenced only from CRT init tables. Neither analyzer created a
  procedure here; found by raw-byte inspection + forced `af`.
- **0x41bf20** `SWAT_FN_SUBOBJ_SCALAR_DTOR_65E234` — scalar-deleting
  wrapper for dtor body 0x41bef0 (vptr 0x65e234), missed by Rizin.

Sweep method note: when a range looks sparse in Rizin's `afl`, verify
with a Ghidra containing-procedure walk before concluding it's data.

## Batch 26 — sweep 0x41f2f0–0x421890 (physics, console object)

- **Collision/LOS**: `0x41fcc0` `SWAT_FN_COLLISION_RESOLVE` ("Limiting
  collision detection rec…" log; self-recursive; radii default
  0x4cbebc20 float bits), sweep `0x41fb60` (per-actor position-delta
  ≥0.001 → resolve; byte+0x334==2 capsule test), segment cache
  lookup `0x4200f0` (twin table view of `SWAT_FN_LOS_CACHE_LOOKUP`),
  blend weights `0x4201d0` (complementary pair weights from +0x184
  fields, random tie-break), raymarch steppers `0x420320`/`0x420460`
  (trace-step loop advancing by radius−dist+0.001).
- **Vec3 kit**: `0x420b30` add-assign, `0x420b60` scale-out,
  `0x420bc0` distance, `0x420c00` normalize-in-place.
- **Actor physics**: step `0x420590` (trace + normalize + scale +
  random), move variant `0x420c50` (2304.0 teleport threshold →
  collision resolve).
- **Console object**: ctor `0x421040` `SWAT_FN_CONSOLE_CTOR` (0x107c:
  font base, 512-entry ×4B array construct at +0x20d with elem ctor
  `0x4022d0`/dtor `0x460f90`, members 0x65e440/0x65e438, vptr
  0x65e3d0), dtor `0x421240`, render lines `0x4214a0` (ring list at
  +0x34, scroll offsets +0x828/+0x830, separator draw), key dispatch
  `0x421890` (engine vtbl slots 8/9 callers; table at +0x834 indexed
  by (param3*0x100+param1) → `SWAT_FN_CONSOLE_EXECUTE`).
- **Forwards**: `0x41f2f0` (vtbl+0x24/+0x30 on [+0x7c] + post-check
  `0x439340`/`0x4368e0`), `0x41f350` (vtbl+0x28). Throttled
  dispatcher `0x41fa20` (type 0x58 + time-window gate → `0x433810`
  schedule; same scheduler as `SWAT_FN_TIMED_ACTION`).
- Dtor one-liners: `0x41fab0` (0x65e38c), `0x4211c0` (0x65d784).

## Batch 27 — sweep 0x422aa0–0x425260 (bindings, string map, UI broadcasts)

- **0x422aa0** `SWAT_FN_EXEC_SCRIPT_FILE` — resolves a file via the
  file manager ([engine+4] vtbl+4), missing → `"%s - file not found"`
  console print; else executes each line via `SWAT_FN_CONSOLE_EXECUTE`.
  Callers incl. keymap reset 0x4400a0.
- **0x422e50** `SWAT_FN_BINDING_SET` — name→object table at
  +0x1038/+0x103c: set value (TEXT_SET ×2) or destroy entry when
  value empty.
- **String map pair**: `0x4231e0` `SWAT_FN_STRINGMAP_FIND` (search
  +0x1050 keys, miss → insert `0x423260`, return value string from
  parallel +0x1068 list); `0x423260` `SWAT_FN_STRINGMAP_UPSERT`.
- **0x4244b0** `SWAT_FN_LOOKAT_COMPUTE` (tentative) — flag-gated
  vec-delta log between engine object +0x3a4 and param fields.
- **0x424c90** `SWAT_FN_OPEN_WITH_SHELL` — `ShellExecuteA` in cwd,
  returns success byte.
- **UI broadcasts** over the element list (`this+4` array, `this+8`
  count): `0x424f30` vtbl+0x4c forward-order (frame subtick A);
  `0x424f60` vtbl+0x60 reverse-order (subtick B — called from
  FRAME_UPDATE and SCREEN_STACK_OP); short-circuit dispatchers
  `0x424f80` (→`0x409d60` mousemove), `0x424fd0` (→`0x409da0`),
  `0x425020` (→`0x409d90`); two-param broadcasts `0x4250c0`
  (vtbl+0x40, caller engine key slot8), `0x425110` (vtbl+0x44,
  caller slot9), `0x425160` (vtbl+0x48); void broadcasts `0x4251e0`
  (vtbl+0x58), `0x425210` (vtbl+0x54).
- **0x425260** `SWAT_FN_TEXT_LAYOUT` (tentative) — string measure/
  layout into a RECT via font metrics (`0x55f520`, `0x568710`).
- Sub-dtors: `0x424e00` (0x65e438); two-string dtors `0x424e80`.

## Batch 28 — sweep 0x425780–0x4278f0 (file managers, SCI messages)

- **File-manager subsystem** (startup path): `0x427390`
  `SWAT_FN_FILEMGR_BUILD` (caller 0x4049a0) — exe-dir path build
  (trailing backslash fix), allocs, opens via `0x4278f0`
  `SWAT_FN_FILEMGR_OPEN` (findfirst `0x62ae5f`, register `0x5688c0`/
  `0x568ae0`), registers dirs via `0x427670`
  `SWAT_FN_REGISTER_SEARCH_DIRS` (strtok on `","`, trim, trailing
  backslash strip; clears + re-adds the search list, then teardown
  calls `0x4075a0`/`0x407710`/`0x55df70`/`0x55e310`).
- **0x426650** `SWAT_FN_SCI_MESSAGE_PARSE` — Sierra SCI message-file
  parser: line reader via vtbl+0x28 (2999 chars), state field +0x50
  (EOF→5), formfeed/`"SCI Message Editor"` header skip, per-line
  sscanf into message entries. Caller 0x425ac0. (SWAT 3 dialog text
  uses SCI message resources.)
- **0x425780** `SWAT_FN_COMPOSITE_KEY_FIND` — sprintf-composed key
  (`"%s%s%s%s"`) BST lookup returning object + index out-param.
- **0x426ca0** `SWAT_FN_BST_FIND_INDEX` — BST find returning u16
  index or −1 (names at object+4).
- **0x426bc0** `SWAT_FN_DIALOG_LINE_CHECK` (tentative) — last-char
  `'!'` test on a name string (dialog priority marker?).
- **0x427140** `SWAT_FN_INDEXED_STRING_COPY` — bounded copy of
  list[idx] string to caller buffer.
- **Startup members**: ctor `0x427190` (two `0x555bd0(0x14)` members,
  vptrs 0x65e4a0/0x65e498/0x65e490, root u16 0xffff) — called from
  engine-startup 0x4049a0; dtor `0x4272d0`. Ctor `0x426f80`
  (vptr 0x65e488) / dtor `0x427030`.
- **Dtors**: big list dtor `0x425900` (0x65e454 chain, nested list
  `0x55e250` per entry), `0x426ad0` (0x65e480), clear helper
  `0x426b80`, sub-dtors `0x426c20` (0x65e480), `0x426d70` (0x65e468),
  `0x426e60` (0x65e470), two-string dtors `0x426ee0`.
- `0x426f40` (8 bytes) has no Ghidra procedure (mid-function/thunk) —
  noted, not registered.

## Batch 29 — sweep 0x429290–0x42cfb0 (mod applicators, entity list, mission params)

- **Mod-file applicators** (Pattern-B post-loads from Batch 19):
  `0x42a200` ammo, `0x42a260` camo, `0x42a2c0` mpmodels, `0x42a320`
  guns, `0x42a380` skins, `0x42a3e0` effects, `0x42a440` sprites,
  `0x42a7f0` config — each walks the mod-source list
  (this+0x38/+0x3c), finds `"mod<file>.dat"` via source vtbl+4, loads
  it into the table (vtbl+8), releases the handle. Pattern-A
  variants `0x42a4a0` (strings) / `0x42a680` (menustrings) use
  `SWAT_FN_INI_GET_STRING2` + `0x46d890`. Generic:
  `0x42ab60` `SWAT_FN_MOD_FILE_APPLY` (filename param).
  Items variant: `0x42a850` → `0x42a8b0` `SWAT_FN_ITEMS_SECTION_PARSE`
  (reads until `Items` header, allocs entries `0x494510`, BST-registers).
- **Entity list** (0x1000-slot pointer array, count at +0x1001
  dwords, mode at +0x1002): ctor `0x42bf50` (vptr 0x65e4e0; world
  ctor builds three), dtor `0x42bfe0`, add `0x42c030` (free-slot or
  append; full → `"Entity list is full"` fatal), set-at `0x42c0a0`,
  remove-at `0x42c0f0`, remove-by-value `0x42c120`, index-of
  `0x42c160`, name-find-from-cursor `0x42c190` (returns entry+0x34
  object), plus per-entry broadcast helpers `0x42c210`
  (gated `0x4711b0`), `0x42c270`, `0x42c2b0`, `0x42c360`, `0x42c3a0`,
  `0x42c3e0`, `0x42c420` (gated `0x4711d0` → `0x431350`), gather
  `0x42c4b0`, two-phase sweep `0x42c2f0` (431450 → ACTOR_SWEEP →
  431490).
- **Roster activate/deactivate**: `0x42acc0` (BST index → entry,
  roster+0xc4 = entry, `0x55b2d0(1, entry+0x78)`; miss → NULL +
  `0x55b2d0(1,0)`), `0x42ad40` (deactivate).
- **Params parsers**: `0x42b800` (sscanf `"%s %s %s"`, '(' section
  check, `"invalid parameters"` / `"no parameters section…"` errors),
  `0x42cbb0` (sibling mission-params parse with trim/resolve).
- **Misc**: mission-name matcher `0x429290` ("Mission_Main" compare
  loop; wrapper `0x429470` = GET_FIELD_7F8 + it, callers incl.
  `0x42d830` string resolve), BST numeric insert `0x42b060`
  (short-key compare), find-or-error `0x42c650` (`"%s entry %s not
  found"` → default [9]), indexed getter `0x42b320`, BST find `0x42b260`,
  string-id resolve `0x42b9c0` (tentative), u16×4 init `0x42be30`.
- **0x429490** (3366 bytes, 22k decompile units) exceeded fetch caps —
  unmapped, registered tentatively as `SWAT_FN_BIG_FN_429490`.
- Sub-dtors: `0x42ae50` (0x65e4a8), `0x42af00` (0x65e498),
  `0x42af80` (0x65e490), `0x42bdd0` (0x65e4d0), `0x42ce80`
  (0x65e508), `0x42cfb0` (0x65e4f8), `0x42beb0` subclass dtor,
  `0x42bf50`-pair `0x42bfe0` above; two-string dtors `0x42afe0`.

## Batch 30 — sweep 0x42d010–0x42fda0 (config getters, facades, state predicates, colors)

- **Config value getters** via finder `0x56af20` (key → entry, value
  string at +4, empty sentinel on miss): `0x42d270` string (+found
  out-flag), `0x42d2b0` int, `0x42d300` float, `0x42d360` float
  variant, `0x42d400` multi-out. Plus `0x42d230`/`0x42d250`
  bounds-checked indexed getters.
- **Table facades** (GET_TABLE(); forward): skin `0x42d530`
  (→461240) / `0x42d550` (→443ca0), char `0x42d570` (→443be0),
  direct `0x42d590` (→465f10), `0x42d5b0` (→443ca0), `0x42d5d0`
  (→55e060), bool `0x42d5f0` (→465f10 out-flag), datatable-find-ex
  `0x42d630`, `0x42d650` (→443ca0); effect `0x42d7f0` (→BST find-or-
  default 42b260) / `0x42d810` (→indexed getter2 42b320); mapload
  `0x42d970` (→443ca0) / `0x42d990` (→448400); officer `0x42d9c0`
  (→44fea0); sprite `0x42da60` (→443be0) / `0x42da80` (→443ca0);
  ensure-only `0x42daa0` (ammo) / `0x42dab0` (camo) / `0x42dae0`
  (gun); gun `0x42daf0` (→443be0) / `0x42db10` (→443ca0); dialog
  `0x42db30` (→composite-key find 425780). Armor facade
  `0x42dac0` = GET_ARMOR + FIND_OR_LOAD.
- **Mod-aware table loaders**: `0x42d670` AnimDataTable, `0x42d6f0`
  TransDataTable, `0x42d770` ScriptDataTable, `0x42d9e0`
  ItemDataTable — exists-check (`0x433b70`) then create
  (`0x433c30`), `"mod%s"` fallback filename, delegates
  (`0x407c0…` tail truncated in heads).
- **Localized/config getters**: `0x42d860` (MenuStrings resolve +
  TEXT_SET), `0x42d900` (Config float with default).
- **World trace forwards**: `0x42db80`/`0x42dbb0` → world-obj
  ([engine+0x4f4]+0x60) vtbl+0x34/+0x38 (the raymarch steps' traces).
- **State predicates/getters** (engine/roster fields): mode checks
  `0x42e080` (engine+0x244≠3), `0x42e2e0`/`300`/`320`
  (roster+0x44 == 3/2/0), flag bits `0x42e0a0` (&2), `0x42e0c0`,
  `0x42e0e0`, `0x42e100` (&1), roster getters `0x42dc70` (name),
  `0x42dc90` (seed +0xa8), `0x42e1f0` (+0x88 active), `0x42e210`
  (+0x8c), `0x42e230` (+0x33c), `0x42e360` (+0x84), engine getters
  `0x42dcb0` (+0x79c), `0x42e120` (+0x554), `0x42e130` (+0x558),
  `0x42e140` compound, `0x42e170` mask test (+0x66c&param),
  `0x42e190` (+0x53c), `0x42e1b0` (+0x684), setter `0x42e1e0`
  (+0x3c8), `0x42e250` (table obj byte+0x1c==1), `0x42e2c0`
  (+0xe4==1 packed).
- **World-chooser forwards**: `0x42e610`/`0x42e670` pick
  [engine+0x4d4]+0xc13c vs [engine+0x4d8]+0x14094 by world-null
  (mission vs menu context); guarded world forwards `0x42f1b0`
  (→5f3120 if +0x14088), `0x42f330` (→5f9c00 if +0x1408c);
  client-obj guards (`DAT_006c9888`) `0x42ebb0`, `0x42f740`,
  `0x42f760`, `0x42f780`, `0x42f7a0`, `0x42f7c0`, predicate
  `0x42fbd0`.
- **Files/textures**: exists-or-append-ext `0x42dcc0`, bitmap
  resolver `0x42dd70` (".bmp" append), texture ensure `0x42de30`/
  `0x42dea0`, `CreateTexture %d` maker `0x42def0` (counter
  0x69a690), textured quad `0x42dfa0` (intern + draw).
- **Colors**: enum→name `0x42fd20` (purple/green/yellow/ltblue/
  copper/pstlgreen/ltgray…), name→RGB floats `0x42fda0` (purple →
  {0x3f1c28f6, 0x3eeb851f, 1.0}…), actor-state color name
  `0x42fc10` (mode2 + byte+0xd6c==1 → "green"…), color packer
  `0x42f4f0` (bytes from +0xb08 fields → `0x6066660`).
- **Stats counters**: inc-max `0x42e980`, TraceRay counter bump +
  actor find `0x42ebd0` (DAT_6c0d90/94/98 accumulators from
  FRAME_UPDATE's stats), gated init `0x42e6b0`, mission cleanup
  `0x42e9a0`, pair validation `0x42eb10`, string collect
  `0x42ec40`, key/value parse `0x42ecb0`, create-by-type `0x42eed0`,
  segment helper `0x42f390`, big query `0x42f560`, cmd parse
  `0x42f800`, pack helper `0x42e520`, forwards `0x42e380`,
  `0x42e3b0`, `0x42e3d0`, `0x42e3f0`, `0x42e4a0`, `0x42e4c0`,
  `0x42e4e0`, `0x42e500`, `0x42f370`, `0x42f540`, name/float getters
  via `0x43a800` (`0x42e410`/`0x42e460`), table getters
  `0x42dc20` (dual vec3 out), default-string index `0x42dbf0`,
  stringmap forward `0x42dc00`, vptr reset pair `0x42f6d0`.

## Batch 31 — sweep 0x430010–0x433fb0 (entity iterators, font/text, table factory)

- **Prefix classifiers**: `0x430010`/`0x430080` — 2-char strnicmp
  chains over DAT_0069a868… returning enum indices (actor/name
  prefix classification).
- **Actor iterators** (world lists via `0x4728xx` next-fns, gated by
  `engine+0x4d8` presence): find-first variants `0x430790`,
  `0x430830`, `0x430880`, `0x4308e0`, `0x430940`, `0x4309b0`
  (predicates `0x434780`/`0x4347c0`/`0x434750`+strcmp), nearest
  `0x430b40` (dist test via `0x46f550`, 1e8 sentinel), nearest-by-
  pos `0x430c80` (squared-distance min), init-iterate twins
  `0x430cf0`/`0x430e40`, thunk `0x430f90`, find-by-id/class
  `0x430fa0`/`0x430fe0`/`0x431020`. Slot predicate `0x4300f0`
  (id<10 + field+0x14 nonzero).
- **Physics touch**: `0x430130` (get obj `0x443ca0`, texture
  `0x55db90`, conditional `0x430320`), `0x4302a0` wrapper,
  `0x430320` apply (velocity/timeout setters `0x55de00/20`,
  `0x55df20`), micro-forwards `0x430450` (→55deb0),
  `0x430470` (bool 55df40==0), `0x430490` (→55de50), get-or-create
  `0x4304b0` (55df40→55de70). Stats bump `0x4304e0` (TraceRay
  counters DAT_6c0d9c/a0/a4 + find `0x55e860`).
- **World forwards**: `0x430620` (guarded TEXT_SET + `0x499d30`),
  `0x4306c0` (→55e9a0), getter `0x430720` (world+0xc114), chooser
  `0x430770` (472920 vs 472880 by world presence).
- **Entity base**: ctor `0x4310a0` (0x88, three `0x555bd0(0x14)`
  members vptr 0x65e5b0, main 0x65e5ac), dtors `0x4311e0`
  (0x65e5ac chain) / `0x431160` (0x65e5b8), release `0x4312c0`
  (--[+0xc] → destroy at 0), push-or-add `0x4312f0` (555d10 →
  ENTITYLIST_ADD), `0x431320` (push or `0x460c00`).
- **Entity forwards** on [this+0x34] sub-object: `0x4313d0`
  (+0x14 + collect), thunks `0x431420` (+0x18), `0x431430` (+0x1c),
  `0x431440` (+0x28), `0x431490` (+0x24), `0x4316d0` (+0x4c);
  broadcasts over [+0x70] list `0x431450` (+0x1c(…,1) then +0x20),
  `0x431570` (+0x1c(…,0) then +0x44); id==65000 specials
  `0x4314a0`/`0x4315b0` (→`0x471110` + refresh), plain `0x4314e0`
  (→471110), `0x431500` (→471070(p,10,p,3)); dual-path apply
  `0x431350`; target-name set `0x431390` ("TargetName" ini →
  strncpy +0x12, vtbl+0x10); timestamped refresh `0x431520`/
  `0x431650` (vtbl+0x40 + timeGetTime stamp +0x38 + collect);
  u16-pair init `0x4316f0`, 4×u16 copy `0x431720`.
- **Data-file loop** `0x4319b0` (tentative; 3000-char line reader
  core), linear name find `0x431b70` (entry+0xc), params parse
  `0x431cb0` (sscanf 4 tokens → `0x44d2a0`).
- **Font/text system**: load `0x431e70` (alloc 0x1824, TEXT_SET name,
  create `0x55f110`, build metrics `0x431fa0`), reload `0x431f10`,
  release `0x431ef0`, glyph metric getters `0x431f40` (+0x18 table)
  / `0x431f70` (+0x1c), width measure `0x432920`, layout engine
  `0x4329b0` (word-wrap), draw cores `0x432410`/`0x432600` with
  wrappers `0x4323d0`/`0x4325b0`, segment draw `0x432b60`/`0x432c00`,
  getters `0x432b20` (+8) / `0x432b30` (rect via `0x55f4b0`),
  thunk `0x432990`.
- **Table factory**: exists-check `0x433b70`, create-or-find
  `0x433c30` (459a30 create + TEXT_SET file + load + push + BST
  insert), unload-by-name `0x433d80`, loaded-tables report
  `0x433f50` ("Loaded game data tables:…"), BST insert `0x433fb0`.
- **Scheduler**: enqueue `0x433810` (timed-action list insert used
  by TIMED_ACTION/THROTTLED_DISPATCH), conditional forwards
  `0x433980` (vtbl+0x18 test → +0xc else fallback obj),
  seq-numbered `0x4339c0`/`0x433a30` (short counter at +100 →
  `0x450de0`/`0x44f970`), dual forward `0x433aa0`, can-continue
  `0x433ad0`.
- **Base/sub dtors**: `0x432d20` base ctor tail (65d6cc),
  `0x432de0` subclass dtor (65e5e0: destroy members + 2 releases),
  refcounted setters `0x432ed0` (triple), `0x432f90` (+0x78),
  `0x432fc0` (+0x7c), `0x432ff0` (+0x80); sub-dtors `0x431770`
  (0x65e5b8), `0x4318a0` (0x65e5c0), `0x431df0` (0x65e5d4);
  two-string dtors `0x431c50`, `0x412410`-family.

## Batch 32 — sweep 0x4340b0–0x436e30 (spawn registry, join entries, gun stats)

- **Node helpers**: ptr getter `0x4340b0` (nodes+idx*8), set
  `0x4340d0` (grow via vtbl+4, store pair, count=max), name/id
  getters `0x434730`/`0x434740`/`0x434750` (+0x12 name), name setter
  `0x434760` (strncpy 0x20), linked-list contains `0x4347c0`,
  conditional destroy `0x4347f0` (type1 → `0x460a60` else roster
  unlink `0x41c9d0`), special-id dispatch `0x4341f0`
  (0xfde9→vtbl+0x34, 0xfdea→vtbl+0x3c), log helper `0x434160`
  ("Client %s" / "Server entity %s: %s").
- **Spawn-class registry**: init `0x4342e0` (one-time DAT_6c3878
  guard; fills table at 0x69a93c with ctor/name pairs incl.
  "trigger"), count-walk `0x4345a0` (collect ≤100 via vtbl+4 chain).
- **JoinPlayer/entry**: reset `0x4351e0`, ctor `0x435430`, dtor
  `0x4354b0`, configure `0x435b10`, assign-from-packet `0x435db0`,
  copy-assign `0x435ee0`, big apply `0x435580`, big setter
  `0x435210`. Roster-entry dtor `0x436c30`, reset `0x436e30`.
- **Gun stat setters** (GunDataTable `0x443ca0` lookups, type==2
  field pair +0x30/+0x40 vs +0x2c/+0x3c): select A `0x436070`
  (store +0x40, clamp-apply via `0x436100`/`0x4361b0`), select B
  `0x436260` (store +0x46, via `0x4362f0`/`0x4363a0`); dimension
  setters `0x436450` (w: clamp 1..0x13, partner sum ≤0x14),
  `0x4364d0` (clamp 1..10), `0x436530` (h); apply-to-entry
  `0x4365b0` (MPModel table index → fields by roster mode);
  camo setter `0x436840` (index → CamoDataTable name TEXT_SET).
- **Refcounted setters**: `0x4368b0` (+0x28), `0x4368e0` (+0x2c),
  `0x436910` (+0x30), `0x436940` (+0x34) — release/addref pattern.
- **Buffer copy** `0x436970` (count<<5 alloc + memcpy from param+0x50),
  string find in 0x20-stride buffer `0x4369c0`.
- **0x4349a0** (2107 B) — big unmapped function between IS_KIND_OF
  and the entry setters; registered tentatively.
- Global destroy `0x434980` (DAT_6c3abc vtbl[0](1) + zero).

## Batch 33 — sweep 0x4371e0–0x439d90 (roster entries, briefing, screens)

- **Roster entry ops**: copy-from-packet `0x4371e0` (10-dword block +
  2 TEXT_SETs, adjusted u8/u16 fields), apply-from-packet
  `0x4377e0` (ushort packet: 3 strings, flag bytes/bits, mod-list
  `0x437510`, blob `0x438500`, sublist rebuild `0x4376a0`),
  copy `0x437d10` (entry copy incl. sublist via JOINENTRY_COPY),
  set-current `0x437380` (entry+0x304 from param[4], buffer rebuild),
  create-from-packet `0x4396a0` (alloc 100 → JOINENTRY_CTOR, packet
  field getters `0x470890`/`0x452180`/`0x4523e0`, configure
  `0x435b10`), register `0x439490` (push + index store +
  GUN_APPLY_ENTRY + net refresh), unregister `0x439540` (destroy +
  slot −1 + reselect first-flagged), remove+destroy `0x439a60`,
  set-field `0x439be0` (mode-based gun apply), activate-by-index
  `0x439d90` (current DAT_6ca708 switch), sweep `0x437970`, prune
  `0x437c20` (remove flagged, rebuild counts, refresh).
- **Validate-all** `0x4374d0` (every +0x58 entry passes
  `0x4476e0`), sublist rebuild `0x4376a0` (free buffer, per-entry
  alloc+configure+push, 0x22 stride).
- **Mission init** `0x437f00` (tentative) — sets +0x104 index,
  `0x452c90(0/1)` pair, screen/text setup calls.
- **Briefing**: parse `0x4387c0` (line tokenizer, alloc+push entries,
  apply `0x438f90`), render `0x438a40` (GET_FIELD_7FC table walk with
  `0x461010` separator strings), screen next/prev `0x438b40`/
  `0x438d90` (index wrap at screen count +100, `0x452cb0`/`0x452c90`
  screen ops), apply-text `0x438f90`.
- **Getters**: subobj field+8 `0x438460`, objectives string
  `0x438470` (lazy StringDataTable "objectives.dat" global
  DAT_6c3abc, fallback resolve), dual-string `0x438790`,
  dual-field `0x4392f0` (+0x118/+0x11c by param), entry finders
  by field+0x14 (`0x439310`), +0xc (`0x439380`), +0x18
  (`0x4393c0`), +0x38 (`0x439400`), by name (`0x439440`).
- **Blob seq appends**: `0x438500` (type 0x24, global seq
  DAT_69aab8++ + engine short ++), `0x4385d0` (type 0x28 +
  `0x465800` send) — net command packet builders.
- **Ini getter III** `0x439240` (this-string + param2 lookup).
- Conditional text/forward `0x438720`, entry init2 `0x438750`
  (TEXT_SET + sublist rebuild from +0x80/+0x84).

## Batch 33 — sweep 0x4371e0–0x43bac0 (roster slots, clamps, packet build)

- **Slot pickers/validators**: slot picker `0x43a320` (mode 0/2 scan
  0..9 or 5..9), team-count recompute `0x43a380` (slots with
  byte+0x56==0; net refresh on change), slot label `0x43a440`
  ("OPS_SLOT_AI" localized fallback).
- **Entry queries by slot** (entry+0xc key): exists `0x43a750`,
  mpmodel object `0x43a790`/`0x43a800` (via u16+0x52),
  name `0x43a860`, camo object `0x43a8b0` (via u16+0x54), field+4
  w/ fallback `0x43a920`, field+8 `0x43a970`, stats copy-out
  `0x43a690` (8 u16 fields +0x40…), screen name `0x43a9b0`
  (GET_FIELD_7FC table). Subtype label `0x43a4e0`
  ("OPS_GAMESUBTYPE_SCENARIO"/"STANDARD").
- **Sync sweep** `0x43aa00` (actor iterator + roster-mode checks).
- **Bitfield unpack** `0x43acd0` ([this+0x2fc] → 4 flag bytes).
- **Paired clamp adjusters** (fields +0xf0/+0xf4, sum ≤ 0x1e via core
  `0x43ae00`): `0x43ad10`, `0x43ae50`, `0x43af40` (negate-toggle),
  `0x43afd0`, `0x43b0c0`, `0x43b1b0` (negate). Single-field clamps:
  +0xf8 setter/inc/dec/negate (`0x43b240`–`0x43b2f0`, range
  0..0x78), +0x100 ±1 (`0x43b330`/`0x43b360`, 0..100),
  +0xe0 inc/dec w/ wraps (`0x43b390`/`0x43b3c0`).
- **Mode setter** `0x43b4a0`: [this+0x44]=param; mode 0 → clear via
  `0x437f00(-2)` unless `0x42e250`, modes 1–3 → `0x437f00(-1)`,
  mode 3 → [+0xe0]=1. Mode validator `0x43b400`, gun-validity
  `0x43b450`, find-with-fallback `0x43b500`.
- **Packet pack/unpack**: entry→packet fields `0x43b590`,
  entry→this copy `0x43b660` (3 strncpy + fields via `0x43b590`),
  roster packet build `0x43b910` (type word **0xc** — matches
  FIND_OR_CREATE's packet type — 3 strings, byte diffs), apply
  wrapper `0x43ba70` (u16 tag or 0x7fff sentinel).
- **0x43bac0** (5825 B, 33k decompile units) — unmapped, registered
  tentatively.

## Batch 34 — sweep 0x43d190–0x43ee60 (name dispatch, roster purge, layouts)

- **Name→handler dispatch** `0x43d280` `SWAT_FN_NAME_DISPATCH` —
  linear search over stacked {name, fn} pairs ("status"→0x43d3f0,
  "scene"→0x43d490, "players"→0x43d4c0, …), registers via
  `0x483fe0` on match.
- **Roster purge** `0x43e160` — with net client present
  (`DAT_006c9268`), removes entries whose sub-object fails the
  `vtbl+0x10(client)` test (unregister `0x555f30`, pair-release
  `0x43d940`, free), then roster-entry dtor sweep
  (`0x436c30` + `0x43f410`).
- **List removals**: by-id `0x43d730` (entry+8 match → unregister +
  pair-release + free), by-field[2] `0x43d960` (twin), member-pair
  release `0x43d940`, current-index clear `0x43ee60`
  (idx at +0x30, list +0xc3c, high-water +0x38 adjust).
- **Layout draw variant** `0x43e760` — entries at +0xc0 (count
  +0xc30), color chosen by param flags (+0x94/+0x98) from
  [+0x4c]/[+0x54]/[+0x50].
- **Dualobj ctor #4** `0x43d9c0` (vptr 0x65e7d4 via 0x65d65c
  intermediate, member ctor `0x43d1d0`, tokenizer `0x46e5f0`),
  ctor tail `0x43d1d0` (vptr 0x65e75c, callback slot LAB_43d460),
  resetter `0x43d190`, indexed getter `0x43d1b0`.
- **Predicate/count pair**: `0x43d350` (entry+0x300 gate + callback
  [this+0x1c]) / `0x43d390` (count of passers).
- Sub-dtors: `0x43d220` (0x65e764), `0x43d550` (0x65e750),
  `0x43d5d0` (0x65e748), `0x43d6b0` (0x65e764), `0x43deb0`
  (0x65e7dc); subclass dtor `0x43df50` (0x65e76c chain +
  `0x43d220`).

## Batch 35 — sweep 0x43f0c0–0x441210 (roster removal, preferences UI)

- **Roster removals**: by-id `0x43f0c0` (entry+0x78 match → list
  remove-at `0x555f90` + entry dtor + current-index adjust),
  set-current-if-exists `0x43f150`, purge-by-id `0x43f1a0`
  (unregister + pair-release + free), find-or-remove-by-name
  `0x43f330` (strcmp entry+0x40), stale purge `0x43f410`
  (zero-flag entries → remove-by-id via `0x43d730` with id fallback
  +0x78→+0x7c, else `0x438720`).
- **Packet type 0x6d handler** `0x43f660` — version check
  ("Ignoring invalid game version %r", expected 0x6d), find-or-create
  entry by id (alloc 0x374 → JOIN_ROSTER_ENTRY_CTOR → push →
  register `0x483fe0`), apply READ_MISSION.
- **Video/preferences apply chain**: mode apply `0x440420`
  (KEYMAP_APPLY-named `0x4401e0` + engine mode fields), adjusters
  `0x440520`/`0x4407a0` (switch: resolution cycle, adapter cycle,
  mode cycle 0..2, value ±5 clamp 0..100), resolution picker
  `0x440a20` (mode table at engine+0x3d0, fallback 640×480),
  adapter cycler `0x440af0` (state 1/2/3 + VIDEO_INIT re-call).
- **Preference labels** dispatcher `0x440bd0` (category switch →
  label getters): resolution `0x440d40` ("%d X %d"), adapter
  `0x440d90` ("pref_adapter_software" / engine fields), detail
  `0x440e10` (low/med/high), numerics `0x440e60`/`0x440eb0`/
  `0x440f00` (fields +0x14/+0x18/+0x1c), difficulty `0x440f50`
  (easy/med/hard), blood `0x440fa0`, invert-mouse `0x440fe0`,
  field+0x13c `0x441020`, float `0x441070` (__ftol), milliseconds
  `0x4410d0`/`0x441130` (+0x148/+0x14c), dual-table string
  `0x441190`. String resetter `0x440d20`.
- **Keybind capture** `0x43fe30` — key-code switch (digits/TAB/
  special-cased), name lookup via engine+0x734 table, bind via
  `SWAT_FN_CFG_SET_BUCKET` (0x422a20) + apply `0x4401e0`.
- **Ctor/dtor tails**: dualobj ctor4 tail `0x43f4d0`
  (`0x43d9c0(30000, 3000, …)` + vptr 0x65e7e4), subclass dtor
  `0x43f520` (65e76c chain, clears DAT_6c3ac0), member ctor
  `0x43f930` (startup; member vptr 0x65e878), dtor `0x43fc20`
  (array destroy 0x32 elems + string releases), sub-dtor
  `0x43f7d0` (0x65e7dc), indexed getter `0x43fe20`.
- **0x441210** (3765 B, 31k units) — the config apply/persist giant
  called from the engine ctor (adapter-name apply); unmapped,
  registered tentatively.

## Batch 36 — sweep 0x4425d0–0x444fe0 (MP profiles, gun picks, parsers)

- **MP officer profiles** (mpofc.dat): loader `0x4425d0`
  (fopen "mpofc.dat", line loop, tokenize, TEXT_SET fields, alloc
  entries via `0x4436f0`), defaults `0x442f60` (random
  DfltFirstName/DfltLastName/DfltNickName via `0x470890` ranges +
  localized lookup), apply/defaults `0x442cb0` (empty nick →
  generated "DfltNickName %d"), ensure `0x443350` (empty list →
  defaults + 0x40 profile alloc + push_back).
- **Current profile**: getter `0x442e60` (local embedded profile at
  +0x1c0 when roster inactive), set-by-ptr `0x442eb0`, set-by-index
  `0x442f20` (both TEXT_SET the profile name at +8).
- **Profile names table** (50×16B at this+0x154): load `0x4430a0`
  (destroy old array, construct 50, file read), field setters
  triplet `0x443170`/`0x4431b0`/`0x4431f0`, field set `0x443230`
  (+0xc), getters `0x443260` (+0), `0x4432a0` (+4), `0x4432e0` (+8),
  `0x443320` (+0xc) — all indexed `(idx*10+sub)*0x10`, sub<10.
- **Name fallbacks** `0x4435c0` (empty field → `"0"` sentinel
  DAT_694d7c), line parser `0x4436f0` (4 tokens + `"%d %d"` sscanf).
- **Random gun picks**: weighted `0x444280` (rand%20 bucket table
  8–16 when param set; else uniform over ≤100 gun indices),
  filtered `0x444470` (entries with +0xc==0, gun table).
- **Parsers**: paren float-list `0x444cc0` ("()" → flag 0, else
  atof fields +0x88/+0x8c…), ammo format `0x444e70`
  ("invalid ammo format"; "()" → {-1,0,0}), token-chain validator
  `0x444660` (10× chained `0x46e880` checks).
- **Finds**: BST find-or-error `0x443be0` (name→obj + idx out),
  indexed getter w/ default `0x443ca0`, BST find-or-create
  `0x4440f0` (`0x621ef0`/`0x6205f0`/`0x621340` path helpers).
- **Gun name by index** `0x444fe0` ("<unknown>" fallback).
- Struct reset `0x444590` (self-ref at +0x2b), twostring dtor
  `0x4445c0` (7 releases), sub-dtor `0x4439e0` (0x65e878).

## Batch 37 — sweep 0x445020–0x447ff0 (startup subsystems, Lines3D, parsers)

- **Startup subsystems** (constructed from 0x4049a0):
  `0x446190` A (0x34: member `0x446a50(0x14)` + `0x443ca0` gun-index
  lookup + INI_GET_STRING + localized text), `0x446530` B (member
  `0x555bd0(0x14)` vptr 0x65e8e4 + INI_GET_STRING + localized),
  `0x447320` C (dualobj base chain, TEXT_SET name, [0xd]=-1,
  vptr 0x65e97c; dtor `0x4473f0` sets global DAT_6c3b28).
  Member ctor `0x446a50` (vptr 0x65e8ec, size=max(param,1)) /
  tail `0x446a80`; flush helpers `0x4474b0`/`0x4474e0` gated by
  DAT_6c3b28.
- **Lines3D** (debug lines renderer): ctor `0x446d20`
  (registers "Lines3D" via `0x56b930`, vptr 0x65e8f4), dtor
  `0x446d80`, buffer setter `0x446e10` (3-float head + realloc
  count×0xc + memcpy + `0x56b9c0` finalize), sub-dtors `0x4471f0`
  (0x65e944) / `0x447270` (0x65e94c).
- **BST finds**: gun-table find-or-error `0x445020` (idx out-param,
  "entry %s not found" log), find-or-error twin `0x447640`,
  find-object `0x4476e0`, gun validity `0x4450e0` (entry+0xc==0),
  BST insert `0x446970` (names at obj+8).
- **Parsers**: big officer-item line `0x4459e0` (13×300 token
  buffers, sscanf — tentative), officer-item format `0x447e60`
  ("invalid officer item format", paren-strip + strtok + atoi),
  medal format `0x447ff0` ("invalid medal format"), big sscanf
  line `0x447c70` (10 conversions).
- **Ctor/dtor tails**: array ctor `0x445880` (3 array members
  2/3/3 elems) / dtor `0x445920`; subclass dtors `0x445260`
  (0x65e890 chain), `0x4460f0` (0x65e8b4 chain), `0x446b60`
  (0x65e8dc), `0x446c90` (0x65e8e0); sub-dtors `0x4451b0`
  (0x65e8a4), `0x446040` (0x65e8c8), `0x446910` (0x65e8e4);
  two-string dtors `0x446ae0`, `0x447bd0` (7 releases);
  field resetter `0x447bb0`.

## Batch 38 — sweep 0x448190–0x44ad50 (BST core, screen modes, big dispatcher)

- **BST core** `0x448d90` `SWAT_FN_BST_FIND` — root `*this` (u16),
  nodes at `[this+4]`, objects at `[this+0xe]` (dword-scaled),
  names via object-first-dword; returns index or −1. Wrappers:
  `0x448400` find+object (idx out-param), `0x448440`
  find-or-log (`"%s entry %s not found"`), count-by-name `0x4484e0`.
- **Screen mode switch** `0x4498a0` — [this+0x34]=param; param1:
  activate sub-screen at +0x40 (vtbl+0x58); param2: `SET_MODE(800,
  600, 0, 0)` + activate +0x48 screen; param3: flag +0x4c=1 +
  `SET_MODE(cfgW, cfgH, 1, 0)` + mission-start sequence.
- **Gamma/brightness setter** `0x449970` (tentative) — scaled value
  recompute on sub-object +0x44, present call unless value==100.
- **Big command dispatcher** `0x449a90` (2353 B) — localized-string
  + ini-get + computed-value (`0x44a3d0` = (a·b)/c+d) command
  handling; unmapped in detail.
- **Actor activate** `0x44a580` — roster find, byte+0x56 gate,
  random packet send (`0x470890`/`0x452180`), first-flagged getter.
- **Stop-and-restart** `0x44a780` — screen deactivate, cloneable
  queue packet (`0x55fe30`), STOP_GAME, STATE_ENTER(0).
- **Profile refresh** `0x449620` — if tables unloaded: roster name
  TEXT_SET, INI_GET_STRING, TABLE_CREATE_OR_FIND, MOD_FILE_APPLY,
  INI_GET_STRING3, FWD_465F10, `0x55db90` texture touch.
- **Ctor/dtor set**: subsystem ctor `0x4491e0` (vptr 0x65eb24,
  0x38 sub-alloc, font-base + member tails), dtor `0x449460`
  (destroy 3 subscreens + PAUSE_LEAVE + unregister), ctor tail
  `0x4493c0`, member ctor/dtor tails `0x448d40`/`0x448d60`
  (65ea2c), ctor `0x4489b0` (member 0x65ea2c) / dtor `0x448a30`,
  subclass dtors `0x448240` (65e9e4 chain), `0x448fe0` (65ea08
  chain), `0x44abc0` (0x65d6d4 twin), `0x44ad50` (0x65ea54 chain),
  sub-dtors `0x448190` (0x65e9f8), `0x448f30` (0x65ea1c).
- **Parsers**: big sscanf line `0x448ab0` (8 tokens, font-create
  `0x55f110`, push_back), mission-guarded forwards `0x449a20`/
  `0x449a50` (→ `0x44bac0`/`0x44bbc0`, next sweep), flag setter
  `0x449a80` ([this+0x50]=1), name resolver `0x4499c0`
  (FIND_BY_FIELD_C → empty if byte+0x56 set, else table string).

## Batch 39 — sweep 0x44b740–0x44de80 (stream deserialize, objective checks)

- **Profile apply** `0x44b740` — clear refs at +0x48/+0x4c
  (`0x55deb0`), queue cloneable packet (0x1c, vptr 0x65d568) from
  [this+0x34], profile refresh (0x449620).
- **Ctor/dtor** `0x44b800` (vptr 0x65eb8c, 10-elem array construct,
  name obj at +0xc) / `0x44b940`; entry field setter `0x44ba40`
  (conditional fields, localized TEXT_SET, scaled recompute +
  vtbl+0x60 refresh + present unless 100).
- **Static type tables**: lookup twins `0x44bac0` (table at
  0x69c718) / `0x44bbc0` (0x69c788) — 16-byte records keyed by id,
  param3 selects value column, tag 3/6 stored at +0x9c, localized
  name TEXT_SET + strncpy into slot.
- **Ctor/dtor pair** `0x44c130` (mission-active inverted flag into
  `0x536350`, vptr 0x65ebf8, 10-entry zero block) / `0x44c1c0`.
- **Stream format**: read-validate `0x44ccc0` (count header +
  per-entry `0x44d330` deserialize + 0xc4-byte records), read
  entries `0x44cd50` (count via vtbl+0x14, alloc 0x2c entries,
  `0x44d420` deserialize, BST register, push_back), deserialize
  `0x44d330` / serialize `0x44d3b0` (field block +0x64…+0x88 with
  TEXT_SET name), record reader `0x44d420` (0xc4-byte read).
- **File loader** `0x44c920` — open via file manager, line loop,
  tokenize, alloc entries, parse `0x44d050`, apply `0x44d4d0`,
  register `0x44d910`, push_back + VEC8_PUSH_BACK.
- **Line parser** `0x44d050` — sscanf `"%s %s %s %d %s"`, name-table
  lookup (pairs at 0x69cc54), secondary parses `0x44d7a0`/`0x44d890`.
  Name↔value tables: `0x44d2a0` (find value in 0x69cb6c table),
  `0x44d2e0` (index→name), `0x44d2f0` (find in 0x69cc54 table).
- **Objective check** `0x44d4d0` — roster-active gated: type 1/2
  requires name "suspect" else fatal-style log
  "ARREST_NEUTRALIZE objective must…", then mission-object scan.
- **Actor counters**: `0x44d7a0` (iterator 4307e0, kind byte+0xb30==3
  with +0x8a8/+0x8bc flags), trigger-flag count `0x44d890`
  (u16+0x43c & 0x400 via "Trigger" iterator `0x430790`).
- **BST core variant** `0x44d910` (find returning index, param2
  mode) + wrappers `0x44c880` (find→object) / `0x44c8b0`
  (TEXT_SET + find). BST insert `0x44db10` (obj+0xe names).
- **Pair comparator** `0x44dc20` (strcmp then int tiebreak — qsort
  comparator for {string,int} pairs).
- Reset pair `0x44cf90`/`0x44d000`; sub-dtors `0x44dab0`
  (0x65eca4), subclass dtors `0x44dca0` (0x65ec90 chain),
  `0x44de80` (0x65ecb4 chain).

## Batch 40 — sweep 0x44f000–0x451fd0 (wheel payloads, big buffer, loadout tables)

- **Wheel net payloads**: `0x44f3d0` (build packet from `0x472780`
  4-arg init: `0x431720` + `0x44ec90(9, …, 8, …)` + per-entry
  append), `0x44f590` (variant: `0x44fc00` buffer writes + `-1`
  marker), dispatched by `0x44f130`/`0x44f170`; `0x44f970`
  (`0x450de0` send wrapper w/ 0x65e38c member), `0x44f7d0`
  (blob-buffer ctor).
- **Big growable buffer** `0x44fc00` `SWAT_FN_BIGBUF_WRITE` —
  grow-by-request (alloc size+used+chunk, copy, free) then append.
- **Entry table manager** (vptr 0x65ed34): ctor `0x44f7d0`,
  dtor `0x44fdf0`, per-entry ops `0x44f0d0` (remove matching),
  `0x44f210` (keyed find-or-create), `0x44f2b0` (age update /
  expiry remove), `0x44f330` (validate against server-side actor
  table, remove invalid), sub-dtors `0x44f1b0` (0x65ed2c),
  `0x44fb20`, `0x44fba0` (0x65ed24).
- **String table find** `0x44fea0` (numeric key BST, entry[0]
  compare, "entry %s not found" log).
- **Loadout table** (item class): `0x4511a0` ctor (vptr 0x65ed7c,
  arrays via `0x62a5a5(…,0x5b5940)`), `0x451430` dtor,
  `0x4517e0` member dtor, `0x451880` init/defaults (fields 7/0x13/
  0x14, pulls gun/char tables `0x42d9c0`/`0x42d570`), `0x451ae0`
  copy-in from record, `0x451b80` per-slot loader (ini get, table
  find), `0x4515f0` reset.
- **Slot meta array** (0x1c-stride, `0x451fd0` index resolver incl.
  roster-aware remap of ids 0x44+): `0x451ef0` set byte, `0x451f20`
  get byte, `0x451f50` threshold checks by category.
- **Item buffer** (0x800 default): `0x450b80` ctor reset,
  `0x450bd0` release, `0x450bf0` fill from param record,
  `0x451fd0`-adjacent readers; `0x450350` two-string dtor,
  `0x4503d0` file-line parser (300-byte tokens, font create),
  `0x4509f0` BST insert (numeric names), `0x450de0` big sender
  (`0x44e710` blob + `0x44ee60`), `0x450990` sub-dtor.

## Batch 41 — sweep 0x452120–0x454ff0 (loadout UI slot meta, menu flow)

- **Slot-meta field accessors** over the 0x1c-stride array (index via
  `SWAT_FN_SLOT_INDEX_RESOLVE`): `0x452120`/`0x452180` ptr getters
  (+0x178 / +0x174), `0x452150`/`0x4521b0` string setters,
  `0x4521e0` ptr w/ roster remap, `0x452240` strncat setter,
  `0x4522a0` byte get, `0x4522d0`/`0x452320` byte inc/dec (cap 0x28),
  `0x452410`/`0x452490` counter inc/dec wrap 0..5,
  `0x4523e0` dword get, `0x4523e0`-family at +0x180,
  `0x452760` per-flag byte get.
- **Loadout slot label/price**: `0x452370` gun-table index (+0x1c),
  `0x4523c0` (+0x10), `0x452790` "elem_serial" label build,
  `0x452850` "elem_years" label.
- **Item picker UI**: `0x4528d0`/`0x452910` cycle index 7..0x12
  (derived row fields 0x1c/20/24/28/2c/30), `0x452950` reset to 0xc,
  `0x4529b0` set row, `0x4529e0` reverse-map 0x4e..0x55 → 0x45..0x48.
- **Slot swap** `0x452960` (two 0x44+ slots exchange via resolve).
- **Wheel-entry string classify** `0x452b40` (strcmp chain → RM_OPTIONS
  table).
- **Menu screen helpers**: `0x452c70` return +0x10 (mission name),
  `0x452c80` store +0xc, `0x452c90`/`0x452cb0` pair set/get
  +0x34/+0x38 (two columns), `0x452cd0` copy column string,
  `0x452d10`/`0x452d80` column index next/prev with count wrap.
- **Entry active flag / model dims**: `0x452e00` (+0x70 of entry),
  `0x452e30` per-slot 0x38-stride field get, `0x452e60`/`0x452e90`
  rotate 0..3, `0x452ec0` ring copy, `0x452f60` field selector
  (case 6/7/8/9 → dims at +4/+8/+0xc…), setters `0x452f30`,
  `0x453190`, `0x453200`.
- **Big functions registered tentatively**: `0x453230` (11.5k
  units, init from ini + sub-construct), `0x453a20` (6k, loads
  Tables via `0x44c920`), `0x454020` (9.3k, time-delta + actor scan),
  `0x4549e0` (6.5k, slot UI update), `0x454ff0` (11.8k, wheel/mode
  switch big function).
- **Misc**: `0x452510` slot render text, `0x452b40` above,
  `0x454700`/`0x4547f0` twin load-or-fail (BST find2), `0x4548e0`
  field setter, `0x4548f0` mission selection validate, `0x454ea0`
  rect+offset copy, `0x454f70` return +0x8c8, `0x454f80`
  slot→screen coords pair.

## Batch 42 — sweep 0x455770–0x457e90 (weapons/loadout stats, leadership)

- **Element table finders**: by id `0x455770` (+8), by name
  `0x4557b0` (strcmp).
- **Stat aggregation** `0x4559a0` (big switch: field id → table
  finders `0x456fc0`, sum via `0x457090`/`0x457100`/`0x457520`/
  `0x4575c0`/`0x457650`); field-pack `0x455800` (byte fields from
  element record + validity switch); aggregate-with-default
  `0x455d80`; current-element stat `0x455e30` (cached at +0x38,
  recompute via `0x456900` + pack `0x455800`).
- **Element finders by mode/flag**: `0x457090` (sum ushort+0x18 for
  type), `0x457100` (+0x14/+0x13==0, +0x10 flag), `0x457520`
  (+0x15 flag), `0x4575c0` (+0x11 flag), `0x457650` (sum bytes
  +0x13/+0x14), `0x457490` (type 6 special), `0x457330`/
  `0x4573e0`/`0x457440` (count entries matching {type, sub}).
- **Name-based element lookup** `0x456fc0` (find by name/type with
  session gates) + `0x457190` (scan list, match, fallback
  `0x457440`).
- **Big aggregators (tentative)**: `0x4560e0` (11.9k units, stat
  init), `0x4579b0` (6.7k, file open 0x55ff40 + entries read),
  `0x457e90` (12.2k, string table build).
- **Leadership stats** `0x4576d0`/`0x457730` — ini-backed init of
  five stats ("Leadership_Init_Surv/Force/Respect/Rescue") with
  lazy recompute guard and `__ftol`.
- **Slot element snapshot** `0x455f40` (copy 4 dwords to +0xb14,
  realloc pair array +0xb18) and dump `0x455fd0` (per-element pack
  into fresh array); `0x456860` calls the font-table loader
  `0x40ad20` with the snapshot.

## Batch 43 — sweep 0x455000–0x45b000 (plugin registry, game-rule tables)

- **Plugin registry** (global 0x6c3c54, count `DAT_006c3f74`):
  `0x459b10` register (log "Registering plugin type %d class %s" to
  the debugger, cap 200, dispatch vtbl+4 then vtbl[0] per registered
  plugin), `0x459bb0` dump ("Loaded plugins: %d", class-type labels
  entity/data_table/effect/charitem/unknown), `0x459c50`
  find-by(type,class) → plugin+0x10 or 0.
- **Game-rule table object** (vptr 0x65ed7c; the table whose entries
  feed batches 41–42): ctor `0x459da0` parses its ini file
  (entries by name, `0x445020` gun-index lookups), file loaders
  `0x4587d0` / `0x458f10` (open via `0x55ff40`, parse lines, member
  init `0x439240`/`0x4043b0`), dtor `0x459950`; member ctor/dtor
  `0x4598b0`/`0x4598d0` (0x65ed84).
- **Entry serialization**: build `0x4591c0` (fixed 100-byte records),
  read `0x4592c0` (0x139-byte record via vtbl+0x14),
  `0x459470` (0x7c-byte record), parse `0x4593a0`, write
  `0x459530` (invokes the 0x44ccc0 stream validator), reload
  `0x4596c0` (RM create + 0x44cd50 stream read).
- Simple: `0x4598a0` return +8, `0x45a4b0` random element from list.
- Condition list parser `0x45a4d0` (tokenizer 0x46e1f0 + atoi),
  `0x45a5c0` big script/condition parser (11.8k units), `0x45ade0`
  token splitter (strtok pair).
- Big registered tentatively: `0x45a260` (format into 13 buffers +
  keyvalue parse), `0x45a400` (substring find across records).

## Batch 44 — sweep 0x45b040–0x45dce0 (deathmatch scoring, entity factories)

- **Deathmatch score config** (ini getters `0x42d8b0`): init-A
  `0x45b040` (+0x118…+0x128: EnemyKill=1, FriendlyKill=-1,
  UnarmedKill=-1, Capture=2, Death=-1), init-B `0x45baf0`
  (+0x28…+0x38 same keys), ctor `0x45b740` (vptr 0x65edb0,
  inline copies of the same ini reads).
- **Random spawn-point pick** `0x45b250` (static string guard,
  list[param] → random element of entry's list).
- **Entity factory family** (vptr 0x65edb0/0x65edb8/0x65edc0):
  ctor `0x45b7f0` (members 0x60/0x48 vptr 0x65edc0, 0x30 vptr
  0x65edb8, `0x45e360`), dtor `0x45b980`, spawn builders
  `0x45b2e0`/`0x45b540` (alloc entries via `0x45e320`, vptr
  0x65e440, push_back), region log `0x45b0b0` ("Origin (%f,%f,%f)"
  / "Angle %f" formats).
- **Actor descriptor ctor** `0x45be10` (0x12c alloc, five member
  ctors `0x45e340/440/570` via CALL_N_TIMES `0x401f40`, deathmatch
  scores `0x45b040`, big script parse `0x45a5c0`).
- **Spawn-table build** `0x45bb50` (big: parse tables, `0x469ba0…`).
- **Name-linked list** `0x45bfe0` (find by name chain, set +0x1c).
- **Big functions (tentative)**: `0x45c060` (entry create), `0x45c2b0`
  (6k units), `0x45c830` (rebuild list + deathmatch init), `0x45c9e0`
  (actor spawn big), `0x45cd00`, `0x45ceb0`, `0x45d210` (6.3k),
  `0x45d720`, `0x45da00` (4.2k), `0x45dce0` (6.3k, entity create
  from params).
- Small: `0x45bad0` indexed getter (+0x1c list), `0x45c7c0` init
  9999999 triple, `0x45c7e0` init {-1}, `0x45c800` index*0x3a0 +
  base.

## Batch 45 — sweep 0x45e000–0x460f90 (server object, entry-list helpers)

- **Server object** (0x140dc, engine+0x4d8; ctor `0x45ed70`, dtor
  `0x45ef80`): `0x45f140` `SWAT_FN_SERVER_START` (log "Server
  started", seed init, `0x407410` dispatch, actor/timer setup,
  `0x42c160` entity lookups); `0x45fb30` server per-frame (stat
  gather `0x4560e0`, snapshots `0x455fd0`/`0x455f40`);
  `0x460d70` (snapshot send via `0x41fa20` type 0x19/…) plus
  wrappers `0x460e20` (type 0x19 loop), `0x460740`/`0x4606d0`/
  `0x460080` (type dispatch loops over `[+0x140d0]` player list).
- **Entry-list helpers** (player list at +0x140d0): find-by-id
  `0x4607a0`, forward `0x4607e0` (to 0x41f2f0), `0x460840` (to
  0x41f350), destroy-entry `0x460890`, score get `0x460bb0`,
  add-if-absent `0x460a60` (entity list + 1000ms stamp),
  `0x460c00` (add when +0x84==0), `0x460c30` (create actor for
  client, log "Client %d does not have…").
- **Critter actor finders**: `0x460b20` (surface→actor via
  `0x55e890`), `0x460b70` (by id), `0x4608f0` (create from classname
  via `0x4310a0` + `0x459a30` + `0x4312c0`).
- **Refcounted setters** `0x45f0e0` (+0x14070), `0x45f110`
  (+0x14074).
- **Sub-object ctors/dtors** (vptr ctor pairs used by the factories):
  `0x45e320` (0x65d784), `0x45e340` (0x65edc8), `0x45e440`
  (0x65edb8), `0x45e570` (0x65edc0), `0x45e810` (0x65e4a8);
  dtors `0x45e360`, `0x45e460`, `0x45e590`, `0x45e690` (0x65edb0),
  `0x45e7b0` (0x65edd0), `0x45ec30` (0x65edec), plus multi-member
  dtors `0x45e3e0`, `0x45e4e0`, `0x45e610`, `0x45e900`.
- **Misc**: `0x45e1d0` server-side trace/update (guarded by
  `DAT_006c988c`, `0x4d3b70`), `0x45e2a0` region sync, `0x45e2f0`
  forward, `0x45ea10` indexed string getter, `0x45fa90` forward
  (mission-guarded), `0x45fae0` per-player timer loop,
  `0x45fb30` above, `0x460120` any-flag check.
- **0x460f90** `SWAT_FN_RMTEXT_RELEASE` `{ EM_FREE(*this) }` —
  partner of `SWAT_FN_TEXT_SET` (RMText release).

## Batch 46 — sweep 0x461010–0x463f20 (net client object, WSA errors)

- **Smart-string append** `0x461010` (grow by old+new length,
  copy, free old) and `0x4610c0` (replace pointer).
- **String table find** `0x461240` (entry[0] compare, "entry %s not
  found" logged twice via log + console).
- **Table pair holder**: ctor `0x4617a0` (two 2-elem arrays),
  dtor `0x461820` (array destroys).
- **Net client object** (the class with `WSAStartup` at
  `FUN_00462460`, vptr 0x65ef18): `0x462460` ctor (Winsock refcount +
  two members 0x65ef64), `0x4625b0` dtor (WSA cleanup refcount
  decrement path), `0x462690` socket cleanup (shutdown+close main
  socket and per-connection sockets), `0x4621e0` **WSA error text
  formatter** (switch over WSAGetLastError codes → human strings,
  logs via `0x556e70`), `0x462410` address formatter
  (`inet_ntoa` + optional ":port" append), `SWAT_FN_RESOLVE_NET_HOST`
  (0x462350) and `SWAT_FN_GET_LOCAL_NET_HOST_NAME` (0x4623b0).
- Ctor helper `0x461fa0` (builds the 0x54/0x5c sub-objects
  `0x463330`/`0x462460`), line parser `0x4618b0` (sscanf 4 tokens),
  BST node remove helper `0x461dc0`.
- **Refcounted smart pointers**: get-with-incref `0x463c20`
  ([this+0x60]), set-with-incref `0x463df0`.
- Sub-dtors `0x461d60` (0x65eebc), `0x461f00` (0x65eea8 chain),
  `0x463290` (0x65ef64), `0x463330` (0x65ef6c region),
  `0x4633d0` (0x65ef6c dtor), `0x463f20` (0x65efc4 ctor of
  net/session helper), `0x463e20` small tagged ctor (vptr 0x65efbc),
  `0x463f00` 4-field reset.

## Batch 47 — sweep 0x464050–0x466fb0 (WON sockets, smart-string ops)

- **WON net objects**: `0x464180` ctor (Winsock refcount, socket
  fields = -1, vptr 0x65f010), `0x464230` dtor (shutdown+close,
  WSACleanup when refcount hits 0), `0x4646a0` global net-object
  create under critical section (`DAT_006c4018`) via `0x5af3f0`,
  `0x464800` release counterpart, `0x4648b0` helper ctor
  (vptr 0x65f05c), `0x464950` helper dtor, `0x464f90`/`0x4650b0`
  big socket send/recv handlers (WSA error paths `0x556e70`).
- **Smart-string ops**: `0x4654f0` copy-assign, `0x4659b0`
  replace/erase range, `0x465c20` erase tail, `0x465d00` set length
  + terminator, `0x465d20` truncate/reserve, `0x465f10` table find
  wrapper (+0x24 array), `0x465f40` find by name (wildcard `*`
  handling).
- **Refcounted object**: ctor `0x4653f0` (vptr 0x666588, refcounted
  param at +0x54), dtor `0x465460`, `0x465650` string release
  helper, `0x465bc0` ref assign (dec old/inc new).
- **Session helper**: `0x4648b0`/`0x464950` above,
  `0x465800` alloc 0x7c session object (vptr 0x65f05c chain),
  `0x4660e0` big dtor (0x65f0bc chain), `0x466620` small list dtor,
  `0x466690` entry clear.
- **Line parser** `0x4666b0` (sscanf two 300-byte strings +
  fields, defaults -1.0f/100), BST insert `0x4667d0` (names via
  entry+8), sub-dtor `0x4669c0` (0x65f0d0), small formatter
  `0x466a40` (`0x62c3d9` into global buffer 0x6c4040, base 10).
- `0x466fb0` (5 bytes) has no Ghidra procedure (thunk) — noted.

## Batch 48 — sweep 0x467030–0x469e30 (sprite3D / viewport widgets)

A family of renderer widgets built on a shared base `0x467180`
("sprite3D" registered via `0x56b930`, vptr 0x65f10c, sprites from
`GET_SPRITE_TABLE(param)`):

- Base `0x467180`, and many subclasses that each install their own
  vptr and then step down through the shared chain
  `0x65e94c`/`0x65e944` → `0x65e924` (the dtor pattern at
  `0x4672d0`, `0x467650`, `0x467b90`, `0x468160`, `0x468410`,
  `0x468c80`, `0x4694d0`): ctors `0x4675e0` (0x65f16c),
  `0x467ac0` (0x65f1cc, scale 1.0 fields), `0x468110` (0x65f238),
  `0x468330` (0x65f298), `0x468b80` (0x65f2f8), `0x469480`
  (0x65f35c), `0x469bb0` (0x65f3bc, texture via `0x565db0`/
  `0x565f30`), `0x469e30` (draw pass: sprite lookup, font rect,
  `0x566580`, text layout `0x432990`).
- Animation controls on the base: frame advance `0x467410`,
  timed advance `0x4674a0` (game-time compare), enable/timing
  `0x467540` (+ flag bit0), stop flags `0x467580` (bit1),
  `0x4675b0` (bit2), set-scale `0x467350` (`__ftol` into +0x90 and
  a packed byte +0x98).
- Geometry: billboard orient `0x467790` (negate+normalize look
  vector, matrix helpers `0x562a80`/`0x562a40`/`0x562ca0`/
  `0x562ff0`), world→screen `0x468490` (12-dword transform copy,
  project, `0x564510`), draw-with-camera `0x468800` (orient,
  project, `0x56ca30`).
- Vec add `0x469ce0`; widescreen/aspect setter `0x467350`.
- Sub-dtors: `0x467030` (0x65f0f4), `0x4670e0` (0x65f0e0 chain),
  `0x469d30` (0x65f3bc).

## Batch 49 — sweep 0x46a000–0x46cfd0 (vec math, line tables, sprite cache)

- **Vec math kit**: dot `0x46a0b0`, billboard orient `0x46a190`
  (same idiom as `0x467790`), matrix·vec `0x46a8b0` (12-dword
  matrix), bbox include `0x46afd0` (min/max 6 floats),
  float→global rounded int `0x46b050` (DAT_006cc254),
  cross product `0x46b060`, vec add `0x469ce0` (batch 48).
- **Sprite3D subclass** `0x46a410` (vptr 0x65f41c, 3×2 twelve-dword
  zero blocks) + dtor `0x46a480` (shared chain down to 0x65e924).
- **Line-table object** (vptr 0x65f480): dtor `0x46b200`
  (per-entry release), `0x46b370`/`0x46b7f0`/`0x46b880` entry
  release/flush variants (flag +0x3c). `0x46bf50` creates a 0x30
  entry (vptr 0x65f4ac) + sub-object (`0x45e320`), `0x46c0f0`
  destroys four sub-objects, `0x46c160`/`0x46c1e0` sub-dtors
  (0x65f4ac / 0x65f4a4).
- **Sprite cache / file object**: `0x46c260` parses a text file via
  the file manager (line reader, `0x46dd40` token split, sscanf),
  `0x46c770` registers entries (alloc, `0x42be30` init,
  `SWAT_FN_VEC8_PUSH_BACK`, `0x40f920` BST insert), `0x46b8c0` line
  parser (12 token buffers → `0x46bd10`), `0x46bd10` texture ensure/
  create (checks engine+0x388, `0x5667a0`/`0x566860`).
- **String-keyed BST helpers**: find-by-name `0x46caa0` ([+8] root,
  numeric compare), `0x46cb60` ([+0xc] root, signed compare),
  `0x46cc20` ([+4] root), `0x46ccb0` ([+0] root), indexed string
  getters `0x46cd40` / `0x46cd70` (via +0x1c table, +0x20 count),
  BST insert `0x46cda0` (names at entry+8).
- Sub-dtor `0x46bec0` (0x65f494), `0x46cfd0` (0x65f4b4).

## Batch 50 — sweep 0x46d000–0x46fdb0 (string toolkit, trace dispatch)

- **String toolkit** (used across the exe): token-aware table find
  `0x46d280` (split via 0x46dd40, then BST; callers 0x42d860
  localized, 0x42d900 config), BST find by name `0x46dd40`,
  BST insert `0x46d890` (alloc + TEXT_SET name), indexed string
  getter `0x46d470`, standard BST find `0x46d3e0`.
  - multiline text parse `0x46db10` ("Error reading multiline text",
    `[tag]` lines until terminator, escape-expand `0x46dc90`
    (char-pair table → control chars)).
  - split-at-char `0x46dfb0` (two-way separator), token into two
    parts `0x46e070`, strchr split `0x46e130`, string duplicate
    `0x46e160`, find-char-and-advance `0x46e1f0`, line token
    `0x46e5f0` (copy until sep/newline), strip prefix via strrev
    `0x46e640` / container `0x46e6d0`, find line with prefix
    `0x46e7c0`, whitespace token extract `0x46e880` (our
    `SWAT_FN_TOKEN_EXTRACT` counterpart used by the section parsers),
    paren float list `0x46e8d0`, find first of patterns
    `0x46e990`, strstr-any `0x46eaa0`, big string parse
    `0x46e230` (builds table entries from path strings).
- **Text/font objects**: ctor `0x46eb00` (vptr 0x65f4e0, font
  handle `0x55f300`/`0x55f470`), dtor `0x46ec20`, measure
  `0x46ece0` (via `0x55f520`/`0x5686b0` metrics), font object ctor
  `0x46ef50` (registers a font via `0x431e70`) / dtor `0x46f080`,
  text assign `0x46f2d0`.
- **Trace result plumbing**: reset `0x46f430` (1e8 defaults),
  copy `0x46f450` (only when distance<1e8), variant `0x46f4b0`,
  12-dword copy `0x46f500`; dispatcher `0x46f550`
  (normalize → `0x46fa90`), trace core `0x46fa90`, path-segment
  find `0x46fdb0` (BST find + node ptr → float10).

## Batch 51 — sweep 0x470000–0x472fd0 (entity iterators, entity base, 3D draw)

- **Entity iterators** (the core of every actor walk): four next-fns
  over the four entity lists, each `entity = list[idx++]` until past
  count: `0x472830` server players ([engine+0x4d8]+0x34/0x4034),
  `0x472880` server actors (+0x4040/0x8040), `0x4728d0` world
  entries ([engine+0x4d4]+0x90/0x4090), `0x472920` world actors
  (+0x409c/0x809c). Lookups: by u16 id pair `0x472780`
  (count at +0x4004), world entry by short id `0x4727f0`
  (→ +0x34), lookup+log `0x472970`.
- **Entity base** (u16 id at +0, sub +2, flags word +0xa):
  init `0x4711e0` (id from string intern, member from
  `DAT_006c3880`), `0x4711b0` clears bit 0x8000 on every entry,
  `0x4711d0` return 1, `0x471330` ctor (vptr 0x65f5f0), family ctors
  `0x4716a0` (0x65f628), `0x471780` (0x65f660), `0x471930`
  (0x65f698), `0x472a70` (0x65e238), `0x472be0` (0x65f6d8),
  `0x472ce0` (0x65f714), `0x472ec0` (0x65f74c), `0x4719c0`
  vptr setter, `0x472610` copy pair from object, `0x472670` set
  pair, `0x472690` parse `"u u"`, `0x4726f0` format `"u u"`,
  `0x472720`/`0x472750` read 2 bytes via vtbl+0x14/+0x18,
  `0x472b10` epsilon compare (|[+0x10] − x| < eps),
  `0x4724f0` clamp index +0x18, `0x471ac0` set member + float.
- **Type-stream parser** `0x471110` (u16 pairs until -1; bounds check
  logs "Client server variable types out…"), list broadcast
  `0x471070` (per-entry conditional vtbl → `0x44efc0`), array ctor
  `0x4712e0` (0x400 × 0x14 elements).
- **3D draw**: `0x471af0` dispatch (camo table → big draw), `0x471b40`
  (2430 B) the big world-space draw (matrix mul `0x46a8b0`, sort
  `0x4764a0`, camera lock `0x472530`, world trace), `0x471630` push
  helper (`0x563a10`).
- **String/table helpers**: `0x4703b0`/`0x470630` BST insert
  variants, pair comparator `0x470760`, pair getter `0x470790`,
  file line loader `0x470bf0`, find-then-count `0x470da0`, value line
  parse `0x470e80`, rand range `0x470890` (int) / `0x4708c0`
  (float), entry parse `0x470910` (atof/atoi family).
- **Dtors**: two-string dtors `0x470360`, `0x470e30`; sub-object
  dtors `0x4705d0` (0x65f5c4), `0x470fb0` (0x65f5e8); subclass
  dtors `0x4707f0` (0x65f5b0), `0x470ae0` (0x65f5d4).
- **Renderer glue**: `0x472f70` (lazy surface from renderer
  `0x55e6c0` then forward `0x571560`), `0x472fd0` (lazy index),
  `0x4724c0` (release +0x28 via 0x55e8f0), entry dtor `0x472f10`.

## Batch 52 — sweep 0x473000–0x475f50 (sub-object wrappers, model object)

- **Sub-object wrappers** on `[this+0x10]` (a model-ish object with
  type dword at +8): `0x473000` forward `0x570da0`, `0x473120`
  forward `0x571040`, `0x473140` flag `|= 4` at +0xc; vec getters
  `0x473020` (+0x10), `0x473060` (+0x28), `0x4730a0` (+0x1c when
  type 1), float `0x4730e0` (+0x54 when type 1), type predicate
  `0x473100`, `0x4732a0` set +0x84, `0x4732b0` PTR get.
- **Matrix helper forwards** (to `0x562a40`…`0x562ca0`):
  `0x473750`, `0x4737a0`, `0x4737c0`, `0x4737e0`, `0x4737f0`,
  `0x473800`, `0x473810`; `0x473760` per-element transform
  (`0x564510`, 0xc stride); `0x473830` scale-apply (matrix scale by
  each component); rotation matrix builder `0x473300` (96 floats via
  sin/cos).
- **Entity-family ctors/dtors** sharing the wheel base chain:
  `0x473190` (0x65f784) + dtor `0x473250`, `0x473660`, `0x4738d0`,
  `0x473d30`/`0x474020`/`0x4741b0` (0x65f800 family),
  `0x474410` (0x65f8ac), `0x474600` (0x65f8e4) + member dtor
  `0x474680`, `0x474a00` + dtor `0x474ab0`.
- **Model object** (0x2c entry then per-slot array):
  `0x474720` get [+0x14]+0xc, `0x474730` name via vtbl+0x10,
  `0x474760` time `[+4]*0.001`, `0x4747b0`/`0x4747d0` vtbl+0x14/+0x18
  forwards, lazy-create `0x4747f0`/`0x474870`/`0x474910`
  (`0x571ad0` on [+0x10]+0x20), `0x4749a0` get +0x434,
  `0x4749c0` name at +0x1b4+idx*0x40.
  - `0x474be0` select by table find (`0x42d530`) → `0x474c20`
    refresh (`0x42d550`, rebuild `0x474e20`).
  - `0x474d90` set u16 at model entry +0x16+idx*0x94,
    `0x474de0` set all entries; `0x474e20`/`0x474e90` release and
    rebuild the two slots.
  - per-entry ops `0x475460` (active entry via `0x55efd0`),
    `0x4754b0` flag 0x1000000, `0x4754e0`, `0x4755e0`,
    `0x475640` find (`0x576fa0`), `0x475700` apply
    (`0x40f1a0` wildcard), `0x475760` mask toggle,
    `0x475780` slot op, `0x475890` quad, `0x475950` index+1,
    `0x475970` position, `0x4759e0` lookup `0x5784a0`,
    `0x475a20` bounds, `0x475af0` get mask 0xffffff,
    `0x475b00` render pass, `0x475e40` epsilon-vs-all,
    `0x475e90` flag check, `0x475f20` release-all,
    `0x475f50` bbox get (1e8 defaults).
- **0x4733e0** (2859 units) and **0x473a70** (list append/format),
  **0x473bb0** (latest timer by game time, sentinel −4.0),
  **0x473c90** (copy from param), **0x473f40** (add with clamp),
  **0x4735d0** (copy ≤100 entries) registered by role.
- **0x474710** (1,037,758 bytes) is an analysis-merged blob spanning
  the rest of the section (same artifact class as earlier giant
  spans) — not a real function; registered as a blob marker only.

## Batch 53 — sweep 0x476000–0x477f40 (model slot ops, widget controller)

- **Model object slot ops** (`[this+0x10]` model, current slot
  `[+0x28]`, entries `[+0x10+idx*4]`): float get `0x476000`
  (entry+0x64), slot ptr `0x476030` (−1 = current), first actor
  `0x476050`, model ptr `0x476460`, pair out + engine counter
  `0x4764a0`, +0xc ptr `0x476510`, vec3 at +0x158 `0x476550`,
  forwarders to vtbl+0x34/0x38 `0x476590`/`0x4765d0`,
  transform A/B `0x476240`/`0x476330` (matrix via model handle from
  `0x55e7f0`), apply D `0x476630`, pair compare via `0x5607d0`
  `0x4766f0`, flag bits 0x2000000/0x4000000 `0x476780`,
  set member `0x476230`.
- **Widget controller** over `[this+0x10]` (a sprite3D-family
  widget): forwards `0x477430` (vtbl+0x4c), `0x477440` (+0x50),
  `0x477450` (+0x58), `0x4776e0` (+0x40), `0x477700` (+0x44);
  getters/setters `0x477680` (+0x74), `0x477690` toggle +0x60
  mask, `0x4776b0` enable (→467540), `0x4776d0` stop flag2
  (→4675b0), `0x477710` stop flag1 (→467580), `0x477730` set +0x88,
  `0x477750` scale (→467350), `0x477770` +0x78, `0x477780`/`0x4777a0`
  flag bits 1/2 of +0x84, `0x4777c0` +0x70, `0x4777d0` frame next,
  `0x4777f0` ptr get, `0x477460` swap-by-id.
- **Timed entry** `0x477dc0` init (start = game time, end =
  start+param, id, string), `0x477e00` reset.
- **Family ctors** (wheel base chain): `0x4760c0` (0x65f954),
  `0x476800` + dtor `0x4768b0` (0x65f998), `0x477370` + dtor
  `0x4773c0` (0x65f9d0), `0x4778e0` (0x65fa08), `0x477c50` +
  dtor `0x477cd0`.
- **State setters** `0x476e10`/`0x476e40`/`0x476e70`/`0x476e90`
  (mode byte +0x12 = 1..4 with u16 +0x10).
- **Table-backed object** `0x476ed0` (u16 via 0x42d590),
  `0x476f00` (resolve name via 0x42d5b0), `0x476f60` set pos and
  forward to physics, `0x476fd0` create from table + set,
  `0x4770f0` big create/apply, `0x477240` is-valid (55df40),
  `0x477260` destroy +0x30 object.
- **Timer globals** `0x477f10` (init + set +0x28, zero DAT_6c91b8),
  `0x477f40` (release 0x44eab0); linked-list dtor `0x477f30`
  (0x65ecd8, frees list nodes).

## Batch 54 — sweep 0x478000–0x47b000 (WON.net client object, message senders)

Rizin's analysis listed only 8 functions here; a Ghidra walk recovered
26 more (the range is WON.net network protocol code).

- **Message-sender family** (~24 functions, shared skeleton):
  `0x477f50`, `0x478060`, `0x478170`, `0x478280`, `0x478390`,
  `0x478510`, `0x478620`, `0x478880`, `0x478990`, `0x478a60`,
  `0x478cc0`, `0x478dd0`, `0x478f50`, `0x479060`, `0x4792d0`,
  `0x4793e0`, `0x479550`, `0x479660`, `0x479840`, `0x4799b0`,
  `0x479b90`, `0x479e00`, `0x47a040`, `0x47a1b0`. Each checks
  `msg[0xd] == 0x186a2` (message magic/size tag), validates the
  global client, packs fields and hands the buffer to the socket
  layer. Registered by address (`SWAT_FN_WON_MSG_<addr>`), semantics
  not individually distinguished.
- **Global WON client object** (`DAT_006c9268`, vptr 0x65faa8):
  ensure `0x47ab40` (alloc 0x1c8 → ctor → vtbl+0x14), destroy
  `0x47abb0` (vtbl+0x10 + zero), ctor `0x47abd0` (member ctors,
  refcounted fields, allocs 0xf0/0x44), dtor `0x47afa0`
  (ring-list teardown, DeleteCriticalSection, base vptr 0x66647c),
  scalar dtor `0x47aeb0`.
- **Refcounted getters with incref**: `0x479800` ([+0x84]),
  `0x479b50` ([+0x88]), `0x479dc0` ([+0x64]).
- **Ring-list append** `0x47a2d0` (alloc 0xc node, link into circular
  list, copy element `0x5b64c0`, count++).
- **Ring-list teardown** `0x47aed0` (iterate, `0x5c11f0` +
  `0x485570` unlink per node).

## Batch 55 — sweep 0x47b000–0x47e000 (WON UI screens, connection timeout)

Again a Rizin-sparse WON region: 22 listed, 11 recovered by Ghidra walk.

- **WON client/session class chain** around vptr 0x65faa8/0x65fa7c:
  base tail `0x47b070`, dtor `0x47b150` (+scalar `0x47b130`), WON
  client dtor `0x47b1e0` (+scalar `0x47b360`), big dtor `0x47b3e0`
  (+scalar `0x47b3c0`), timer-member init `0x47b2d0` (0x30 alloc →
  `SWAT_FN_TIMER_GLOBAL_SET`), global release `0x47b340` /
  `0x47b380` (stops two members' vtbl+0x18).
- **Connection timeout** `0x47be20`: in state 6, if `[+0x150]`
  timestamp is older than 240000 ms → `0x480b50` on both members.
- **WON UI screens** opened via console commands:
  `0x47c1d0` ("run wonpickserver_con"), `0x47c430`
  ("run wondownload_con"), `0x47c860` ("run wonloginstatus_con"),
  `0x47c8e0` ("run wonchgpassstatus_con").
- **List/slot helpers**: `0x47c230` remove-at index (0x55e50),
  `0x47c270` name copy from +0xf0, `0x47c360` create 0x78 screen
  object, `0x47ccd0` find entry by name in +0x1a4 list.
- **Ini read** `0x47c960` (swat.ini + GetPrivateProfileStringA) and
  critical-section call wrapper `0x47bfc0` (`0x5b5800` + callback).
- vptr-only helper `0x47c060` (0x66647c) + scalar dtor `0x47c040`.
- **Big functions (tentative, registered by address)**: `0x47b640`
  (8449 units), `0x47be80`, `0x47c070`, `0x47c4b0` (5629),
  `0x47ca40` (3400), `0x47cd30` (4927 bytes / 39717 units).

## Batch 56 — sweep 0x47e000–0x481000 (WON connection/session internals)

WON networking again: 26 listed by Rizin, 4 more recovered by walk.

- Refcount release `0x47e0d0` ([+0x5c]); dtor chain
  `0x47e170` (+scalar `0x47e150`); WON client ctor #2 `0x47f0a0`
  (reuses 0x4493c0 base, vptr 0x65faa8, members 0x65fb…); big dtor
  `0x47f1c0` (+scalar `0x47f1a0`, vptr 0x65fb30); timer field init
  `0x47f3b0` ([+0xe0]=0, [+0xe4]=0xffff after `SWAT_FN_INIT_TIMER_30`).
- Teardown `0x47f9e0`: releases the socket object at +0x80
  (refcounted), zeroes +0x6c, resets u16 +0xd4 to 0xffff.
- Small tagged ctor `0x47e290` (vptr 0x65fb20); u16 array copy
  `0x47f070`; wrapper `0x480850` (`0x5cb970(8,8,0x20000,0x20000,0)`);
  find-by-name `0x480870` (strcmp at entry+2 in +0x58 list);
  decimal formatter `0x480a50` (`0x62c3d9` base 10 + smart-string
  assign into global buffer 0x6c91e0).
- **Registered by address (tentative)**: `0x47e2b0`, `0x47e540`,
  `0x47e890`, `0x47e9d0`, `0x47eb60`, `0x47f3d0`, `0x47f5c0`,
  `0x47fa70`, `0x47fc20`, `0x47fd40`, `0x47fe70`, `0x480280`,
  `0x4806c0`, `0x4808d0`, `0x480b50`, `0x480c10`, `0x480e40` —
  WON session/connection protocol functions whose exact roles need
  targeted follow-ups (notably they cluster around the WON client at
  `DAT_006c9268` and the socket object at +0x80).

## Batch 57 — sweep 0x481000–0x484000 (WON chat/join/create screens)

WON UI again (20 listed, 7 more by walk).

- WON screen openers via console: `0x4810d0`/`0x481170`/`0x4811e0`
  ("run wonchatstatus_con" variants), `0x4827c0`
  ("run wonjoingamestatus_con"), `0x482830`
  ("run woncreategamestatus_con").
- Socket/lifecycle: `0x4814a0` release u16 handle (`0x5cb7d0`),
  `0x4814c0` teardown + `0x5cb970(8,0,0x20000,0,0)`,
  `0x482700` teardown variant (same shape as `0x47f9e0`: release
  +0x80 refcounted socket), `0x4814f0`/`0x481620` WON session work.
- `0x481990` set +0x50 and iterate entries (fields +0xe6/+0xea/+0xee).
- `0x482ae0` set game info (names TEXT_SET×2, +0xac, u16 id +0xd4
  unless -1).
- `0x483c20` ctor (vptr 0x65fb6c, two interface params) + dtor
  `0x483cf0` (+scalar `0x483cd0`); `0x483db0` release two members;
  `0x483e10` activate + push entries (`0x555ce0`); `0x483ec0`
  sub-dtor (0x65fad0, +scalar `0x483ea0`).
- `0x483f20` name-dispatch table init (like `0x43d280`'s stacked
  {name, fn} pairs); `0x483fe0` sorted insert (binary search with
  compare callback + shift).
- **Registered by address (tentative)**: `0x481250`, `0x4814f0`,
  `0x481620`, `0x4819f0` (18k decompile units), `0x4828c0`,
  `0x482b40`, `0x482d30` (19k units), `0x483ac0`.

## Batch 58 — sweep 0x484000–0x487000 (MSVC STL instantiations)

This range is the compiler's STL template library statically linked:
`std::string` (narrow + wide) and the red-black tree behind
`std::map`/`std::set`.

- **std::string (narrow)**: assign-range `0x484160`, ctor
  `0x484330`, compare `0x4844c0`, compare-range `0x4848b0`,
  reserve `0x484920`, insert-range `0x484a90`, assign-n `0x4851a0`,
  alloc `0x485240`, release `0x484d00`, max-size `0x486470`,
  memmove-overlap `0x484cb0`, memcpy `0x485170`, strcmp `0x486990`,
  format `0x4866d0`/`0x486800`.
- **std::wstring**: assign `0x485330`, set-length `0x4853e0`,
  reserve `0x485400`, alloc `0x486480`, shrink `0x486580`,
  wcscmp-ish `0x4869f0`, wmemcmp range `0x486a60`.
- **Red-black tree**: header ctor `0x484360`/`0x484d50`,
  rebalance-insert `0x484510`, rebalance variants `0x485570`
  (insert), `0x485990`, `0x486050`; erase-range
  `0x484dc0`/`0x4850c0`; erase-node `0x485530`; insert-find
  `0x484e70`; destroy-all `0x485950`/`0x485d90`/`0x486430`;
  node create `0x485e00`/`0x486600`; next `0x486620`;
  min `0x486680`; hint insert `0x4843d0`.
- **RMString glue**: `0x484a40` RMSTRING_RELEASE (already
  registered) is the STL-string release used by the smart-string
  classes.
- Sub-object dtors for engine UI classes in the same span:
  `0x484570` (0x65fb5c), `0x4845d0` (0x65fb54), `0x484650`
  (0x65faa0), `0x484730` (0x65fad0), pair dtors `0x4847b0`,
  `0x484840`; dual vptr init `0x486e40`, vptr setter `0x486de0`;
  text draw rect `0x486f00`; big string op `0x486be0`.

## Batch 59 — sweep 0x487000–0x48a000 (RM render/UI drawing layer)

The RM framework's drawing and HUD layer (28 listed, 12 more by walk).

- **HUD/actor UI**: `0x488130` big key handler (compares the current
  actor id against `0x5e9cc0`, sets render flags +0x4c/+0x4d),
  `0x488610` render entry (calls `0x487ae0`), `0x487ae0` big draw
  (param-driven rect + text), `0x488090` set selection index
  (bounded), `0x4880b0` is-last predicate, `0x488400` set u16 +0x42
  + vtbl+0x58, `0x488450` reset index + vtbl+0x54.
- **Actor state rendering**: `0x487940` (per-state dispatch on
  current actor +0x8a8/0x928/0x914 fields), `0x487d80` (state field
  compare + lazy init), `0x488960` (key apply with `param_1 == 0x2c`
  and float 1.0 / index cases), `0x4871b0` per-frame delayed-decrement
  (0.2 s spacing on count +0x110), `0x487a90` anim getter by type
  0x17/0x18 via `0x622a30` lookup.
- **Delayed event list**: `0x487090` list init (`0x48c690` + copy
  fields), entries inited by `0x489f90` (fields from two gun-table
  string getters), dispatched by `0x489850` (timestamp <= game time
  → type 0x27 → `0x4093f0`, else `0x5e9eb0` with 7 params; then
  unlink+free). This is the queue that `0x4093f0`'s post-mission
  dispatch feeds.
- **Renderer state**: `0x4870c0` big setup (viewport fields
  +0x90…+0x9c from +0xf8/+0xfc/+0x108, modulo flags), `0x4872e0`
  flush A, `0x487590` state set, `0x487440` font select.
- **Tables/containers**: BST find by short `0x489390`, BST insert by
  short `0x489400`, object ctor `0x4896a0` (reuses 0x414c80 +
  0x416d40), `0x48...` sub-dtors `0x4876e0` (0x65e924 chain),
  `0x487cc0`, `0x4888a0`, `0x489780` (0x65ff48), `0x4899f0`;
  scalar wrappers `0x4876c0`, `0x487ca0`, `0x488880`, `0x489760`,
  `0x4899d0`; vptr reset pair `0x4898e0`; field setter `0x489a50`.
- **Registered by address (tentative)**: `0x488b40`, `0x488d20`,
  `0x489020` (big text/sprite draw), `0x4895c0`, `0x4898f0`,
  `0x489bf0` (3000-char parser with prefix tables).

## Batch 60 — sweep 0x48a000–0x48d000 (HUD/render object, text list, screen main)

- **HUD/render object** (vptr 0x65ff70, sub-objects 0x65ff94 at +4,
  0x65ff8c at +0x18): ctor tail `0x48a080`, dtors `0x48a2d0`
  (+scalar `0x48a230`), member dtor `0x48a250`, base sub-dtor
  `0x48c420` (+scalar `0x48c580`), `0x48c5d0` (+scalar `0x48c5b0`),
  `0x48c4f0` (+scalar `0x48c630`), 5-release dtor `0x48c460`,
  `0x48c9e0` (+scalar `0x48c9c0`).
- **Text line list**: `0x48bbc0` reset (50 ids = -1, 25 zeros),
  `0x48bbf0` append (u16 code, u32 arg, u8 flag into parallel arrays,
  capped 100), `0x48bc40` reset variant, table getter `0x48c550`.
- **Main screen update**: `0x48ce20` (16.5k units, registered by
  address) plus `0x48cc70` update (floats), `0x48cc00` conditional
  trio (`0x499b80`, `0x49e270`), `0x48cc30` key filter
  (Enter/Space → command 4 + 1.0 when not paused/in mission).
- **Big geometry/draw functions (tentative)**: `0x48a3f0`
  (draw call with string+id), `0x48a740` (hit/rect test),
  `0x48ac20` (rect clip + list), `0x48b190` (draw variant),
  `0x48b870` (rect setup), `0x48bcd0` (big), `0x48c0f0`
  (key switch incl. command 0x13 toggling `0x48bc40`/`0x48bbc0`).
- `0x48c380` team/name label lookup ("PLAYER", "RED_TEAM1",
  "RED_TEAM2", … by index).
- **Centered position compute** `0x48c690` (mode switch on `[0xe]`
  using engine screen dims from `PTR_DAT_006b0448`).
- `0x48c8b0` ctor (reuses `0x4493c0` base); `0x48c070` clear + draw
  call; `0x48b840`/`0x48b850`/`0x48b860` ptr getters (+4/+0x24/+0x3c).

## Batch 61 — sweep 0x48d000–0x490000 (RM draw/list objects, UI elements)

Rizin listed 16 of ~20; walk added the rest.

- `0x48dee0` init from params (stores rect/coords + list ptr +
  count); `0x48df50` big 3D-ish draw/transform (float math, trig,
  matrix helpers); `0x48e340` draw text into a 150×21 rect;
  `0x48e7d0` big draw variant.
- Object `0x48e440` dtor (vptr 0x66010c) + scalar `0x48e420`;
  `0x48e4e0` mode-gated vtbl dispatch (checks roster/world state
  then calls slot +0x54/+0x58 and `0x4918d0`).
- Array-backed UI objects (element 0xc×0x19 arrays with elem ctor
  `0x5b5940` / dtor thunk `0x503ca0`): `0x48ea30` construct,
  `0x48ec00` ctor, `0x48eca0` dtor, `0x48ed20` destroy helper,
  `0x48ea60` ctor (`0x4f1300` + member vptr 0x66033c), `0x48eae0`
  dtor, `0x48eba0` sub-dtor (0x660344), `0x48ed30`/`0x48eeb0` big
  dtors (+scalar `0x48ee90`).
- `0x48f510` big render/list function; `0x48fbe0` big render with
  local tables (4576 units); `0x48fff0` validity check against the
  9999999 sentinel and global `DAT_006c9394`.
- `0x48ea20` is a 5-byte thunk to `0x503ca0` (not registered).

## Batch 62 — sweep 0x490000–0x493000 (HUD UI elements, wheel list drawing)

The widget cluster behind `SWAT_FN_SCREEN_MAIN_UPDATE` (0x48ce20):
several UI-element classes sharing vptr 0x660440 with identical big
dtors (`0x490ea0`, `0x491b60`, `0x491d50`, `0x491ff0`, `0x4922f0`;
each frees its font/text handle and unregisters) plus scalar-deleting
wrappers (`0x490e80`, `0x491b40`, `0x491d30`, `0x491fd0`,
`0x4922d0`).

- **Text-in-rect draws** (150×21 rect via SetRect): `0x490a20`,
  `0x491a90`, `0x491ca0`, `0x491f20` (four variants, likely
  label/value/units/status fields).
- **Wheel/menu list drawing**: `0x4915f0` (rect from +0x78
  column width × +0x84 index), `0x4916c0` (variant), `0x491770`
  (draw with 0xff00ff color when +0xa8 set, mode +0xb4==2),
  `0x4918d0` (state update: mission-active check `0x477240`,
  wheel sound stop `0x476fb0`, +0x104 flag).
- **Position adjust** `0x4919c0` (switch on [0xe]: 6 alignment
  modes adjusting x by half/full width).
- **Entry equality** `0x490030` (same x and z, |y diff| < 0x12).
- **Per-frame poll** `0x490290` (any-input or 1 s elapsed →
  `0x490440` with throttle field +0x50).
- **Cursor handling**: `0x4929f0` (set cursor 0x506d40 when
  actor byte +0xb1c > 4) and `0x492a80` (widget-type byte +0x42 →
  `0x506b50` query, cursor 2 set/clear via `0x5068c0`/`0x506bc0`,
  then `0x492ca0`).
- **Dispatch** `0x492a40` (vtbl+0x58 when actor float +0xcd8 > 0,
  else vtbl+0x54, then `0x4918d0`).
- Sub-dtors `0x490070` (0x660344), `0x490130` (0x66033c).
- **Big functions registered by address (tentative)**: `0x490440`
  (input/update core, 3772 units), `0x4907f0` (SEH ctor),
  `0x490d40`, `0x490fb0` (3000-char buffer), `0x491150`
  (6235 units, 3000-char buffer + 52-char fields), `0x492130`,
  `0x492ca0` (5235 units, called from cursor handler).

## Batch 63 — sweep 0x493000–0x496000 (trace test, UI objects, clamp setter)

Sparse range: only 14 Rizin-listed functions across 12 KB. **Gap noted**
for the second pass (do not gap-walk now per revised workflow).

- **Actor trace test** `0x4934a0`: builds a trace from actor+0x1c via
  `SWAT_FN_WORLD_TRACE` (0x46f8b0) with mask 0xf10080 and checks the
  result against the actor id.
- **Big parsers (tentative)**: `0x493dc0` (3000-char buffer),
  `0x494510` (4200 units, char* param + 3000-char buffer),
  `0x4948e0` (5871 units, many locals).
- **Rect draw** `0x493f30` (SetRect + text).
- **UI objects**: dtor `0x4940d0` (vptr 0x6606d8, clears global
  DAT_006c9444), sub-dtor `0x494390` (0x660758), sub-dtor `0x494d60`
  (0x660788) + member ctor `0x494dc0` (0x555bd0 + 0x660788),
  dtor chain `0x495070` (0x65d6d4 family), ctor `0x495e10`
  (0x4493c0 base), dtor `0x495f70` (vptr 0x660860, several releases).
- **Mouse/click handler** `0x494ee0` (POINT local, 1894 units,
  tentative).
- **Clamp setter** `0x495cc0`: `[+0x50] = param2`, `[+0x54] = clamp(param1,
  ±DAT_006c9488)`.

## Batch 64 — sweep 0x496000–0x499000 (view object family, renderer element)

Small gaps deferred (second pass). 13 listed, one already named
(`SWAT_FN_VIEW_ELEMENT_LOOK` 0x496ff0).

- **Actor mask helper** `0x4966c0`: `0x49a7b0(param, 1 << actorByte[+0xaf4])`
  with SEH frame (986 units).
- **View object dtor family** (vptr 0x66099c, member at +0x88 vptr
  0x660994, release at +0x9c): three identical variants `0x496860`,
  `0x496960`, `0x496a40`; sub-dtor `0x4971e0` (0x660994).
- **Vec3 pair setter** `0x496f30`: `[+0xe4..+0xec] = p1`, `[+0xd8..+0xe0] = p2`.
- **Vptr reset** `0x497280`: `[+0x20] = 0x65e924`, u16 `[+0x44] = 0`.
- **Huge merged blob** `0x497390` (5659 bytes, 27504 decompile units) —
  registered by address; likely several functions merged by analysis.
- `0x498a30` ctor (0x65d6cc base tail), `0x498b60`/`0x498c30` dtor
  twins (0x65d6d4 chain), `0x498de0` ctor (vptr 0x660d60, renderer
  vtbl+0x58 call, member 0x660788).

## Batch 65 — sweep 0x499000–0x49c000 (wheel/inventory HUD screen)

Moderate gaps deferred (second pass). 28 listed.

- **Screen key/event handling**: big `0x4991c0` (8034 units, by
  address), key filter `0x499730` (key 0x2f toggles flag +0x8c,
  0x22 press...), big event handler `0x499bc0` (2681 units; gates on
  actor state byte +0xdf0 not 3/4, flag +0x8c, find-by-type 0x17,
  calls `0x41d360`...), big `0x499d30` (3589 units, SEH, has an
  unreachable block removed by analysis).
- **Entry list helpers** ([entry+0x40] key): find-or-error
  `0x499a20` (error 0x555d10), silent find `0x499a90`, plain find
  `0x499b80`; release helper `0x499ae0` (0x555f30 + virtual dtor).
- **Random player name** `0x499b00`: if no pending input, `rand()%3+1`
  → format "RANDOM %d" → set PLAYER text.
- **Color mask** `0x499fb0`: engine byte +0x7a4 == 0 →
  `0x5e9c70(~(1 << actorByte[+0xaf4] & 0x1f) & 0xffffff)` else all-white.
- **Timed u16 set** `0x49a610` (2 s since [+0x110] → set [+0x108],
  reset [0x84], vtbl+0x58) and timer update `0x49a660`
  (`0x5e9d80((idx+1)*10)`, stamp, vtbl+0x54).
- **Draw functions**: text-in-150×21 `0x49a2d0`; full draw `0x49a3b0`;
  big list layout `0x49a940` (3245 units, SetRect from screen dims);
  big draw `0x49ac70` (3634 units, enter draw, `0x55f410`, text out
  +0xb0); rect clamp `0x49b040` (ftol into +0xf4/+0xf8 clamped by
  +0xb8/+0xc0); `0x49a7b0` shared layout helper (called by
  `0x4966c0` and `0x49b0d0`, the latter passing
  `1 << actorByte[+0xaf4]`).
- `0x49a050` ctor-ish (min clamp 1, vptr 0x660a54); sub-dtors
  `0x499ff0` (0x660dd0), `0x49a0f0` (0x660dd8); dtor chain
  `0x49b200` (vptr 0x660fc4, mission-gated wheel sound stop +
  `0x4768b0`); `0x49bdd0` = mission-gated wheel sound stop wrapper.
- **Label build** `0x49b310`: format "arial 15pt %s vest" via
  `0x42fc10`; `0x49a920` copies +0xfc/+0x100 → +0xf4/+0xf8 and
  clears +0x24; big `0x49bdf0` (find type 0x17, flag +0x69,
  vtbl+0x54...).
- `0x49a4e0` is a 5-byte thunk to the UI element dtor `0x490ea0`
  (batch 62) — not registered.

## Batch 66 — sweep 0x49c000–0x49f000 (wheel HUD objects continued, fade/clamp, killcmd)

Moderate gaps deferred (second pass). 23 listed.

- **HUD element objects** (arrays of 4×5 strings at +0x10c torn down
  via `0x62a4c7(..., FUN_00460f90)`): dtor tail `0x49c140`, ctor
  `0x49c540` (vptr 0x661114, `0x406350` base), init `0x49c010`
  (8 params) and `0x49d2b0` (8 params + ftol), update `0x49c1a0`
  (stamp +0x190, iterate strings), big update `0x49cc00`
  (fields +0x200/+0x204/+0x210/+0x214, calls `0x431f40` per list
  byte), rect draw `0x49c3e0`.
- **KillCmd dispatch** `0x49d190`: reads "KillCmd" ini string
  (`0x42d830`), strcmp against a 256-char buffer chain.
- **Text/layout helpers**: big `0x49cce0` (5885 units, char* params,
  analysis removed unreachable blocks), big `0x49d7a0` (3086, calls
  `0x56b5xx` renderer), big `0x49da30` (2235, SetRect + floats +
  engine), `0x49dcc0` (6 params), big `0x49dfd0` (2831, gated on
  +0x90 count), big `0x49e270` (5744, float* pairs + float),
  big `0x49e910` (3695), `0x49ec90` (1301, iterate lists),
  big `0x49ed90` (4734, 2 params).
- **Fade/clamp state**: reset `0x49dc10` (zeros, scales = 1.0,
  [0x1c] = -1), fade update `0x49dc40` ([2] += dt·[1]; below 1.0 →
  full reset), clamp update `0x49dc90` ([8] += dt·[4]; floor 0).
- **List release update** `0x49de80`: iterate +0x8c list, release
  entries whose object is null (`0x555f30`, `0x497280`, `0x555aa0`).
- Ctor `0x49e860` (0x65d6cc base tail); dtor chain `0x49d3e0`
  (0x65d6d4 family).

## Batch 67 — sweep 0x49f000–0x4a2000 (menu list iteration, UI object setup)

Gaps deferred (notably ~3.5 KB after 0x4a0300) for the second pass.

- **Container iteration helpers** (begin/end pairs): `0x49f120`
  (`0x4a23e0`..`0x4a2420`), `0x4a0250` (`0x4a2960`..`0x4a29a0`);
  similar big walkers `0x49f1d0`, `0x49f320`, `0x49f490`,
  `0x49f590` (param), plus near-identical twin pairs `0x49fa20`/
  `0x49fcc0` (1478) and `0x49fb40`/`0x49fde0` (1888) — likely
  narrow/wide or const/non-const template instantiations.
- **Big functions registered by address (tentative)**: `0x49f700`
  (4267 units, 2 params), `0x49ff60` (4694, 2 params), `0x4a1250`
  (3301, 300-byte buffer + many params), `0x4a1d40` (2515, uses
  GetTickCount).
- **UI object setup** `0x4a11a0`: set [0x3c]=-1, `0x460fa0`
  ("&DAT_00695c98" module name), `0x4a2280(name string)`, then
  `0x4a29e0` begin.
- **Triple alloc stores** `0x4a1590`, `0x4a15e0`, `0x4a1630`:
  identical `{ p = alloc(0xc); p[0]=a; p[1]=b; p[2]=c; 0x555d10(p); }`
  (three list/triple constructors).
- Ctor `0x4a1680` (vptr 0x6612ec, member 0x661354), dtor
  `0x4a0300` (vptr 0x661284), sub-dtor `0x4a1ef0` (0x661354).

## Batch 68 — sweep 0x4a2000–0x4a5000 (selection container, 28 iterators, template run)

- **Selection container** (index at +0x3c, entry array at +0x24,
  entry field +0xb0): set index `0x4a2350` (returns 1),
  resolve-selection `0x4a2a60` (2088 units, find-or-insert by name),
  get-by-index `0x4a2bb0`, get-selected `0x4a2c10`, selected name
  `0x4a2c60`, name find `0x4a2280` (1500 units), dtor `0x4a20c0`
  (vptr 0x661380).
- **28 identical selection getters** `0x4a2360`–`0x4a2a20` (28 ×
  ~60 bytes, same body: `if (idx >= 0) entry = array[idx]; if
  (entry[0xb0] == -1) return entry[...]`). These are the
  begin/end/iterator methods consumed by batch 67's walkers
  (`0x4a23e0`/`0x4a2420` pair, `0x4a2960`/`0x4a29a0` pair).
  Registered `SWAT_FN_SELECTION_GET_1..28` in address order.
- Ctor `0x4a3000` (1583), dtor `0x4a31e0` (vptr 0x6613xx), dtor
  `0x4a2ff0` (vptr 0x661380), big `0x4a32a0` (4823 units, many
  stack params) and `0x4a37c0` (4122, char param).
- **Nine near-identical template instantiations** `0x4a3b00`,
  `0x4a3d60`, `0x4a3fc0`, `0x4a4220`, `0x4a4480`, `0x4a46e0`,
  `0x4a4940`, `0x4a4ba0`, `0x4a4e00` (~600 bytes each, 2693–2744
  units, same u16-loop body) — registered as `SWAT_FN_TMPL_<addr>`.

## Batch 69 — sweep 0x4a5000–0x4a8000 (container chain iteration, dtor family)

- **Big container functions**: `0x4a5060` (2741), `0x4a52c0`
  (4103, char param), `0x4a55f0` (2669), `0x4a5850` (3157, 4 params)
  — same u16-loop shape as the batch-68 templates; registered by
  address.
- **Chain iteration over the selection container** (entry chain via
  `[+0x28]`, next = `entry[0xb0]`): getter `0x4a5a40`, variants
  `0x4a5a90` (1625), `0x4a5b90` (1272), then **30 identical
  ~55-byte methods** `0x4a5d30`–`0x4a6470` (`SWAT_FN_CHAIN_ITER_1..30`;
  the last returns the entry name). One per derived class, same
  template body.
- **Text/parse**: `0x4a64b0` (2171, two params), `0x4a6610` (2274,
  one param) — u16-loop text handling.
- **Ctor/dtor family**: ctors `0x4a6770`, `0x4a6800`, `0x4a6a50`
  (8 params), `0x4a7e50`; init `0x4a7e10` (zeros + vptr); ten dtor
  variants `0x4a6ae0`–`0x4a7be0` (400–492 units each, vptr resets).

## Batch 70 — sweep 0x4a8000–0x4ab000 (string registry, debrief dispatch)

Sparse range (13 listed; most bytes are the 7.8 KB merged blob at
`0x4a8790`). Gaps deferred to the second pass.

- **String registry** around the interned-string table: lookup
  `0x4a8720` (intern via `0x407750` + token table find `0x46d280`),
  register `0x4a8770` (intern + BST insert `0x46d890`), BST u16
  find/insert `0x4a8550` (0xffff sentinel), wrapper `0x4a86f0`
  around the big string parse `0x46e230` (returns its first arg).
- **Name-keyed lookups**: `0x4aa710` (3489 units, strcmp on the
  interned string), `0x4aa9a0` (838, compares name against
  "DebriefMain" → debrief dispatch), `0x4aaa20` (2642, resolves
  attribute names like "Years" via the PTR_s_Years table),
  `0x4aac90` (3732, same param shape, second attribute resolver).
- Init `0x4a86d0` ([0]=0x44, rest 0); stub `0x4aac80` (return 1).
- Sub-dtors `0x4a8440` (0x6613a8), `0x4a84f0` (0x661370).
- **`0x4a8790`** is a 7835-byte analysis-merged blob (36272 units) —
  registered as a blob marker only.

## Batch 71 — sweep 0x4ab000–0x4ae000 (officer equipment UI: toolkit/shoes)

- **Equipment name getters**: class name `0x4ab070`
  (`PTR_DAT_006a5098[0x452e30(id)]`), toolkit `0x4ab090`
  (`PTR_s_Toolkit_006a5040[[+4]*2]`), shoes `0x4ab0a0`
  (`PTR_s_Shoes_006a5080[[+8]]`).
- **Equipment cycling**: toolkit next `0x4ab0b0` / prev `0x4ab0e0`
  (strcmp-based wrap), shoes next `0x4ab210` / prev `0x4ab240`.
- **Slot meta 0xc cycling**: inc `0x4ab1a0` / dec `0x4ab1d0`
  (wrap 0..5, via batch-41 `0x451f20`/`0x451ef0`).
- **Three identical 1687-unit functions** `0x4ab300`, `0x4ab480`,
  `0x4ab600` (same param shape) — template instantiations.
- **Value formatting**: `0x4ab780` id compare (`0x4529e0`, special
  ids 0x45/0x46), `0x4ab8c0` (string via `0x452760(param-10)`),
  `0x4ab930` (`0x452f30`), `0x4ab980` (`0x4522a0`),
  `0x4ab9d0` (`0x4559a0`, 3 params), `0x4aba30` (`0x455d80`) —
  all format the value to decimal into a 100-byte buffer.
- **`0x4aba80`** is a 6288-byte analysis-merged blob (19546 units) —
  marker only. Big `0x4ad310` (10395 units) and `0x4adfc0` (932)
  registered by address / tentative.

## Batch 72 — sweep 0x4ae000–0x4b1000 (big UI/session functions)

Sparse range (9 listed). Gaps deferred to the second pass.

- BST chain find `0x4ae0a0` (u16 key walk, same shape as 0x46d040).
- Ctor `0x4ae150` (0x65d6cc base tail), dtor `0x4ae1f0`
  (vptr 0x6614bc). `0x4ae280` is a 5-byte thunk to `0x460f90`
  (not registered).
- **Big functions**: `0x4af4b0` (9198 units, 260/1024-char buffers),
  `0x4afa90` (5723), `0x4aff00` (12061), `0x4b0690` (2620 bytes,
  15290 units) — registered by address.
- **`0x4ae900`** (2992 bytes, 39643 units) is an analysis-merged
  blob marker.

## Batch 73 — sweep 0x4b1000–0x4b4000 (command handlers, big UI updates)

Sparse-ish range (13 listed); gaps deferred to the second pass.

- **Packet copy ctor** `0x4b10d0`: builds a cloneable queue packet
  (vptr 0x65d568) from another packet's fields + buffer params.
- **Name-compared command handlers** (dispatch on the string at
  `[[this+0x10]+4]`): `0x4b1150` (compares "Inc…", 4560 units),
  `0x4b1560` (compares "IncTactical"), `0x4b2880` (compares
  `DAT_006a4804`) — the officer/equipment increment commands.
- **Big UI/update functions registered by address (tentative)**:
  `0x4b1780` (5363), `0x4b1ad0` (5239), `0x4b1e60` (11031),
  `0x4b2560` (3704), `0x4b2a50` (3317), `0x4b2cc0` (8715),
  `0x4b3450` (5934), `0x4b3920` (10847).
- Out-param helper `0x4b33a0` (996 units, returns param_1).

## Batch 74 — sweep 0x4b4000–0x4b7000 (command class family)

25 listed; gaps deferred.

- **Command-class family** (each with its own vtable and a big method
  taking the same param shapes): dtors `0x4b4a70` (0x6614c4),
  `0x4b5500` (0x66152c), `0x4b5790` (0x661594), `0x4b5ba0`
  (0x6615fc), `0x4b5ec0` (0x661664), `0x4b6130` (0x6616cc),
  `0x4b6500` (0x661734); matching methods `0x4b5690`, `0x4b5d60`,
  `0x4b5fc0`, `0x4b6370`, `0x4b6f90` (all `(param…, char, param…)`
  send-style shape with 100-byte buffers), plus `0x4b53a0` and
  `0x4b59e0`.
- **Name dispatch** `0x4b4e90`: `0x4a2bb0` (selection container get)
  then `0x4b4ed0` (name compare handler); `0x4b51c0` set-name with
  empty-string default.
- **Tick** `0x4b5220` (GetTickCount, unreachable block removed by
  analysis) and big `0x4b6980` (6394 units).
- **Three identical 1529-unit functions** `0x4b4510`, `0x4b4630`,
  `0x4b4750`; big `0x4b40b0` (4279), `0x4b4360` (2165),
  `0x4b4890` (1953).

## Batch 75 — sweep 0x4b7000–0x4bb000 (command family continues, switch dispatch)

27 listed over 16 KB (first 0x4000-wide batch); gaps deferred.

- **Command family continuation**: dtor `0x4b7150` (0x66179c),
  set-name `0x4b7700` (`0x460fa0(param string)`), big `0x4b77d0`
  (4896), many-param `0x4b7d50` (2263, 11 params), ctor `0x4b7f20`.
- **Alloc-store pairs** (`p = alloc(0xc); p[0..2] = a,b,c` into a
  member): `0x4b80f0` (+0x80), `0x4b8130` (+0x84), `0x4b9620`
  (+0x40), `0x4b9660` (+0x44); set-if-zero `0x4b9f20` (+0x40).
- Rect copy `0x4b8830` (+0x48/+0x4c into locals).
- **Switch dispatch** `0x4ba210` (switch on `[+4]`, 2653 units).
- **Big functions**: `0x4ba450` (10617 units), `0x4bac50` (4066,
  7 params), `0x4bafb0` (2545, 4 params), `0x4b9a50` (3950).
- Dtors `0x4b9010` (0x65d6d4 family D), `0x4b91c0` (0x6618d4),
  `0x4b9470`; middling members `0x4b8470` (2081), `0x4b85b0`
  (2036), `0x4b86f0` (991), `0x4b8f30`, `0x4b90d0`, `0x4b9370`,
  `0x4b9d60`.

## Batch 76 — sweep 0x4bb000–0x4bf000 (element/AI command helpers)

28 listed (0x4bb500 already named). 0x4000-wide batch; gaps deferred.

- **Element helpers**: `0x4bb1e0` get element field (via 0x624620, returns +0x38 by +0x70 flag); `0x4bb220` reset element state (clears indices, calls 0x471250/0x472670); `0x4bb260` select nearest element indices (9999999 sentinel).
- **Mode/command checks**: `0x4bb390` applies action (0x505110/0x4ea830); `0x4bb410` validates selected element indices vs globals; `0x4bb540` is-in-element-mode flag check (+0x278/+0xdf0==5); `0x4bbee0` is mode 1..3.
- **Big element/command logic (tentative names)**: `0x4bb570` (4753), `0x4bb8a0` (7240), `0x4bbf00` (10231), `0x4bc9c0` (4040), `0x4bcd10` (6394), `0x4bd310` (3502), `0x4bd670` (1556), `0x4bd7c0` (1797), `0x4bd940` (2253), `0x4bde50` (2678), `0x4be170` (5120), `0x4be550` (1451), `0x4bea30` (8996).
- **State stores/helpers**: `0x4bccd0` store command params (+0x558..+0x564); `0x4bdb20` reset/clear substate; `0x4bdc10`/`0x4bdce0` similar param-apply helpers (different EH labels); `0x4bddb0` reset command state (+0x58a/0x518/0x51c); `0x4be0a0` angle/distance calc.
- Smaller: `0x4bc870` (1347), `0x4be170`/etc. as above.

## Batch 77 — sweep 0x4bf000–0x4c3000 (AI command/door logic continuation)

30 listed. 0x4000-wide batch; gaps deferred.

- **Small helpers/ctors**: `0x4c0a50` reset (calls 0x471250/0x472670); `0x4c0a80` ctor (vptr 0x65d56c, inits 0x558); `0x4c0b10` ctor/vptr set (0x66033c); `0x4c10c0` normalize 3-int index triple (9999999 sentinel).
- **State/flag helpers**: `0x4c1020` set pending action (+0x46e/+0x474/+0x4a0); `0x4c1830` pending-action timer check (+0x46c vs _DAT_006a76cc).
- **Decision/step functions (tentative, entity+command context)**: `0x4bf140`, `0x4bf210` (4416), `0x4bf4d0` (3689), `0x4bf7a0`, `0x4bf9e0` (6028), `0x4bfe90`, `0x4bfff0`, `0x4c00f0`, `0x4c01a0` (distance/type gate), `0x4c0200`, `0x4c0920`, `0x4c0d50` (3794), `0x4c1150` (7760), `0x4c1880/1990/1af0/1bc0/1c80` (float-param selectors returning int), `0x4c1d90` (5856), `0x4c2260` (3708), `0x4c2530` (5771), `0x4c2af0` (2732), `0x4c2d80`, `0x4c2ec0` (5266).
- This range is dense AI/command/element logic; names kept conservative (tentative) pending deeper second-pass labeling.

## Batch 78 — sweep 0x4c3000–0x4c7000 (AI cmd tail + UI/text input)

17 listed (0x4c5f20/0x4c5f60 already named wheel rotate). 0x4000-wide batch; gaps deferred.

- **AI/command tail (tentative)**: `0x4c3320` (3547), `0x4c35e0` (3791), `0x4c5400` (1690, builds 240-byte local), `0x4c55c0` (10136, big param-heavy fn).
- **`0x4c39e0`** (6398 bytes, 39159 units) is an analysis-merged blob — marker only.
- **Wheel/UI helpers**: `0x4c5f90` wheel/action dispatch (DAT_006c9888, param2/3/4 cases); `0x4c6330` trig vector calc (fsin, builds vec); `0x4c63b0` reset+setup (471250/472670); `0x4c64c0` init/copy from params (sets +0x18/0x1a etc.); `0x4c6610` char-allowed check (backspace/range); `0x4c6660` text input handler (3498); `0x4c68f0` small state step (7->8->9, calls 0x4d69e0); `0x4c6920` text input/validate (4089); `0x4c6c60` text input helper (2457); `0x4c6e60` text parse/advance (2645).

## Batch 79 — sweep 0x4c7000–0x4cf000 (text input/char handling + grid/coord/path helpers)

74 functions (0x8000 window; classified via rizin disasm, no trivial thunks/dtors found; REA decompiled in parallel). Gaps deferred.

- **Text/char input (0x4c7060–0x4c8290):** `0x4c7060/7100/71d0/7340/73c0/7460/7530/7760/7b50/7d00/7da0/7e40/7ee0/7fe0/8110/81c0/8290/87e0` text-field/key handlers (char codes 8/9/backspace/tab, local buffers; tentative). Helpers: `0x4c72f0` char-class lookup, `0x4c7310` bit-test allowed, `0x4c7690` input state helper, `0x4c7740` copy 3 dwords, `0x4c8240` bool wrapper for `0x4e72c0`, `0x4c8270` vcall `[*+0x18]` if slot set.
- **Element/grid selection (0x4c89e0–0x4cc4a0):** `0x4c89e0` find by param (`0x42ebd0`), `0x4c8a20` contains-id, `0x4c8a50` index-of, `0x4c8aa0` apply-to-all, `0x4c8bf0` reset (9999999 sentinels), `0x4c8c20` big grid/select (4590), `0x4c8fe0` ftol helper, `0x4c9020` init table (loops/LAB), `0x4c9100` big init (5564), `0x4c94e0` store 3 shorts, `0x4c9500` iterate/apply, `0x4c95e0` big query (4212), `0x4c9930/9c80` big grid ops (4044/8173), `0x4ca1e0` char offset, `0x4ca200` bit unpack, `0x4ca2e0` bounds check 3 shorts, `0x4ca320/ a430/a4e0` nearest/score helpers, `0x4caa50` two-call helper (0x4d6b60/0x4d7340), `0x4caa80` copy 3 shorts, `0x4caaa0/cac70/aeb0/b2b0/b990/bab0` grid/path search fns (tentative), `0x4cbc70` linear index (3 shorts), `0x4cbcb0` index via decompose, `0x4cbd10/be80` coord decompose/compose, `0x4cbfe0/c190/c4a0` grid query fns, `0x4cc160` 3-short lt compare.
- **Path/visibility/AI movement (0x4cc6d0–0x4cef60):** `0x4cc6d0` big path/move (5993), `0x4ccbc0` normalize 3-int 9999999 triple, `0x4ccc90` big path fn (5714), `0x4cd180/380/430/880/ddb0/e0b0/e360/e760` path/LOS/step functions (tentative), `0x4cedc0` copy 6 dwords+byte, `0x4cee10/ef60` collect/select from list.

## Batch 80 — sweep 0x4cf000–0x4d7000 (grid occupancy + direction/octant kit + debug log)

77 listed (0x8000 window); rizin pre-classify found no trivial thunks/getters/dtors; all REA'd in parallel. Gaps deferred.

- **Grid/cell records** (arrays at +0x370 with 0x18-byte stride): `0x4cf4b0`/`0x4cf600` cell lookup by index, `0x4cf460` init 9999999 triple, `0x4cf950` 3-short greater-equal compare, plus big grid fns `0x4cf0a0` (3214), `0x4cf300` (1800), `0x4cf500` (1383), `0x4cf660` (4145), `0x4cf980`/`0x4cfa00`/`0x4cfaa0` iterators, `0x4cfaf0` (4625), `0x4cfed0` (6256), `0x4d0410` (4200), `0x4d08d0` (8493).
- **Loop-call helpers**: `0x4cfe90` (calls 0x4c8270), `0x4d2c60` (calls 0x4c9500), `0x4d35e0` (calls 0x4cfed0).
- **Array helpers**: `0x4d0850` push record (max 99 at +0x320), `0x4d0890` find record.
- **Message/UI**: `0x4d0f50` message dialog (tagMSG + CHAR[152]), `0x4d1040`, `0x4d1370` (10 params), `0x4d16c0`, `0x4d1690` reads flags +0x128/+0x114.
- **Grid/planning fns**: `0x4d1200`/`0x4d1260` contains/index loops, `0x4d12c0`, `0x4d17a0`, `0x4d1a20`, `0x4d1c60`, `0x4d1e50`/`0x4d1f00` near-identical pair (624), `0x4d1fb0` (4723), `0x4d24e0`, `0x4d27d0`, `0x4d2930`, `0x4d2cb0`/`0x4d2d50`/`0x4d2e00`/`0x4d2eb0`/`0x4d2f50` sentinel-triple guarded ops, `0x4d3090` bool, `0x4d30f0` returns ptr, `0x4d32c0` (8 params), `0x4d3620` (6551), `0x4d3b70`, `0x4d3f40`, `0x4d40b0`, `0x4d43b0` (10 params), `0x4d46c0` (8907), `0x4d4d60`, `0x4d4f50` (9265, 12 params), `0x4d5660`, `0x4d5930`, `0x4d5d30`, `0x4d5e60`, `0x4d6110`.
- **Setter**: `0x4d4f40` `[+8] = param ?: *this`.
- **Tile/direction kit**: `0x4d6460` index switch (strides 5/2/3), `0x4d6680` planning helper (3273), `0x4d69c0` 9x9 table lookup, `0x4d69e0`/`0x4d6a20` dir mod 8 pair, `0x4d6a60`/`0x4d6ae0` near-identical can-move checks, `0x4d6b60` dir → dx/dy switch, `0x4d6c60` dir add (bounds -1..1), `0x4d6cf0` angle → octant (pi/8 sectors), `0x4d6e40` octant → angle table (pi/4), `0x4d6ef0` dir compare/step, `0x4d6f40` dir rotate by 4, `0x4d6f60` dir mod 8.
- **Debug log**: `0x4d64f0` lazy open AIDebug.txt, `0x4d6510` close, `0x4d6530` write+flush; `0x4d6640` clear 9-byte array (skips index 7).

## Batch 81 — sweep 0x4d7000–0x4df000 (officer arrays + timers + ctors)

53 listed (0x4dd3e0, 0x4defb0 already named). 0x8000 window; rizin pre-classify found no trivial thunks/getters/dtors; 51 REA'd in parallel. Gaps deferred.

- **Officer arrays** (counts at +0x48c0 / +0x278f0, 0x688/0x5e8 strides): iterate `0x4dc5e0`, find by id `0x4dda30`, flag check `0x4dd410` (`DAT_006c9888+0x278fa+idx`), loops `0x4de4b0`/`0x4de5b0`/`0x4de6d0`, plus members `0x4ddb50` (4727), `0x4ddf40` (4813), `0x4de340` (1830), `0x4de770` (5297), `0x4deb60` (2762), `0x4dee00` (1798).
- **Timers (GetTickCount)**: `0x4dc9b0` (4193), `0x4dce00` (2407), `0x4dcff0` (2025), `0x4dd190` (3224, updates `DAT_006c988c+0x18`).
- **Ctors/resets/dtors**: `0x4d74c0` init, `0x4d74e0` releases +[4]/+[2] (0x555aa0), `0x4d9f60` ctor (vptr 0x662d00 + sentinels), `0x4d9fa0` reset, `0x4d9fc0` cleanup (vtable +0x514, clears +0x558), `0x4da6d0` reset, `0x4da710` ctor, `0x4da8a0` reset pair (0x4e9410 + 0x472670/0x472640), `0x4da8d0` init (float -1000.0 at +0x10), `0x4dc2c0` ctor (vptr 0x65d56c, [3]=0xfff), `0x4d9410` (4970), `0x4d99a0` (2247), `0x4d9b80` (1957), `0x4db230` (1159), `0x4dc2e0` (2855), `0x4dc4f0` (1039).
- **Small state/angle kit**: `0x4d7080` clear 9-array (dup of 0x4d6640), `0x4d71a0` toggle state, `0x4d7340` state → out (0xffff/0/…), `0x4d7380` angle → facing (-1/0/1 at ±pi/2).
- **Big/mid functions (tentative)**: `0x4d71e0`, `0x4d7540` (bool, 2307), `0x4d76b0` (9316), `0x4d7d20`, `0x4d7e60`, `0x4d7f90`, `0x4d8110`, `0x4d8230` (11340), `0x4d8910`, `0x4d8950` small range getter, `0x4d8970`/`0x4d8d40`/`0x4d9020` (7-8 param send style), `0x4db360` (13862 units).

## Batch 82 — sweep 0x4df000–0x4e7000 (officer AI handlers + 0x30-array + path kit)

78 listed (5 already named), 73 REA'd in parallel; rizin pre-classify found no trivial matches. Gaps deferred.

- **Officer slot table** (`DAT_006c9888 + 0x278fa`, 0x688 stride): `0x4e5a60`/`0x4e5aa0`/`0x4e5ae0`/`0x4e5b20` slot ptr/get/set (fallbacks +0x77c/+0x7ac/+0x7c0), `0x4e0820` find officer + RESTRAIN command, `0x4e4b70` find-officer loop, near-identical trio `0x4e3940`/`0x4e3970`/`0x4e39a0` + `0x4e39d0` ([2]==3 action), `0x4e4850` (3488), `0x4e4c40` (3067).
- **Per-type handler family** `(param_1, param_2*, float)`: `0x4e1390`, `0x4e16e0`, `0x4e1840`, `0x4e19d0`, `0x4e1b20`, `0x4e1ca0`, `0x4e1df0`, `0x4e1f40`, `0x4e20c0`, `0x4e2410`, `0x4e26b0`, `0x4e2950`, `0x4e2c30`, `0x4e2e40`, `0x4e3000`.
- **Big functions**: `0x4df520` (11189), `0x4dffa0` (5562), `0x4e0bf0` (7462), `0x4e1200` (2108), `0x4e3210` (swap loop via 0x4727b0/0x4d1200), `0x4e32e0` (2027), `0x4e3450` (1931), `0x4e3590` (2331), `0x4e3740` (2689), `0x4e38f0` (render, DAT_00697a30), `0x4e5b70`/`0x4e5ce0`/`0x4e5ed0` path fns.
- **Setters/resets**: `0x4df270` set byte +0x10, `0x4dff80` (0x472640), `0x4df440` reset loop, `0x4e6440` sentinel reset, `0x4e03d0` wrapper (0x4e03f0).
- **Vector/misc kit**: `0x4e6110` 3-int subtract, `0x4e6140` direction-add switch, `0x4e6280` clamp/wrap, `0x4e62b0` compare (1296), `0x4e6400` debug print triple ("%d %d %d" → debug log write), `0x4e6470` (908), `0x4e6ef0`/`0x4e6f80` sentinel checks (-1000.0 = 0x4cbebc20).
- **0x30-stride array family**: `0x4e65b0` alloc count*0x30, `0x4e6630` realloc, `0x4e66c0` free, `0x4e66e0` (4119), `0x4e69b0` find free, `0x4e6a40` first used, `0x4e6a80` next free, `0x4e6ac0` first free, `0x4e6af0` find, `0x4e6b50` (1567), `0x4e6ca0` apply, `0x4e6d10` (1908), `0x4e6e60` (990).
- `0x4e3a10` (3646 B, 14039 units) and `0x4e4f00` (2847 B, 16485 units) are analysis-merged blobs — markers only.

## Batch 83 — sweep 0x4e7000–0x4ef000 (team/officer AI core + element state machine)

72 listed (0x4e9480 already named). 0x8000 window; pre-classify no trivial matches; 71 REA'd in parallel. Gaps deferred.

- **Officer/team core around `DAT_006c9888`** (+0x1519c officer count): `0x4e8510` team iterate, `0x4e72c0` (3227, the fn wrapped by batch-79 `0x4c8240`), `0x4e7050` (1946), `0x4e7780` (3025), `0x4e7bc0` (6441), `0x4e8600` (10506), `0x4e8dd0` (2078), `0x4e8f80` (1106), `0x4e8fd0` char getter (switch, reads +0x1f), `0x4e9030` wrapper → `0x4e90b0` (3596), `0x4e92f0`, `0x4e93b0`.
- **Element state machine** (state byte at [0], float at +8): `0x4e9410` reset (14 bytes), `0x4e9420` state-4 float compare, `0x4e9460` init state 1, `0x4e94a0` (799), `0x4e9500` reset (+0x358.. via 0x503ca0), `0x4ea450` check (state 2/4), `0x4ea480` apply, `0x4eaa10` set +0x478, `0x4eaa80` timer (`_DAT_006a76d0+0x448`), `0x4eaae0`/`0x4eab50` ftol compares, `0x4ec4b0` set 0xfe/0xfb.., `0x4ed030` reset (3x 0x503ca0).
- **Big functions (tentative)**: `0x4e9560` (3178), `0x4e9820` (3264), `0x4e9aa0` (2342), `0x4e9cd0` (7445), `0x4ea4e0` (3562), `0x4ea670` (3457), `0x4ea830` (3887), `0x4eabe0` (1852), `0x4ead40` (1712), `0x4eaec0` (3707), `0x4ebc80` (2612), `0x4ebf60` (5524), `0x4ec950` (9069), `0x4ed060` (3876), `0x4ed470` (3165), `0x4ed6e0` (5065), `0x4edc20` (5897), `0x4ee130` (4601), `0x4ee360` (3370), `0x4ee540` (2646), `0x4ee760` (2723), `0x4ee960` (2866), `0x4eeb70` (6269), `0x4eef60` (2466, name-command fn).
- **Small helpers**: `0x4e7570`/`0x4e7680` near-identical pair, `0x4e9c90` range get (4..6 → 0x502ff0), `0x4ea310` dir clamp -2..2 → +0x35c, `0x4ebc30` mode check (+0x300 1..3, not 3/4), `0x4ebc60` [+4] byte getter, `0x4ec6c0`/`0x4ec780`/`0x4ec820`/`0x4ec8b0` four near-identical 10000/40000 scale ladders, `0x4ec350` sentinel triple check, `0x4ec570` (1107), `0x4ed3d0` float compare vs `DAT_006c9888+0x278`, `0x4edb30` returns 0, `0x4edb40` (1257), `0x4ee100` init pair 0/1, `0x4ee110` calls angle helpers 0x4d6cf0/0x4d7380.
- **`0x4eb0b0`** (2744 B, 15079 units) is an analysis-merged blob — marker only.

## Batch 84 — sweep 0x4ef000–0x4f7000 (cover-choice AI + list class + cleanup)

53 listed (9 already named). 0x8000 window; pre-classify no trivial matches; 44 REA'd in parallel. Gaps deferred.

- **Dynamic list class** (calls 0x555bd0/0x555ce0/0x555d10/0x555d70, vptr 0x660344): `0x4f1300` ctor, `0x4f1f90` ctor head, `0x4f1320` (780), `0x4f13b0` clear+loop, `0x4f1400`/`0x4f1430` near-identical find-from-end, `0x4f1470` insert (memmove), `0x4f15a0` apply loop, `0x4f15e0` (2121), `0x4f17a0` reset, `0x4f17c0` (8030), plus `0x4f0690` vptr pair init and `0x4f0e70` sentinel reset.
- **Cover-choice AI continuation** (after the named 0x4f45b0 family): `0x4ef070` (calls 0x4e90b0), `0x4ef100` (3256, bool), `0x4ef3c0`/`0x4ef480`/`0x4ef5d0`/`0x4ef670` (send-style family), `0x4ef7e0` (1942), `0x4ef9d0`, `0x4efa40`, `0x4efbd0`, `0x4efdc0` (3467), `0x4f0200` (1149), `0x4f0540` (1094), `0x4f07e0` (3016), `0x4f0ac0` (846), `0x4f0ec0` (5164), `0x4f1280` list find, `0x4f2090` (6702), `0x4f2580` (12808), `0x4f2cf0`/`0x4f2d70`/`0x4f2de0`/`0x4f2f60`/`0x4f2fd0`, `0x4f3060` (9850), `0x4f4580` mode check (+0x594 in {5,1,0x1c,0}), `0x4f6b60` (12936).
- **Ctors/dtors/cleanup**: `0x4f0690` vptr pair (0x65d56c/0x65e6cc), `0x4f3040` dtor (0x48eba0 + conditional delete), `0x4f37e0` cleanup (same shape as 0x4d9fc0).
- **`0x4f39d0`** (2979 B, 18809 units) is an analysis-merged blob — marker only.

## Batch 85 — sweep 0x4f7000–0x4ff000 (cover-choice AI tail + officer command state)

34 listed (3 already named: ACT5/ACT6/IDLE cover choice). 0x8000 window; pre-classify no trivial matches; 31 REA'd in parallel. Gaps deferred.

- **Cover-choice / officer command AI**: `0x4f77d0` (1681, 5 params), `0x4f82b0` (574, float10 result), `0x4f9360` (1986, mode +0x59c check), `0x4f94c0` (2965), `0x4f9720` (13032), `0x4fa170` (9828), `0x4fa940` (4214), `0x4fae70` (3073, 7 params), `0x4fb220` (4654), `0x4fb6a0` (9441), `0x4fbe70` (1826), `0x4fc010` (3201), `0x4fc2e0` (2116), `0x4fc4d0` (10937), `0x4fcd90` (5489), `0x4fd190` (2662), `0x4fd3a0` (1281), `0x4fd5a0` (4232), `0x4fd900` (5806), `0x4fde50` (875), `0x4fdef0` (2649), `0x4fe630` (2575), `0x4fe840` (6523), `0x4fee00` (2940).
- **Mode field +0x594 kit**: `0x4fbda0` (mode 0x1d check), `0x4fd510` (mode + +0x590 compare), `0x4fa870` (switch on `[+4]+0xb1c`).
- **Command name/log**: `0x4fe160` switch on `[0x165]` formatting command names via sprintf (`0x62ab18`); `0x4fe120` logs "Officer %d changed to command st..." through `0x403300`.
- **`0x4f8330`** (3131 B, 14857 units) is an analysis-merged blob — marker only. `0x4fb160` stores a pair at +0x187/+0x188.

## Batch 86 — sweep 0x4ff000–0x507000 (officer command view class + state switches)

76 listed (0x506d40 already named). 0x8000 window; pre-classify no trivial matches (small fns here are branchy guards, spot-checked 0x503fa0/0x504080/0x5040b0 by hand); 75 REA'd in parallel. Gaps deferred.

- **State switches on +0x2f0**: `0x502ff0` dispatch, `0x5037a0` dispatch, `0x501ea0` (state 5 → 0x501ef0(0,1)), `0x501ef0` (2865), `0x503050` nearest (9999999 locals).
- **Linked-list kit** (next at +0x14): `0x503ca0` release head, `0x503ce0` recursive release, `0x503fa0` tail call, `0x503fb0`/`0x503ff0` sentinel init (9999999 triple), `0x504030` pop, `0x504080` advance, `0x504090` u16 get, `0x5040b0` [+4]+0x1c get, `0x5040c0` read +0x18, `0x5040e0` walk, `0x504120` find.
- **0xc-stride array**: `0x5042e0` lookup, `0x504360` loop (count at +0x300), `0x504270` next index (from +0x12e), `0x504250` reset +0x12e.
- **Bitset**: `0x504720` bit get, `0x504750` bit set.
- **Percent/clamp pair**: `0x5050f0` clamp 0..100, `0x505110` set+clamp, `0x505140`/`0x505290` near-identical 912-unit fns, `0x5053e0` (910).
- **Switch accessor family** (param switch → member ptr / value): `0x5068c0` (+0xc/+0x24), `0x506910` (+0x9c/+0xb4), `0x506970` (+0x1b4/+0x1dc), `0x5069d0` (bool), `0x506a50` (+0x3ac/+0x3d4), `0x506ab0`, `0x506b50`, `0x506bc0`, `0x506630` setter switch.
- **Vtable/reset**: `0x5063a0` vtable init (0x65d56c at 0x14x..0x156), `0x5064e0` reset (release +0x534, clears +0x540).
- **Other big functions**: `0x4ff560` (6009), `0x5006d0` (5709), `0x501180` (5743), `0x502990` (6379), `0x506e00` (4919), plus the 0x4ff/0x500/0x501 mid-size fns registered by address.
- **`0x505620`** (3333 B, 15733 units) is an analysis-merged blob — marker only.

## Batch 87 — sweep 0x507000–0x50f000 (officer AI command continuation + queue appends)

43 listed (0x507680 already named). 0x8000 window; pre-classify no trivial matches; 42 REA'd in parallel. Gaps deferred.

- **Officer AI command continuation (tentative by address)**: `0x5070e0` (4415), `0x507a20` (3673), `0x507db0` (2016), `0x507f40` (6619), `0x508590` (1848), `0x508750` (1641), `0x5088a0` (829, count +0x127 > 99 clamp), `0x508970`/`0x508a60`/`0x508b50` float-param selectors (1227/1255/1585), `0x508cd0` (786), `0x508d80` (2063), `0x508f40` (2585), `0x509170` (3994), `0x5094a0` (4969), `0x5098f0` (5432), `0x509d70` (10381), `0x50af70` (2223), `0x50b190` (3624), `0x50b4d0` (7233), `0x50bd70` (5066), `0x50c440` (2932), `0x50c6c0` (5064), `0x50cbc0` (4849), `0x50cfe0` (3078), `0x50d520` (2660), `0x50d9a0` (2758), `0x50dd80` (5929), `0x50e2e0` (9156), `0x50eb20` (1137), `0x50ec30` (3677, bool), `0x50ef10` (2353).
- **Queue/record list** (count byte at +0x1d, entries from +0x19): `0x50bcc0` sentinel init, `0x50bce0` append (count++), `0x50c290` iterate.
- **Command setters through 0x512ed0**: `0x50d300` (0xc), `0x50d900` (0x10), `0x50d950` (6).
- **Switch dispatch**: `0x507480` (switch on param_2). `0x50e250` sentinel check. `0x50a6f0` calls `0x4e9030`.
- **`0x50a710`** (2129 B, 14842 units) is an analysis-merged blob — marker only.

## Batch 88 — sweep 0x50f000–0x517000 (officer HUD panel + per-officer accessors)

72 listed (0x512e40 already named). 0x8000 window; pre-classify no trivial matches; 71 REA'd in parallel. Gaps deferred.

- **Command panel class** (0x138-stride officer records under `DAT_006c9888`): `0x512ed0` stores command id at +0x24 (used by batch-87 setters), `0x5124f0` sets +0x108/+0xfe flags, `0x512660` resets +0x65 to -1, `0x513fd0` init (0xff + sentinel triple), `0x513ff0` field copy, `0x5149e0` dword copy (0,1,2,4), plus big members `0x50f900`/`0x50ffd0`/`0x510310` (3673 each), `0x50fc30` (4078), `0x510640` (4235), `0x511090` (7060), `0x511710` (8664), `0x5126e0` (6586), `0x513010` (5906), `0x513730` (3513), `0x513a00` (7927), `0x514080` (12396), `0x5153c0` (6071), `0x515eb0` (3930).
- **Per-officer guard wrappers** (`-1 < idx < 6`): `0x516410`→0x513010, `0x516450`→0x513570, `0x5165b0`→0x50eb20, `0x516620`→0x514080, `0x516870`→0x514c10, `0x5168a0`→0x514ce0, `0x5168d0`→0x514de0, `0x516910`/`0x516990`→0x5153c0, `0x516a30`→0x515a40, `0x516a70`→0x515b20; loops `0x516480`/`0x516660`; flag set `0x5167d0` (+0x154 + i*0x138); get officer `0x516800` (0x4e5a60).
- **Per-officer getters** (i*0x138 from `DAT_006c9888`): `0x516b60` u16 +0x58, `0x516b90` u16 +0x6c, `0x516bc0` dword +0x80, `0x516bf0` dword +0x34 (all return defaults out of range); `0x5165e0` checks +0x34.
- **Misc**: `0x50f760` (calls 0x4e5a20), `0x515dd0` (0x4e6ef0 + 0x42ebd0), `0x5161e0` sprintf switch on +0x14, `0x516c20` (603), `0x516d80` ctor with EH.

## Batch 89 — sweep 0x517000–0x527000 (0x10000 window; UI/MissionPack class family)

87 listed (1 named). First run of the `tools/sweep_plan.py` fast pass: no trivial stubs, no byte-hash duplicates (DB seeded with 2833 hashes from 0x401000–0x517000). 86 REA'd in parallel. Gaps deferred.

- ~25 EH ctors with vptr stores (`0x5172b0`…`0x523120`) registered `CTOR_<addr>`.
- Big workers: `0x518350` (5775), `0x518080` (3419), `0x51aab0` (2124), `0x51ace0` (3349), `0x51caa0` (4415), `0x51e9d0` (5572), `0x526a50` (5853), plus mid-size fns by address.
- Math/vector kit: `0x51ce50` 3-float scale, `0x51f590` float pair op, `0x51fd50` accumulator (+0xd), `0x51af80` 5-dword copy.
- Small dtors setting vptrs: `0x522550` (0x66363c), `0x522a00` (0x6636f4), `0x525970` (0x663844), each calling a base dtor.
- String/parse: `0x522700` _strstr wrapper, `0x522780`/`0x522800` param-in-{0,3} checks.
- `0x5214e0` GetTickCount timer.

## Batch 90 — sweep 0x527000–0x537000 (0x10000 window; UI widget class + 0xc array family)

68 listed (2 named). sweep_plan: 2 trivial setters (+0x24) auto-classified, no hash dups. 64 REA'd in parallel. Gaps deferred.

- UI widget class: ~8 EH ctors, vtable stubs dispatching through `[*+0x80]` (six `VCALL80_*`) and `[*+0x68]`, window/client-rect accessors (LPRECT), `0x536440` base dtor (called by batch-89 dtors 0x522550/0x522a00), big workers `0x5350f0` (4545), `0x535cc0` (5605), `0x536d30` (7205), `0x535710` (4865).
- 0xc-stride array family: `0x5342f0` ptr lookup + six element getters (`0x534310`…`0x5343b0`, 0..0xc clamp), `0x5343d0`/`0x5343f0` (bool).
- Misc: `0x534450` bounds-9 get (default 0xfffffffe), `0x534710` clamp(count-1), `0x534aa0` dtor (0x43fb90), `0x534ac0` ctor (0x555bd0(0x14), vptr 0x663434), `0x5356d0` rect store, `0x5354c0` loop (+0x98 count), `0x536720` flag test (0xa0000000), `0x536880`/`0x5368c0`/`0x536970`/`0x536a10` callback wrappers (0x54be60 / 0x425070 with FUN_409d.. callbacks), `0x536ab0` switch (0x556070).
- `0x527140` (26378 units) marker only.

## Batch 91 — sweep 0x537000–0x547000 (0x10000 window; UI class family continued)

83 listed (3 named). sweep_plan: 1 thunk (`0x540a00` → 0x44ebc0) auto-classified, no hash dups. 79 REA'd in parallel. Gaps deferred.

- UI widget classes continued: ~20 EH ctors (`0x537a90`…`0x546be0`), vptr dtors (`0x5389c0` @0x663c40 → 0x534c10, `0x53f8c0` @0x664218 → 0x536440, `0x545e30` @0x664570 → 0x54d980), vptr ctors (`0x538950` @0x663c40, `0x541540` @0x664418).
- Global list iteration over `DAT_006ca388`: `0x5377e0`, `0x537840`.
- Big workers: `0x537240` (5667), `0x5378a0` (4475), `0x538500` (3920), `0x53b9d0` (6503), `0x53c340` (5365), `0x53fa40` (6942), `0x5403b0` (5713), `0x543000` (5778, GetTickCount), `0x545e40` (2958).
- Misc: `0x537c10`/`0x53ee30` init helpers (0x534ae0 + zeroed slots), `0x537db0` (+0xbc compare), `0x539a40` memcpy-ish, `0x53c7c0` stores +0x108, `0x53e260` (+0x34 → 0x536ab0), `0x53e2e0` (+0x44/+0x45 pair), `0x542940` 10-iter loop, `0x542b90` CHAR[2048] buffer, `0x542ca0` (0x439340), `0x545d60` (+0xa0/+0x94).
- `0x53c800` (20707 units) marker only.

## Batch 92 — sweep 0x547000–0x557000 (0x10000 window; UI classes + custom heap manager)

124 listed (9 named). sweep_plan: no trivial stubs, no hash dups. 115 REA'd in parallel (split into two calls). Gaps deferred.

- UI class family continues: ~20 EH ctors, ~8 vptr dtors all calling `0x536440` (`0x54b700` @0x664930, `0x54d980` @0x664bc0, `0x54edd0` @0x664d90, `0x54f2a0` @0x664e28, `0x551020` @0x664ff0, `0x5549c0` @0x665448, `0x555380` @0x665580), vptr ctor `0x54c840` @0x664ad0 → `0x54bd10`.
- **Custom heap manager** at 0x555xxx: `0x555bc0` global get, `0x555bd0` init (vptr 0x665690), `0x555c50` dtor, `0x555ce0` reset, `0x555ad0` (1537), `0x555dc0` (1352), `0x555e50` (1725), `0x555f90`, `0x555fd0` (1514), `0x556070` find, `0x5560a0` (1269), `0x556130` (3799) — the allocator the UI list classes call.
- Winsock `__WSAFDIsSet` at `0x555a40` (flirt-recognized name kept).
- Big workers: `0x549050` (8206), `0x549fd0` (6237), `0x54aa80` (6294), `0x54e740` (7515), `0x551b70` (6658), `0x556550` (5943), `0x551510` (3582), `0x553fa0` (3409), `0x54ba00` (3395).
- Callback registrar `0x54be60` (used by batch-90 wrappers), `0x54c140` vcall [*+0x58], `0x552380` calls 0x47ca40, `0x54bf70` clears +0x24, `0x54be10`/`0x54be20` +0x24 guards, `0x54b710`/`0x54d990` identical param-store pairs.
- No merged blob in this range.

## Batch 93 — sweep 0x557000–0x567000 (0x10000 window; audio/UI wrappers + float math)

283 listed (22 named). sweep_plan: 1 trivial getter (`0x55a1b0` → +0x3c), no hash dups. 260 REA'd in parallel in five chunks of 52. Gaps deferred.

- **Wrapper-heavy zone**: dozens of thin wrappers forwarding to 0x56xxx/0x57xxx (registered `WRAP_<target>`), plus vcall stubs on fixed member offsets (`VCALL_90/150/180/1B0/30/60/F0`, `VCALL_150_A/B` pairs).
- **Ctor swarm** (~8 EH ctors + heap-base ctors via `0x555bd0`).
- **Float/vector math kit**: `0x560c00`/`0x560e00` (2.2k each), `0x562960` length, `0x562b30`/`0x562be0`/`0x562ca0` (1.1–1.6k), `0x562d50`/`0x562e70`, `0x563070` cross, `0x563240`, `0x563360`, `0x5635b0`/`0x5636b0` (5 float* params), `0x563770` (float10), `0x563a10` (3.6k), `0x563d40` double*, `0x564080` (3.1k), `0x564260` (3.1k), `0x565100`/`0x565260`; `0x564060` counts trailing zeros.
- **Big workers**: `0x559ab0` (6960), `0x55cb70` (4704), `0x55bd80` (4447), `0x564910` (11135), `0x561310` (9977), `0x565950` (5920), `0x565730` (3996).
- **UI/misc**: cursor show `0x559590` (ShowCursor), mouse `0x557ec0` (HWND/LPPOINT), string kit `0x5591e0`/`0x559230`/`0x559280`/`0x559300`, `0x55f750` (RECT), `0x566b30` (RECT).
- **Pairs/twins**: many functions registered as A/B pairs with identical shapes (e.g. `0x55a520`/`0x55a8a0`, `0x55da e0`/`0x55db10`, `0x566580`/`0x566690`) — template instantiations.
- **Merged blobs**: `0x55c350` (15899 units), `0x561c60` (21121 units) — markers only.

## Batch 94 — sweep 0x567000-0x577000 (0x10000 window; audio/UI wrappers + float math)

- `0x567020` SWAT_FN_FN_567020 — loop over count (322)
- `0x5670b0` SWAT_FN_FN_5670B0 — timeGetTime timer (368)
- `0x5670f0` SWAT_FN_FN_5670F0 — vcall + store (517)
- `0x567140` SWAT_FN_FN_567140 — find + call (200)
- `0x567170` SWAT_FN_FN_567170 — returns ptr (1420)
- `0x567240` SWAT_FN_FN_567240 — calls 0x585cb0 + heap funcs (133)
- `0x567270` SWAT_FN_FN_567270 — float* compare/set (858)
- `0x567330` SWAT_FN_FN_567330 — compare + set (429)
- `0x567370` SWAT_FN_FN_567370 — field get (125)
- `0x567380` SWAT_FN_FN_567380 — store into object (584)
- `0x5673d0` SWAT_FN_CTOR_5673D0 — ctor with EH (401)
- `0x567430` SWAT_FN_CTOR_567430 — ctor with EH (401)
- `0x5674d0` SWAT_FN_FN_5674D0 — two-param init (672)
- `0x567560` SWAT_FN_FN_567560 — init with EH (634)
- `0x567610` SWAT_FN_FN_567610 — array index compare (433)
- `0x567660` SWAT_FN_FN_567660 — array store (974)
- `0x5676f0` SWAT_FN_FN_5676F0 — set field (246)
- `0x567710` SWAT_FN_FN_567710 — copy from param (224)
- `0x567730` SWAT_FN_FN_567730 — set fields from param (562)
- `0x5677d0` SWAT_FN_FN_5677D0 — store pair (190)
- `0x5677f0` SWAT_FN_FN_5677F0 — copy pair to out (194)
- `0x567840` SWAT_FN_FN_567840 — compare char at +0x60 (453)
- `0x567880` SWAT_FN_FN_567880 — timeGetTime based (1125)
- `0x5679b0` SWAT_FN_FN_5679B0 — timer/update (2900)
- `0x567c20` SWAT_FN_FN_567C20 — flags +0x54 check (528)
- `0x567c70` SWAT_FN_FN_567C70 — float calc (1187)
- `0x567d10` SWAT_FN_FN_567D10 — index/float calc (1950)
- `0x567e70` SWAT_FN_FN_567E70 — float calc (2179)
- `0x568180` SWAT_FN_CTOR_568180 — ctor via 0x56b5d0 (187)
- `0x5681d0` SWAT_FN_FN_5681D0 — dtor-ish with EH (701)
- `0x568280` SWAT_FN_FN_568280 — vcall wrapper (391)
- `0x5682d0` SWAT_FN_FN_5682D0 — fn (793)
- `0x568360` SWAT_FN_FN_568360 — fn (793, pair of 0x5682d0)
- `0x5684e0` SWAT_FN_FN_5684E0 — fn (490, int*)
- `0x568540` SWAT_FN_FN_568540 — fn (490, pair of 0x5684e0)
- `0x5685a0` SWAT_FN_FN_5685A0 — bool fn (1752)
- `0x5686b0` SWAT_FN_FN_5686B0 — vcall result (249)
- `0x5686e0` SWAT_FN_FN_5686E0 — returns u16 (280)
- `0x568710` SWAT_FN_FN_568710 — returns u16 (280, pair)
- `0x568740` SWAT_FN_FN_568740 — returns u16 (280, pair)
- `0x568770` SWAT_FN_FN_568770 — vcall + heap (123)
- `0x568790` SWAT_FN_FN_568790 — heap + vcall (123)
- `0x5687b0` SWAT_FN_FN_5687B0 — fn (334)
- `0x5687f0` SWAT_FN_FN_5687F0 — fn (361, 3 params)
- `0x5688c0` SWAT_FN_CTOR_5688C0 — ctor with EH (960)
- `0x568a30` SWAT_FN_CTOR_568A30 — ctor with EH (713)
- `0x568ae0` SWAT_FN_FN_568AE0 — fn (3537)
- `0x568ca0` SWAT_FN_FN_568CA0 — fn (11189)
- `0x5696f0` SWAT_FN_FN_5696F0 — fn (1396)
- `0x569980` SWAT_FN_CTOR_569980 — ctor with EH (401)
- `0x5699e0` SWAT_FN_FN_5699E0 — ushort param fn (1231)
- `0x569ab0` SWAT_FN_FN_569AB0 — ushort param fn (979)
- `0x569ba0` SWAT_FN_CTOR_569BA0 — ctor with EH (911)
- `0x569d20` SWAT_FN_CTOR_569D20 — ctor with EH (768)
- `0x569e00` SWAT_FN_FN_569E00 — CHAR param fn (4358)
- `0x56a000` SWAT_FN_BIG_56A000 — merged blob marker (18653 units)
- `0x56a890` SWAT_FN_CTOR_56A890 — ctor with EH (423)
- `0x56a9d0` SWAT_FN_FN_56A9D0 — returns int* (2171)
- `0x56ad20` SWAT_FN_CTOR_56AD20 — ctor with EH (401)
- `0x56ad80` SWAT_FN_FN_56AD80 — string fn (1138)
- `0x56ae90` SWAT_FN_FN_56AE90 — two-string fn (1851)
- `0x56af20` SWAT_FN_FN_56AF20 — fn (444)
- `0x56af70` SWAT_FN_CTOR_56AF70 — ctor (vptr 0x665968)
- `0x56b010` SWAT_FN_FN_56B010 — fn (554)
- `0x56b070` SWAT_FN_FN_56B070 — fn (465)
- `0x56b0c0` SWAT_FN_FN_56B0C0 — fn (604)
- `0x56b120` SWAT_FN_FN_56B120 — 3 uint* compare (368)
- `0x56b160` SWAT_FN_FN_56B160 — fn (532)
- `0x56b1c0` SWAT_FN_FN_56B1C0 — fn (355)
- `0x56b1f0` SWAT_FN_FN_56B1F0 — fn (2500, RECT)
- `0x56b3c0` SWAT_FN_FN_56B3C0 — fn (842, 3 params)
- `0x56b440` SWAT_FN_FN_56B440 — set field (311)
- `0x56b470` SWAT_FN_FN_56B470 — COLORREF fn (1258)
- `0x56b550` SWAT_FN_FN_56B550 — fn (669, int*)
- `0x56b5d0` SWAT_FN_CTOR_56B5D0 — ctor (char*)
- `0x56b650` SWAT_FN_FN_56B650 — fn (190)
- `0x56b670` SWAT_FN_FN_56B670 — fn (1347)
- `0x56b740` SWAT_FN_FN_56B740 — fn (2919)
- `0x56b8f0` SWAT_FN_NULLSUB_56B8F0 — empty
- `0x56b930` SWAT_FN_CTOR_56B930 — ctor with EH (698)
- `0x56b9c0` SWAT_FN_FN_56B9C0 — fn (1462)
- `0x56bb10` SWAT_FN_FN_56BB10 — calls heap reset/alloc (135)
- `0x56bb40` SWAT_FN_FN_56BB40 — fn (1006)
- `0x56bca0` SWAT_FN_FN_56BCA0 — fn (2434, 5 params)
- `0x56bf30` SWAT_FN_FN_56BF30 — float* fn (3479)
- `0x56c2b0` SWAT_FN_FN_56C2B0 — fn (10249)
- `0x56c880` SWAT_FN_FN_56C880 — fn (1423, 2 params)
- `0x56c960` SWAT_FN_FN_56C960 — char fn (985)
- `0x56ca30` SWAT_FN_FN_56CA30 — float* fn (4876)
- `0x56cd10` SWAT_FN_FN_56CD10 — fn (662)
- `0x56cd90` SWAT_FN_FN_56CD90 — fn (4057, ushort*)
- `0x56d010` SWAT_FN_FN_56D010 — fn (2322)
- `0x56d150` SWAT_FN_FN_56D150 — fn (952, uint*)
- `0x56d290` SWAT_FN_FN_56D290 — uint* fn (731)
- `0x56d370` SWAT_FN_FN_56D370 — fn (5587, 6+ params)
- `0x56d6e0` SWAT_FN_FN_56D6E0 — fn (4403)
- `0x56d980` SWAT_FN_FN_56D980 — float* fn (2248)
- `0x56dae0` SWAT_FN_FN_56DAE0 — copy to out (210)
- `0x56db00` SWAT_FN_FN_56DB00 — array get (283)
- `0x56db90` SWAT_FN_FN_56DB90 — fn (1678)
- `0x56dcb0` SWAT_FN_FN_56DCB0 — fn (1752)
- `0x56de30` SWAT_FN_FN_56DE30 — fn (3994)
- `0x56e0c0` SWAT_FN_GET_A0 — getter +0xa0
- `0x56e0d0` SWAT_FN_FN_56E0D0 — fn (576)
- `0x56e110` SWAT_FN_FN_56E110 — fn (1518)
- `0x56e1f0` SWAT_FN_FN_56E1F0 — fn (2202, int*)
- `0x56e3a0` SWAT_FN_FN_56E3A0 — store from param (686)
- `0x56e3f0` SWAT_FN_FN_56E3F0 — fn (638)
- `0x56e460` SWAT_FN_FN_56E460 — bool fn (613)
- `0x56e4f0` SWAT_FN_GET_7C — get +0x7c (184)
- `0x56e510` SWAT_FN_FN_56E510 — fn (470, int*)
- `0x56e570` SWAT_FN_SET_8C — store +0x8c (126)
- `0x56e580` SWAT_FN_FN_56E580 — heap append + store (218)
- `0x56e5b0` SWAT_FN_FN_56E5B0 — heap append + store (218, pair)
- `0x56e5e0` SWAT_FN_FN_56E5E0 — bool fn (1493)
- `0x56e6c0` SWAT_FN_FN_56E6C0 — set (318)
- `0x56e6e0` SWAT_FN_CTOR_56E6E0 — ctor with EH (401)
- `0x56e760` SWAT_FN_CTOR_56E760 — ctor with EH (401)
- `0x56e7e0` SWAT_FN_FN_56E7E0 — fn with EH (505)
- `0x56e8b0` SWAT_FN_CTOR_56E8B0 — ctor with EH (401)
- `0x56e910` SWAT_FN_FN_56E910 — fn (1049, 2 params)
- `0x56ea20` SWAT_FN_CTOR_56EA20 — ctor with EH (697)
- `0x56ed80` SWAT_FN_FN_56ED80 — float* fn (1429)
- `0x56f070` SWAT_FN_MATH_56F070 — float math (4353)
- `0x56faa0` SWAT_FN_FN_56FAA0 — float* fn (2991)
- `0x56fd80` SWAT_FN_FN_56FD80 — float* fn (353)
- `0x56fdd0` SWAT_FN_MATH_56FDD0 — float math (1425)
- `0x56ff50` SWAT_FN_FN_56FF50 — float* fn (2857)
- `0x570270` SWAT_FN_FN_570270 — fn (2094)
- `0x570410` SWAT_FN_FN_570410 — float* fn (2042)
- `0x570580` SWAT_FN_FN_570580 — fn (717, 4 params)
- `0x570610` SWAT_FN_OUT_0C — out param + 0xc (90)
- `0x570630` SWAT_FN_FN_570630 — fn (687)
- `0x5706e0` SWAT_FN_FN_5706E0 — fn (6248)
- `0x570ca0` SWAT_FN_CTOR_570CA0 — ctor with EH (986)
- `0x570da0` SWAT_FN_FN_570DA0 — float* fn (2604)
- `0x570fc0` SWAT_FN_FN_570FC0 — loop (271)
- `0x571000` SWAT_FN_FN_571000 — loop (265)
- `0x571030` SWAT_FN_FN_571030 — heap call (88)
- `0x571040` SWAT_FN_FN_571040 — fn (908)
- `0x5710d0` SWAT_FN_FN_5710D0 — fn (2694, uint*)
- `0x5712d0` SWAT_FN_FN_5712D0 — float* fn (1984)
- `0x571560` SWAT_FN_MATH_571560 — float math (3062)
- `0x5717f0` SWAT_FN_FN_5717F0 — fn (502, int*)
- `0x571850` SWAT_FN_FN_571850 — loop (365)
- `0x5718b0` SWAT_FN_FN_5718B0 — fn (1033)
- `0x571960` SWAT_FN_FN_571960 — loop (595)
- `0x5719c0` SWAT_FN_CTOR_5719C0 — ctor with EH (401)
- `0x571a40` SWAT_FN_FN_571A40 — float* scale (269)
- `0x571a70` SWAT_FN_FN_571A70 — set (282)
- `0x571aa0` SWAT_FN_FN_571AA0 — copy (248)
- `0x571ad0` SWAT_FN_FN_571AD0 — returns ptr (858)
- `0x571ba0` SWAT_FN_FN_571BA0 — fn (952)
- `0x571cd0` SWAT_FN_FN_571CD0 — bool fn (2530)
- `0x571e80` SWAT_FN_FN_571E80 — fn (672, 5 params)
- `0x571f10` SWAT_FN_FN_571F10 — fn (1194)
- `0x572040` SWAT_FN_FN_572040 — fn with EH (523)
- `0x5725a0` SWAT_FN_CTOR_5725A0 — ctor with EH (401)
- `0x5726c0` SWAT_FN_FN_5726C0 — fn (700, 4 params)
- `0x572750` SWAT_FN_FN_572750 — fn (1094, 5 params)
- `0x572870` SWAT_FN_FN_572870 — fn (649)
- `0x572d10` SWAT_FN_FN_572D10 — fn (673, 4 params)
- `0x572da0` SWAT_FN_FN_572DA0 — fn (903, 4 params)
- `0x572e90` SWAT_FN_FN_572E90 — fn (618)
- `0x5732d0` SWAT_FN_FN_5732D0 — fn (728)
- `0x5733a0` SWAT_FN_FN_5733A0 — fn (827)
- `0x573460` SWAT_FN_FN_573460 — fn (884)
- `0x573510` SWAT_FN_FN_573510 — fn (3110)
- `0x5736c0` SWAT_FN_FN_5736C0 — u16 get (188)
- `0x5736f0` SWAT_FN_GET_9C — get +0x9c (104)
- `0x573700` SWAT_FN_FN_573700 — fn (1301)
- `0x573800` SWAT_FN_FN_573800 — fn (450)
- `0x573850` SWAT_FN_FN_573850 — fn (4975, int*)
- `0x573e00` SWAT_FN_FN_573E00 — set pair (235)
- `0x573e70` SWAT_FN_FN_573E70 — float store (253)
- `0x573ea0` SWAT_FN_FN_573EA0 — copy +0x78 (557)
- `0x573f00` SWAT_FN_FN_573F00 — 0x562a40 + 0x5873c0 (336)
- `0x573f40` SWAT_FN_FN_573F40 — set with default (169)
- `0x573fb0` SWAT_FN_FN_573FB0 — fn (778, 4 params)
- `0x574090` SWAT_FN_FN_574090 — fn (1533)
- `0x5756d0` SWAT_FN_FN_5756D0 — fn (11810)
- `0x5760d0` SWAT_FN_FN_5760D0 — float* fn (5510)
- `0x576580` SWAT_FN_FN_576580 — float* fn (3306)
- `0x576850` SWAT_FN_MATH_576850 — float math (6671)
- `0x576de0` SWAT_FN_FN_576DE0 — uint/float* fn (2034)
- `0x576fa0` SWAT_FN_FN_576FA0 — fn (502)

190 listed (3 named); sweep_plan: no trivial stubs, no hash dups; 186 REA'd in parallel in four chunks. Gaps deferred.

- Wrapper-heavy zone again: many thin forwards into 0x56xxx/0x57xxx (`WRAP_<target>`), vcall + table-get stubs, HEAP-based ctors.
- Float/vector kit: `0x568ca0` (11189), `0x56f070` (4353), `0x576850` (6671), `0x5756d0` (11810), `0x56c2b0` (10249), plus ~15 mid-size float* math fns.
- `0x56a000` (18653 units) is an analysis-merged blob - marker only.
- `0x56adf0` could not be decompiled: REA reports it as a mapped analysis address, not a function entry - deferred to the gap/second pass.

## Batch 95 — sweep 0x577000-0x587000 (0x10000 window; 3D math + file/UI classes)

- `0x577060` SWAT_FN_FN_577060 — fn (1657, ushort*/uint*)
- `0x5771d0` SWAT_FN_CTOR_5771D0 — ctor EH (401)
- `0x577270` SWAT_FN_NORMALIZE_3F — normalize 3 floats (1/z)
- `0x5772d0` SWAT_FN_FN_5772D0 — bool fn (1173)
- `0x5773c0` SWAT_FN_FN_5773C0 — fn (1958, 4 params)
- `0x5775a0` SWAT_FN_CTOR_5775A0 — ctor EH (389)
- `0x577610` SWAT_FN_CTOR_577610 — ctor EH (507)
- `0x577670` SWAT_FN_FN_577670 — fn (1741)
- `0x5777f0` SWAT_FN_RESET_5777F0 — zeros +0x88..
- `0x5779d0` SWAT_FN_BIG_5779D0 — merged blob marker (22670 units)
- `0x5783e0` SWAT_FN_FN_5783E0 — fn (456)
- `0x578440` SWAT_FN_FN_578440 — fn (456, pair)
- `0x5784a0` SWAT_FN_FN_5784A0 — fn (591)
- `0x5785b0` SWAT_FN_FN_5785B0 — fn (877, LONG*)
- `0x5789d0` SWAT_FN_INIT_5789D0 — init (-1000.0 at +0x1c)
- `0x578a70` SWAT_FN_SET_578A70 — set from param
- `0x578aa0` SWAT_FN_RPM_578AA0 — rpm = 60/param
- `0x578ad0` SWAT_FN_ANGLE_NORM_A — normalize angle to 2pi
- `0x578b30` SWAT_FN_ANGLE_NORM_B — normalize angle (pair)
- `0x578b90` SWAT_FN_ANGLE_NORM_C — normalize angle (pair)
- `0x578bf0` SWAT_FN_MATH_578BF0 — float math (5076)
- `0x579060` SWAT_FN_FN_579060 — 3 ptr params (398)
- `0x5790a0` SWAT_FN_MATH_5790A0 — float math (575)
- `0x579210` SWAT_FN_MATH_579210 — float math (3271)
- `0x579480` SWAT_FN_MATH_579480 — float math (500)
- `0x5794c0` SWAT_FN_MATH_5794C0 — float math (3549)
- `0x579710` SWAT_FN_MATH_579710 — float math (1682)
- `0x5798b0` SWAT_FN_MATH_5798B0 — float math (4961)
- `0x579b40` SWAT_FN_MATH_579B40 — float math (1847)
- `0x579d00` SWAT_FN_MATH_579D00 — float math bool (3213)
- `0x579f60` SWAT_FN_MATH_579F60 — float math bool (3479)
- `0x57a1b0` SWAT_FN_FN_57A1B0 — fn (1463)
- `0x57a2b0` SWAT_FN_DTOR_57A2B0 — releases +0xc
- `0x57a2d0` SWAT_FN_FN_57A2D0 — fn (456)
- `0x57a310` SWAT_FN_FN_57A310 — jumptable dispatch (272)
- `0x57a320` SWAT_FN_COPY_57A320 — copies dwords to out (955)
- `0x57a650` SWAT_FN_FN_57A650 — fn (3503)
- `0x57a870` SWAT_FN_FN_57A870 — fn (969)
- `0x57aa10` SWAT_FN_DTOR_57AA10 — vptr 0x665b5c
- `0x57b390` SWAT_FN_FN_57B390 — fn (4518)
- `0x57b640` SWAT_FN_MATH_57B640 — float math (1284)
- `0x57bc50` SWAT_FN_FN_57BC50 — fn (690, 2 params)
- `0x57bd00` SWAT_FN_CTOR_57BD00 — ctor EH (507)
- `0x57bd60` SWAT_FN_FN_57BD60 — fn (965)
- `0x57c150` SWAT_FN_FN_57C150 — fn (3136)
- `0x57c2d0` SWAT_FN_FN_57C2D0 — fn (838)
- `0x57c360` SWAT_FN_FN_57C360 — fn (2805)
- `0x57c4b0` SWAT_FN_FN_57C4B0 — fn (421)
- `0x57c4f0` SWAT_FN_FN_57C4F0 — fn (1872)
- `0x57c660` SWAT_FN_FN_57C660 — fn (1443)
- `0x57c730` SWAT_FN_CTOR_57C730 — ctor via 0x56b5d0
- `0x57c780` SWAT_FN_CTOR_57C780 — ctor EH (701)
- `0x57ca10` SWAT_FN_FN_57CA10 — fn (979)
- `0x57cab0` SWAT_FN_MATH_57CAB0 — float10 fn (293)
- `0x57caf0` SWAT_FN_FN_57CAF0 — fn (3102, returns int*)
- `0x57cd60` SWAT_FN_CTOR_57CD60 — ctor EH (825)
- `0x57ce40` SWAT_FN_SET_57CE40 — copy +0x10
- `0x57ce70` SWAT_FN_FN_57CE70 — fn (6026)
- `0x57d240` SWAT_FN_FN_57D240 — fn (5317, 3 params)
- `0x57d420` SWAT_FN_CTOR_57D420 — ctor EH (1015)
- `0x57d540` SWAT_FN_CTOR_57D540 — ctor EH (1204)
- `0x57d680` SWAT_FN_FN_57D680 — fn (940)
- `0x57df30` SWAT_FN_FN_57DF30 — fn (5897)
- `0x57e410` SWAT_FN_FN_57E410 — fn (2899)
- `0x57e610` SWAT_FN_GET_6C — get +0x6c
- `0x57e640` SWAT_FN_FN_57E640 — fn (621, 2 params)
- `0x57e6c0` SWAT_FN_FN_57E6C0 — fn (1793, 4 params)
- `0x57e800` SWAT_FN_FN_57E800 — fn (319)
- `0x57e840` SWAT_FN_FN_57E840 — fn (2346)
- `0x57eaf0` SWAT_FN_FN_57EAF0 — fn (1824)
- `0x57ec00` SWAT_FN_CTOR_57EC00 — ctor EH (401)
- `0x57ec60` SWAT_FN_CTOR_57EC60 — ctor EH (401)
- `0x57ed20` SWAT_FN_FN_57ED20 — fn (1372, 2 params)
- `0x57ee80` SWAT_FN_CTOR_57EE80 — ctor EH (1535)
- `0x57f010` SWAT_FN_FN_57F010 — bool fn (5270)
- `0x57f3e0` SWAT_FN_FN_57F3E0 — fn (3099, int*)
- `0x57f5d0` SWAT_FN_FN_57F5D0 — fn (678, float*)
- `0x57f650` SWAT_FN_FN_57F650 — fn (3139)
- `0x57fd50` SWAT_FN_MATH_57FD50 — float math (4455)
- `0x580210` SWAT_FN_MATH_580210 — float math (3743)
- `0x580530` SWAT_FN_MATH_580530 — float math (4039)
- `0x580880` SWAT_FN_MATH_580880 — float math (2277)
- `0x580a70` SWAT_FN_FN_580A70 — fn (575, 5 params)
- `0x580ac0` SWAT_FN_MATH_580AC0 — float math (3374)
- `0x580e90` SWAT_FN_MATH_580E90 — float math (1737)
- `0x581090` SWAT_FN_FN_581090 — fn (983, byte* x3)
- `0x581150` SWAT_FN_FN_581150 — fn (1064, int*)
- `0x5811f0` SWAT_FN_FN_5811F0 — fn (1085, int*)
- `0x581290` SWAT_FN_BIG_581290 — merged blob marker (17313 units)
- `0x581cb0` SWAT_FN_FN_581CB0 — fn (9450)
- `0x582310` SWAT_FN_FN_582310 — fn (5187)
- `0x5825f0` SWAT_FN_FN_5825F0 — fn (4258)
- `0x582860` SWAT_FN_MATH_582860 — float math (8664)
- `0x582da0` SWAT_FN_FN_582DA0 — fn (1085, int*)
- `0x582e60` SWAT_FN_FN_582E60 — fn (1261, 4 params)
- `0x582f00` SWAT_FN_DTOR_582F00 — releases +8
- `0x582f20` SWAT_FN_FN_582F20 — fn (485, 2 params)
- `0x582f90` SWAT_FN_FN_582F90 — fn (1733, 3 params)
- `0x5830e0` SWAT_FN_FN_5830E0 — fn (8701)
- `0x583680` SWAT_FN_FN_583680 — fn (3325, 4 params)
- `0x583910` SWAT_FN_CTOR_583910 — ctor EH (401)
- `0x583990` SWAT_FN_FN_583990 — vcall result (292)
- `0x5839c0` SWAT_FN_FN_5839C0 — fn (387, 4 params)
- `0x583a10` SWAT_FN_SET_9C — stores +0x9c
- `0x583b30` SWAT_FN_FN_583B30 — fn (467)
- `0x583b80` SWAT_FN_FN_583B80 — fn (2020, int*)
- `0x583cf0` SWAT_FN_FN_583CF0 — fn (503, int*)
- `0x583d50` SWAT_FN_FN_583D50 — fn (389, 4 params)
- `0x583d90` SWAT_FN_FN_583D90 — heap op (186)
- `0x583db0` SWAT_FN_FN_583DB0 — heap op (186, pair)
- `0x583e70` SWAT_FN_FN_583E70 — bool fn (644, int*)
- `0x583f10` SWAT_FN_OUT_14 — out param + 0x14 (91)
- `0x583f30` SWAT_FN_CTOR_583F30 — ctor (0x56af70)
- `0x583f70` SWAT_FN_CTOR_583F70 — ctor EH (519)
- `0x583fe0` SWAT_FN_FN_583FE0 — fn (1826, 3 params)
- `0x584200` SWAT_FN_FN_584200 — fn (2324, byte*)
- `0x584320` SWAT_FN_FN_584320 — fn (2305, uint)
- `0x584530` SWAT_FN_FN_584530 — fn (2264, byte*, 3 params)
- `0x5847a0` SWAT_FN_FN_5847A0 — fn (1792)
- `0x584900` SWAT_FN_FN_584900 — fn (1792, pair)
- `0x584a60` SWAT_FN_FN_584A60 — fn (2749)
- `0x584c40` SWAT_FN_FN_584C40 — fn (2731)
- `0x584e70` SWAT_FN_CTOR_584E70 — ctor EH (519)
- `0x584f70` SWAT_FN_CTOR_584F70 — ctor (0x56af70, pair)
- `0x584fb0` SWAT_FN_CTOR_584FB0 — ctor EH (519, pair)
- `0x585240` SWAT_FN_FN_585240 — fn (1800, int, byte*)
- `0x585360` SWAT_FN_FN_585360 — fn (2071, int, uint)
- `0x585950` SWAT_FN_CRIT_INIT — InitializeCriticalSection
- `0x5859a0` SWAT_FN_CRIT_FN_5859A0 — critical section fn (869)
- `0x585a40` SWAT_FN_CRIT_FN_585A40 — critical section fn (2359)
- `0x585bc0` SWAT_FN_FN_585BC0 — fn (1643, 5 params)
- `0x585cb0` SWAT_FN_FN_585CB0 — fn (1284)
- `0x585d60` SWAT_FN_FN_585D60 — fn (661)
- `0x585dd0` SWAT_FN_FN_585DD0 — fn (661, pair)
- `0x585e40` SWAT_FN_FN_585E40 — fn (2808)
- `0x586100` SWAT_FN_CTOR_586100 — ctor (0x56af70)
- `0x586140` SWAT_FN_DTOR_586140 — vptr 0x665d88
- `0x5861e0` SWAT_FN_FN_5861E0 — fn (520, int*)
- `0x586360` SWAT_FN_FN_586360 — fn (918, int*)
- `0x586440` SWAT_FN_FN_586440 — fn (3200, byte*, ushort*)
- `0x5865d0` SWAT_FN_FN_5865D0 — fn (3184, int, uint)

151 listed (8 named); sweep_plan: 1 nullsub (`0x585560`), no hash dups; 142 REA'd in parallel in three chunks. Gaps deferred.

- Merged blobs: `0x5779d0` (22670 units), `0x581290` (17313 units) - markers only.
- `0x583dd0` could not be decompiled: REA reports it as a mapped analysis address, not a function entry - deferred (second occurrence of this pattern, after 0x56adf0).
- 3D/vector math kit: `0x578bf0` (5076), `0x579210`, `0x5794c0`, `0x5798b0`, `0x579d00`/`0x579f60` (bool), `0x57b640`, `0x57fd50`, `0x580210`, `0x580530`, `0x580880`, `0x580ac0`, `0x580e90`, `0x582860` (8664); `0x577270` normalizes 3 floats by 1/z; `0x578ad0`/`0x578b30`/`0x578b90` normalize angles into [-2pi, 2pi].
- File/stream + UI class members: `0x577060`, `0x57caf0`, `0x57ce70`, `0x57d240`, `0x5830e0` (8701), `0x581cb0` (9450), `0x582310`, `0x5825f0`, `0x586440`, `0x5865d0`.
- Critical-section kit: `0x585950` InitializeCriticalSection, `0x5859a0` (869), `0x585a40` (2359).
- Ctors/dtors: ~20 EH ctors, `0x57aa10` (vptr 0x665b5c), `0x586140` (vptr 0x665d88), plus vptr pairs.

## Batch 96 — sweep 0x587000-0x597000 (0x10000 window; sparse: file mapping + float kit)

- `0x587070` SWAT_FN_RESET_587070 — reset fields
- `0x5870a0` SWAT_FN_FILE_OPEN — CreateFile wrapper
- `0x587160` SWAT_FN_FILE_MAP — MapViewOfFile wrapper
- `0x5871f0` SWAT_FN_FILE_UNMAP — UnmapViewOfFile
- `0x587250` SWAT_FN_FILE_RELEASE — release via 0x59b530
- `0x587270` SWAT_FN_MATH_587270 — float math (1389)
- `0x5873c0` SWAT_FN_MATH_5873C0 — float math (1067)
- `0x5874c0` SWAT_FN_INIT_5874C0 — init (+0x28 = 1)
- `0x5874f0` SWAT_FN_FN_5874F0 — bool fn (6206)
- `0x5878c0` SWAT_FN_MATH_5878C0 — float math (2766)
- `0x587a80` SWAT_FN_DEC_14 — decrements +0x14
- `0x587ea0` SWAT_FN_HANDLER_587EA0 — int-param handler (tentative)
- `0x587fd0` SWAT_FN_HANDLER_587FD0 — int-param handler (tentative)
- `0x588530` SWAT_FN_HANDLER_588530 — int-param handler (tentative)
- `0x588670` SWAT_FN_HANDLER_588670 — int-param handler (tentative)

15 listed; sweep_plan: no trivial stubs or hash dups; all 15 REA'd. This window is mostly empty address space (only 15 functions in 64 KB) - remaining gaps noted for the second pass.

- File-mapping kit: `0x5870a0` open (CreateFile), `0x587160` map (MapViewOfFile), `0x5871f0` unmap (UnmapViewOfFile), `0x587250` release via 0x59b530, `0x587070` field reset.
- Float math: `0x587270` (1389), `0x5873c0` (1067), `0x5878c0` (2766).
- Int-param handler family (tentative): `0x587ea0`, `0x587fd0`, `0x588530`, `0x588670`.
- `0x5874f0` bool fn (6206), `0x5874c0` init (+0x28 = 1), `0x587a80` decrements +0x14.

## Batch 97 — sweep 0x597000-0x5a7000 (0x10000 window; crit-section manager + file/stream)

- `0x59a570` SWAT_FN_FN_59A570 — fn (260, int*)
- `0x59ac90` SWAT_FN_FN_59AC90 — fn (2040)
- `0x59ae00` SWAT_FN_CTOR_59AE00 — ctor EH (513)
- `0x59af50` SWAT_FN_FN_59AF50 — fn (438)
- `0x59afa0` SWAT_FN_FN_59AFA0 — fn (460)
- `0x59aff0` SWAT_FN_FN_59AFF0 — fn (1468, 4 params)
- `0x59b100` SWAT_FN_FN_59B100 — fn (6387, int*)
- `0x59b530` SWAT_FN_FN_59B530 — fn (1313, byte*)
- `0x59b670` SWAT_FN_FN_59B670 — fn (643, 3 params)
- `0x59b6f0` SWAT_FN_FN_59B6F0 — fn (982, returns ptr)
- `0x59b790` SWAT_FN_BIG_59B790 — merged blob marker (18242 units)
- `0x59c490` SWAT_FN_WRAP_59C490 — 0x59b670 + vcall
- `0x59c630` SWAT_FN_FN_59C630 — fn (483, 5 params)
- `0x59c670` SWAT_FN_FN_59C670 — fn (12116)
- `0x59ce20` SWAT_FN_VCALL_24 — vcall [param+0x24]
- `0x59ce40` SWAT_FN_FN_59CE40 — fn (826, 5 params)
- `0x59cef0` SWAT_FN_FN_59CEF0 — fn (7648, 6 params)
- `0x59d3c0` SWAT_FN_FN_59D3C0 — fn (2122, 6 params)
- `0x59d550` SWAT_FN_FN_59D550 — fn (246, 4 ptr params)
- `0x59d580` SWAT_FN_FN_59D580 — fn (2977, 3 params)
- `0x59d6c0` SWAT_FN_FN_59D6C0 — fn (6354, 6 params)
- `0x59da50` SWAT_FN_FN_59DA50 — fn (1231, 2 params)
- `0x59db40` SWAT_FN_FN_59DB40 — fn (598)
- `0x59dbb0` SWAT_FN_FN_59DBB0 — fn (851)
- `0x59dc40` SWAT_FN_FN_59DC40 — fn (400)
- `0x59dcb0` SWAT_FN_FN_59DCB0 — bool fn (225)
- `0x59dce0` SWAT_FN_FN_59DCE0 — fn (326)
- `0x59dd10` SWAT_FN_CTOR_59DD10 — ctor EH (1444)
- `0x59de80` SWAT_FN_CTOR_59DE80 — ctor EH (1444, pair)
- `0x59dfc0` SWAT_FN_FN_59DFC0 — fn (1234, +0xbc)
- `0x59e110` SWAT_FN_FN_59E110 — fn (1772)
- `0x59e900` SWAT_FN_FN_59E900 — fn (3314, crit section)
- `0x59eb20` SWAT_FN_GET_59EB20 — returns ptr (lazy global)
- `0x59eb70` SWAT_FN_FN_59EB70 — fn (1862)
- `0x59f130` SWAT_FN_FN_59F130 — fn (2014, crit)
- `0x59f380` SWAT_FN_FN_59F380 — fn (2522, crit, int param)
- `0x59f580` SWAT_FN_FN_59F580 — fn (1321, crit)
- `0x59f670` SWAT_FN_FN_59F670 — fn (896, crit)
- `0x59f700` SWAT_FN_FN_59F700 — fn (2374, char param)
- `0x59f8c0` SWAT_FN_FN_59F8C0 — fn (2331, int param)
- `0x59fa80` SWAT_FN_FN_59FA80 — fn (1072)
- `0x59fb40` SWAT_FN_FN_59FB40 — fn (2767, 2 params, crit)
- `0x59fd10` SWAT_FN_FN_59FD10 — fn (2521, int*)
- `0x59feb0` SWAT_FN_WRAP_5D8D10 — 0x5d8d10(&DAT_006b32fc, 0x331, 0)
- `0x59ff00` SWAT_FN_FN_59FF00 — fn (1550)
- `0x5a0020` SWAT_FN_FN_5A0020 — fn (1024, crit)
- `0x5a00d0` SWAT_FN_CRIT_WRAP_A — EnterCriticalSection + fn
- `0x5a0130` SWAT_FN_FN_5A0130 — fn (2379, int param)
- `0x5a02c0` SWAT_FN_FN_5A02C0 — fn (2167, int param)
- `0x5a0400` SWAT_FN_FN_5A0400 — fn (2171, int param, pair of 0x5a02c0)
- `0x5a0540` SWAT_FN_FN_5A0540 — fn (1367, local buffer)
- `0x5a06f0` SWAT_FN_FN_5A06F0 — fn (1688, crit)
- `0x5a07d0` SWAT_FN_FN_5A07D0 — fn (1511)
- `0x5a08b0` SWAT_FN_WRAP_5A3600 — calls 0x5a3600
- `0x5a08e0` SWAT_FN_FN_5A08E0 — fn (2246)
- `0x5a0a40` SWAT_FN_FN_5A0A40 — fn (1944, 2 params, crit)
- `0x5a0bd0` SWAT_FN_FN_5A0BD0 — fn (1301, crit)
- `0x5a0ca0` SWAT_FN_FN_5A0CA0 — fn (1295, crit)
- `0x5a0d70` SWAT_FN_WRAP_5A0CA0 — 0x5a0ca0 + 0x5a0bd0
- `0x5a0d90` SWAT_FN_FN_5A0D90 — fn (1397, 2 params)
- `0x5a0e80` SWAT_FN_FN_5A0E80 — fn (4507, 2 params)
- `0x5a11f0` SWAT_FN_FN_5A11F0 — fn (3115, 2 params)
- `0x5a1420` SWAT_FN_FN_5A1420 — fn (5147, int param)
- `0x5a1820` SWAT_FN_FN_5A1820 — fn (2852)
- `0x5a1a40` SWAT_FN_FN_5A1A40 — fn (1421, crit)
- `0x5a1b30` SWAT_FN_FN_5A1B30 — fn (1294, uint param)
- `0x5a1c20` SWAT_FN_FN_5A1C20 — fn (1809)
- `0x5a1d60` SWAT_FN_FN_5A1D60 — fn (1718, crit, int*)
- `0x5a1e50` SWAT_FN_FN_5A1E50 — fn (1885, 2 params, crit)
- `0x5a1fa0` SWAT_FN_CRIT_WRAP_B — EnterCriticalSection + int*
- `0x5a1ff0` SWAT_FN_FN_5A1FF0 — fn (1243, crit)
- `0x5a20b0` SWAT_FN_FN_5A20B0 — fn (1301, crit, pair of 0x5a0bd0)
- `0x5a2180` SWAT_FN_FN_5A2180 — fn (2741)
- `0x5a24c0` SWAT_FN_FN_5A24C0 — fn (2758, 5 params)
- `0x5a2720` SWAT_FN_FN_5A2720 — fn (1434, crit)
- `0x5a2860` SWAT_FN_WRAP_5A2C50 — calls 0x5a2c50
- `0x5a2870` SWAT_FN_WRAP_59DCB0 — calls 0x59dcb0
- `0x5a2890` SWAT_FN_FN_5A2890 — fn (294)
- `0x5a28c0` SWAT_FN_FN_5A28C0 — fn (306)
- `0x5a2900` SWAT_FN_FN_5A2900 — fn (761)
- `0x5a2c50` SWAT_FN_FN_5A2C50 — fn (514)
- `0x5a2ca0` SWAT_FN_FN_5A2CA0 — fn (711)
- `0x5a2d10` SWAT_FN_FN_5A2D10 — fn (3908)
- `0x5a3030` SWAT_FN_CTOR_5A3030 — ctor (vptr + 729 units)
- `0x5a30b0` SWAT_FN_FN_5A30B0 — fn (3026, int*)
- `0x5a32d0` SWAT_FN_FN_5A32D0 — fn (3993, int*)
- `0x5a3600` SWAT_FN_FN_5A3600 — fn (339)
- `0x5a3720` SWAT_FN_FN_5A3720 — fn (1418, crit)
- `0x5a3820` SWAT_FN_FN_5A3820 — fn (4321)
- `0x5a3ac0` SWAT_FN_FN_5A3AC0 — fn (929, 3 params)
- `0x5a3bd0` SWAT_FN_FN_5A3BD0 — fn (661, 4 params)
- `0x5a3c30` SWAT_FN_FN_5A3C30 — fn (415, 3 params)
- `0x5a3cc0` SWAT_FN_FN_5A3CC0 — fn (273, 3 params)
- `0x5a3d00` SWAT_FN_FN_5A3D00 — fn (2079)
- `0x5a3e90` SWAT_FN_FN_5A3E90 — fn (1488, returns ptr)
- `0x5a4120` SWAT_FN_FN_5A4120 — fn (2129)
- `0x5a44b0` SWAT_FN_FN_5A44B0 — fn (1295, crit)
- `0x5a45b0` SWAT_FN_FN_5A45B0 — fn (2216, crit)
- `0x5a47a0` SWAT_FN_FN_5A47A0 — fn (1889, crit)
- `0x5a48f0` SWAT_FN_FN_5A48F0 — fn (1214)
- `0x5a49e0` SWAT_FN_FN_5A49E0 — fn (1134, crit)
- `0x5a4ad0` SWAT_FN_FN_5A4AD0 — fn (2437, crit)
- `0x5a54a0` SWAT_FN_BIG_5A54A0 — merged blob marker (14696 units)
- `0x5a61b0` SWAT_FN_FN_5A61B0 — fn (434)
- `0x5a6210` SWAT_FN_FN_5A6210 — fn (1839, ptr param)
- `0x5a65d0` SWAT_FN_CTOR_5A65D0 — ctor EH (498)
- `0x5a6650` SWAT_FN_CLEAR_217C — clears +0x217c
- `0x5a6660` SWAT_FN_FN_5A6660 — fn (4639, 2 params)
- `0x5a69a0` SWAT_FN_FN_5A69A0 — fn (2769, int*)
- `0x5a6bc0` SWAT_FN_FN_5A6BC0 — fn (3818, ptr param)
- `0x5a6e30` SWAT_FN_FN_5A6E30 — fn (3484, ptr param)

115 listed (4 named); sweep_plan: no trivial stubs or hash dups; 111 REA'd in parallel in three chunks. Gaps deferred.

- Heavy critical-section usage everywhere (Enter/LeaveCriticalSection, LPCRITICAL_SECTION members) - a thread-safe manager class.
- File/stream kit: `0x59b530` (release used by batch 96), `0x59b670`, `0x59b6f0`, `0x59c490` wrapper.
- Big workers: `0x59c670` (12116), `0x59cef0` (7648), `0x59d6c0` (6354), `0x59b100` (6387), `0x5a6660` (4639), `0x5a3820` (4321), `0x5a0e80` (4507), `0x5a1420` (5147).
- Ctors: `0x59dd10`/`0x59de80` identical pair (1444), `0x59ae00`, `0x5a3030` (vptr), `0x5a65d0`.
- Lazy global getter `0x59eb20`; vcall `0x59ce20`; `0x5a6650` clears +0x217c.
- Merged blobs: `0x59b790` (18242 units), `0x5a54a0` (14696 units) - markers only.

## Batch 98 — sweep 0x5a7000-0x5b7000 (0x10000 window; net/socket layer + thread-safe manager)

- `0x5a70b0` SWAT_FN_FN_5A70B0
- `0x5a7240` SWAT_FN_FN_5A7240
- `0x5a7380` SWAT_FN_FN_5A7380
- `0x5a7660` SWAT_FN_FN_5A7660
- `0x5a7ad0` SWAT_FN_FN_5A7AD0
- `0x5a7b10` SWAT_FN_FN_5A7B10
- `0x5a7b30` SWAT_FN_FN_5A7B30
- `0x5a7bd0` SWAT_FN_FN_5A7BD0
- `0x5a7d20` SWAT_FN_FN_5A7D20
- `0x5a7dd0` SWAT_FN_FN_5A7DD0
- `0x5a7f30` SWAT_FN_FN_5A7F30
- `0x5a8050` SWAT_FN_FN_5A8050
- `0x5a8150` SWAT_FN_FN_5A8150
- `0x5a8290` SWAT_FN_FN_5A8290
- `0x5a8320` SWAT_FN_FN_5A8320
- `0x5a8400` SWAT_FN_FN_5A8400
- `0x5a8470` SWAT_FN_FN_5A8470
- `0x5a8ae0` SWAT_FN_FN_5A8AE0
- `0x5a8bd0` SWAT_FN_FN_5A8BD0
- `0x5a8c60` SWAT_FN_FN_5A8C60
- `0x5a8d90` SWAT_FN_FN_5A8D90
- `0x5a8ea0` SWAT_FN_FN_5A8EA0
- `0x5a8ec0` SWAT_FN_FN_5A8EC0
- `0x5a8ff0` SWAT_FN_FN_5A8FF0
- `0x5a90b0` SWAT_FN_FN_5A90B0
- `0x5a9110` SWAT_FN_FN_5A9110
- `0x5a91a0` SWAT_FN_FN_5A91A0
- `0x5a9260` SWAT_FN_FN_5A9260
- `0x5a9350` SWAT_FN_FN_5A9350
- `0x5a9410` SWAT_FN_FN_5A9410
- `0x5a95f0` SWAT_FN_FN_5A95F0
- `0x5a9630` SWAT_FN_FN_5A9630
- `0x5a96f0` SWAT_FN_FN_5A96F0
- `0x5a97b0` SWAT_FN_FN_5A97B0
- `0x5a9950` SWAT_FN_FN_5A9950
- `0x5a9ac0` SWAT_FN_FN_5A9AC0
- `0x5a9b90` SWAT_FN_FN_5A9B90
- `0x5a9c30` SWAT_FN_FN_5A9C30
- `0x5a9cf0` SWAT_FN_FN_5A9CF0
- `0x5a9f30` SWAT_FN_FN_5A9F30
- `0x5a9f90` SWAT_FN_FN_5A9F90
- `0x5aa060` SWAT_FN_FN_5AA060
- `0x5aa270` SWAT_FN_FN_5AA270
- `0x5aa2f0` SWAT_FN_FN_5AA2F0
- `0x5aa3e0` SWAT_FN_FN_5AA3E0
- `0x5aa490` SWAT_FN_FN_5AA490
- `0x5aa580` SWAT_FN_FN_5AA580
- `0x5aa5f0` SWAT_FN_FN_5AA5F0
- `0x5aa6a0` SWAT_FN_FN_5AA6A0
- `0x5aa7c0` SWAT_FN_FN_5AA7C0
- `0x5aa8b0` SWAT_FN_FN_5AA8B0
- `0x5aa960` SWAT_FN_FN_5AA960
- `0x5aa9c0` SWAT_FN_FN_5AA9C0
- `0x5aaa70` SWAT_FN_FN_5AAA70
- `0x5aab60` SWAT_FN_FN_5AAB60
- `0x5aabd0` SWAT_FN_FN_5AABD0
- `0x5aafb0` SWAT_FN_FN_5AAFB0
- `0x5ab060` SWAT_FN_FN_5AB060
- `0x5ab170` SWAT_FN_FN_5AB170
- `0x5ab1c0` SWAT_FN_FN_5AB1C0
- `0x5ab410` SWAT_FN_FN_5AB410
- `0x5ab460` SWAT_FN_FN_5AB460
- `0x5ab4c0` SWAT_FN_FN_5AB4C0
- `0x5ab4f0` SWAT_FN_FN_5AB4F0
- `0x5ab540` SWAT_FN_FN_5AB540
- `0x5ab5b0` SWAT_FN_FN_5AB5B0
- `0x5ab670` SWAT_FN_FN_5AB670
- `0x5ab690` SWAT_FN_FN_5AB690
- `0x5ab6e0` SWAT_FN_RETCONST_5AB6E0 — returns 0xfffffffd
- `0x5ab6f0` SWAT_FN_FN_5AB6F0
- `0x5ab810` SWAT_FN_FN_5AB810
- `0x5ab850` SWAT_FN_FN_5AB850
- `0x5abc30` SWAT_FN_FN_5ABC30
- `0x5abc70` SWAT_FN_FN_5ABC70
- `0x5abcb0` SWAT_FN_FN_5ABCB0
- `0x5abcc0` SWAT_FN_FN_5ABCC0
- `0x5abd00` SWAT_FN_FN_5ABD00
- `0x5ac0e0` SWAT_FN_FN_5AC0E0
- `0x5ac120` SWAT_FN_FN_5AC120
- `0x5ac180` SWAT_FN_FN_5AC180
- `0x5ac1c0` SWAT_FN_FN_5AC1C0
- `0x5ac5a0` SWAT_FN_FN_5AC5A0
- `0x5ac5e0` SWAT_FN_FN_5AC5E0
- `0x5ac640` SWAT_FN_FN_5AC640
- `0x5ac890` SWAT_FN_FN_5AC890
- `0x5acc70` SWAT_FN_FN_5ACC70
- `0x5accb0` SWAT_FN_FN_5ACCB0
- `0x5acd10` SWAT_FN_FN_5ACD10
- `0x5ad0f0` SWAT_FN_FN_5AD0F0
- `0x5ad130` SWAT_FN_FN_5AD130
- `0x5ad1e0` SWAT_FN_FN_5AD1E0
- `0x5ad1f0` SWAT_FN_FN_5AD1F0
- `0x5ad2a0` SWAT_FN_FN_5AD2A0
- `0x5ad310` SWAT_FN_FN_5AD310
- `0x5ad560` SWAT_FN_FN_5AD560
- `0x5ad7b0` SWAT_FN_FN_5AD7B0
- `0x5ad7d0` SWAT_FN_FN_5AD7D0
- `0x5ad830` SWAT_FN_FN_5AD830
- `0x5ada80` SWAT_FN_FN_5ADA80
- `0x5adae0` SWAT_FN_FN_5ADAE0
- `0x5adb00` SWAT_FN_FN_5ADB00
- `0x5adb60` SWAT_FN_FN_5ADB60
- `0x5adf30` SWAT_FN_FN_5ADF30
- `0x5adf70` SWAT_FN_FN_5ADF70
- `0x5ae350` SWAT_FN_FN_5AE350
- `0x5ae390` SWAT_FN_FN_5AE390
- `0x5ae3f0` SWAT_FN_GET_ARG0 — returns arg0
- `0x5ae400` SWAT_FN_FN_5AE400
- `0x5ae5f0` SWAT_FN_FN_5AE5F0
- `0x5ae6f0` SWAT_FN_FN_5AE6F0
- `0x5ae710` SWAT_FN_FN_5AE710
- `0x5ae860` SWAT_FN_FN_5AE860
- `0x5aea00` SWAT_FN_FN_5AEA00
- `0x5aed70` SWAT_FN_FN_5AED70
- `0x5af080` SWAT_FN_FN_5AF080
- `0x5af100` SWAT_FN_FN_5AF100
- `0x5af120` SWAT_FN_FN_5AF120
- `0x5af1a0` SWAT_FN_FN_5AF1A0
- `0x5af260` SWAT_FN_FN_5AF260
- `0x5af280` SWAT_FN_FN_5AF280
- `0x5af2b0` SWAT_FN_FN_5AF2B0
- `0x5af2d0` SWAT_FN_FN_5AF2D0
- `0x5af300` SWAT_FN_FN_5AF300
- `0x5af3f0` SWAT_FN_FN_5AF3F0
- `0x5af550` SWAT_FN_FN_5AF550
- `0x5af690` SWAT_FN_FN_5AF690
- `0x5af6a0` SWAT_FN_FN_5AF6A0
- `0x5af6b0` SWAT_FN_FN_5AF6B0
- `0x5af760` SWAT_FN_FN_5AF760
- `0x5af810` SWAT_FN_FN_5AF810
- `0x5af8c0` SWAT_FN_WSA_ERROR_5AF8C0 — WSAGetLastError wrapper
- `0x5af8e0` SWAT_FN_FN_5AF8E0
- `0x5af8f0` SWAT_FN_FN_5AF8F0
- `0x5af900` SWAT_FN_FN_5AF900
- `0x5af910` SWAT_FN_FN_5AF910
- `0x5af9a0` SWAT_FN_FN_5AF9A0
- `0x5af9c0` SWAT_FN_GET_24 — getter +0x24
- `0x5af9d0` SWAT_FN_FN_5AF9D0
- `0x5afbb0` SWAT_FN_FN_5AFBB0
- `0x5afd00` SWAT_FN_FN_5AFD00
- `0x5afe10` SWAT_FN_FN_5AFE10
- `0x5afeb0` SWAT_FN_FN_5AFEB0
- `0x5affe0` SWAT_FN_FN_5AFFE0
- `0x5b0090` SWAT_FN_FN_5B0090
- `0x5b0140` SWAT_FN_FN_5B0140
- `0x5b0260` SWAT_FN_FN_5B0260
- `0x5b0380` SWAT_FN_FN_5B0380
- `0x5b04c0` SWAT_FN_FN_5B04C0
- `0x5b0600` SWAT_FN_FN_5B0600
- `0x5b0690` SWAT_FN_FN_5B0690
- `0x5b0750` SWAT_FN_FN_5B0750
- `0x5b07d0` SWAT_FN_FN_5B07D0
- `0x5b0850` SWAT_FN_FN_5B0850
- `0x5b0900` SWAT_FN_FN_5B0900
- `0x5b0a70` SWAT_FN_FN_5B0A70
- `0x5b0b60` SWAT_FN_FN_5B0B60
- `0x5b0c70` SWAT_FN_FN_5B0C70
- `0x5b0cb0` SWAT_FN_FN_5B0CB0
- `0x5b0db0` SWAT_FN_FN_5B0DB0
- `0x5b0f20` SWAT_FN_FN_5B0F20
- `0x5b1000` SWAT_FN_FN_5B1000
- `0x5b1130` SWAT_FN_FN_5B1130
- `0x5b1350` SWAT_FN_FN_5B1350
- `0x5b1420` SWAT_FN_FN_5B1420
- `0x5b1450` SWAT_FN_FN_5B1450
- `0x5b14b0` SWAT_FN_FN_5B14B0
- `0x5b1510` SWAT_FN_FN_5B1510
- `0x5b15f0` SWAT_FN_FN_5B15F0
- `0x5b1650` SWAT_FN_FN_5B1650
- `0x5b1870` SWAT_FN_FN_5B1870
- `0x5b1990` SWAT_FN_FN_5B1990
- `0x5b1aa0` SWAT_FN_FN_5B1AA0
- `0x5b1ba0` SWAT_FN_FN_5B1BA0
- `0x5b1cb0` SWAT_FN_FN_5B1CB0
- `0x5b1d40` SWAT_FN_NTOHL_WRAP — ntohl(+0x18)
- `0x5b1d50` SWAT_FN_FN_5B1D50
- `0x5b1ec0` SWAT_FN_FN_5B1EC0
- `0x5b1ff0` SWAT_FN_NTOHS_WRAP — ntohs(+0x16)
- `0x5b2000` SWAT_FN_FN_5B2000
- `0x5b2010` SWAT_FN_GET_14 — returns +0x14
- `0x5b2020` SWAT_FN_FN_5B2020
- `0x5b2050` SWAT_FN_FN_5B2050
- `0x5b2080` SWAT_FN_CRIT_INIT_5B2080 — InitializeCriticalSection (global)
- `0x5b20c0` SWAT_FN_FN_5B20C0
- `0x5b21f0` SWAT_FN_FN_5B21F0
- `0x5b2370` SWAT_FN_FN_5B2370
- `0x5b2420` SWAT_FN_FN_5B2420
- `0x5b2560` SWAT_FN_FN_5B2560
- `0x5b27e0` SWAT_FN_FN_5B27E0
- `0x5b2850` SWAT_FN_FN_5B2850
- `0x5b2900` SWAT_FN_FN_5B2900
- `0x5b2a90` SWAT_FN_FN_5B2A90
- `0x5b2c00` SWAT_FN_FN_5B2C00
- `0x5b2db0` SWAT_FN_FN_5B2DB0
- `0x5b2ed0` SWAT_FN_FN_5B2ED0
- `0x5b2f70` SWAT_FN_FN_5B2F70
- `0x5b30f0` SWAT_FN_FN_5B30F0
- `0x5b3160` SWAT_FN_FN_5B3160
- `0x5b31f0` SWAT_FN_FN_5B31F0
- `0x5b3490` SWAT_FN_FN_5B3490
- `0x5b3500` SWAT_FN_FN_5B3500
- `0x5b3580` SWAT_FN_FN_5B3580
- `0x5b3680` SWAT_FN_FN_5B3680
- `0x5b3790` SWAT_FN_FN_5B3790
- `0x5b3be0` SWAT_FN_FN_5B3BE0
- `0x5b3d40` SWAT_FN_FN_5B3D40
- `0x5b3e90` SWAT_FN_FN_5B3E90
- `0x5b4090` SWAT_FN_FN_5B4090
- `0x5b40e0` SWAT_FN_FN_5B40E0
- `0x5b4160` SWAT_FN_THUNK_5B9B00 — thunk -> 0x5b9b00
- `0x5b4170` SWAT_FN_FN_5B4170
- `0x5b41b0` SWAT_FN_FN_5B41B0
- `0x5b41f0` SWAT_FN_FN_5B41F0
- `0x5b43e0` SWAT_FN_FN_5B43E0
- `0x5b4cb0` SWAT_FN_FN_5B4CB0
- `0x5b4da0` SWAT_FN_FN_5B4DA0
- `0x5b51c0` SWAT_FN_FN_5B51C0
- `0x5b5650` SWAT_FN_FN_5B5650
- `0x5b57f0` SWAT_FN_GET_0 — getter [ecx]
- `0x5b5800` SWAT_FN_FN_5B5800
- `0x5b5830` SWAT_FN_FN_5B5830
- `0x5b58a0` SWAT_FN_FN_5B58A0
- `0x5b58f0` SWAT_FN_FN_5B58F0
- `0x5b5940` SWAT_FN_FN_5B5940
- `0x5b5950` SWAT_FN_FN_5B5950
- `0x5b59e0` SWAT_FN_FN_5B59E0
- `0x5b5a10` SWAT_FN_FN_5B5A10
- `0x5b5c40` SWAT_FN_FN_5B5C40
- `0x5b5cf0` SWAT_FN_FN_5B5CF0
- `0x5b5d40` SWAT_FN_FN_5B5D40
- `0x5b5f70` SWAT_FN_FN_5B5F70
- `0x5b6020` SWAT_FN_FN_5B6020
- `0x5b6150` SWAT_FN_FN_5B6150
- `0x5b61c0` SWAT_FN_FN_5B61C0
- `0x5b6200` SWAT_FN_FN_5B6200
- `0x5b6450` SWAT_FN_FN_5B6450
- `0x5b6490` SWAT_FN_FN_5B6490
- `0x5b64c0` SWAT_FN_FN_5B64C0
- `0x5b6510` SWAT_FN_FN_5B6510
- `0x5b65a0` SWAT_FN_FN_5B65A0
- `0x5b6610` SWAT_FN_FN_5B6610
- `0x5b6680` SWAT_FN_FN_5B6680
- `0x5b6760` SWAT_FN_FN_5B6760
- `0x5b6790` SWAT_FN_FN_5B6790
- `0x5b67c0` SWAT_FN_FN_5B67C0
- `0x5b67e0` SWAT_FN_FN_5B67E0
- `0x5b6800` SWAT_FN_FN_5B6800
- `0x5b6820` SWAT_FN_FN_5B6820
- `0x5b6840` SWAT_FN_FN_5B6840
- `0x5b68e0` SWAT_FN_FN_5B68E0
- `0x5b6990` SWAT_FN_FN_5B6990
- `0x5b6ab0` SWAT_FN_FN_5B6AB0
- `0x5b6af0` SWAT_FN_FN_5B6AF0
- `0x5b6bf0` SWAT_FN_WRAP_5B6AF0_A — 0x5b6af0(1,param)
- `0x5b6c00` SWAT_FN_WRAP_5B6AF0_B — 0x5b6af0(2,param) bool
- `0x5b6c20` SWAT_FN_FN_5B6C20
- `0x5b6c50` SWAT_FN_FN_5B6C50
- `0x5b6d50` SWAT_FN_FN_5B6D50
- `0x5b6e20` SWAT_FN_FN_5B6E20
- `0x5b6ec0` SWAT_FN_FN_5B6EC0
- `0x5b6fe0` SWAT_FN_FN_5B6FE0

274 listed (7 named, 6 library auto-filtered via flirt/sym.imp names); sweep_plan: 5 trivial stubs auto-classified (`0x5ab6e0` ret 0xfffffffd, `0x5ae3f0` ret arg0, `0x5af9c0` getter +0x24, `0x5b4160` thunk -> 0x5b9b00, `0x5b57f0` getter [ecx]), no hash dups; 256 REA'd in parallel in five chunks. Gaps deferred.

- Net/socket layer: winsock wrappers (`WSAGetLastError` at `0x5af8c0`, SOCKET ops around `0x5afeb0`), `ntohl`/`ntohs` helpers (`0x5b1d40`/`0x5b1ff0`), sockaddr setup `0x5b0600`, and many crit-section locked accessors (members take LPCRITICAL_SECTION).
- Thread-safe manager family: dozens of Enter/LeaveCriticalSection members (`0x5af9d0`, `0x5afbb0`, `0x5b0140`...`0x5b04c0`, `0x5b6840`, `0x5b68e0`, `0x5b6990`, `0x5b6af0`, `0x5b6ec0`, `0x5b6fe0`).
- Big workers: `0x5aabd0` (9773), `0x5ab850` (9757), `0x5abd00` (9725), `0x5ac1c0` (9773), `0x5ac890` (9757), `0x5acd10` (9725), `0x5adb60` (9706), `0x5adf70` (9725) - eight near-identical ~9.7k-unit worker instantiations; also `0x5ab1c0` (3954), `0x5ac640`/`0x5ad560`/`0x5ad830`/`0x5b6200` (5.5k each), `0x5b1650` (4448), `0x5b31f0` (3590).
- Filler: the remaining ~200 functions are small accessors/ctors/helpers auto-named `SWAT_FN_FN_<addr>` for the second naming pass.
- `0x5b2080` initializes a global critical section.

## Batch 99 — sweep 0x5b7000-0x5c7000 (0x10000 window; net/manager continuation + MD5 + Unicode helpers)

- `0x5b7160` SWAT_FN_FN_5B7160
- `0x5b7310` SWAT_FN_CRIT_FN_5B7310 — PRTL_CRITICAL_SECTION_DEBUG (2273)
- `0x5b7480` SWAT_FN_CRIT_FN_5B7480 — LPCRITICAL_SECTION (2080)
- `0x5b75d0` SWAT_FN_FN_5B75D0
- `0x5b7600` SWAT_FN_FN_5B7600
- `0x5b7730` SWAT_FN_FN_5B7730
- `0x5b7790` SWAT_FN_FN_5B7790
- `0x5b77a0` SWAT_FN_FN_5B77A0
- `0x5b79b0` SWAT_FN_FN_5B79B0
- `0x5b7a90` SWAT_FN_FN_5B7A90
- `0x5b7bc0` SWAT_FN_FN_5B7BC0
- `0x5b7c50` SWAT_FN_FN_5B7C50
- `0x5b7cc0` SWAT_FN_FN_5B7CC0
- `0x5b7e30` SWAT_FN_FN_5B7E30
- `0x5b7ee0` SWAT_FN_FN_5B7EE0
- `0x5b7f80` SWAT_FN_FN_5B7F80
- `0x5b8030` SWAT_FN_FN_5B8030
- `0x5b8050` SWAT_FN_FN_5B8050
- `0x5b8070` SWAT_FN_FN_5B8070
- `0x5b80c0` SWAT_FN_MD5_RESET — wrapper -> 0x5b80d0
- `0x5b80d0` SWAT_FN_MD5_INIT — MD5 init (0x67452301...)
- `0x5b8100` SWAT_FN_MD5_UPDATE — MD5 block update (2190, tentative)
- `0x5b81e0` SWAT_FN_MD5_FINAL — MD5 finalize (1360, tentative)
- `0x5b8280` SWAT_FN_FN_5B8280
- `0x5b8af0` SWAT_FN_FN_5B8AF0
- `0x5b8b10` SWAT_FN_FN_5B8B10
- `0x5b8b30` SWAT_FN_FN_5B8B30
- `0x5b8da0` SWAT_FN_FN_5B8DA0
- `0x5b8db0` SWAT_FN_FN_5B8DB0
- `0x5b8dc0` SWAT_FN_FN_5B8DC0
- `0x5b8dd0` SWAT_FN_FN_5B8DD0
- `0x5b8de0` SWAT_FN_FN_5B8DE0
- `0x5b8e20` SWAT_FN_FN_5B8E20
- `0x5b8f50` SWAT_FN_FN_5B8F50
- `0x5b8f70` SWAT_FN_FN_5B8F70
- `0x5b9050` SWAT_FN_FN_5B9050
- `0x5b9070` SWAT_FN_FN_5B9070
- `0x5b9120` SWAT_FN_FN_5B9120
- `0x5b9130` SWAT_FN_FN_5B9130
- `0x5b9240` SWAT_FN_FN_5B9240
- `0x5b92a0` SWAT_FN_FN_5B92A0
- `0x5b92c0` SWAT_FN_FN_5B92C0
- `0x5b9370` SWAT_FN_FN_5B9370
- `0x5b93a0` SWAT_FN_FN_5B93A0
- `0x5b96d0` SWAT_FN_REG_QUERY — registry value query (lpValueName)
- `0x5b97a0` SWAT_FN_FN_5B97A0
- `0x5b98d0` SWAT_FN_MB_TO_WIDE — MultiByteToWideChar wrapper
- `0x5b9900` SWAT_FN_FN_5B9900
- `0x5b9a50` SWAT_FN_WIDE_TO_MB — WideCharToMultiByte wrapper
- `0x5b9a90` SWAT_FN_FN_5B9A90
- `0x5b9b00` SWAT_FN_FN_5B9B00
- `0x5b9b40` SWAT_FN_FN_5B9B40
- `0x5b9b80` SWAT_FN_FN_5B9B80
- `0x5b9b90` SWAT_FN_FN_5B9B90
- `0x5b9bb0` SWAT_FN_FN_5B9BB0
- `0x5b9be0` SWAT_FN_FN_5B9BE0
- `0x5b9bf0` SWAT_FN_FN_5B9BF0
- `0x5b9c40` SWAT_FN_FN_5B9C40
- `0x5b9c60` SWAT_FN_FN_5B9C60
- `0x5b9c90` SWAT_FN_FN_5B9C90
- `0x5b9ce0` SWAT_FN_FN_5B9CE0
- `0x5b9d00` SWAT_FN_FN_5B9D00
- `0x5b9d20` SWAT_FN_FN_5B9D20
- `0x5b9d60` SWAT_FN_FN_5B9D60
- `0x5b9d70` SWAT_FN_FN_5B9D70
- `0x5b9d90` SWAT_FN_FN_5B9D90
- `0x5b9da0` SWAT_FN_FN_5B9DA0
- `0x5b9db0` SWAT_FN_FN_5B9DB0
- `0x5b9df0` SWAT_FN_FN_5B9DF0
- `0x5b9e30` SWAT_FN_FN_5B9E30
- `0x5b9e70` SWAT_FN_FN_5B9E70
- `0x5b9eb0` SWAT_FN_FN_5B9EB0
- `0x5b9ee0` SWAT_FN_FN_5B9EE0
- `0x5b9f00` SWAT_FN_FN_5B9F00
- `0x5b9f20` SWAT_FN_FN_5B9F20
- `0x5ba000` SWAT_FN_FN_5BA000
- `0x5ba0c0` SWAT_FN_FN_5BA0C0
- `0x5ba260` SWAT_FN_FN_5BA260
- `0x5ba310` SWAT_FN_FN_5BA310
- `0x5ba360` SWAT_FN_FN_5BA360
- `0x5ba440` SWAT_FN_FN_5BA440
- `0x5ba600` SWAT_FN_FN_5BA600
- `0x5ba620` SWAT_FN_FN_5BA620
- `0x5ba640` SWAT_FN_FN_5BA640
- `0x5ba660` SWAT_FN_FN_5BA660
- `0x5ba6a0` SWAT_FN_FN_5BA6A0
- `0x5ba6e0` SWAT_FN_FN_5BA6E0
- `0x5ba770` SWAT_FN_FN_5BA770
- `0x5ba7b0` SWAT_FN_FN_5BA7B0
- `0x5ba9e0` SWAT_FN_FN_5BA9E0
- `0x5baa20` SWAT_FN_FN_5BAA20
- `0x5bac70` SWAT_FN_FN_5BAC70
- `0x5bacc0` SWAT_FN_FN_5BACC0
- `0x5bad20` SWAT_FN_FN_5BAD20
- `0x5bad60` SWAT_FN_FN_5BAD60
- `0x5badd0` SWAT_FN_FN_5BADD0
- `0x5bbe90` SWAT_FN_FN_5BBE90
- `0x5bc080` SWAT_FN_FN_5BC080
- `0x5bc1d0` SWAT_FN_FN_5BC1D0
- `0x5bc2e0` SWAT_FN_FN_5BC2E0
- `0x5bc3f0` SWAT_FN_FN_5BC3F0
- `0x5bc6a0` SWAT_FN_FN_5BC6A0
- `0x5bc810` SWAT_FN_FN_5BC810
- `0x5bc870` SWAT_FN_FN_5BC870
- `0x5bc950` SWAT_FN_FN_5BC950
- `0x5bcaf0` SWAT_FN_FN_5BCAF0
- `0x5bcd30` SWAT_FN_FN_5BCD30
- `0x5bcd70` SWAT_FN_FN_5BCD70
- `0x5bce90` SWAT_FN_FN_5BCE90
- `0x5bd590` SWAT_FN_FN_5BD590
- `0x5bd6b0` SWAT_FN_FN_5BD6B0
- `0x5bdcc0` SWAT_FN_FN_5BDCC0
- `0x5bdd20` SWAT_FN_FN_5BDD20
- `0x5bded0` SWAT_FN_FN_5BDED0
- `0x5be060` SWAT_FN_FN_5BE060
- `0x5be4f0` SWAT_FN_FN_5BE4F0
- `0x5be5c0` SWAT_FN_FN_5BE5C0
- `0x5be740` SWAT_FN_FN_5BE740
- `0x5be8d0` SWAT_FN_FN_5BE8D0
- `0x5be980` SWAT_FN_FN_5BE980
- `0x5bea50` SWAT_FN_FN_5BEA50
- `0x5beac0` SWAT_FN_FN_5BEAC0
- `0x5bec20` SWAT_FN_FN_5BEC20
- `0x5bee80` SWAT_FN_FN_5BEE80
- `0x5befb0` SWAT_FN_FN_5BEFB0
- `0x5bf150` SWAT_FN_FN_5BF150
- `0x5bf190` SWAT_FN_FN_5BF190
- `0x5bf280` SWAT_FN_FN_5BF280
- `0x5bf2b0` SWAT_FN_FN_5BF2B0
- `0x5bf2e0` SWAT_FN_FN_5BF2E0
- `0x5bf310` SWAT_FN_FN_5BF310
- `0x5bf340` SWAT_FN_FN_5BF340
- `0x5bf370` SWAT_FN_FN_5BF370
- `0x5bf3c0` SWAT_FN_FN_5BF3C0
- `0x5bf470` SWAT_FN_FN_5BF470
- `0x5bf520` SWAT_FN_FN_5BF520
- `0x5bf580` SWAT_FN_FN_5BF580
- `0x5bf650` SWAT_FN_FN_5BF650
- `0x5bf7e0` SWAT_FN_FN_5BF7E0
- `0x5bf850` SWAT_FN_FN_5BF850
- `0x5bf890` SWAT_FN_RET_186D7 — 0x5bf850(0x186dd); return 0x186d7
- `0x5bf8a0` SWAT_FN_FN_5BF8A0
- `0x5bfa60` SWAT_FN_FN_5BFA60
- `0x5bfbe0` SWAT_FN_FN_5BFBE0
- `0x5bfe80` SWAT_FN_FN_5BFE80
- `0x5c0150` SWAT_FN_FN_5C0150
- `0x5c0300` SWAT_FN_FN_5C0300
- `0x5c03d0` SWAT_FN_FN_5C03D0
- `0x5c0490` SWAT_FN_FN_5C0490
- `0x5c0640` SWAT_FN_FN_5C0640
- `0x5c0760` SWAT_FN_FN_5C0760
- `0x5c0850` SWAT_FN_FN_5C0850
- `0x5c0890` SWAT_FN_FN_5C0890
- `0x5c09a0` SWAT_FN_FN_5C09A0
- `0x5c0a30` SWAT_FN_FN_5C0A30
- `0x5c0a60` SWAT_FN_FN_5C0A60
- `0x5c0c80` SWAT_FN_FN_5C0C80
- `0x5c0d00` SWAT_FN_FN_5C0D00
- `0x5c0d60` SWAT_FN_FN_5C0D60
- `0x5c1140` SWAT_FN_FN_5C1140
- `0x5c11f0` SWAT_FN_FN_5C11F0
- `0x5c1240` SWAT_FN_FN_5C1240
- `0x5c12b0` SWAT_FN_FN_5C12B0
- `0x5c1360` SWAT_FN_FN_5C1360
- `0x5c1390` SWAT_FN_FN_5C1390
- `0x5c13c0` SWAT_FN_FN_5C13C0
- `0x5c15a0` SWAT_FN_FN_5C15A0
- `0x5c15d0` SWAT_FN_FN_5C15D0
- `0x5c1610` SWAT_FN_FN_5C1610
- `0x5c1680` SWAT_FN_FN_5C1680
- `0x5c18d0` SWAT_FN_FN_5C18D0
- `0x5c1af0` SWAT_FN_FN_5C1AF0
- `0x5c1b30` SWAT_FN_FN_5C1B30
- `0x5c1b70` SWAT_FN_FN_5C1B70
- `0x5c1dc0` SWAT_FN_FN_5C1DC0
- `0x5c1de0` SWAT_FN_FN_5C1DE0
- `0x5c2030` SWAT_FN_FN_5C2030
- `0x5c2050` SWAT_FN_FN_5C2050
- `0x5c2070` SWAT_FN_FN_5C2070
- `0x5c20a0` SWAT_FN_FN_5C20A0
- `0x5c2100` SWAT_FN_FN_5C2100
- `0x5c2280` SWAT_FN_FN_5C2280
- `0x5c2410` SWAT_FN_FN_5C2410
- `0x5c25c0` SWAT_FN_FN_5C25C0
- `0x5c2750` SWAT_FN_FN_5C2750
- `0x5c2820` SWAT_FN_FN_5C2820
- `0x5c28c0` SWAT_FN_FN_5C28C0
- `0x5c2af0` SWAT_FN_FN_5C2AF0
- `0x5c2c00` SWAT_FN_FN_5C2C00
- `0x5c2ca0` SWAT_FN_FN_5C2CA0
- `0x5c2e00` SWAT_FN_FN_5C2E00
- `0x5c2f50` SWAT_FN_FN_5C2F50
- `0x5c3020` SWAT_FN_FN_5C3020
- `0x5c30c0` SWAT_FN_FN_5C30C0
- `0x5c3200` SWAT_FN_FN_5C3200
- `0x5c33b0` SWAT_FN_FN_5C33B0
- `0x5c3400` SWAT_FN_FN_5C3400
- `0x5c35d0` SWAT_FN_FN_5C35D0
- `0x5c3790` SWAT_FN_FN_5C3790
- `0x5c38d0` SWAT_FN_FN_5C38D0
- `0x5c3940` SWAT_FN_FN_5C3940
- `0x5c3960` SWAT_FN_FN_5C3960
- `0x5c39e0` SWAT_FN_FN_5C39E0
- `0x5c3b80` SWAT_FN_FN_5C3B80
- `0x5c3d40` SWAT_FN_FN_5C3D40
- `0x5c4170` SWAT_FN_FN_5C4170
- `0x5c4310` SWAT_FN_FN_5C4310
- `0x5c4940` SWAT_FN_FN_5C4940
- `0x5c4f80` SWAT_FN_FN_5C4F80
- `0x5c5550` SWAT_FN_FN_5C5550
- `0x5c5850` SWAT_FN_FN_5C5850
- `0x5c5b60` SWAT_FN_FN_5C5B60
- `0x5c5bd0` SWAT_FN_FN_5C5BD0
- `0x5c5cd0` SWAT_FN_FN_5C5CD0
- `0x5c5d60` SWAT_FN_FN_5C5D60
- `0x5c5df0` SWAT_FN_FN_5C5DF0
- `0x5c5f40` SWAT_FN_FN_5C5F40
- `0x5c6070` SWAT_FN_FN_5C6070
- `0x5c60f0` SWAT_FN_FN_5C60F0
- `0x5c61e0` SWAT_FN_FN_5C61E0
- `0x5c6350` SWAT_FN_FN_5C6350
- `0x5c6430` SWAT_FN_BIT_TEST_5C6430 — ~param >> 1 & 1
- `0x5c6440` SWAT_FN_BIT_TEST_5C6440 — (param & 5) == 0
- `0x5c6450` SWAT_FN_FN_5C6450
- `0x5c6af0` SWAT_FN_FN_5C6AF0
- `0x5c6c40` SWAT_FN_FN_5C6C40
- `0x5c6ce0` SWAT_FN_FN_5C6CE0
- `0x5c6da0` SWAT_FN_FN_5C6DA0
- `0x5c6e80` SWAT_FN_FN_5C6E80
- `0x5c6ea0` SWAT_FN_FN_5C6EA0
- `0x5c6fd0` SWAT_FN_FN_5C6FD0

236 listed (3 named, 2 library auto-filtered); sweep_plan: no trivial stubs, no hash dups; 231 REA'd in parallel in five chunks. Gaps deferred.

- **MD5 implementation** at `0x5b80c0`-`0x5b81e0`: init writes the classic constants 0x67452301/0xefcdab89/0x98badcfe/0x10325476, plus block update and finalize; the big `0x5b8280` (9311) is adjacent.
- **Unicode/string helpers**: `0x5b98d0` (MultiByteToWideChar wrapper), `0x5b9a50` (WideCharToMultiByte wrapper), `0x5b9900`/`0x5b97a0` string builders.
- **Registry**: `0x5b96d0` queries a registry value by name (RegQueryValueEx-style).
- **Crit-section manager continuation**: `0x5b7310` (PRTL_CRITICAL_SECTION_DEBUG), `0x5b7480`, `0x5b7a90`, `0x5b7cc0`, `0x5be4f0`, `0x5beac0`, `0x5bee80`, `0x5c3200`, `0x5c2af0`, plus many locked accessors.
- Big workers: `0x5b8280` (9311), `0x5c0d60` (9757), `0x5c6450` (9642), `0x5c4940` (8802), `0x5c4310` (7924), `0x5c3d40` (6631), `0x5c1680`/`0x5c1de0` identical pair (5510), `0x5c1b70`/`0x5baa20` (5430).
- Filler auto-named `SWAT_FN_FN_<addr>` for the naming pass.
- `0x5badd0` (25747 units) is an analysis-merged blob - marker only.

## Batch 100 — sweep 0x5c7000-0x5d7000 (0x10000 window; manager/net continuation)

- `0x5c7050` SWAT_FN_FN_5C7050
- `0x5c7360` SWAT_FN_SET_94_4 — stores +0x94 = 4
- `0x5c7380` SWAT_FN_FN_5C7380
- `0x5c7490` SWAT_FN_FN_5C7490
- `0x5c7660` SWAT_FN_FN_5C7660
- `0x5c7740` SWAT_FN_FN_5C7740
- `0x5c7c20` SWAT_FN_FN_5C7C20
- `0x5c7cb0` SWAT_FN_FN_5C7CB0
- `0x5c7d20` SWAT_FN_FN_5C7D20
- `0x5c7d90` SWAT_FN_FN_5C7D90
- `0x5c7e40` SWAT_FN_FN_5C7E40
- `0x5c7e80` SWAT_FN_FN_5C7E80
- `0x5c7ec0` SWAT_FN_FN_5C7EC0
- `0x5c7f20` SWAT_FN_FN_5C7F20
- `0x5c7f80` SWAT_FN_FN_5C7F80
- `0x5c8360` SWAT_FN_FN_5C8360
- `0x5c83a0` SWAT_FN_FN_5C83A0
- `0x5c8470` SWAT_FN_FN_5C8470
- `0x5c85a0` SWAT_FN_FN_5C85A0
- `0x5c8660` SWAT_FN_FN_5C8660
- `0x5c87b0` SWAT_FN_FN_5C87B0
- `0x5c8880` SWAT_FN_FN_5C8880
- `0x5c8a00` SWAT_FN_FN_5C8A00
- `0x5c8b10` SWAT_FN_FN_5C8B10
- `0x5c8c00` SWAT_FN_FN_5C8C00
- `0x5c9470` SWAT_FN_FN_5C9470
- `0x5c9510` SWAT_FN_FN_5C9510
- `0x5c95f0` SWAT_FN_FN_5C95F0
- `0x5c96d0` SWAT_FN_FN_5C96D0
- `0x5c9780` SWAT_FN_FN_5C9780
- `0x5c9830` SWAT_FN_FN_5C9830
- `0x5c9960` SWAT_FN_FN_5C9960
- `0x5c9a60` SWAT_FN_FN_5C9A60
- `0x5c9b90` SWAT_FN_FN_5C9B90
- `0x5c9c40` SWAT_FN_FN_5C9C40
- `0x5c9d20` SWAT_FN_FN_5C9D20
- `0x5c9dd0` SWAT_FN_FN_5C9DD0
- `0x5c9e80` SWAT_FN_FN_5C9E80
- `0x5c9f60` SWAT_FN_FN_5C9F60
- `0x5ca040` SWAT_FN_FN_5CA040
- `0x5ca0f0` SWAT_FN_FN_5CA0F0
- `0x5ca1a0` SWAT_FN_FN_5CA1A0
- `0x5ca280` SWAT_FN_FN_5CA280
- `0x5ca330` SWAT_FN_FN_5CA330
- `0x5ca3e0` SWAT_FN_FN_5CA3E0
- `0x5ca500` SWAT_FN_FN_5CA500
- `0x5ca5d0` SWAT_FN_FN_5CA5D0
- `0x5ca6b0` SWAT_FN_FN_5CA6B0
- `0x5ca790` SWAT_FN_FN_5CA790
- `0x5ca870` SWAT_FN_FN_5CA870
- `0x5ca950` SWAT_FN_FN_5CA950
- `0x5caaf0` SWAT_FN_FN_5CAAF0
- `0x5caf10` SWAT_FN_FN_5CAF10
- `0x5cb010` SWAT_FN_FN_5CB010
- `0x5cb130` SWAT_FN_FN_5CB130
- `0x5cb1e0` SWAT_FN_FN_5CB1E0
- `0x5cb300` SWAT_FN_FN_5CB300
- `0x5cb440` SWAT_FN_FN_5CB440
- `0x5cb560` SWAT_FN_FN_5CB560
- `0x5cb6a0` SWAT_FN_FN_5CB6A0
- `0x5cb7d0` SWAT_FN_FN_5CB7D0
- `0x5cb8f0` SWAT_FN_FN_5CB8F0
- `0x5cb970` SWAT_FN_FN_5CB970
- `0x5cbaa0` SWAT_FN_FN_5CBAA0
- `0x5cbb20` SWAT_FN_FN_5CBB20
- `0x5cbc20` SWAT_FN_FN_5CBC20
- `0x5cbd40` SWAT_FN_FN_5CBD40
- `0x5cbeb0` SWAT_FN_FN_5CBEB0
- `0x5cbfa0` SWAT_FN_FN_5CBFA0
- `0x5cc0c0` SWAT_FN_FN_5CC0C0
- `0x5cc210` SWAT_FN_FN_5CC210
- `0x5cc2f0` SWAT_FN_FN_5CC2F0
- `0x5cc320` SWAT_FN_FN_5CC320
- `0x5cc480` SWAT_FN_FN_5CC480
- `0x5cc5a0` SWAT_FN_FN_5CC5A0
- `0x5cc6b0` SWAT_FN_FN_5CC6B0
- `0x5cc920` SWAT_FN_FN_5CC920
- `0x5cc9a0` SWAT_FN_FN_5CC9A0
- `0x5ccb00` SWAT_FN_FN_5CCB00
- `0x5ccb90` SWAT_FN_FN_5CCB90
- `0x5ccfc0` SWAT_FN_FN_5CCFC0
- `0x5cd040` SWAT_FN_FN_5CD040
- `0x5cd220` SWAT_FN_FN_5CD220
- `0x5cd280` SWAT_FN_FN_5CD280
- `0x5cd7b0` SWAT_FN_FN_5CD7B0
- `0x5cd8a0` SWAT_FN_FN_5CD8A0
- `0x5cd910` SWAT_FN_FN_5CD910
- `0x5cd930` SWAT_FN_FN_5CD930
- `0x5cda10` SWAT_FN_FN_5CDA10
- `0x5cda70` SWAT_FN_FN_5CDA70
- `0x5cddb0` SWAT_FN_FN_5CDDB0
- `0x5ce3f0` SWAT_FN_FN_5CE3F0
- `0x5ce520` SWAT_FN_FN_5CE520
- `0x5ce990` SWAT_FN_FN_5CE990
- `0x5cea10` SWAT_FN_FN_5CEA10
- `0x5cea90` SWAT_FN_FN_5CEA90
- `0x5cead0` SWAT_FN_FN_5CEAD0
- `0x5cebe0` SWAT_FN_FN_5CEBE0
- `0x5ced90` SWAT_FN_FN_5CED90
- `0x5cee50` SWAT_FN_FN_5CEE50
- `0x5cef30` SWAT_FN_FN_5CEF30
- `0x5cf0a0` SWAT_FN_FN_5CF0A0
- `0x5cf2c0` SWAT_FN_FN_5CF2C0
- `0x5cf380` SWAT_FN_FN_5CF380
- `0x5cf430` SWAT_FN_FN_5CF430
- `0x5cf540` SWAT_FN_FN_5CF540
- `0x5cfb10` SWAT_FN_FN_5CFB10
- `0x5cfb80` SWAT_FN_FN_5CFB80
- `0x5cfd10` SWAT_FN_FN_5CFD10
- `0x5cfd50` SWAT_FN_FN_5CFD50
- `0x5cfdb0` SWAT_FN_FN_5CFDB0
- `0x5cfef0` SWAT_FN_FN_5CFEF0
- `0x5cffb0` SWAT_FN_FN_5CFFB0
- `0x5d0060` SWAT_FN_FN_5D0060
- `0x5d0160` SWAT_FN_FN_5D0160
- `0x5d01c0` SWAT_FN_FN_5D01C0
- `0x5d03f0` SWAT_FN_FN_5D03F0
- `0x5d04a0` SWAT_FN_FN_5D04A0
- `0x5d05a0` SWAT_FN_FN_5D05A0
- `0x5d0640` SWAT_FN_FN_5D0640
- `0x5d06d0` SWAT_FN_FN_5D06D0
- `0x5d0710` SWAT_FN_FN_5D0710
- `0x5d07a0` SWAT_FN_FN_5D07A0
- `0x5d07e0` SWAT_FN_FN_5D07E0
- `0x5d0840` SWAT_FN_FN_5D0840
- `0x5d0a90` SWAT_FN_FN_5D0A90
- `0x5d0b10` SWAT_FN_FN_5D0B10
- `0x5d0c40` SWAT_FN_FN_5D0C40
- `0x5d0ca0` SWAT_FN_FN_5D0CA0
- `0x5d0dc0` SWAT_FN_FN_5D0DC0
- `0x5d1520` SWAT_FN_FN_5D1520
- `0x5d1710` SWAT_FN_FN_5D1710
- `0x5d1750` SWAT_FN_FN_5D1750
- `0x5d17c0` SWAT_FN_FN_5D17C0
- `0x5d1a80` SWAT_FN_FN_5D1A80
- `0x5d1b60` SWAT_FN_FN_5D1B60
- `0x5d1cb0` SWAT_FN_FN_5D1CB0
- `0x5d1d60` SWAT_FN_FN_5D1D60
- `0x5d1e80` SWAT_FN_FN_5D1E80
- `0x5d2260` SWAT_FN_FN_5D2260
- `0x5d22d0` SWAT_FN_FN_5D22D0
- `0x5d2340` SWAT_FN_FN_5D2340
- `0x5d23a0` SWAT_FN_FN_5D23A0
- `0x5d2450` SWAT_FN_FN_5D2450
- `0x5d24a0` SWAT_FN_FN_5D24A0
- `0x5d2550` SWAT_FN_FN_5D2550
- `0x5d27a0` SWAT_FN_FN_5D27A0
- `0x5d2a10` SWAT_FN_FN_5D2A10
- `0x5d2df0` SWAT_FN_FN_5D2DF0
- `0x5d2e30` SWAT_FN_FN_5D2E30
- `0x5d3200` SWAT_FN_FN_5D3200
- `0x5d3240` SWAT_FN_FN_5D3240
- `0x5d3470` SWAT_FN_FN_5D3470
- `0x5d3850` SWAT_FN_FN_5D3850
- `0x5d3890` SWAT_FN_FN_5D3890
- `0x5d3ae0` SWAT_FN_FN_5D3AE0
- `0x5d3d30` SWAT_FN_FN_5D3D30
- `0x5d4110` SWAT_FN_FN_5D4110
- `0x5d4150` SWAT_FN_FN_5D4150
- `0x5d43a0` SWAT_FN_FN_5D43A0
- `0x5d43c0` SWAT_FN_FN_5D43C0
- `0x5d43e0` SWAT_FN_FN_5D43E0
- `0x5d4440` SWAT_FN_FN_5D4440
- `0x5d4460` SWAT_FN_FN_5D4460
- `0x5d44c0` SWAT_FN_FN_5D44C0
- `0x5d4510` SWAT_FN_FN_5D4510
- `0x5d4560` SWAT_FN_FN_5D4560
- `0x5d46e0` SWAT_FN_FN_5D46E0
- `0x5d48a0` SWAT_FN_FN_5D48A0
- `0x5d48c0` SWAT_FN_FN_5D48C0
- `0x5d48f0` SWAT_FN_FN_5D48F0
- `0x5d4a20` SWAT_FN_FN_5D4A20
- `0x5d4a70` SWAT_FN_FN_5D4A70
- `0x5d4ab0` SWAT_FN_FN_5D4AB0
- `0x5d4ae0` SWAT_FN_FN_5D4AE0
- `0x5d4b60` SWAT_FN_FN_5D4B60
- `0x5d4b80` SWAT_FN_DTOR_667ED8_A — vptr 0x667ed8
- `0x5d4bc0` SWAT_FN_FN_5D4BC0
- `0x5d4bf0` SWAT_FN_FN_5D4BF0
- `0x5d4c30` SWAT_FN_FN_5D4C30
- `0x5d4e40` SWAT_FN_FN_5D4E40
- `0x5d4f20` SWAT_FN_FN_5D4F20
- `0x5d4f40` SWAT_FN_FN_5D4F40
- `0x5d4f60` SWAT_FN_FN_5D4F60
- `0x5d5020` SWAT_FN_FN_5D5020
- `0x5d50d0` SWAT_FN_FN_5D50D0
- `0x5d51d0` SWAT_FN_FN_5D51D0
- `0x5d5230` SWAT_FN_FN_5D5230
- `0x5d52a0` SWAT_FN_FN_5D52A0
- `0x5d5520` SWAT_FN_FN_5D5520
- `0x5d5540` SWAT_FN_FN_5D5540
- `0x5d55d0` SWAT_FN_FN_5D55D0
- `0x5d5690` SWAT_FN_FN_5D5690
- `0x5d56e0` SWAT_FN_FN_5D56E0
- `0x5d5710` SWAT_FN_FN_5D5710
- `0x5d5820` SWAT_FN_FN_5D5820
- `0x5d5910` SWAT_FN_FN_5D5910
- `0x5d5980` SWAT_FN_FN_5D5980
- `0x5d5a30` SWAT_FN_FN_5D5A30
- `0x5d5be0` SWAT_FN_FN_5D5BE0
- `0x5d5d90` SWAT_FN_FN_5D5D90
- `0x5d5f90` SWAT_FN_FN_5D5F90
- `0x5d6160` SWAT_FN_FN_5D6160
- `0x5d6460` SWAT_FN_FN_5D6460
- `0x5d6590` SWAT_FN_FN_5D6590
- `0x5d6620` SWAT_FN_FN_5D6620
- `0x5d6760` SWAT_FN_FN_5D6760
- `0x5d67a0` SWAT_FN_FN_5D67A0
- `0x5d69f0` SWAT_FN_FN_5D69F0
- `0x5d6df0` SWAT_FN_WRAP_5D6ED0_A — 0x5d6ed0(0)
- `0x5d6e40` SWAT_FN_WRAP_5D6ED0_B — 0x5d6ed0(1)
- `0x5d6e80` SWAT_FN_DTOR_667ED8_B — vptr 0x667ed8
- `0x5d6ea0` SWAT_FN_DTOR_667ED8_C — vptr 0x667ed8
- `0x5d6ed0` SWAT_FN_CTOR_667ED8 — vptr 0x667ed8
- `0x5d6f20` SWAT_FN_FN_5D6F20
- `0x5d6f40` SWAT_FN_FN_5D6F40

220 listed (0 named, 4 library auto-filtered); sweep_plan: no trivial stubs, no hash dups; 216 REA'd in parallel in five chunks. Gaps deferred.

- Continuation of the crit-section manager / net layer; many near-identical ~667/1082-unit locked members.
- Nine more ~9.7k-unit near-identical worker instantiations (`0x5c7f80`, `0x5d2a10`, `0x5d2e30`, `0x5d3470`, `0x5d3d30`, ...).
- Big workers: `0x5d0dc0` (8188), `0x5cda70` (4973), `0x5d0840`/`0x5d3890` (5440), `0x5d4150` (5492), `0x5d69f0` (4364), `0x5d6160` (4276).
- CTOR/DTOR family at vptr 0x667ed8: `0x5d6ed0` ctor, `0x5d4b80`/`0x5d6e80`/`0x5d6ea0` dtors, wrappers `0x5d6df0`/`0x5d6e40`.
- Filler auto-named `SWAT_FN_FN_<addr>` for the naming pass.

## Batch 101 — catch-up: 70 unprocessed functions below 0x5d7000 (pass-1 rescan)

- `0x406430` SWAT_FN_FN_406430
- `0x409d40` SWAT_FN_FN_409D40
- `0x409d50` SWAT_FN_FN_409D50
- `0x409d70` SWAT_FN_FN_409D70
- `0x409d80` SWAT_FN_FN_409D80
- `0x409d90` SWAT_FN_FN_409D90
- `0x409da0` SWAT_FN_FN_409DA0
- `0x409db0` SWAT_FN_FN_409DB0
- `0x409dc0` SWAT_FN_FN_409DC0
- `0x409dd0` SWAT_FN_FN_409DD0
- `0x409de0` SWAT_FN_FN_409DE0
- `0x409df0` SWAT_FN_FN_409DF0
- `0x409e00` SWAT_FN_FN_409E00
- `0x40bee0` SWAT_FN_BIG_40BEE0 — merged blob marker (65233 units)
- `0x4211c0` SWAT_FN_FN_4211C0
- `0x426f40` SWAT_FN_FN_426F40
- `0x42d010` SWAT_FN_FN_42D010
- `0x42d0b0` SWAT_FN_FN_42D0B0
- `0x42def0` SWAT_FN_FN_42DEF0
- `0x431160` SWAT_FN_FN_431160
- `0x43d9c0` SWAT_FN_FN_43D9C0
- `0x43f250` SWAT_FN_FN_43F250
- `0x43f7d0` SWAT_FN_FN_43F7D0
- `0x43fb90` SWAT_FN_FN_43FB90
- `0x44e080` SWAT_FN_FN_44E080
- `0x44e350` SWAT_FN_FN_44E350
- `0x44e510` SWAT_FN_FN_44E510
- `0x44e5d0` SWAT_FN_FN_44E5D0
- `0x44e680` SWAT_FN_FN_44E680
- `0x44e7f0` SWAT_FN_FN_44E7F0
- `0x44e840` SWAT_FN_FN_44E840
- `0x44e880` SWAT_FN_CRIT_INIT_44E880 — InitializeCriticalSection
- `0x44e8d0` SWAT_FN_FN_44E8D0
- `0x44e930` SWAT_FN_FN_44E930
- `0x44ea50` SWAT_FN_FN_44EA50
- `0x44eab0` SWAT_FN_FN_44EAB0
- `0x44eb80` SWAT_FN_CTOR_65ECDC — ctor (vptr 0x65ecdc)
- `0x44ebd0` SWAT_FN_DEC_14_44EBD0 — decrement pair (+0x14)
- `0x44ec00` SWAT_FN_TIMER_44EC00 — timeGetTime based
- `0x44ec50` SWAT_FN_FN_44EC50
- `0x44ec90` SWAT_FN_FN_44EC90
- `0x44ee60` SWAT_FN_FN_44EE60
- `0x44eed0` SWAT_FN_CTOR_HEAP_44EED0 — ctor (0x555bd0(0x14) + vptr)
- `0x44eef0` SWAT_FN_FN_44EEF0
- `0x44ef50` SWAT_FN_WRAP_555C80 — 0x555c80(1)
- `0x44ef60` SWAT_FN_FN_44EF60
- `0x44efc0` SWAT_FN_FN_44EFC0
- `0x453eb0` SWAT_FN_FN_453EB0
- `0x465800` SWAT_FN_FN_465800
- `0x466fb0` SWAT_FN_FN_466FB0
- `0x46ae50` SWAT_FN_FN_46AE50
- `0x46bd10` SWAT_FN_FN_46BD10
- `0x46d030` SWAT_FN_FN_46D030
- `0x473020` SWAT_FN_FN_473020
- `0x4756b0` SWAT_FN_FN_4756B0
- `0x484570` SWAT_FN_FN_484570
- `0x4845d0` SWAT_FN_FN_4845D0
- `0x484650` SWAT_FN_FN_484650
- `0x484730` SWAT_FN_FN_484730
- `0x4847b0` SWAT_FN_FN_4847B0
- `0x484840` SWAT_FN_FN_484840
- `0x49a4e0` SWAT_FN_THUNK_490EA0 — thunk -> 0x490ea0
- `0x4ae280` SWAT_FN_THUNK_460F90 — thunk -> 0x460f90
- `0x4f1470` SWAT_FN_FN_4F1470
- `0x55a1b0` SWAT_FN_GET_3C — getter +0x3c
- `0x5af9c0` SWAT_FN_GET_24 — getter +0x24

Rescan of `swat-named103.rzdb` found exactly 70 unnamed non-library functions below 0x5d7000 (no whole region was missing). Handling: 62 swept here; 5 refused by REA as mapped non-function addresses (`0x426f40`, `0x466fb0`, `0x46d030`, `0x56adf0`, `0x583dd0`) - deferred to a manual/analysis pass; 2 giant analysis artifacts kept as blob markers (`0x4306e0` spans 1.9 MB, `0x4312e0` spans 262 KB); `0x40bee0` decompiled to 65233 units and is a merged blob marker too.

- `0x409d40`-`0x409e00` are 12 near-identical 268-unit dispatch stubs (the callback targets referenced by batch-90 wrappers).
- `0x44e000` cluster: crit-section kit (`0x44e880` InitializeCriticalSection, `0x44e930`/`0x44ea50`/`0x44eab0` locked fns), heap ctor `0x44eed0` (0x555bd0(0x14)), vptr ctor `0x44eb80` (0x65ecdc), `timeGetTime` `0x44ec00`, `0x44efc0` (1469).
- Thunks: `0x49a4e0` -> 0x490ea0, `0x4ae280` -> 0x460f90.
- Two 4-byte getters missed earlier: `0x55a1b0` (+0x3c), `0x5af9c0` (+0x24).

## Batch 102 — sweep 0x5d7000-0x5e7000 (0x10000 window; manager continuation + repeated worker families)

- `0x5d7000` SWAT_FN_WRAP_5D4A20 — calls 0x5d4a20
- `0x5d7040` SWAT_FN_FN_5D7040
- `0x5d70c0` SWAT_FN_WRAP_5D48C0 — calls 0x5d48c0
- `0x5d70d0` SWAT_FN_FN_5D70D0
- `0x5d7160` SWAT_FN_FN_5D7160
- `0x5d71e0` SWAT_FN_FN_5D71E0
- `0x5d7260` SWAT_FN_FN_5D7260
- `0x5d72e0` SWAT_FN_FN_5D72E0
- `0x5d7360` SWAT_FN_WRAP_5D5690 — calls 0x5d5690
- `0x5d7380` SWAT_FN_WRAP_5D5820 — calls 0x5d5820
- `0x5d73a0` SWAT_FN_BOOL_5D73A0 — bool (calls 0x5d7360)
- `0x5d73c0` SWAT_FN_FN_5D73C0
- `0x5d7440` SWAT_FN_FN_5D7440
- `0x5d74d0` SWAT_FN_FN_5D74D0
- `0x5d7520` SWAT_FN_FN_5D7520
- `0x5d7840` SWAT_FN_FN_5D7840
- `0x5d7920` SWAT_FN_FN_5D7920
- `0x5d7df0` SWAT_FN_FN_5D7DF0
- `0x5d82c0` SWAT_FN_FN_5D82C0
- `0x5d83c0` SWAT_FN_FN_5D83C0
- `0x5d8740` SWAT_FN_FN_5D8740
- `0x5d8ae0` SWAT_FN_FN_5D8AE0
- `0x5d8c60` SWAT_FN_FN_5D8C60
- `0x5d8d10` SWAT_FN_FN_5D8D10
- `0x5d8df0` SWAT_FN_CLEAR_1A0 — clears +0x1a0
- `0x5d8e00` SWAT_FN_GET_5D8E00 — byte getter
- `0x5d8e10` SWAT_FN_GET_5D8E10 — byte getter (pair)
- `0x5d8e20` SWAT_FN_FN_5D8E20
- `0x5d8f90` SWAT_FN_FN_5D8F90
- `0x5d90f0` SWAT_FN_FN_5D90F0
- `0x5d9560` SWAT_FN_FN_5D9560
- `0x5d99c0` SWAT_FN_FN_5D99C0
- `0x5d9b00` SWAT_FN_FN_5D9B00
- `0x5d9e20` SWAT_FN_FN_5D9E20
- `0x5d9ff0` SWAT_FN_FN_5D9FF0
- `0x5da0d0` SWAT_FN_FN_5DA0D0
- `0x5da280` SWAT_FN_FN_5DA280
- `0x5da370` SWAT_FN_FN_5DA370
- `0x5da420` SWAT_FN_FN_5DA420
- `0x5da4d0` SWAT_FN_FN_5DA4D0
- `0x5da530` SWAT_FN_FN_5DA530
- `0x5da6c0` SWAT_FN_FN_5DA6C0
- `0x5da770` SWAT_FN_FN_5DA770
- `0x5da7c0` SWAT_FN_SET_50 — stores +0x50
- `0x5da7f0` SWAT_FN_FN_5DA7F0
- `0x5da8f0` SWAT_FN_WRAP_5DAC00 — calls 0x5dac00
- `0x5da920` SWAT_FN_FN_5DA920
- `0x5dac00` SWAT_FN_FN_5DAC00
- `0x5dac20` SWAT_FN_FN_5DAC20
- `0x5dae20` SWAT_FN_FN_5DAE20
- `0x5dae60` SWAT_FN_FN_5DAE60
- `0x5daea0` SWAT_FN_FN_5DAEA0
- `0x5daee0` SWAT_FN_FN_5DAEE0
- `0x5daf20` SWAT_FN_WRAP_5DAF40 — 0x5db710 + 0x5daf40
- `0x5daf40` SWAT_FN_FN_5DAF40
- `0x5db710` SWAT_FN_FN_5DB710
- `0x5db810` SWAT_FN_FN_5DB810
- `0x5db870` SWAT_FN_FN_5DB870
- `0x5db930` SWAT_FN_FN_5DB930
- `0x5dbac0` SWAT_FN_FN_5DBAC0
- `0x5dbcf0` SWAT_FN_FN_5DBCF0
- `0x5dbe50` SWAT_FN_FN_5DBE50
- `0x5dbf60` SWAT_FN_FN_5DBF60
- `0x5dc040` SWAT_FN_FN_5DC040
- `0x5dc100` SWAT_FN_FN_5DC100
- `0x5dc1c0` SWAT_FN_FN_5DC1C0
- `0x5dca00` SWAT_FN_FN_5DCA00
- `0x5de4d0` SWAT_FN_FN_5DE4D0
- `0x5e0480` SWAT_FN_FN_5E0480
- `0x5e04a0` SWAT_FN_FN_5E04A0
- `0x5e05d0` SWAT_FN_FN_5E05D0
- `0x5e0640` SWAT_FN_FN_5E0640
- `0x5e09d0` SWAT_FN_FN_5E09D0
- `0x5e0db0` SWAT_FN_FN_5E0DB0
- `0x5e0de0` SWAT_FN_FN_5E0DE0
- `0x5e0eb0` SWAT_FN_FN_5E0EB0
- `0x5e1310` SWAT_FN_FN_5E1310
- `0x5e1330` SWAT_FN_FN_5E1330
- `0x5e1dd0` SWAT_FN_FN_5E1DD0
- `0x5e1e20` SWAT_FN_FN_5E1E20
- `0x5e1f30` SWAT_FN_FN_5E1F30
- `0x5e2050` SWAT_FN_FN_5E2050
- `0x5e2160` SWAT_FN_FN_5E2160
- `0x5e25b0` SWAT_FN_FN_5E25B0
- `0x5e2650` SWAT_FN_FN_5E2650
- `0x5e2d50` SWAT_FN_FN_5E2D50
- `0x5e3040` SWAT_FN_COPY_9F0 — copies into +0x9f0
- `0x5e3270` SWAT_FN_CLEAR_9F0 — clears +0x9f0
- `0x5e32c0` SWAT_FN_CHECK_9F4 — checks +0x9f4
- `0x5e32f0` SWAT_FN_CHECK_9EC_A — checks +0x9ec
- `0x5e3310` SWAT_FN_CHECK_9EC_B — checks +0x9ec
- `0x5e3380` SWAT_FN_CLEAR_9EC — clears +0x9ec
- `0x5e3430` SWAT_FN_FN_5E3430
- `0x5e3500` SWAT_FN_FN_5E3500
- `0x5e3560` SWAT_FN_FN_5E3560
- `0x5e37f0` SWAT_FN_FN_5E37F0
- `0x5e4a70` SWAT_FN_FN_5E4A70
- `0x5e4bf0` SWAT_FN_FN_5E4BF0
- `0x5e4eb0` SWAT_FN_FN_5E4EB0
- `0x5e51b0` SWAT_FN_FN_5E51B0
- `0x5e52c0` SWAT_FN_FN_5E52C0
- `0x5e56b0` SWAT_FN_FN_5E56B0
- `0x5e57c0` SWAT_FN_FN_5E57C0
- `0x5e5850` SWAT_FN_FN_5E5850
- `0x5e5b10` SWAT_FN_FN_5E5B10
- `0x5e6030` SWAT_FN_FN_5E6030

108 listed (1 named, 1 library auto-filtered); sweep_plan: no trivial stubs, no hash dups; 106 REA'd in parallel in three chunks. Gaps deferred.

- Repeated families: seven identical 424-unit parameterized members (`0x5d7040`...`0x5d7440`), the `0x5dae20`-`0x5daee0` quartet, identical 5549-unit pair `0x5d7920`/`0x5d7df0`, and the ~3.78k-unit quartet `0x5e4bf0`/`0x5e52c0`/`0x5e5850`/`0x5e5b10`.
- Wrappers: `0x5d7000` -> 0x5d4a20, `0x5d70c0` -> 0x5d48c0, `0x5d7360` -> 0x5d5690, `0x5d7380` -> 0x5d5820, `0x5da8f0` -> 0x5dac00, `0x5daf20` (0x5db710 + 0x5daf40).
- Big workers: `0x5daf40` (5502), `0x5d7520` (5215), `0x5d8740` (6587), `0x5d83c0` (5538), `0x5dc1c0` (4843), `0x5de4d0` (4583), `0x5e09d0` (4899), `0x5e0640` (4037), `0x5e2650` (6528).
- Small field kit around +0x9ec/+0x9f0/+0x9f4: `0x5e3040` copy, `0x5e3270` clear, `0x5e32c0` check, `0x5e32f0`/`0x5e3310` checks, `0x5e3380` clear.
- `0x5dca00` (29912 units) is an analysis-merged blob - marker only.

## Batch 103 — sweep 0x5e7000-0x5f7000 (0x10000 window; sound/UI wrappers + math)

- `0x5e70e0` SWAT_FN_FN_5E70E0
- `0x5e7190` SWAT_FN_FN_5E7190
- `0x5e72d0` SWAT_FN_FN_5E72D0
- `0x5e75d0` SWAT_FN_FN_5E75D0
- `0x5e77b0` SWAT_FN_FN_5E77B0
- `0x5e78a0` SWAT_FN_FN_5E78A0
- `0x5e7990` SWAT_FN_FN_5E7990
- `0x5e7a60` SWAT_FN_FN_5E7A60
- `0x5e7d30` SWAT_FN_FN_5E7D30
- `0x5e7fa0` SWAT_FN_FN_5E7FA0
- `0x5e80c0` SWAT_FN_FN_5E80C0
- `0x5e8220` SWAT_FN_FN_5E8220
- `0x5e84e0` SWAT_FN_FN_5E84E0
- `0x5e86c0` SWAT_FN_WRAP_623040 — calls 0x623040
- `0x5e86d0` SWAT_FN_WRAP_622F30 — calls 0x622f30
- `0x5e86e0` SWAT_FN_WRAP_623250 — calls 0x623250
- `0x5e86f0` SWAT_FN_WRAP_623150 — calls 0x623150
- `0x5e8700` SWAT_FN_WRAP_623E30 — calls 0x623e30
- `0x5e8710` SWAT_FN_WRAP_623E40 — calls 0x623e40
- `0x5e8720` SWAT_FN_WRAP_623B40 — calls 0x623b40
- `0x5e8830` SWAT_FN_FN_5E8830
- `0x5e8d60` SWAT_FN_ANGLE_NORM_D — normalize angle to 2pi
- `0x5e93d0` SWAT_FN_FN_5E93D0
- `0x5e9a60` SWAT_FN_FN_5E9A60
- `0x5e9c50` SWAT_FN_FN_5E9C50
- `0x5e9c70` SWAT_FN_FN_5E9C70
- `0x5e9cc0` SWAT_FN_FN_5E9CC0
- `0x5e9ce0` SWAT_FN_WRAP_622A30 — calls 0x622a30
- `0x5e9d00` SWAT_FN_FN_5E9D00
- `0x5e9d10` SWAT_FN_FN_5E9D10
- `0x5e9d40` SWAT_FN_FN_5E9D40
- `0x5e9d80` SWAT_FN_FN_5E9D80
- `0x5e9db0` SWAT_FN_FN_5E9DB0
- `0x5e9eb0` SWAT_FN_FN_5E9EB0
- `0x5ea130` SWAT_FN_FN_5EA130
- `0x5ea190` SWAT_FN_FN_5EA190
- `0x5ea1f0` SWAT_FN_FN_5EA1F0
- `0x5ea370` SWAT_FN_FN_5EA370
- `0x5eaa00` SWAT_FN_FN_5EAA00
- `0x5eaa30` SWAT_FN_FN_5EAA30
- `0x5ead90` SWAT_FN_FN_5EAD90
- `0x5eae20` SWAT_FN_FN_5EAE20
- `0x5eaf00` SWAT_FN_FN_5EAF00
- `0x5eb200` SWAT_FN_FN_5EB200
- `0x5eb280` SWAT_FN_FN_5EB280
- `0x5eb2b0` SWAT_FN_FN_5EB2B0
- `0x5eb2e0` SWAT_FN_FN_5EB2E0
- `0x5eb300` SWAT_FN_FN_5EB300
- `0x5eb350` SWAT_FN_CTOR_HEAP_5EB350 — ctor (0x555bd0(0x14) + vptr)
- `0x5eb370` SWAT_FN_FN_5EB370
- `0x5eb8e0` SWAT_FN_FN_5EB8E0
- `0x5ec330` SWAT_FN_FN_5EC330
- `0x5ec350` SWAT_FN_FN_5EC350
- `0x5ec690` SWAT_FN_FN_5EC690
- `0x5ece40` SWAT_FN_FN_5ECE40
- `0x5ed8c0` SWAT_FN_FN_5ED8C0
- `0x5eda60` SWAT_FN_FN_5EDA60
- `0x5ee4f0` SWAT_FN_FN_5EE4F0
- `0x5ee590` SWAT_FN_FN_5EE590
- `0x5ee9b0` SWAT_FN_FN_5EE9B0
- `0x5eeb70` SWAT_FN_FN_5EEB70
- `0x5ef4d0` SWAT_FN_LOG_5EF4D0 — calls 0x403300 (log)
- `0x5ef500` SWAT_FN_FN_5EF500
- `0x5ef5c0` SWAT_FN_FN_5EF5C0
- `0x5ef9c0` SWAT_FN_FN_5EF9C0
- `0x5efc70` SWAT_FN_FN_5EFC70
- `0x5f0130` SWAT_FN_FN_5F0130
- `0x5f02d0` SWAT_FN_FN_5F02D0
- `0x5f08b0` SWAT_FN_FN_5F08B0
- `0x5f0ac0` SWAT_FN_FN_5F0AC0
- `0x5f1090` SWAT_FN_FN_5F1090
- `0x5f1200` SWAT_FN_FN_5F1200
- `0x5f1300` SWAT_FN_FN_5F1300
- `0x5f16a0` SWAT_FN_FN_5F16A0
- `0x5f26c0` SWAT_FN_FN_5F26C0
- `0x5f2b70` SWAT_FN_FN_5F2B70
- `0x5f2da0` SWAT_FN_FN_5F2DA0
- `0x5f2dc0` SWAT_FN_FN_5F2DC0
- `0x5f3090` SWAT_FN_FN_5F3090
- `0x5f3120` SWAT_FN_FN_5F3120
- `0x5f37c0` SWAT_FN_FN_5F37C0
- `0x5f3800` SWAT_FN_FN_5F3800
- `0x5f3a50` SWAT_FN_FN_5F3A50
- `0x5f4030` SWAT_FN_FN_5F4030
- `0x5f4230` SWAT_FN_FN_5F4230
- `0x5f45f0` SWAT_FN_FN_5F45F0
- `0x5f46c0` SWAT_FN_FN_5F46C0
- `0x5f4850` SWAT_FN_FN_5F4850
- `0x5f4920` SWAT_FN_FN_5F4920
- `0x5f4c40` SWAT_FN_FN_5F4C40
- `0x5f4de0` SWAT_FN_FN_5F4DE0
- `0x5f50f0` SWAT_FN_FN_5F50F0
- `0x5f5200` SWAT_FN_FN_5F5200
- `0x5f5500` SWAT_FN_FN_5F5500
- `0x5f5840` SWAT_FN_FN_5F5840
- `0x5f5ac0` SWAT_FN_FN_5F5AC0
- `0x5f64d0` SWAT_FN_FN_5F64D0
- `0x5f66d0` SWAT_FN_FN_5F66D0
- `0x5f68a0` SWAT_FN_FN_5F68A0
- `0x5f6cf0` SWAT_FN_FN_5F6CF0

103 listed (3 named); sweep_plan: no trivial stubs, no hash dups; 100 REA'd in parallel in three chunks. Gaps deferred.

- Sound/UI wrappers: `0x5e86c0`-`0x5e8720` seven 67-unit forwards to 0x62xxxx (`0x623040`, `0x622f30`, `0x623250`, `0x623150`, `0x623e30`, `0x623e40`, `0x623b40`).
- Math kit: `0x5e72d0` (3486, 2 floats), `0x5e75d0`, `0x5e7a60` (float10), `0x5e8830`, `0x5e9a60`, `0x5f26c0` (4899, float*), `0x5f2da0`, `0x5e8d60` angle normalize (dup of 0x578ad0).
- Big workers: `0x5ece40` (12176), `0x5eda60` (10201), `0x5eb370` (5879), `0x5ec350` (3367), `0x5f4920` (5909), `0x5f68a0` (4497), `0x5e8220` (3780).
- Ctors/misc: `0x5eb350` heap ctor (0x555bd0(0x14)), `0x5e9ce0` -> 0x622a30, `0x5ef4d0` -> 0x403300, `0x5e9cc0` checks +0x9a8.
- No merged blob in this range.

## Batch 104 — sweep 0x5f7000-0x607000 (0x10000 window; class member families)

- `0x5f75a0` SWAT_FN_FN_5F75A0
- `0x5f7840` SWAT_FN_CTOR_668620 — ctor (vptr 0x668620)
- `0x5f7870` SWAT_FN_FN_5F7870
- `0x5f7b80` SWAT_FN_FN_5F7B80
- `0x5f7c60` SWAT_FN_FN_5F7C60
- `0x5f7d60` SWAT_FN_FN_5F7D60
- `0x5f7e30` SWAT_FN_FN_5F7E30
- `0x5f7f20` SWAT_FN_FN_5F7F20
- `0x5f8040` SWAT_FN_FN_5F8040
- `0x5f8580` SWAT_FN_FN_5F8580
- `0x5f9850` SWAT_FN_FN_5F9850
- `0x5f9890` SWAT_FN_FN_5F9890
- `0x5f9b70` SWAT_FN_FN_5F9B70
- `0x5f9c00` SWAT_FN_FN_5F9C00
- `0x5fa0c0` SWAT_FN_FN_5FA0C0
- `0x5fa100` SWAT_FN_FN_5FA100
- `0x5fa360` SWAT_FN_FN_5FA360
- `0x5fa4d0` SWAT_FN_FN_5FA4D0
- `0x5fabd0` SWAT_FN_FN_5FABD0
- `0x5fb5b0` SWAT_FN_FN_5FB5B0
- `0x5fb8d0` SWAT_FN_FN_5FB8D0
- `0x5fc9f0` SWAT_FN_FN_5FC9F0
- `0x5fcd50` SWAT_FN_FN_5FCD50
- `0x5fce80` SWAT_FN_VPTR_SET_D56C_ALIAS — byte-identical to 0x4719c0 (hash dup)
- `0x5fce90` SWAT_FN_FN_5FCE90
- `0x5feb00` SWAT_FN_FN_5FEB00
- `0x5fedd0` SWAT_FN_FN_5FEDD0
- `0x5ff040` SWAT_FN_FN_5FF040
- `0x5ffee0` SWAT_FN_FN_5FFEE0
- `0x5fff10` SWAT_FN_FN_5FFF10
- `0x5fff70` SWAT_FN_FN_5FFF70
- `0x6003b0` SWAT_FN_FN_6003B0
- `0x600550` SWAT_FN_FN_600550
- `0x600bb0` SWAT_FN_FN_600BB0
- `0x600e90` SWAT_FN_FN_600E90
- `0x601260` SWAT_FN_FN_601260
- `0x6013f0` SWAT_FN_FN_6013F0
- `0x601410` SWAT_FN_FN_601410
- `0x6015a0` SWAT_FN_FN_6015A0
- `0x6016d0` SWAT_FN_CTOR_668B98 — ctor (vptr 0x668b98)
- `0x601710` SWAT_FN_FN_601710
- `0x601890` SWAT_FN_FN_601890
- `0x601b40` SWAT_FN_FN_601B40
- `0x601d50` SWAT_FN_FN_601D50
- `0x6022b0` SWAT_FN_FN_6022B0
- `0x602400` SWAT_FN_FN_602400
- `0x602550` SWAT_FN_FN_602550
- `0x602610` SWAT_FN_FN_602610
- `0x602640` SWAT_FN_FN_602640
- `0x602730` SWAT_FN_FN_602730
- `0x602960` SWAT_FN_FN_602960
- `0x602a40` SWAT_FN_FN_602A40
- `0x602bc0` SWAT_FN_FN_602BC0
- `0x602c30` SWAT_FN_FN_602C30
- `0x602d20` SWAT_FN_FN_602D20
- `0x603020` SWAT_FN_FN_603020
- `0x603280` SWAT_FN_FN_603280
- `0x603980` SWAT_FN_FN_603980
- `0x6039c0` SWAT_FN_FN_6039C0
- `0x603a20` SWAT_FN_FN_603A20
- `0x603ac0` SWAT_FN_FN_603AC0
- `0x603c20` SWAT_FN_FN_603C20
- `0x603ca0` SWAT_FN_FN_603CA0
- `0x603e20` SWAT_FN_FN_603E20
- `0x604040` SWAT_FN_FN_604040
- `0x6042b0` SWAT_FN_CTOR_668FE0 — ctor (vptr 0x668fe0)
- `0x6042f0` SWAT_FN_FN_6042F0
- `0x6047e0` SWAT_FN_FN_6047E0
- `0x604a70` SWAT_FN_FN_604A70
- `0x604cb0` SWAT_FN_FN_604CB0
- `0x604fa0` SWAT_FN_FN_604FA0
- `0x6054f0` SWAT_FN_FN_6054F0
- `0x605a50` SWAT_FN_FN_605A50
- `0x605c90` SWAT_FN_FN_605C90
- `0x606210` SWAT_FN_FN_606210
- `0x606480` SWAT_FN_FN_606480
- `0x606660` SWAT_FN_FN_606660
- `0x606980` SWAT_FN_FN_606980
- `0x606b20` SWAT_FN_FN_606B20
- `0x606c80` SWAT_FN_FN_606C80
- `0x606cf0` SWAT_FN_FN_606CF0
- `0x606d60` SWAT_FN_FN_606D60

94 listed (12 named); sweep_plan: no trivial stubs, **1 hash dup** (`0x5fce80` is byte-identical to `0x4719c0` = SWAT_FN_VPTR_SET_D56C - registered as an alias with no REA); 81 REA'd in parallel in two chunks. Gaps deferred.

- Class member families around vptr 0x668620/0x668b98/0x668fe0 (ctors plus many EH-framed members).
- Big workers: `0x5fabd0` (10761), `0x600550` (6738), `0x5fa4d0` (5829), `0x5f8040` (5394), `0x6042f0` (4025), `0x5fff70` (4424), `0x606d60` (3216), `0x6054f0` (3152), `0x5fedd0` (2982), `0x5f9890` (2921), `0x604cb0` (2895).
- Math/geometry helpers: `0x5f7d60`, `0x5f7e30`, `0x5f7f20`, `0x6047e0` (2231, float*).
- `0x5fb8d0` (16667 units) is an analysis-merged blob - marker only.

## Batch 105 — sweep 0x607000-0x617000 (0x10000 window; class members + math kit)

- `0x607010` SWAT_FN_FN_607010
- `0x607bd0` SWAT_FN_FN_607BD0
- `0x608140` SWAT_FN_FN_608140
- `0x608350` SWAT_FN_FN_608350
- `0x608490` SWAT_FN_FN_608490
- `0x6088f0` SWAT_FN_FN_6088F0
- `0x608d90` SWAT_FN_FN_608D90
- `0x609230` SWAT_FN_FN_609230
- `0x609360` SWAT_FN_FN_609360
- `0x6096b0` SWAT_FN_FN_6096B0
- `0x609a40` SWAT_FN_FN_609A40
- `0x609e80` SWAT_FN_FN_609E80
- `0x60a250` SWAT_FN_MATH_60A250 — float10 dot-ish
- `0x60a280` SWAT_FN_FN_60A280
- `0x60a610` SWAT_FN_FN_60A610
- `0x60a6c0` SWAT_FN_FN_60A6C0
- `0x60ab20` SWAT_FN_FN_60AB20
- `0x60ae80` SWAT_FN_FN_60AE80
- `0x60b050` SWAT_FN_CTOR_6694EC — ctor (vptr 0x6694ec)
- `0x60ba80` SWAT_FN_FN_60BA80
- `0x60bce0` SWAT_FN_CTOR_6695B4 — ctor (vptr 0x6695b4)
- `0x60c5b0` SWAT_FN_FN_60C5B0
- `0x60c900` SWAT_FN_FN_60C900
- `0x60d8f0` SWAT_FN_FN_60D8F0
- `0x60db80` SWAT_FN_FN_60DB80
- `0x60de40` SWAT_FN_FN_60DE40
- `0x60e120` SWAT_FN_FN_60E120
- `0x60e260` SWAT_FN_FN_60E260
- `0x60e440` SWAT_FN_FN_60E440
- `0x60e650` SWAT_FN_FN_60E650
- `0x60e9b0` SWAT_FN_FN_60E9B0
- `0x60eb90` SWAT_FN_FN_60EB90
- `0x60ef50` SWAT_FN_FN_60EF50
- `0x60f6c0` SWAT_FN_FN_60F6C0
- `0x610330` SWAT_FN_FN_610330
- `0x610ff0` SWAT_FN_FN_610FF0
- `0x611130` SWAT_FN_FN_611130
- `0x611500` SWAT_FN_FN_611500
- `0x611a60` SWAT_FN_FN_611A60
- `0x612250` SWAT_FN_FN_612250
- `0x6126a0` SWAT_FN_FN_6126A0
- `0x6127f0` SWAT_FN_CTOR_6699EC — ctor (vptr 0x6699ec)
- `0x612b30` SWAT_FN_FN_612B30
- `0x612f10` SWAT_FN_CTOR_669AD8 — ctor (vptr 0x669ad8)
- `0x614100` SWAT_FN_FN_614100
- `0x614330` SWAT_FN_FN_614330
- `0x614580` SWAT_FN_FN_614580
- `0x615100` SWAT_FN_SUB_3F — subtract 3 floats
- `0x615130` SWAT_FN_FN_615130
- `0x615350` SWAT_FN_FN_615350
- `0x6153c0` SWAT_FN_VPTR_INIT_65E6CC — vptr 0x65e6cc
- `0x615420` SWAT_FN_FN_615420
- `0x6157c0` SWAT_FN_CTOR_669BE4 — ctor (vptr 0x669be4)
- `0x615ee0` SWAT_FN_FN_615EE0
- `0x615fe0` SWAT_FN_FN_615FE0
- `0x616250` SWAT_FN_FN_616250
- `0x6168a0` SWAT_FN_FN_6168A0
- `0x616920` SWAT_FN_FN_616920

58 listed (0 named); sweep_plan: no trivial stubs, no hash dups; 58 REA'd in parallel in two chunks. Gaps deferred.

- Class member families with vptr ctors at 0x6694ec, 0x6695b4, 0x6699ec, 0x669ad8, 0x669be4 and a 0x65e6cc vptr init.
- Math kit: `0x609a40` (4024), `0x609e80` (3928), `0x611500` (5234), `0x611a60` (3962), `0x612250` (5032), `0x614330` (2559), `0x614100` (2284), `0x614580` (11752, float), `0x615100` subtract-3-floats, `0x615fe0` (1094, floats/dot-ish), `0x610ff0` (1376), `0x611130` (3238), `0x609360`/`0x6096b0` (float params).
- Big workers: `0x60ef50` (8047), `0x616250` (6744), `0x608d90` (4845), `0x608490` (4707).
- Merged blobs: `0x607010` (22947 units), `0x610330` (20701 units) - markers only.

## Batch 106 — sweep 0x617000-0x627000 (0x10000 window; repeated EH families + officer lookups)

- `0x6175c0` SWAT_FN_FN_6175C0
- `0x617620` SWAT_FN_FN_617620
- `0x6176d0` SWAT_FN_THUNK_5DE4D0 — thunk -> 0x5de4d0
- `0x6176e0` SWAT_FN_FN_6176E0
- `0x617790` SWAT_FN_FN_617790
- `0x617840` SWAT_FN_FN_617840
- `0x6178f0` SWAT_FN_FN_6178F0
- `0x6179a0` SWAT_FN_FN_6179A0
- `0x617a50` SWAT_FN_FN_617A50
- `0x617b00` SWAT_FN_FN_617B00
- `0x617bb0` SWAT_FN_FN_617BB0
- `0x617c60` SWAT_FN_FN_617C60
- `0x617d10` SWAT_FN_FN_617D10
- `0x617dc0` SWAT_FN_FN_617DC0
- `0x617e90` SWAT_FN_FN_617E90
- `0x617f70` SWAT_FN_FN_617F70
- `0x6182d0` SWAT_FN_FN_6182D0
- `0x6183f0` SWAT_FN_FN_6183F0
- `0x618940` SWAT_FN_FN_618940
- `0x6189e0` SWAT_FN_FN_6189E0
- `0x618a80` SWAT_FN_FN_618A80
- `0x618ac0` SWAT_FN_FN_618AC0
- `0x618b00` SWAT_FN_FN_618B00
- `0x618bf0` SWAT_FN_FN_618BF0
- `0x618c10` SWAT_FN_FN_618C10
- `0x618c70` SWAT_FN_FN_618C70
- `0x618c90` SWAT_FN_FN_618C90
- `0x618da0` SWAT_FN_FN_618DA0
- `0x618ed0` SWAT_FN_FN_618ED0
- `0x618f60` SWAT_FN_FN_618F60
- `0x6192d0` SWAT_FN_FN_6192D0
- `0x619340` SWAT_FN_FN_619340
- `0x619aa0` SWAT_FN_FN_619AA0
- `0x619bb0` SWAT_FN_FN_619BB0
- `0x619be0` SWAT_FN_VPTR_INIT_65DCDC — vptr 0x65dcdc
- `0x619da0` SWAT_FN_FN_619DA0
- `0x619f00` SWAT_FN_FN_619F00
- `0x619fa0` SWAT_FN_FN_619FA0
- `0x61a0e0` SWAT_FN_FN_61A0E0
- `0x61a100` SWAT_FN_FN_61A100
- `0x61a120` SWAT_FN_FN_61A120
- `0x61a140` SWAT_FN_FN_61A140
- `0x61a160` SWAT_FN_WRAP_6271A0 — calls 0x6271a0
- `0x61a170` SWAT_FN_FN_61A170
- `0x61a1f0` SWAT_FN_FN_61A1F0
- `0x61a220` SWAT_FN_FN_61A220
- `0x61a3b0` SWAT_FN_FN_61A3B0
- `0x61a550` SWAT_FN_FN_61A550
- `0x61a560` SWAT_FN_FN_61A560
- `0x61a570` SWAT_FN_FN_61A570
- `0x61a5b0` SWAT_FN_WRAP_627840 — 0x627840(0.1f)
- `0x61a5c0` SWAT_FN_FN_61A5C0
- `0x61a870` SWAT_FN_FN_61A870
- `0x61a990` SWAT_FN_FN_61A990
- `0x61ab60` SWAT_FN_WRAP_6274C0 — calls 0x6274c0
- `0x61ab90` SWAT_FN_FN_61AB90
- `0x61b300` SWAT_FN_FN_61B300
- `0x61bdd0` SWAT_FN_FN_61BDD0
- `0x61c190` SWAT_FN_FN_61C190
- `0x61c790` SWAT_FN_FN_61C790
- `0x61d6d0` SWAT_FN_FN_61D6D0
- `0x61d920` SWAT_FN_FN_61D920
- `0x61dbb0` SWAT_FN_FN_61DBB0
- `0x61dd80` SWAT_FN_FN_61DD80
- `0x61f300` SWAT_FN_FN_61F300
- `0x61f780` SWAT_FN_FN_61F780
- `0x61f8a0` SWAT_FN_FN_61F8A0
- `0x61fbc0` SWAT_FN_FN_61FBC0
- `0x61ff50` SWAT_FN_FN_61FF50
- `0x6205f0` SWAT_FN_FN_6205F0
- `0x620800` SWAT_FN_FN_620800
- `0x620c30` SWAT_FN_FN_620C30
- `0x621230` SWAT_FN_FN_621230
- `0x621340` SWAT_FN_FN_621340
- `0x621510` SWAT_FN_FN_621510
- `0x621ef0` SWAT_FN_FN_621EF0
- `0x6220a0` SWAT_FN_FN_6220A0
- `0x6223d0` SWAT_FN_FN_6223D0
- `0x622450` SWAT_FN_FN_622450
- `0x6227f0` SWAT_FN_FN_6227F0
- `0x6228d0` SWAT_FN_FN_6228D0
- `0x622900` SWAT_FN_FN_622900
- `0x622920` SWAT_FN_FN_622920
- `0x6229c0` SWAT_FN_FN_6229C0
- `0x622a30` SWAT_FN_ARRAY_GET_ALIAS — byte-identical to 0x48c550 (hash dup)
- `0x622a40` SWAT_FN_FN_622A40
- `0x622ab0` SWAT_FN_FN_622AB0
- `0x622b00` SWAT_FN_FN_622B00
- `0x622b80` SWAT_FN_FN_622B80
- `0x622dc0` SWAT_FN_FN_622DC0
- `0x622f30` SWAT_FN_FN_622F30
- `0x623040` SWAT_FN_FN_623040
- `0x623150` SWAT_FN_FN_623150
- `0x623250` SWAT_FN_FN_623250
- `0x623350` SWAT_FN_FN_623350
- `0x623510` SWAT_FN_FN_623510
- `0x623560` SWAT_FN_FN_623560
- `0x623700` SWAT_FN_FN_623700
- `0x623880` SWAT_FN_FN_623880
- `0x623940` SWAT_FN_FN_623940
- `0x623a00` SWAT_FN_FN_623A00
- `0x623b40` SWAT_FN_FN_623B40
- `0x623c00` SWAT_FN_FN_623C00
- `0x623cf0` SWAT_FN_FN_623CF0
- `0x623e10` SWAT_FN_FN_623E10
- `0x623e20` SWAT_FN_FN_623E20
- `0x623e30` SWAT_FN_FN_623E30
- `0x623e40` SWAT_FN_FN_623E40
- `0x623e50` SWAT_FN_FN_623E50
- `0x623e60` SWAT_FN_FN_623E60
- `0x623e70` SWAT_FN_FN_623E70
- `0x623e80` SWAT_FN_FN_623E80
- `0x623ea0` SWAT_FN_FN_623EA0
- `0x623ef0` SWAT_FN_FN_623EF0
- `0x623f40` SWAT_FN_FN_623F40
- `0x624040` SWAT_FN_FN_624040
- `0x624170` SWAT_FN_FN_624170
- `0x624620` SWAT_FN_OFC_LOOKUP_A — find officer by param (called from 0x4bb1e0)
- `0x624650` SWAT_FN_OFC_LOOKUP_B — find current officer
- `0x624680` SWAT_FN_FN_624680
- `0x6247d0` SWAT_FN_FN_6247D0
- `0x624810` SWAT_FN_FN_624810
- `0x624890` SWAT_FN_FN_624890
- `0x6248c0` SWAT_FN_FN_6248C0
- `0x624950` SWAT_FN_FN_624950
- `0x624b00` SWAT_FN_CTOR_66AED4 — ctor (vptr 0x66aed4)
- `0x624b60` SWAT_FN_FN_624B60
- `0x625310` SWAT_FN_FN_625310
- `0x6254b0` SWAT_FN_FN_6254B0
- `0x625760` SWAT_FN_FN_625760
- `0x625780` SWAT_FN_FN_625780
- `0x625a50` SWAT_FN_FN_625A50
- `0x626180` SWAT_FN_FN_626180
- `0x626640` SWAT_FN_FN_626640
- `0x6266f0` SWAT_FN_FN_6266F0
- `0x6267d0` SWAT_FN_FN_6267D0
- `0x626910` SWAT_FN_FN_626910
- `0x6269b0` SWAT_FN_FN_6269B0

142 listed (4 named); sweep_plan: 1 thunk (`0x6176d0` -> 0x5de4d0) and **1 hash dup** (`0x622a30` = `0x48c550` = SWAT_FN_ARRAY_GET, registered as alias only); 136 REA'd in parallel in three chunks. Gaps deferred.

- Repeated families: a run of 13 identical 469-unit EH-framed functions (`0x617620`-`0x617dc0`), eight identical 329-unit stubs (`0x623e10`-`0x623e80`), and a 6-function switch family (`0x623880`/`0x623940`/`0x623b40`/`0x623c00`/...).
- Officer lookups referenced by earlier named code: `0x624620` find-by-param (called from 0x4bb1e0), `0x624650` find-current.
- Big workers: `0x61b300` (8933), `0x626180` (7686), `0x624170` (6504), `0x6269b0` (5905), `0x61ff50` (5523), `0x61c190` (5511), `0x61bdd0` (4557), `0x61c790` (4520), `0x61a5c0` (2662).
- Vptr ctors/inits: `0x619be0` (0x65dcdc), `0x624b00` (0x66aed4).
- No merged blob in this range.

## Batch 107 — sweep 0x627000-0x637000 (0x10000 window; CRT region)

- `0x627000` SWAT_FN_FN_627000
- `0x6270e0` SWAT_FN_FN_6270E0
- `0x6271a0` SWAT_FN_FN_6271A0
- `0x6271d0` SWAT_FN_FN_6271D0
- `0x6274c0` SWAT_FN_FN_6274C0
- `0x627840` SWAT_FN_FN_627840
- `0x6279a0` SWAT_FN_FN_6279A0
- `0x627a90` SWAT_FN_FN_627A90
- `0x627f10` SWAT_FN_FN_627F10
- `0x6280a0` SWAT_FN_FN_6280A0
- `0x628490` SWAT_FN_FN_628490
- `0x628600` SWAT_FN_FN_628600
- `0x628760` SWAT_FN_FN_628760
- `0x6288c0` SWAT_FN_FN_6288C0
- `0x628a80` SWAT_FN_FN_628A80
- `0x628c20` SWAT_FN_FN_628C20
- `0x628c90` SWAT_FN_FN_628C90
- `0x628ce0` SWAT_FN_FN_628CE0
- `0x628f90` SWAT_FN_FN_628F90
- `0x6290d0` SWAT_FN_FN_6290D0
- `0x6290e0` SWAT_FN_FN_6290E0
- `0x6290f0` SWAT_FN_FN_6290F0
- `0x629100` SWAT_FN_FN_629100
- `0x629270` SWAT_FN_FN_629270
- `0x629600` SWAT_FN_FN_629600
- `0x629810` SWAT_FN_FN_629810
- `0x629b40` SWAT_FN_FN_629B40
- `0x629b70` SWAT_FN_FN_629B70
- `0x629bca` SWAT_FN_FN_629BCA
- `0x629c58` SWAT_FN_FN_629C58
- `0x629cb1` SWAT_FN_FN_629CB1
- `0x629d0e` SWAT_FN_FN_629D0E
- `0x629d84` SWAT_FN_FN_629D84
- `0x629d9c` SWAT_FN_FN_629D9C
- `0x629df6` SWAT_FN_FN_629DF6
- `0x629e6c` SWAT_FN_FN_629E6C
- `0x629eae` SWAT_FN_FN_629EAE
- `0x629ed0` SWAT_FN_FN_629ED0
- `0x629f04` SWAT_FN_FN_629F04
- `0x629f0b` SWAT_FN_FN_629F0B
- `0x629f12` SWAT_FN_FN_629F12
- `0x629f61` SWAT_FN_FN_629F61
- `0x629f97` SWAT_FN_FN_629F97
- `0x62a010` SWAT_FN_FN_62A010
- `0x62a13b` SWAT_FN_FN_62A13B
- `0x62a1fa` SWAT_FN_CRT_LOCAL_UNWIND2 — __local_unwind2
- `0x62a262` SWAT_FN_CRT_ABNORMAL_TERMINATION — __abnormal_termination
- `0x62a285` SWAT_FN_CRT_NLG_NOTIFY1 — __NLG_Notify1
- `0x62a28e` SWAT_FN_FN_62A28E
- `0x62a2c0` SWAT_FN_CRT_STRCHR — _strchr
- `0x62a37c` SWAT_FN_FN_62A37C
- `0x62a3d3` SWAT_FN_FN_62A3D3
- `0x62a48f` SWAT_FN_FN_62A48F
- `0x62a547` SWAT_FN_FN_62A547
- `0x62a627` SWAT_FN_FN_62A627
- `0x62a6b2` SWAT_FN_FN_62A6B2
- `0x62a6c0` SWAT_FN_CRT_STRNCMP — _strncmp
- `0x62a6f8` SWAT_FN_FN_62A6F8
- `0x62a776` SWAT_FN_FN_62A776
- `0x62a7b7` SWAT_FN_FN_62A7B7
- `0x62a813` SWAT_FN_FN_62A813
- `0x62a87d` SWAT_FN_FN_62A87D
- `0x62a8d5` SWAT_FN_FN_62A8D5
- `0x62a8fc` SWAT_FN_CRT_MALLOC — _malloc
- `0x62a90e` SWAT_FN_CRT_NH_MALLOC — __nh_malloc
- `0x62a93a` SWAT_FN_FN_62A93A
- `0x62a9a1` SWAT_FN_FN_62A9A1
- `0x62aa00` SWAT_FN_FN_62AA00
- `0x62ab18` SWAT_FN_FN_62AB18
- `0x62ab6a` SWAT_FN_FN_62AB6A
- `0x62ab91` SWAT_FN_FN_62AB91
- `0x62ac66` SWAT_FN_FN_62AC66
- `0x62accc` SWAT_FN_FN_62ACCC
- `0x62acf9` SWAT_FN_FN_62ACF9
- `0x62ad0a` SWAT_FN_CRT_EXIT — __exit
- `0x62ad1b` SWAT_FN_FN_62AD1B
- `0x62adc0` SWAT_FN_FN_62ADC0
- `0x62adc9` SWAT_FN_FN_62ADC9
- `0x62add2` SWAT_FN_FN_62ADD2
- `0x62adfa` SWAT_FN_FN_62ADFA
- `0x62ae30` SWAT_FN_FN_62AE30
- `0x62ae5f` SWAT_FN_FN_62AE5F
- `0x62af2c` SWAT_FN_FN_62AF2C
- `0x62aff4` SWAT_FN_FN_62AFF4
- `0x62b014` SWAT_FN_CRT_TIMET_FROM_FT — ___timet_from_ft
- `0x62b078` SWAT_FN_FN_62B078
- `0x62b0a7` SWAT_FN_FN_62B0A7
- `0x62b18f` SWAT_FN_FN_62B18F
- `0x62b1be` SWAT_FN_FN_62B1BE
- `0x62b2c8` SWAT_FN_FN_62B2C8
- `0x62b2ea` SWAT_FN_FN_62B2EA
- `0x62b44b` SWAT_FN_FN_62B44B
- `0x62b477` SWAT_FN_FN_62B477
- `0x62b510` SWAT_FN_FN_62B510
- `0x62b850` SWAT_FN_CRT_STRNCPY — _strncpy
- `0x62b94e` SWAT_FN_FN_62B94E
- `0x62b976` SWAT_FN_FN_62B976
- `0x62b99e` SWAT_FN_FN_62B99E
- `0x62b9d0` SWAT_FN_FN_62B9D0
- `0x62bae0` SWAT_FN_CRT_STRSTR — _strstr
- `0x62bbb1` SWAT_FN_FN_62BBB1
- `0x62bbe2` SWAT_FN_CRT_FCLOSE_LK — __fclose_lk
- `0x62bc2e` SWAT_FN_FN_62BC2E
- `0x62bc6a` SWAT_FN_FN_62BC6A
- `0x62bc9b` SWAT_FN_FN_62BC9B
- `0x62bcae` SWAT_FN_FN_62BCAE
- `0x62bd10` SWAT_FN_FN_62BD10
- `0x62bd5e` SWAT_FN_FN_62BD5E
- `0x62bd90` SWAT_FN_CRT_STRNCAT — _strncat
- `0x62bec0` SWAT_FN_FN_62BEC0
- `0x62befa` SWAT_FN_FN_62BEFA
- `0x62c02e` SWAT_FN_FN_62C02E
- `0x62c09d` SWAT_FN_FN_62C09D
- `0x62c169` SWAT_FN_FN_62C169
- `0x62c2bd` SWAT_FN_FN_62C2BD
- `0x62c30b` SWAT_FN_FN_62C30B
- `0x62c361` SWAT_FN_FN_62C361
- `0x62c398` SWAT_FN_FN_62C398
- `0x62c3d9` SWAT_FN_FN_62C3D9
- `0x62c406` SWAT_FN_FN_62C406
- `0x62c470` SWAT_FN_FN_62C470
- `0x62c4b0` SWAT_FN_CRT_STRREV — __strrev
- `0x62c4e0` SWAT_FN_FN_62C4E0
- `0x62c531` SWAT_FN_FN_62C531
- `0x62c54e` SWAT_FN_FN_62C54E
- `0x62c583` SWAT_FN_FN_62C583
- `0x62c6c0` SWAT_FN_FN_62C6C0
- `0x62c6dd` SWAT_FN_FN_62C6DD
- `0x62c78b` SWAT_FN_FN_62C78B
- `0x62c7ba` SWAT_FN_FN_62C7BA
- `0x62c7e8` SWAT_FN_FN_62C7E8
- `0x62c84d` SWAT_FN_FN_62C84D
- `0x62c900` SWAT_FN_FN_62C900
- `0x62c922` SWAT_FN_FN_62C922
- `0x62caf5` SWAT_FN_FN_62CAF5
- `0x62cc25` SWAT_FN_CRT_AMSG_EXIT — __amsg_exit
- `0x62cc4a` SWAT_FN_FN_62CC4A
- `0x62cc6e` SWAT_FN_CRT_CXX_THROW_EXCEPTION — __CxxThrowException
- `0x62ccb0` SWAT_FN_CRT_STRRCHR — _strrchr
- `0x62ccd7` SWAT_FN_FN_62CCD7
- `0x62ce1e` SWAT_FN_FN_62CE1E
- `0x62cf5a` SWAT_FN_FN_62CF5A
- `0x62d064` SWAT_FN_FN_62D064
- `0x62d0a3` SWAT_FN_FN_62D0A3
- `0x62d13c` SWAT_FN_FN_62D13C
- `0x62d1c5` SWAT_FN_FN_62D1C5
- `0x62d1e0` SWAT_FN_FN_62D1E0
- `0x62d225` SWAT_FN_FN_62D225
- `0x62d301` SWAT_FN_FN_62D301
- `0x62d332` SWAT_FN_FN_62D332
- `0x62d3a0` SWAT_FN_FN_62D3A0
- `0x62d4b7` SWAT_FN_FN_62D4B7
- `0x62d4cf` SWAT_FN_THUNK_62D919 — thunk -> 0x62d919
- `0x62d4ec` SWAT_FN_FN_62D4EC
- `0x62d506` SWAT_FN_FN_62D506
- `0x62d560` SWAT_FN_FN_62D560
- `0x62d659` SWAT_FN_FN_62D659
- `0x62d791` SWAT_FN_FN_62D791
- `0x62d7c0` SWAT_FN_CRT_MEMCHR — _memchr
- `0x62d865` SWAT_FN_FN_62D865
- `0x62d892` SWAT_FN_FN_62D892
- `0x62d8cf` SWAT_FN_FN_62D8CF
- `0x62d919` SWAT_FN_FN_62D919
- `0x62d93c` SWAT_FN_FN_62D93C
- `0x62d9ab` SWAT_FN_FN_62D9AB
- `0x62dbd6` SWAT_FN_FN_62DBD6
- `0x62dbe4` SWAT_FN_FN_62DBE4
- `0x62ddc8` SWAT_FN_FN_62DDC8
- `0x62df50` SWAT_FN_FN_62DF50
- `0x62df6d` SWAT_FN_FN_62DF6D
- `0x62e020` SWAT_FN_CRT_STRLEN — _strlen
- `0x62e0c0` SWAT_FN_FN_62E0C0
- `0x62e3f5` SWAT_FN_FN_62E3F5
- `0x62e490` SWAT_FN_FN_62E490
- `0x62e643` SWAT_FN_FN_62E643
- `0x62e6ed` SWAT_FN_FN_62E6ED
- `0x62e74a` SWAT_FN_FN_62E74A
- `0x62e7fe` SWAT_FN_FN_62E7FE
- `0x62e879` SWAT_FN_FN_62E879
- `0x62e946` SWAT_FN_FN_62E946
- `0x62e9be` SWAT_FN_FN_62E9BE
- `0x62eb82` SWAT_FN_FN_62EB82
- `0x62ebe9` SWAT_FN_FN_62EBE9
- `0x62ec5c` SWAT_FN_FN_62EC5C
- `0x62ecb0` SWAT_FN_FN_62ECB0
- `0x62ecc3` SWAT_FN_FN_62ECC3
- `0x62ed2a` SWAT_FN_FN_62ED2A
- `0x62edca` SWAT_FN_FN_62EDCA
- `0x62ee2b` SWAT_FN_FN_62EE2B
- `0x62ee81` SWAT_FN_FN_62EE81
- `0x62ef00` SWAT_FN_FN_62EF00
- `0x62ef75` SWAT_FN_FN_62EF75
- `0x62ef87` SWAT_FN_FN_62EF87
- `0x62efc5` SWAT_FN_FN_62EFC5
- `0x62f0ec` SWAT_FN_FN_62F0EC
- `0x62f14d` SWAT_FN_FN_62F14D
- `0x62f20f` SWAT_FN_FN_62F20F
- `0x62f264` SWAT_FN_FN_62F264
- `0x62f30b` SWAT_FN_FN_62F30B
- `0x62f3ef` SWAT_FN_FN_62F3EF
- `0x62f414` SWAT_FN_FN_62F414
- `0x62f59f` SWAT_FN_FN_62F59F
- `0x62f6ed` SWAT_FN_FN_62F6ED
- `0x62f743` SWAT_FN_FN_62F743
- `0x62f7ad` SWAT_FN_FN_62F7AD
- `0x62f828` SWAT_FN_FN_62F828
- `0x62f831` SWAT_FN_FN_62F831
- `0x630256` SWAT_FN_FN_630256
- `0x6302a7` SWAT_FN_FN_6302A7
- `0x6302be` SWAT_FN_FN_6302BE
- `0x6302e2` SWAT_FN_FN_6302E2
- `0x63030f` SWAT_FN_FN_63030F
- `0x630457` SWAT_FN_FN_630457
- `0x6304b4` SWAT_FN_FN_6304B4
- `0x6304fc` SWAT_FN_FN_6304FC
- `0x630527` SWAT_FN_FN_630527
- `0x630850` SWAT_FN_FN_630850
- `0x630b59` SWAT_FN_FN_630B59
- `0x630c0a` SWAT_FN_FN_630C0A
- `0x630d05` SWAT_FN_FN_630D05
- `0x630ffb` SWAT_FN_FN_630FFB
- `0x63113f` SWAT_FN_FN_63113F
- `0x631195` SWAT_FN_FN_631195
- `0x631257` SWAT_FN_FN_631257
- `0x6312ae` SWAT_FN_FN_6312AE
- `0x6312f3` SWAT_FN_FN_6312F3
- `0x6314fb` SWAT_FN_FN_6314FB
- `0x63161f` SWAT_FN_FN_63161F
- `0x6316c8` SWAT_FN_FN_6316C8
- `0x6316f1` SWAT_FN_FN_6316F1
- `0x631752` SWAT_FN_FN_631752
- `0x631782` SWAT_FN_FN_631782
- `0x63189a` SWAT_FN_FN_63189A
- `0x631fdb` SWAT_FN_FN_631FDB
- `0x632010` SWAT_FN_FN_632010
- `0x632041` SWAT_FN_FN_632041
- `0x6320b0` SWAT_FN_FN_6320B0
- `0x6320c0` SWAT_FN_FN_6320C0
- `0x6321a0` SWAT_FN_FN_6321A0
- `0x632213` SWAT_FN_FN_632213
- `0x63221c` SWAT_FN_FN_63221C
- `0x632230` SWAT_FN_CRT_CINTRINDISP2 — __cintrindisp2
- `0x6322f3` SWAT_FN_FN_6322F3
- `0x6322fa` SWAT_FN_FN_6322FA
- `0x632659` SWAT_FN_FN_632659
- `0x632e76` SWAT_FN_FN_632E76
- `0x63307c` SWAT_FN_FN_63307C
- `0x6333fb` SWAT_FN_FN_6333FB
- `0x6334bd` SWAT_FN_FN_6334BD
- `0x633599` SWAT_FN_FN_633599
- `0x6335fe` SWAT_FN_FN_6335FE
- `0x6337d7` SWAT_FN_FN_6337D7
- `0x63383c` SWAT_FN_FN_63383C
- `0x6339c7` SWAT_FN_FN_6339C7
- `0x633b83` SWAT_FN_FN_633B83
- `0x633be8` SWAT_FN_FN_633BE8
- `0x633c5b` SWAT_FN_FN_633C5B
- `0x633cb8` SWAT_FN_FN_633CB8
- `0x633d3b` SWAT_FN_CRT_FREEBUF — __freebuf
- `0x633d66` SWAT_FN_FN_633D66
- `0x633df3` SWAT_FN_FN_633DF3
- `0x633e1d` SWAT_FN_FN_633E1D
- `0x633f8d` SWAT_FN_FN_633F8D
- `0x634055` SWAT_FN_FN_634055
- `0x6343a0` SWAT_FN_FN_6343A0
- `0x6343b7` SWAT_FN_CRT_START_ONE_ARG_ERROR — __startOneArgErrorHandler
- `0x63458c` SWAT_FN_FN_63458C
- `0x634827` SWAT_FN_FN_634827
- `0x634957` SWAT_FN_FN_634957
- `0x6349bc` SWAT_FN_FN_6349BC
- `0x634b34` SWAT_FN_FN_634B34
- `0x634b8c` SWAT_FN_FN_634B8C
- `0x634c45` SWAT_FN_FN_634C45
- `0x634cde` SWAT_FN_FN_634CDE
- `0x634e92` SWAT_FN_FN_634E92
- `0x634fc4` SWAT_FN_FN_634FC4
- `0x634ffd` SWAT_FN_FN_634FFD
- `0x6351b4` SWAT_FN_FN_6351B4
- `0x635361` SWAT_FN_FN_635361
- `0x635407` SWAT_FN_FN_635407
- `0x63558c` SWAT_FN_FN_63558C
- `0x6355a8` SWAT_FN_FN_6355A8
- `0x635642` SWAT_FN_FN_635642
- `0x6356c0` SWAT_FN_CRT_MEMSET — _memset
- `0x635720` SWAT_FN_CRT_STRCMP — _strcmp
- `0x635825` SWAT_FN_FN_635825
- `0x635985` SWAT_FN_FN_635985
- `0x6359b3` SWAT_FN_FN_6359B3
- `0x635c3a` SWAT_FN_FN_635C3A
- `0x635c5b` SWAT_FN_FN_635C5B
- `0x635e07` SWAT_FN_FN_635E07
- `0x635ff7` SWAT_FN_FN_635FF7
- `0x63604d` SWAT_FN_FN_63604D
- `0x63611b` SWAT_FN_FN_63611B
- `0x6361a8` SWAT_FN_FN_6361A8
- `0x636314` SWAT_FN_FN_636314
- `0x63632a` SWAT_FN_FN_63632A
- `0x636340` SWAT_FN_FN_636340
- `0x63636d` SWAT_FN_FN_63636D
- `0x63639a` SWAT_FN_FN_63639A
- `0x63686b` SWAT_FN_FN_63686B
- `0x6369b4` SWAT_FN_FN_6369B4
- `0x6369e9` SWAT_FN_FN_6369E9
- `0x6369ff` SWAT_FN_FN_6369FF
- `0x636a91` SWAT_FN_FN_636A91
- `0x636b1a` SWAT_FN_FN_636B1A
- `0x636b91` SWAT_FN_FN_636B91
- `0x636bed` SWAT_FN_FN_636BED
- `0x636cac` SWAT_FN_FN_636CAC
- `0x636d09` SWAT_FN_FN_636D09
- `0x636dff` SWAT_FN_FN_636DFF
- `0x636e84` SWAT_FN_FN_636E84

373 listed (22 named, 29 library auto-filtered); sweep_plan: 1 thunk (`0x62d4cf` -> 0x62d919), no hash dups; 321 REA'd in parallel in four calls. This window is the **CRT region** - Ghidra tagged many as 'Library Function - Single Match'. Gaps deferred.

- 10 addresses refused by REA as mapped non-function addresses (skipped, not registered): `0x62c844`, `0x62e7e8`, `0x62e994`, `0x632670`, `0x632c26`, `0x632c39`, `0x63312e`, `0x633334`, `0x63477e`, `0x6347c1`.
- Identified CRT functions registered `SWAT_FN_CRT_*`: strchr, strncmp, malloc, __nh_malloc, __exit, strncpy, strstr, __fclose_lk, strncat, __strrev, __amsg_exit, __CxxThrowException, strrchr, memchr, strlen, memset, strcmp, __local_unwind2, __abnormal_termination, __NLG_Notify1, ___timet_from_ft, __freebuf, __startOneArgErrorHandler, __cintrindisp2.
- `0x62f831` (19634 units) is an analysis-merged blob - marker only.
- Everything else auto-named `SWAT_FN_FN_<addr>` for the naming pass.

## Batch 108 — sweep 0x637000-0x647000 (0x10000 window; CRT tail + import thunks)

- `0x637089` SWAT_FN_FN_637089
- `0x6370f6` SWAT_FN_FN_6370F6
- `0x63714f` SWAT_FN_FN_63714F
- `0x6371b8` SWAT_FN_FN_6371B8
- `0x637288` SWAT_FN_FN_637288
- `0x6373ab` SWAT_FN_FN_6373AB
- `0x637427` SWAT_FN_FN_637427
- `0x6374a6` SWAT_FN_FN_6374A6
- `0x6374e8` SWAT_FN_FN_6374E8
- `0x6375c5` SWAT_FN_FN_6375C5
- `0x637917` SWAT_FN_FN_637917
- `0x6379ea` SWAT_FN_FN_6379EA
- `0x637a7c` SWAT_FN_FN_637A7C
- `0x637abe` SWAT_FN_FN_637ABE
- `0x637b47` SWAT_FN_FN_637B47
- `0x637bc4` SWAT_FN_FN_637BC4
- `0x637da4` SWAT_FN_CRT_ADD_12 — ___add_12
- `0x637e5d` SWAT_FN_FN_637E5D
- `0x637f24` SWAT_FN_FN_637F24
- `0x638144` SWAT_FN_FN_638144
- `0x6381c0` SWAT_FN_FN_6381C0
- `0x638453` SWAT_FN_FN_638453
- `0x638706` SWAT_FN_FN_638706
- `0x63891d` SWAT_FN_FN_63891D
- `0x638945` SWAT_FN_RET0_638945 — returns 0
- `0x638988` SWAT_FN_FN_638988
- `0x6389e0` SWAT_FN_FN_6389E0
- `0x638ab0` SWAT_FN_FN_638AB0
- `0x638bd5` SWAT_FN_CRT_MBSNBICOLL — __mbsnbicoll
- `0x638c14` SWAT_FN_FN_638C14
- `0x638c82` SWAT_FN_FN_638C82
- `0x638ce3` SWAT_FN_FN_638CE3
- `0x638f60` SWAT_FN_FN_638F60
- `0x6390e7` SWAT_FN_FN_6390E7
- `0x63913f` SWAT_FN_FN_63913F
- `0x6391a6` SWAT_FN_FN_6391A6
- `0x63923d` SWAT_FN_FN_63923D
- `0x639270` SWAT_FN_RTLUNWIND — RtlUnwind
- `0x639276` SWAT_FN_DSOUND_CREATE_THUNK — DirectSoundCreate thunk
- `0x63927c` SWAT_FN_DDRAW_ENUM_THUNK — DirectDrawEnumerateA thunk
- `0x639282` SWAT_FN_DDRAW_CREATE_THUNK — DirectDrawCreate thunk
- `0x639290` SWAT_FN_CRT_MEMCCPY — __memccpy
- `0x6392e3` SWAT_FN_FN_6392E3
- `0x63931a` SWAT_FN_FN_63931A
- `0x639451` SWAT_FN_FN_639451
- `0x639509` SWAT_FN_FN_639509
- `0x6397c4` SWAT_FN_FN_6397C4
- `0x639861` SWAT_FN_FN_639861
- `0x6399f6` SWAT_FN_FN_6399F6
- `0x639a68` SWAT_FN_FN_639A68
- `0x639b0d` SWAT_FN_FN_639B0D
- `0x639b50` SWAT_FN_FN_639B50
- `0x639bcb` SWAT_FN_FN_639BCB

67 listed (12 named, 2 library auto-filtered); sweep_plan: 1 ret0 stub (`0x638945`), no hash dups; 52 REA'd in parallel in two chunks. Gaps deferred.

- CRT tail: locale/collation (`__mbsnbicoll`, `__memccpy`, `___add_12`), wide-char and multibyte conversion helpers (`0x638c14`, `0x638ce3` LCID, `0x638f60`, `0x639509` LPCSTR), numeric parsing (`0x639861`, `0x6399f6`, `0x639bcb`), `0x639a68` LPSTR/LPCSTR/DWORD.
- Import thunks in the CRT tail: `0x639270` RtlUnwind, `0x639276` DirectSoundCreate, `0x63927c` DirectDrawEnumerateA, `0x639282` DirectDrawCreate.
- Big workers: `0x6381c0` (5216), `0x637f24` (4979), `0x638ce3` (4427), `0x6375c5` (4228), `0x638453` (3840), `0x639509` (3643), `0x638706` (3106).
- No merged blob in this range.

## Batch 109-110 (pass 1 complete) - 0x647000-0x65d000

- `0x647000-0x657000`: no functions (empty window).
- `0x657000-0x65d000` (final 0x6000 tail): 2 functions, both already named - nothing to add.
- **Pass 1 (address-order sweep of the whole .text 0x401000-0x65d000) is complete.** Next: pass 2 (undefined gaps + REA-refused addresses), then pass 3 (naming refinement), then the symbol split.

## Batch 111 - repair: duplicate symbol names + remaining cutter-reported fns

- User reported 20 fns still `fcn.*` in Cutter. Root cause: **11 duplicate symbol names** in the header (e.g. `SWAT_FN_GET_3C` defined at both 0x48b860 and 0x55a1b0). Rizin `afr` refuses the second address because the flag name already exists, and the header had silent C++ redefinitions.
- Fix: first occurrence keeps the name, later ones get a `_<ADDR>` suffix, exact repeats dropped. `rizin_import_symbols.py` now aborts on duplicates.
- Registered the last 14 never-registered entries: giant analysis artifacts `0x4306e0`/`0x4312e0` (blob markers) and 12 REA-refused fragments as `SWAT_FN_FRAG_<addr>` (`0x56adf0`, `0x583dd0`, and 10 in the CRT region).
- Re-applied to `swat-named113.rzdb`; all 20 reported addresses now carry SWAT names (verified via aflj).

## Batch 112 — pass 2 gap-code range 1 (0x401000-0x501000): Ghidra-only functions missed by rizin

- `0x401f70` SWAT_FN_DTOR_65D3AC — dtor (vptr 0x65d3ac, releases +4)
- `0x401fb0` SWAT_FN_FN_401FB0
- `0x401fd0` SWAT_FN_FN_401FD0
- `0x402000` SWAT_FN_FN_402000
- `0x4022a0` SWAT_FN_FN_4022A0 — registers callbacks (0x62a5a5)
- `0x4022f0` SWAT_FN_FN_4022F0
- `0x4023b0` SWAT_FN_FN_4023B0
- `0x403040` SWAT_FN_DTOR_65D3F4 — dtor (vptr 0x65d3f4)
- `0x403080` SWAT_FN_FN_403080
- `0x4030a0` SWAT_FN_FN_4030A0
- `0x4030d0` SWAT_FN_FN_4030D0
- `0x403180` SWAT_FN_FN_403180
- `0x404450` SWAT_FN_FN_404450
- `0x404510` SWAT_FN_FN_404510
- `0x404590` SWAT_FN_FN_404590
- `0x404610` SWAT_FN_FN_404610
- `0x4058a0` SWAT_FN_FN_4058A0
- `0x406240` SWAT_FN_FN_406240
- `0x406290` SWAT_FN_FN_406290
- `0x406ca0` SWAT_FN_FN_406CA0
- `0x406d90` SWAT_FN_FN_406D90
- `0x409640` SWAT_FN_FN_409640 — dtor-ish (vptr 0x65d568)
- `0x409810` SWAT_FN_FN_409810
- `0x409850` SWAT_FN_DTOR_65D4EC — dtor (vptr 0x65d4ec)
- `0x409870` SWAT_FN_DTOR_65D4DC — dtor (vptr 0x65d4dc)
- `0x4098b0` SWAT_FN_FN_4098B0
- `0x409930` SWAT_FN_FN_409930
- `0x409960` SWAT_FN_FN_409960
- `0x4099e0` SWAT_FN_FN_4099E0
- `0x409a10` SWAT_FN_FN_409A10
- `0x409f10` SWAT_FN_FN_409F10
- `0x40a100` SWAT_FN_FN_40A100
- `0x40a200` SWAT_FN_FN_40A200
- `0x40a960` SWAT_FN_DTOR_65D5C4 — dtor (vptr 0x65d5c4)
- `0x40a980` SWAT_FN_FN_40A980
- `0x40a9b0` SWAT_FN_FN_40A9B0
- `0x40aa50` SWAT_FN_FN_40AA50
- `0x40e120` SWAT_FN_FN_40E120
- `0x40e2f0` SWAT_FN_FN_40E2F0
- `0x40e360` SWAT_FN_FN_40E360
- `0x40e3e0` SWAT_FN_DTOR_65D6CC_B — dtor (vptr 0x65d6cc)
- `0x40e4d0` SWAT_FN_FN_40E4D0
- `0x40e5a0` SWAT_FN_FN_40E5A0
- `0x40e650` SWAT_FN_FN_40E650
- `0x40e710` SWAT_FN_FN_40E710
- `0x40e720` SWAT_FN_FN_40E720
- `0x40e740` SWAT_FN_FN_40E740
- `0x40e8c0` SWAT_FN_FN_40E8C0
- `0x40e8e0` SWAT_FN_FN_40E8E0
- `0x40f600` SWAT_FN_DTOR_65D70C — dtor (vptr 0x65d70c)
- `0x40f730` SWAT_FN_DTOR_65D6FC — dtor (vptr 0x65d6fc)
- `0x40f770` SWAT_FN_FN_40F770
- `0x40f7a0` SWAT_FN_FN_40F7A0
- `0x40f820` SWAT_FN_FN_40F820
- `0x40f850` SWAT_FN_FN_40F850
- `0x410ab0` SWAT_FN_FN_410AB0
- `0x410ad0` SWAT_FN_FN_410AD0
- `0x410af0` SWAT_FN_FN_410AF0
- `0x410b10` SWAT_FN_FN_410B10
- `0x4110f0` SWAT_FN_FN_4110F0
- `0x411260` SWAT_FN_VPTR_SET_65D794 — vptr store 0x65d794
- `0x4112a0` SWAT_FN_FN_4112A0
- `0x411340` SWAT_FN_FN_411340
- `0x411360` SWAT_FN_FN_411360
- `0x411390` SWAT_FN_FN_411390
- `0x4113c0` SWAT_FN_FN_4113C0
- `0x4113e0` SWAT_FN_FN_4113E0
- `0x411410` SWAT_FN_FN_411410
- `0x411700` SWAT_FN_FN_411700
- `0x411ca0` SWAT_FN_FN_411CA0
- `0x411cc0` SWAT_FN_FN_411CC0
- `0x411ce0` SWAT_FN_FN_411CE0
- `0x411e30` SWAT_FN_FN_411E30
- `0x411ff0` SWAT_FN_FN_411FF0
- `0x412600` SWAT_FN_DTOR_65D820 — dtor (vptr 0x65d820)
- `0x412640` SWAT_FN_FN_412640
- `0x412670` SWAT_FN_FN_412670
- `0x412720` SWAT_FN_FN_412720
- `0x412980` SWAT_FN_FN_412980
- `0x413000` SWAT_FN_FN_413000
- `0x413190` SWAT_FN_TIMER_413190 — timeGetTime based (525)
- `0x413210` SWAT_FN_FN_413210
- `0x4132d0` SWAT_FN_FN_4132D0
- `0x413330` SWAT_FN_FN_413330
- `0x4138f0` SWAT_FN_FN_4138F0
- `0x413ce0` SWAT_FN_FN_413CE0
- `0x4143f0` SWAT_FN_FN_4143F0
- `0x414cb0` SWAT_FN_FN_414CB0
- `0x415560` SWAT_FN_FN_415560
- `0x416080` SWAT_FN_FN_416080
- `0x4165e0` SWAT_FN_FN_4165E0
- `0x416680` SWAT_FN_FN_416680
- `0x416730` SWAT_FN_FN_416730
- `0x416de0` SWAT_FN_FN_416DE0
- `0x416e60` SWAT_FN_FN_416E60
- `0x4170c0` SWAT_FN_FN_4170C0
- `0x4174d0` SWAT_FN_FN_4174D0
- `0x4175b0` SWAT_FN_FN_4175B0
- `0x417690` SWAT_FN_FN_417690
- `0x417770` SWAT_FN_FN_417770
- `0x417930` SWAT_FN_FN_417930
- `0x417a10` SWAT_FN_FN_417A10
- `0x417af0` SWAT_FN_FN_417AF0
- `0x417bd0` SWAT_FN_FN_417BD0
- `0x417cb0` SWAT_FN_FN_417CB0
- `0x417e70` SWAT_FN_FN_417E70
- `0x417f50` SWAT_FN_FN_417F50
- `0x418030` SWAT_FN_FN_418030
- `0x418110` SWAT_FN_FN_418110
- `0x4181f0` SWAT_FN_FN_4181F0
- `0x4183b0` SWAT_FN_FN_4183B0
- `0x418490` SWAT_FN_FN_418490
- `0x418570` SWAT_FN_FN_418570
- `0x418650` SWAT_FN_FN_418650
- `0x418730` SWAT_FN_FN_418730
- `0x4188f0` SWAT_FN_FN_4188F0
- `0x4189d0` SWAT_FN_FN_4189D0
- `0x418ab0` SWAT_FN_FN_418AB0
- `0x418b90` SWAT_FN_FN_418B90
- `0x418c70` SWAT_FN_FN_418C70
- `0x418e30` SWAT_FN_FN_418E30
- `0x418f10` SWAT_FN_FN_418F10
- `0x418ff0` SWAT_FN_FN_418FF0
- `0x4190d0` SWAT_FN_FN_4190D0
- `0x4191b0` SWAT_FN_FN_4191B0
- `0x419370` SWAT_FN_FN_419370
- `0x419450` SWAT_FN_FN_419450
- `0x419530` SWAT_FN_FN_419530
- `0x419610` SWAT_FN_FN_419610
- `0x4196f0` SWAT_FN_FN_4196F0
- `0x4198b0` SWAT_FN_FN_4198B0
- `0x419990` SWAT_FN_FN_419990
- `0x419a70` SWAT_FN_FN_419A70
- `0x419b50` SWAT_FN_FN_419B50
- `0x419c30` SWAT_FN_FN_419C30
- `0x419df0` SWAT_FN_FN_419DF0
- `0x419ed0` SWAT_FN_FN_419ED0
- `0x419fb0` SWAT_FN_FN_419FB0
- `0x41a090` SWAT_FN_FN_41A090
- `0x41a170` SWAT_FN_FN_41A170
- `0x41a330` SWAT_FN_FN_41A330
- `0x41a410` SWAT_FN_FN_41A410
- `0x41a5d0` SWAT_FN_FN_41A5D0
- `0x41a6b0` SWAT_FN_FN_41A6B0
- `0x41a870` SWAT_FN_FN_41A870
- `0x41a9b0` SWAT_FN_FN_41A9B0
- `0x41ab70` SWAT_FN_FN_41AB70
- `0x41abd0` SWAT_FN_FN_41ABD0
- `0x41ac70` SWAT_FN_FN_41AC70
- `0x41ad50` SWAT_FN_FN_41AD50
- `0x41ae30` SWAT_FN_FN_41AE30
- `0x41b620` SWAT_FN_FN_41B620
- `0x41c320` SWAT_FN_FN_41C320
- `0x41c400` SWAT_FN_FN_41C400
- `0x41c500` SWAT_FN_FN_41C500
- `0x41e1b0` SWAT_FN_FN_41E1B0
- `0x41e1d0` SWAT_FN_FN_41E1D0
- `0x41eb70` SWAT_FN_FN_41EB70
- `0x41f480` SWAT_FN_FN_41F480
- `0x41f5d0` SWAT_FN_FN_41F5D0
- `0x41f650` SWAT_FN_FN_41F650
- `0x41fae0` SWAT_FN_FN_41FAE0
- `0x4211a0` SWAT_FN_FN_4211A0
- `0x421220` SWAT_FN_FN_421220
- `0x421750` SWAT_FN_FN_421750
- `0x4220e0` SWAT_FN_FN_4220E0
- `0x422380` SWAT_FN_FN_422380
- `0x422650` SWAT_FN_FN_422650
- `0x423600` SWAT_FN_FN_423600
- `0x424cf0` SWAT_FN_FN_424CF0
- `0x424ed0` SWAT_FN_FN_424ED0
- `0x424ef0` SWAT_FN_FN_424EF0
- `0x4251b0` SWAT_FN_FN_4251B0
- `0x425640` SWAT_FN_FN_425640
- `0x425860` SWAT_FN_FN_425860
- `0x425880` SWAT_FN_FN_425880
- `0x425ac0` SWAT_FN_FN_425AC0
- `0x426d30` SWAT_FN_DTOR_65E478 — dtor (vptr 0x65e478)
- `0x426df0` SWAT_FN_FN_426DF0
- `0x426e10` SWAT_FN_FN_426E10
- `0x426e40` SWAT_FN_FN_426E40
- `0x426ec0` SWAT_FN_FN_426EC0
- `0x427010` SWAT_FN_FN_427010
- `0x427230` SWAT_FN_FN_427230
- `0x427250` SWAT_FN_FN_427250
- `0x427e00` SWAT_FN_FN_427E00
- `0x427e80` SWAT_FN_FN_427E80
- `0x4280a0` SWAT_FN_FN_4280A0
- `0x4289b0` SWAT_FN_FN_4289B0
- `0x42ad70` SWAT_FN_DTOR_65E4B0 — dtor (vptr 0x65e4b0)
- `0x42ad90` SWAT_FN_VPTR_SET_65E4B8 — vptr store 0x65e4b8
- `0x42adc0` SWAT_FN_DTOR_65E4A0 — dtor (vptr 0x65e4a0)
- `0x42ae00` SWAT_FN_FN_42AE00
- `0x42ae30` SWAT_FN_FN_42AE30
- `0x42aeb0` SWAT_FN_FN_42AEB0
- `0x42aee0` SWAT_FN_FN_42AEE0
- `0x42af60` SWAT_FN_FN_42AF60
- `0x42b140` SWAT_FN_FN_42B140
- `0x42b400` SWAT_FN_FN_42B400
- `0x42bd40` SWAT_FN_DTOR_65E4D8 — dtor (vptr 0x65e4d8)
- `0x42bd80` SWAT_FN_FN_42BD80
- `0x42bdb0` SWAT_FN_FN_42BDB0
- `0x42be90` SWAT_FN_FN_42BE90
- `0x42bf80` SWAT_FN_FN_42BF80
- `0x42c530` SWAT_FN_FN_42C530
- `0x42c7a0` SWAT_FN_FN_42C7A0
- `0x42cf00` SWAT_FN_DTOR_65E500 — dtor (vptr 0x65e500)
- `0x42cf40` SWAT_FN_FN_42CF40
- `0x42cf60` SWAT_FN_FN_42CF60
- `0x42cf90` SWAT_FN_FN_42CF90
- `0x42d090` SWAT_FN_FN_42D090
- `0x431140` SWAT_FN_FN_431140
- `0x4311c0` SWAT_FN_FN_4311C0
- `0x4713a0` SWAT_FN_FN_4713A0
- `0x4713e0` SWAT_FN_FN_4713E0
- `0x471710` SWAT_FN_FN_471710
- `0x4717d0` SWAT_FN_FN_4717D0
- `0x471810` SWAT_FN_FN_471810
- `0x471870` SWAT_FN_FN_471870
- `0x4719a0` SWAT_FN_FN_4719A0
- `0x471a00` SWAT_FN_FN_471A00
- `0x472b70` SWAT_FN_FN_472B70 — via 0x62a7b7 (308)
- `0x472d30` SWAT_FN_FN_472D30
- `0x472d70` SWAT_FN_FN_472D70
- `0x472dd0` SWAT_FN_FN_472DD0
- `0x473230` SWAT_FN_FN_473230
- `0x473ed0` SWAT_FN_FN_473ED0
- `0x474460` SWAT_FN_FN_474460
- `0x4744a0` SWAT_FN_FN_4744A0
- `0x474530` SWAT_FN_FN_474530
- `0x474660` SWAT_FN_FN_474660
- `0x474b00` SWAT_FN_FN_474B00
- `0x474b80` SWAT_FN_FN_474B80
- `0x476110` SWAT_FN_FN_476110
- `0x4761c0` SWAT_FN_FN_4761C0
- `0x477b20` SWAT_FN_FN_477B20
- `0x477b80` SWAT_FN_FN_477B80
- `0x477d20` SWAT_FN_FN_477D20
- `0x477d70` SWAT_FN_FN_477D70
- `0x47b060` SWAT_FN_CRIT_DELETE_WRAPPER — DeleteCriticalSection wrapper
- `0x4842f0` SWAT_FN_FN_4842F0
- `0x4846d0` SWAT_FN_FN_4846D0
- `0x4846f0` SWAT_FN_FN_4846F0
- `0x484710` SWAT_FN_FN_484710
- `0x484790` SWAT_FN_FN_484790
- `0x486d30` SWAT_FN_FN_486D30
- `0x486e00` SWAT_FN_FN_486E00
- `0x486e20` SWAT_FN_FN_486E20
- `0x48ea20` SWAT_FN_THUNK_503CA0 — thunk -> 0x503ca0
- `0x493330` SWAT_FN_FN_493330
- `0x4940b0` SWAT_FN_FN_4940B0
- `0x4943f0` SWAT_FN_FN_4943F0
- `0x494c70` SWAT_FN_FN_494C70
- `0x494cf0` SWAT_FN_DTOR_660780 — dtor (vptr 0x660780)
- `0x494d10` SWAT_FN_FN_494D10
- `0x494d40` SWAT_FN_FN_494D40
- `0x495050` SWAT_FN_FN_495050
- `0x495100` SWAT_FN_FN_495100
- `0x495f50` SWAT_FN_FN_495F50
- `0x496840` SWAT_FN_FN_496840
- `0x496940` SWAT_FN_FN_496940
- `0x496f70` SWAT_FN_FN_496F70
- `0x497260` SWAT_FN_FN_497260
- `0x498af0` SWAT_FN_FN_498AF0
- `0x498b40` SWAT_FN_FN_498B40
- `0x498c10` SWAT_FN_FN_498C10
- `0x498cc0` SWAT_FN_FN_498CC0
- `0x498ce0` SWAT_FN_FN_498CE0
- `0x498d60` SWAT_FN_FN_498D60
- `0x4990f0` SWAT_FN_FN_4990F0
- `0x499990` SWAT_FN_FN_499990
- `0x4999c0` SWAT_FN_FN_4999C0
- `0x49a0d0` SWAT_FN_DTOR_660A54 — dtor (vptr 0x660a54)
- `0x49a160` SWAT_FN_FN_49A160
- `0x49a180` SWAT_FN_FN_49A180
- `0x49a1b0` SWAT_FN_FN_49A1B0
- `0x49a360` SWAT_FN_FN_49A360
- `0x49a550` SWAT_FN_FN_49A550
- `0x49a900` SWAT_FN_FN_49A900
- `0x49b1e0` SWAT_FN_FN_49B1E0
- `0x49b5d0` SWAT_FN_FN_49B5D0
- `0x49b610` SWAT_FN_FN_49B610
- `0x49c120` SWAT_FN_FN_49C120
- `0x49c520` SWAT_FN_FN_49C520
- `0x49c5c0` SWAT_FN_FN_49C5C0
- `0x49ca40` SWAT_FN_FN_49CA40
- `0x49cb00` SWAT_FN_FN_49CB00
- `0x49d3c0` SWAT_FN_FN_49D3C0
- `0x49ec70` SWAT_FN_FN_49EC70
- `0x4a04d0` SWAT_FN_FN_4A04D0
- `0x4a0f90` SWAT_FN_FN_4A0F90
- `0x4a1130` SWAT_FN_FN_4A1130
- `0x4a1570` SWAT_FN_FN_4A1570
- `0x4a1b70` SWAT_FN_FN_4A1B70
- `0x4a1f80` SWAT_FN_FN_4A1F80
- `0x4a1fc0` SWAT_FN_FN_4A1FC0
- `0x4a20a0` SWAT_FN_FN_4A20A0
- `0x4a2180` SWAT_FN_FN_4A2180
- `0x4a2d40` SWAT_FN_FN_4A2D40
- `0x4a3140` SWAT_FN_FN_4A3140
- `0x4a3160` SWAT_FN_FN_4A3160
- `0x4a5c50` SWAT_FN_FN_4A5C50
- `0x4a67e0` SWAT_FN_FN_4A67E0
- `0x4a6ac0` SWAT_FN_FN_4A6AC0
- `0x4a6b40` SWAT_FN_FN_4A6B40
- `0x4a6c60` SWAT_FN_FN_4A6C60
- `0x4a6cf0` SWAT_FN_FN_4A6CF0
- `0x4a6de0` SWAT_FN_FN_4A6DE0
- `0x4a6e80` SWAT_FN_FN_4A6E80
- `0x4a6fe0` SWAT_FN_FN_4A6FE0
- `0x4a7060` SWAT_FN_FN_4A7060
- `0x4a7170` SWAT_FN_FN_4A7170
- `0x4a7200` SWAT_FN_FN_4A7200
- `0x4a7300` SWAT_FN_FN_4A7300
- `0x4a7390` SWAT_FN_FN_4A7390
- `0x4a74f0` SWAT_FN_FN_4A74F0
- `0x4a7580` SWAT_FN_FN_4A7580
- `0x4a7730` SWAT_FN_FN_4A7730
- `0x4a77d0` SWAT_FN_FN_4A77D0
- `0x4a7980` SWAT_FN_FN_4A7980
- `0x4a7a10` SWAT_FN_FN_4A7A10
- `0x4a7bc0` SWAT_FN_FN_4A7BC0
- `0x4a7c60` SWAT_FN_FN_4A7C60
- `0x4a7e30` SWAT_FN_FN_4A7E30
- `0x4a8230` SWAT_FN_FN_4A8230
- `0x4a8250` SWAT_FN_FN_4A8250
- `0x4a83b0` SWAT_FN_DTOR_6613B0 — dtor (vptr 0x6613b0)
- `0x4a83d0` SWAT_FN_DTOR_661378 — dtor (vptr 0x661378)
- `0x4a83f0` SWAT_FN_FN_4A83F0
- `0x4a8420` SWAT_FN_FN_4A8420
- `0x4a84a0` SWAT_FN_FN_4A84A0
- `0x4a84d0` SWAT_FN_FN_4A84D0
- `0x4ae1d0` SWAT_FN_FN_4AE1D0
- `0x4ae290` SWAT_FN_FN_4AE290
- `0x4b4a50` SWAT_FN_FN_4B4A50
- `0x4b4ba0` SWAT_FN_FN_4B4BA0
- `0x4b4bc0` SWAT_FN_FN_4B4BC0
- `0x4b5000` SWAT_FN_FN_4B5000
- `0x4b50d0` SWAT_FN_FN_4B50D0
- `0x4b54e0` SWAT_FN_FN_4B54E0
- `0x4b5650` SWAT_FN_FN_4B5650
- `0x4b5770` SWAT_FN_FN_4B5770
- `0x4b5850` SWAT_FN_FN_4B5850
- `0x4b5b80` SWAT_FN_FN_4B5B80
- `0x4b5d30` SWAT_FN_FN_4B5D30
- `0x4b5ea0` SWAT_FN_FN_4B5EA0
- `0x4b6110` SWAT_FN_FN_4B6110
- `0x4b6210` SWAT_FN_FN_4B6210
- `0x4b62f0` SWAT_FN_FN_4B62F0
- `0x4b64e0` SWAT_FN_FN_4B64E0
- `0x4b6660` SWAT_FN_FN_4B6660
- `0x4b66a0` SWAT_FN_FN_4B66A0
- `0x4b7130` SWAT_FN_FN_4B7130
- `0x4b7320` SWAT_FN_FN_4B7320
- `0x4b7670` SWAT_FN_FN_4B7670
- `0x4b7f00` SWAT_FN_FN_4B7F00
- `0x4b8180` SWAT_FN_FN_4B8180
- `0x4b8300` SWAT_FN_FN_4B8300
- `0x4b8780` SWAT_FN_FN_4B8780
- `0x4b89b0` SWAT_FN_FN_4B89B0
- `0x4b89e0` SWAT_FN_FN_4B89E0
- `0x4b8ff0` SWAT_FN_FN_4B8FF0
- `0x4b91a0` SWAT_FN_FN_4B91A0
- `0x4b9280` SWAT_FN_FN_4B9280
- `0x4b92e0` SWAT_FN_FN_4B92E0
- `0x4b9330` SWAT_FN_FN_4B9330
- `0x4b9450` SWAT_FN_FN_4B9450
- `0x4b9770` SWAT_FN_FN_4B9770
- `0x4b9900` SWAT_FN_FN_4B9900
- `0x4b9980` SWAT_FN_FN_4B9980
- `0x4b9e40` SWAT_FN_FN_4B9E40
- `0x4bc860` SWAT_FN_THUNK_4E66C0 — thunk -> 0x4e66c0
- `0x4c0c10` SWAT_FN_RAND_FN_4C0C10 — uses _rand (1351)
- `0x4c5590` SWAT_FN_FN_4C5590
- `0x4c8b00` SWAT_FN_FN_4C8B00
- `0x4d0820` SWAT_FN_FN_4D0820
- `0x4d93b0` SWAT_FN_FN_4D93B0
- `0x4d9820` SWAT_FN_FN_4D9820
- `0x4d9d40` SWAT_FN_FN_4D9D40
- `0x4d9e00` SWAT_FN_FN_4D9E00
- `0x4da0f0` SWAT_FN_FN_4DA0F0
- `0x4da190` SWAT_FN_FN_4DA190
- `0x4da340` SWAT_FN_FN_4DA340
- `0x4da3b0` SWAT_FN_FN_4DA3B0
- `0x4da570` SWAT_FN_FN_4DA570
- `0x4da900` SWAT_FN_FN_4DA900
- `0x4daa30` SWAT_FN_FN_4DAA30
- `0x4dabc0` SWAT_FN_FN_4DABC0
- `0x4dace0` SWAT_FN_FN_4DACE0
- `0x4dd4b0` SWAT_FN_FN_4DD4B0
- `0x4dd760` SWAT_FN_FN_4DD760
- `0x4e11f0` SWAT_FN_VPTR_SET_65E6CC_B — vptr store 0x65e6cc
- `0x4f04e0` SWAT_FN_FN_4F04E0
- `0x4f0670` SWAT_FN_FN_4F0670
- `0x4f0780` SWAT_FN_FN_4F0780
- `0x4f0aa0` SWAT_FN_FN_4F0AA0

396 functions Ghidra knows but rizin never promoted (diffed REA list_procedures vs rizin aflj, excluding entries inside rizin function bodies). Functions created in the project with `af @ addr`, then REA-decompiled. The bulk are MSVC scalar-deleting dtors (130-unit byte-param pattern: call base dtor, free if flag&1) and vptr dtors/dtors reachable only via vtables, plus a run of ~60 identical 456/457-unit EH ctor instantiations at 0x4174d0-0x41a870. Remaining candidates: range2 (662) and range3-sparse (162) follow in later batches; the >=0x639c60 Unwind@ fragment region is excluded as EH landing pads, not functions.

## Batch 113 — pass 2 gap-code range 2 (0x501000-0x601000): Ghidra-only functions missed by rizin

- `0x5055c0` SWAT_FN_FN_5055C0
- `0x506380` SWAT_FN_FN_506380
- `0x506d90` SWAT_FN_FN_506D90
- `0x5078f0` SWAT_FN_FN_5078F0
- `0x513570` SWAT_FN_FN_513570
- `0x51a090` SWAT_FN_FN_51A090
- `0x51a170` SWAT_FN_FN_51A170
- `0x51a3c0` SWAT_FN_FN_51A3C0
- `0x51a4e0` SWAT_FN_FN_51A4E0
- `0x51a5f0` SWAT_FN_FN_51A5F0
- `0x51a780` SWAT_FN_FN_51A780
- `0x51b200` SWAT_FN_FN_51B200
- `0x51b440` SWAT_FN_FN_51B440
- `0x51b4c0` SWAT_FN_FN_51B4C0
- `0x51b9f0` SWAT_FN_FN_51B9F0
- `0x51c160` SWAT_FN_FN_51C160
- `0x51c1d0` SWAT_FN_FN_51C1D0
- `0x51c250` SWAT_FN_FN_51C250
- `0x51c2e0` SWAT_FN_FN_51C2E0
- `0x51c4f0` SWAT_FN_FN_51C4F0
- `0x51c640` SWAT_FN_FN_51C640
- `0x51c830` SWAT_FN_FN_51C830
- `0x51ce80` SWAT_FN_FN_51CE80
- `0x51cf30` SWAT_FN_FN_51CF30
- `0x51cf80` SWAT_FN_FN_51CF80
- `0x51d080` SWAT_FN_FN_51D080
- `0x51d2c0` SWAT_FN_FN_51D2C0
- `0x51dd10` SWAT_FN_FN_51DD10
- `0x51e180` SWAT_FN_FN_51E180
- `0x51e240` SWAT_FN_FN_51E240
- `0x51e290` SWAT_FN_FN_51E290
- `0x51e3a0` SWAT_FN_FN_51E3A0
- `0x51e420` SWAT_FN_FN_51E420
- `0x51e4a0` SWAT_FN_FN_51E4A0
- `0x51e530` SWAT_FN_FN_51E530
- `0x51e5b0` SWAT_FN_FN_51E5B0
- `0x51e920` SWAT_FN_FN_51E920
- `0x51f2c0` SWAT_FN_FN_51F2C0
- `0x51f5c0` SWAT_FN_DTOR_6632C8 — dtor (vptr 0x6632c8)
- `0x51f5e0` SWAT_FN_FN_51F5E0
- `0x51f610` SWAT_FN_FN_51F610
- `0x51f8e0` SWAT_FN_FN_51F8E0
- `0x51fd00` SWAT_FN_FN_51FD00
- `0x51fe00` SWAT_FN_FN_51FE00
- `0x51feb0` SWAT_FN_FN_51FEB0
- `0x51ffe0` SWAT_FN_FN_51FFE0
- `0x520060` SWAT_FN_FN_520060
- `0x5201b0` SWAT_FN_FN_5201B0
- `0x5201d0` SWAT_FN_FN_5201D0
- `0x5202f0` SWAT_FN_FN_5202F0
- `0x520550` SWAT_FN_FN_520550
- `0x5205f0` SWAT_FN_FN_5205F0
- `0x521290` SWAT_FN_FN_521290
- `0x521700` SWAT_FN_FN_521700
- `0x5218a0` SWAT_FN_FN_5218A0
- `0x522530` SWAT_FN_FN_522530
- `0x522560` SWAT_FN_FN_522560
- `0x5229e0` SWAT_FN_FN_5229E0
- `0x522a10` SWAT_FN_FN_522A10
- `0x523100` SWAT_FN_FN_523100
- `0x5231e0` SWAT_FN_FN_5231E0
- `0x523510` SWAT_FN_FN_523510
- `0x523c40` SWAT_FN_FN_523C40
- `0x524bb0` SWAT_FN_FN_524BB0
- `0x525950` SWAT_FN_FN_525950
- `0x525ac0` SWAT_FN_FN_525AC0
- `0x525b10` SWAT_FN_FN_525B10
- `0x525ea0` SWAT_FN_FN_525EA0
- `0x526350` SWAT_FN_FN_526350
- `0x526470` SWAT_FN_FN_526470
- `0x527010` SWAT_FN_FN_527010
- `0x5270c0` SWAT_FN_FN_5270C0
- `0x534bf0` SWAT_FN_FN_534BF0
- `0x5362b0` SWAT_FN_VPTR_SET_663AFC — vptr store 0x663afc
- `0x536420` SWAT_FN_FN_536420
- `0x5365f0` SWAT_FN_FN_5365F0
- `0x537070` SWAT_FN_FN_537070
- `0x537110` SWAT_FN_FN_537110
- `0x537600` SWAT_FN_FN_537600
- `0x537af0` SWAT_FN_FN_537AF0
- `0x537b10` SWAT_FN_FN_537B10
- `0x537b80` SWAT_FN_FN_537B80
- `0x537c70` SWAT_FN_FN_537C70
- `0x537d40` SWAT_FN_FN_537D40
- `0x538190` SWAT_FN_FN_538190
- `0x5383d0` SWAT_FN_FN_5383D0
- `0x5389a0` SWAT_FN_FN_5389A0
- `0x538d90` SWAT_FN_FN_538D90
- `0x539920` SWAT_FN_FN_539920
- `0x539940` SWAT_FN_FN_539940
- `0x539f90` SWAT_FN_FN_539F90
- `0x53aa90` SWAT_FN_FN_53AA90
- `0x53aca0` SWAT_FN_FN_53ACA0
- `0x53ad00` SWAT_FN_FN_53AD00
- `0x53ad40` SWAT_FN_THUNK_5356B0 — thunk -> 0x5356b0
- `0x53ad60` SWAT_FN_FN_53AD60
- `0x53b0a0` SWAT_FN_FN_53B0A0
- `0x53b260` SWAT_FN_FN_53B260
- `0x53b360` SWAT_FN_FN_53B360
- `0x53b400` SWAT_FN_FN_53B400
- `0x53b450` SWAT_FN_FN_53B450
- `0x53b4a0` SWAT_FN_FN_53B4A0
- `0x53b4f0` SWAT_FN_FN_53B4F0
- `0x53b540` SWAT_FN_FN_53B540
- `0x53b590` SWAT_FN_FN_53B590
- `0x53b5e0` SWAT_FN_FN_53B5E0
- `0x53b630` SWAT_FN_FN_53B630
- `0x53b680` SWAT_FN_FN_53B680
- `0x53b6d0` SWAT_FN_FN_53B6D0
- `0x53b720` SWAT_FN_FN_53B720
- `0x53b750` SWAT_FN_FN_53B750
- `0x53b7a0` SWAT_FN_FN_53B7A0
- `0x53b7c0` SWAT_FN_FN_53B7C0
- `0x53b7e0` SWAT_FN_FN_53B7E0
- `0x53bf10` SWAT_FN_FN_53BF10
- `0x53c010` SWAT_FN_FN_53C010
- `0x53c0a0` SWAT_FN_FN_53C0A0
- `0x53c0f0` SWAT_FN_FN_53C0F0
- `0x53c6f0` SWAT_FN_FN_53C6F0
- `0x53db10` SWAT_FN_FN_53DB10
- `0x53dce0` SWAT_FN_FN_53DCE0
- `0x53dd00` SWAT_FN_FN_53DD00
- `0x53e090` SWAT_FN_FN_53E090
- `0x53e8a0` SWAT_FN_FN_53E8A0
- `0x53e8c0` SWAT_FN_FN_53E8C0
- `0x53eca0` SWAT_FN_FN_53ECA0
- `0x53ee70` SWAT_FN_FN_53EE70
- `0x53f0b0` SWAT_FN_FN_53F0B0
- `0x53f590` SWAT_FN_FN_53F590
- `0x53f730` SWAT_FN_FN_53F730
- `0x53f750` SWAT_FN_FN_53F750
- `0x53f7c0` SWAT_FN_FN_53F7C0
- `0x53f8a0` SWAT_FN_FN_53F8A0
- `0x5401d0` SWAT_FN_FN_5401D0
- `0x5409e0` SWAT_FN_FN_5409E0
- `0x540a10` SWAT_FN_FN_540A10
- `0x5411c0` SWAT_FN_FN_5411C0
- `0x541250` SWAT_FN_FN_541250
- `0x541550` SWAT_FN_FN_541550
- `0x5415c0` SWAT_FN_FN_5415C0
- `0x541670` SWAT_FN_FN_541670
- `0x541b00` SWAT_FN_FN_541B00
- `0x543940` SWAT_FN_FN_543940
- `0x543a40` SWAT_FN_FN_543A40
- `0x543ce0` SWAT_FN_FN_543CE0
- `0x544200` SWAT_FN_FN_544200
- `0x5442a0` SWAT_FN_FN_5442A0
- `0x5444f0` SWAT_FN_FN_5444F0
- `0x544560` SWAT_FN_FN_544560
- `0x545520` SWAT_FN_FN_545520
- `0x545610` SWAT_FN_FN_545610
- `0x545e10` SWAT_FN_FN_545E10
- `0x546160` SWAT_FN_FN_546160
- `0x5463a0` SWAT_FN_FN_5463A0
- `0x546620` SWAT_FN_FN_546620
- `0x546780` SWAT_FN_FN_546780
- `0x546b00` SWAT_FN_FN_546B00
- `0x546c60` SWAT_FN_FN_546C60
- `0x547570` SWAT_FN_FN_547570
- `0x547c60` SWAT_FN_FN_547C60
- `0x547c80` SWAT_FN_FN_547C80
- `0x547ea0` SWAT_FN_FN_547EA0
- `0x549000` SWAT_FN_FN_549000
- `0x5495f0` SWAT_FN_FN_5495F0
- `0x5499b0` SWAT_FN_FN_5499B0
- `0x549bf0` SWAT_FN_FN_549BF0
- `0x54af90` SWAT_FN_FN_54AF90
- `0x54b050` SWAT_FN_FN_54B050
- `0x54b120` SWAT_FN_FN_54B120
- `0x54b6e0` SWAT_FN_FN_54B6E0
- `0x54bcf0` SWAT_FN_FN_54BCF0
- `0x54c050` SWAT_FN_FN_54C050
- `0x54c1f0` SWAT_FN_FN_54C1F0
- `0x54c820` SWAT_FN_FN_54C820
- `0x54cef0` SWAT_FN_FN_54CEF0
- `0x54d5e0` SWAT_FN_FN_54D5E0
- `0x54d6b0` SWAT_FN_FN_54D6B0
- `0x54d960` SWAT_FN_FN_54D960
- `0x54db90` SWAT_FN_FN_54DB90
- `0x54e160` SWAT_FN_FN_54E160
- `0x54e2b0` SWAT_FN_FN_54E2B0
- `0x54e2f0` SWAT_FN_FN_54E2F0
- `0x54e330` SWAT_FN_FN_54E330
- `0x54e370` SWAT_FN_FN_54E370
- `0x54edb0` SWAT_FN_FN_54EDB0
- `0x54ede0` SWAT_FN_FN_54EDE0
- `0x54f1d0` SWAT_FN_FN_54F1D0
- `0x54f280` SWAT_FN_FN_54F280
- `0x54f3d0` SWAT_FN_FN_54F3D0
- `0x54f6e0` SWAT_FN_FN_54F6E0
- `0x54f840` SWAT_FN_FN_54F840
- `0x5501f0` SWAT_FN_FN_5501F0
- `0x550350` SWAT_FN_FN_550350
- `0x5504d0` SWAT_FN_FN_5504D0
- `0x550dd0` SWAT_FN_FN_550DD0
- `0x551000` SWAT_FN_FN_551000
- `0x5513a0` SWAT_FN_FN_5513A0
- `0x5519e0` SWAT_FN_FN_5519E0
- `0x551ae0` SWAT_FN_FN_551AE0
- `0x5525d0` SWAT_FN_FN_5525D0
- `0x5526e0` SWAT_FN_FN_5526E0
- `0x552e40` SWAT_FN_FN_552E40
- `0x5535d0` SWAT_FN_FN_5535D0
- `0x553860` SWAT_FN_FN_553860
- `0x553ef0` SWAT_FN_FN_553EF0
- `0x554220` SWAT_FN_FN_554220
- `0x554250` SWAT_FN_FN_554250
- `0x5549a0` SWAT_FN_FN_5549A0
- `0x554c40` SWAT_FN_FN_554C40
- `0x554e10` SWAT_FN_FN_554E10
- `0x555360` SWAT_FN_FN_555360
- `0x555390` SWAT_FN_FN_555390
- `0x555750` SWAT_FN_FN_555750
- `0x555c00` SWAT_FN_FN_555C00
- `0x5564b0` SWAT_FN_FN_5564B0
- `0x5564d0` SWAT_FN_FN_5564D0
- `0x556f00` SWAT_FN_FN_556F00
- `0x5576a0` SWAT_FN_DTOR_66572C — dtor (vptr 0x66572c)
- `0x557780` SWAT_FN_FN_557780
- `0x5577b0` SWAT_FN_FN_5577B0
- `0x5577d0` SWAT_FN_FN_5577D0
- `0x55794e` SWAT_FN_CATCH_55794E — EH catch handler -> 0x55793d
- `0x559020` SWAT_FN_FN_559020
- `0x559820` SWAT_FN_FN_559820
- `0x559910` SWAT_FN_FN_559910
- `0x55a4e0` SWAT_FN_FN_55A4E0
- `0x55ae10` SWAT_FN_FN_55AE10
- `0x55b2f0` SWAT_FN_FN_55B2F0
- `0x55b330` SWAT_FN_FN_55B330
- `0x55b380` SWAT_FN_FN_55B380
- `0x55b3e0` SWAT_FN_FN_55B3E0
- `0x55b430` SWAT_FN_FN_55B430
- `0x55cfa0` SWAT_FN_FN_55CFA0
- `0x55d2d0` SWAT_FN_FN_55D2D0
- `0x55d330` SWAT_FN_FN_55D330
- `0x567490` SWAT_FN_FN_567490
- `0x5674b0` SWAT_FN_FN_5674B0
- `0x567540` SWAT_FN_FN_567540
- `0x5675e0` SWAT_FN_FN_5675E0
- `0x5681b0` SWAT_FN_FN_5681B0
- `0x568250` SWAT_FN_FN_568250
- `0x568400` SWAT_FN_FN_568400
- `0x568830` SWAT_FN_FN_568830
- `0x568990` SWAT_FN_FN_568990
- `0x5689b0` SWAT_FN_FN_5689B0
- `0x5698f0` SWAT_FN_DTOR_665908 — dtor (vptr 0x665908)
- `0x569930` SWAT_FN_FN_569930
- `0x569960` SWAT_FN_FN_569960
- `0x569b70` SWAT_FN_DTOR_665910 — dtor (vptr 0x665910)
- `0x569c80` SWAT_FN_FN_569C80
- `0x569ca0` SWAT_FN_FN_569CA0
- `0x56a8f0` SWAT_FN_FN_56A8F0
- `0x56a910` SWAT_FN_FN_56A910
- `0x56ac90` SWAT_FN_DTOR_66592C — dtor (vptr 0x66592c)
- `0x56acd0` SWAT_FN_FN_56ACD0
- `0x56ad00` SWAT_FN_FN_56AD00
- `0x56afa0` SWAT_FN_FN_56AFA0
- `0x56e850` SWAT_FN_FN_56E850
- `0x56e870` SWAT_FN_FN_56E870
- `0x56e890` SWAT_FN_FN_56E890
- `0x56ea00` SWAT_FN_FN_56EA00
- `0x56fd40` SWAT_FN_FN_56FD40
- `0x5706c0` SWAT_FN_FN_5706C0
- `0x571a20` SWAT_FN_FN_571A20
- `0x571c70` SWAT_FN_FN_571C70
- `0x572020` SWAT_FN_FN_572020
- `0x572600` SWAT_FN_FN_572600
- `0x572640` SWAT_FN_DTOR_665A2C — dtor (vptr 0x665a2c)
- `0x572660` SWAT_FN_FN_572660
- `0x572850` SWAT_FN_FN_572850
- `0x572e70` SWAT_FN_FN_572E70
- `0x573380` SWAT_FN_FN_573380
- `0x574070` SWAT_FN_FN_574070
- `0x574200` SWAT_FN_FN_574200
- `0x577250` SWAT_FN_FN_577250
- `0x5775f0` SWAT_FN_FN_5775F0
- `0x578500` SWAT_FN_FN_578500
- `0x57a610` SWAT_FN_FN_57A610
- `0x57a9f0` SWAT_FN_FN_57A9F0
- `0x57ad70` SWAT_FN_FN_57AD70
- `0x57afa0` SWAT_FN_FN_57AFA0
- `0x57b0e0` SWAT_FN_FN_57B0E0
- `0x57b2c0` SWAT_FN_FN_57B2C0
- `0x57b750` SWAT_FN_FN_57B750
- `0x57b790` SWAT_FN_FN_57B790
- `0x57b9c0` SWAT_FN_FN_57B9C0
- `0x57bbd0` SWAT_FN_FN_57BBD0
- `0x57bc10` SWAT_FN_FN_57BC10
- `0x57bce0` SWAT_FN_FN_57BCE0
- `0x57c760` SWAT_FN_FN_57C760
- `0x57cd40` SWAT_FN_FN_57CD40
- `0x57cdf0` SWAT_FN_FN_57CDF0
- `0x57d400` SWAT_FN_FN_57D400
- `0x57d520` SWAT_FN_FN_57D520
- `0x57e9f0` SWAT_FN_FN_57E9F0
- `0x57ece0` SWAT_FN_FN_57ECE0
- `0x57ed00` SWAT_FN_FN_57ED00
- `0x57ee60` SWAT_FN_FN_57EE60
- `0x583970` SWAT_FN_FN_583970
- `0x583a60` SWAT_FN_FN_583A60
- `0x583aa0` SWAT_FN_FN_583AA0
- `0x583f50` SWAT_FN_FN_583F50
- `0x584e40` SWAT_FN_FN_584E40
- `0x584e50` SWAT_FN_FN_584E50
- `0x584ee0` SWAT_FN_FN_584EE0
- `0x584f00` SWAT_FN_FN_584F00
- `0x584f90` SWAT_FN_FN_584F90
- `0x5854a0` SWAT_FN_FN_5854A0
- `0x585980` SWAT_FN_FN_585980
- `0x585f90` SWAT_FN_FN_585F90
- `0x5860c0` SWAT_FN_CRIT_DELETE_WRAPPER_B — DeleteCriticalSection wrapper
- `0x5860e0` SWAT_FN_FN_5860E0
- `0x586120` SWAT_FN_FN_586120
- `0x586770` SWAT_FN_FN_586770
- `0x587a90` SWAT_FN_FN_587A90
- `0x588140` SWAT_FN_FN_588140
- `0x59a2f0` SWAT_FN_FN_59A2F0
- `0x59a450` SWAT_FN_FN_59A450
- `0x59a5a0` SWAT_FN_FN_59A5A0
- `0x59ade0` SWAT_FN_FN_59ADE0
- `0x59c4d0` SWAT_FN_FN_59C4D0
- `0x59c600` SWAT_FN_FN_59C600
- `0x59db20` SWAT_FN_FN_59DB20
- `0x59de60` SWAT_FN_FN_59DE60
- `0x59e060` SWAT_FN_FN_59E060
- `0x59e2f0` SWAT_FN_FN_59E2F0
- `0x59e310` SWAT_FN_FN_59E310
- `0x59e3d0` SWAT_FN_FN_59E3D0
- `0x59e810` SWAT_FN_FN_59E810
- `0x59ed00` SWAT_FN_FN_59ED00
- `0x59ed20` SWAT_FN_FN_59ED20
- `0x59edf0` SWAT_FN_FN_59EDF0
- `0x59eec0` SWAT_FN_FN_59EEC0
- `0x59ef90` SWAT_FN_FN_59EF90
- `0x59f060` SWAT_FN_FN_59F060
- `0x59fed0` SWAT_FN_FN_59FED0
- `0x5a13e0` SWAT_FN_FN_5A13E0
- `0x5a2390` SWAT_FN_FN_5A2390
- `0x5a23b0` SWAT_FN_FN_5A23B0
- `0x5a2480` SWAT_FN_FN_5A2480
- `0x5a24a0` SWAT_FN_FN_5A24A0
- `0x5a2f90` SWAT_FN_FN_5A2F90
- `0x5a3010` SWAT_FN_FN_5A3010
- `0x5a358f` SWAT_FN_CATCH_5A358F — EH catch handler
- `0x5a4780` SWAT_FN_FN_5A4780
- `0x5a4ab0` SWAT_FN_FN_5A4AB0
- `0x5a4e90` SWAT_FN_FN_5A4E90
- `0x5a4fa0` SWAT_FN_FN_5A4FA0
- `0x5a52c0` SWAT_FN_FN_5A52C0
- `0x5a7355` SWAT_FN_CATCH_5A7355 — EH catch handler
- `0x5a7500` SWAT_FN_FN_5A7500
- `0x5a7520` SWAT_FN_FN_5A7520
- `0x5a7d00` SWAT_FN_FN_5A7D00
- `0x5a7db0` SWAT_FN_FN_5A7DB0
- `0x5a7e90` SWAT_FN_FN_5A7E90
- `0x5a7f10` SWAT_FN_FN_5A7F10
- `0x5a8270` SWAT_FN_FN_5A8270
- `0x5a83e0` SWAT_FN_FN_5A83E0
- `0x5a8bb0` SWAT_FN_FN_5A8BB0
- `0x5a8c40` SWAT_FN_FN_5A8C40
- `0x5a9140` SWAT_FN_FN_5A9140
- `0x5a9590` SWAT_FN_FN_5A9590
- `0x5a99b0` SWAT_FN_FN_5A99B0
- `0x5a9a60` SWAT_FN_FN_5A9A60
- `0x5a9b30` SWAT_FN_FN_5A9B30
- `0x5a9d80` SWAT_FN_FN_5A9D80
- `0x5a9e40` SWAT_FN_FN_5A9E40
- `0x5a9f10` SWAT_FN_FN_5A9F10
- `0x5aed30` SWAT_FN_FN_5AED30
- `0x5aed50` SWAT_FN_FN_5AED50
- `0x5af340` SWAT_FN_FN_5AF340
- `0x5af390` SWAT_FN_FN_5AF390
- `0x5af3e0` SWAT_FN_RET1_5AF3E0 — returns 1
- `0x5af4d0` SWAT_FN_FN_5AF4D0
- `0x5af530` SWAT_FN_FN_5AF530
- `0x5b0870` SWAT_FN_FN_5B0870
- `0x5b08e0` SWAT_FN_FN_5B08E0
- `0x5b1270` SWAT_FN_FN_5B1270
- `0x5b1330` SWAT_FN_FN_5B1330
- `0x5b2090` SWAT_FN_FN_5B2090
- `0x5b2160` SWAT_FN_FN_5B2160
- `0x5b21d0` SWAT_FN_FN_5B21D0
- `0x5b27c0` SWAT_FN_FN_5B27C0
- `0x5b3060` SWAT_FN_FN_5B3060
- `0x5b30d0` SWAT_FN_FN_5B30D0
- `0x5b3470` SWAT_FN_FN_5B3470
- `0x5b3660` SWAT_FN_FN_5B3660
- `0x5b3700` SWAT_FN_FN_5B3700
- `0x5b3770` SWAT_FN_FN_5B3770
- `0x5b3860` SWAT_FN_FN_5B3860
- `0x5b38b0` SWAT_FN_FN_5B38B0
- `0x5b3a00` SWAT_FN_FN_5B3A00
- `0x5b3b90` SWAT_FN_FN_5B3B90
- `0x5b3e40` SWAT_FN_FN_5B3E40
- `0x5b3e70` SWAT_FN_FN_5B3E70
- `0x5b3f30` SWAT_FN_FN_5B3F30
- `0x5b3fc0` SWAT_FN_FN_5B3FC0
- `0x5b4120` SWAT_FN_FN_5B4120
- `0x5b4140` SWAT_FN_FN_5B4140
- `0x5b4190` SWAT_FN_FN_5B4190
- `0x5b4310` SWAT_FN_FN_5B4310
- `0x5b4550` SWAT_FN_FN_5B4550
- `0x5b4610` SWAT_FN_FN_5B4610
- `0x5b4720` SWAT_FN_FN_5B4720
- `0x5b4830` SWAT_FN_FN_5B4830
- `0x5b4ba0` SWAT_FN_FN_5B4BA0
- `0x5b4f60` SWAT_FN_FN_5B4F60
- `0x5b5350` SWAT_FN_FN_5B5350
- `0x5b65f0` SWAT_FN_FN_5B65F0
- `0x5b6ce0` SWAT_FN_DTOR_6667DC — dtor (vptr 0x6667dc)
- `0x5b6d00` SWAT_FN_FN_5B6D00
- `0x5b6d30` SWAT_FN_FN_5B6D30
- `0x5b7710` SWAT_FN_FN_5B7710
- `0x5b78c0` SWAT_FN_FN_5B78C0
- `0x5b78e0` SWAT_FN_FN_5B78E0
- `0x5b7e80` SWAT_FN_FN_5B7E80
- `0x5b7ec0` SWAT_FN_FN_5B7EC0
- `0x5b8c40` SWAT_FN_FN_5B8C40
- `0x5b91a0` SWAT_FN_FN_5B91A0
- `0x5b9ae0` SWAT_FN_FN_5B9AE0
- `0x5b9c20` SWAT_FN_FN_5B9C20
- `0x5bbf90` SWAT_FN_FN_5BBF90
- `0x5bbfb0` SWAT_FN_FN_5BBFB0
- `0x5bc3d0` SWAT_FN_FN_5BC3D0
- `0x5bc490` SWAT_FN_FN_5BC490
- `0x5bc550` SWAT_FN_FN_5BC550
- `0x5bc5f5` SWAT_FN_CATCH_5BC5F5 — EH catch handler
- `0x5bd0f0` SWAT_FN_FN_5BD0F0
- `0x5bd4c0` SWAT_FN_FN_5BD4C0
- `0x5bd690` SWAT_FN_FN_5BD690
- `0x5bd890` SWAT_FN_FN_5BD890
- `0x5bdd00` SWAT_FN_FN_5BDD00
- `0x5be1b0` SWAT_FN_FN_5BE1B0
- `0x5be390` SWAT_FN_FN_5BE390
- `0x5bf260` SWAT_FN_FN_5BF260
- `0x5bfc10` SWAT_FN_FN_5BFC10
- `0x5bfe62` SWAT_FN_CATCH_5BFE62 — EH catch handler
- `0x5c0471` SWAT_FN_CATCH_5C0471 — EH catch handler
- `0x5c05a0` SWAT_FN_FN_5C05A0
- `0x5c0960` SWAT_FN_FN_5C0960
- `0x5c2a00` SWAT_FN_FN_5C2A00
- `0x5c2ad0` SWAT_FN_FN_5C2AD0
- `0x5c2d80` SWAT_FN_FN_5C2D80
- `0x5c2ee0` SWAT_FN_FN_5C2EE0
- `0x5c3040` SWAT_FN_FN_5C3040
- `0x5c31a0` SWAT_FN_FN_5C31A0
- `0x5c35b0` SWAT_FN_FN_5C35B0
- `0x5c5040` SWAT_FN_FN_5C5040
- `0x5c5290` SWAT_FN_FN_5C5290
- `0x5c56c0` SWAT_FN_FN_5C56C0
- `0x5c61c0` SWAT_FN_FN_5C61C0
- `0x5c6c20` SWAT_FN_FN_5C6C20
- `0x5c7030` SWAT_FN_FN_5C7030
- `0x5c7210` SWAT_FN_FN_5C7210
- `0x5c7320` SWAT_FN_FN_5C7320
- `0x5c7470` SWAT_FN_FN_5C7470
- `0x5c7630` SWAT_FN_FN_5C7630
- `0x5c7890` SWAT_FN_FN_5C7890
- `0x5c7bc0` SWAT_FN_FN_5C7BC0
- `0x5c7c50` SWAT_FN_FN_5C7C50
- `0x5c8580` SWAT_FN_FN_5C8580
- `0x5c8640` SWAT_FN_FN_5C8640
- `0x5c86c0` SWAT_FN_FN_5C86C0
- `0x5c8790` SWAT_FN_FN_5C8790
- `0x5c8860` SWAT_FN_FN_5C8860
- `0x5c9450` SWAT_FN_FN_5C9450
- `0x5c94f0` SWAT_FN_FN_5C94F0
- `0x5c95d0` SWAT_FN_FN_5C95D0
- `0x5c96b0` SWAT_FN_FN_5C96B0
- `0x5c9760` SWAT_FN_FN_5C9760
- `0x5c9810` SWAT_FN_FN_5C9810
- `0x5c9940` SWAT_FN_FN_5C9940
- `0x5c9a40` SWAT_FN_FN_5C9A40
- `0x5c9b70` SWAT_FN_FN_5C9B70
- `0x5c9c20` SWAT_FN_FN_5C9C20
- `0x5c9d00` SWAT_FN_FN_5C9D00
- `0x5c9db0` SWAT_FN_FN_5C9DB0
- `0x5c9e60` SWAT_FN_FN_5C9E60
- `0x5c9f40` SWAT_FN_FN_5C9F40
- `0x5ca020` SWAT_FN_FN_5CA020
- `0x5ca0d0` SWAT_FN_FN_5CA0D0
- `0x5ca180` SWAT_FN_FN_5CA180
- `0x5ca260` SWAT_FN_FN_5CA260
- `0x5ca310` SWAT_FN_FN_5CA310
- `0x5ca3c0` SWAT_FN_FN_5CA3C0
- `0x5ca4e0` SWAT_FN_FN_5CA4E0
- `0x5ca5b0` SWAT_FN_FN_5CA5B0
- `0x5ca690` SWAT_FN_FN_5CA690
- `0x5ca770` SWAT_FN_FN_5CA770
- `0x5ca850` SWAT_FN_FN_5CA850
- `0x5ca930` SWAT_FN_FN_5CA930
- `0x5caa00` SWAT_FN_FN_5CAA00
- `0x5caad0` SWAT_FN_FN_5CAAD0
- `0x5cab90` SWAT_FN_FN_5CAB90
- `0x5cad95` SWAT_FN_CATCH_5CAD95 — EH catch handler
- `0x5cb110` SWAT_FN_FN_5CB110
- `0x5cb1c0` SWAT_FN_FN_5CB1C0
- `0x5cb420` SWAT_FN_FN_5CB420
- `0x5cb8d0` SWAT_FN_FN_5CB8D0
- `0x5cba80` SWAT_FN_FN_5CBA80
- `0x5cbe90` SWAT_FN_FN_5CBE90
- `0x5cc1f0` SWAT_FN_FN_5CC1F0
- `0x5cc980` SWAT_FN_FN_5CC980
- `0x5ccaa0` SWAT_FN_FN_5CCAA0
- `0x5ccb70` SWAT_FN_FN_5CCB70
- `0x5ccc60` SWAT_FN_FN_5CCC60
- `0x5cd020` SWAT_FN_FN_5CD020
- `0x5cd110` SWAT_FN_FN_5CD110
- `0x5cd260` SWAT_FN_FN_5CD260
- `0x5cd320` SWAT_FN_FN_5CD320
- `0x5cd360` SWAT_FN_FN_5CD360
- `0x5cd4a0` SWAT_FN_FN_5CD4A0
- `0x5cd500` SWAT_FN_FN_5CD500
- `0x5cd5e0` SWAT_FN_FN_5CD5E0
- `0x5cd61e` SWAT_FN_FN_5CD61E
- `0x5cde0a` SWAT_FN_CATCH_5CDE0A — EH catch handler
- `0x5cdf00` SWAT_FN_FN_5CDF00
- `0x5ce500` SWAT_FN_FN_5CE500
- `0x5ce640` SWAT_FN_FN_5CE640
- `0x5ce900` SWAT_FN_FN_5CE900
- `0x5ce9f0` SWAT_FN_FN_5CE9F0
- `0x5cee30` SWAT_FN_FN_5CEE30
- `0x5cf2a0` SWAT_FN_FN_5CF2A0
- `0x5cf3da` SWAT_FN_CATCH_5CF3DA — EH catch handler
- `0x5cf410` SWAT_FN_FN_5CF410
- `0x5cf680` SWAT_FN_FN_5CF680
- `0x5cf950` SWAT_FN_FN_5CF950
- `0x5cf9c0` SWAT_FN_FN_5CF9C0
- `0x5cfac0` SWAT_FN_FN_5CFAC0
- `0x5cfb60` SWAT_FN_FN_5CFB60
- `0x5cfc20` SWAT_FN_FN_5CFC20
- `0x5cfea0` SWAT_FN_FN_5CFEA0
- `0x5d0b30` SWAT_FN_FN_5D0B30
- `0x5d0c60` SWAT_FN_FN_5D0C60
- `0x5d0cc0` SWAT_FN_FN_5D0CC0
- `0x5d18d0` SWAT_FN_FN_5D18D0
- `0x5d18f0` SWAT_FN_FN_5D18F0
- `0x5d19c0` SWAT_FN_FN_5D19C0
- `0x5d1e60` SWAT_FN_FN_5D1E60
- `0x5d2040` SWAT_FN_FN_5D2040
- `0x5d4ba0` SWAT_FN_FN_5D4BA0
- `0x5d5c30` SWAT_FN_FN_5D5C30
- `0x5d6e50` SWAT_FN_FN_5D6E50
- `0x5d9fcb` SWAT_FN_CATCH_5D9FCB — EH catch handler
- `0x5da0a8` SWAT_FN_CATCH_5DA0A8 — EH catch handler
- `0x5da26d` SWAT_FN_CATCH_5DA26D — EH catch handler
- `0x5dc020` SWAT_FN_FN_5DC020
- `0x5dc9b0` SWAT_FN_FN_5DC9B0
- `0x5dc9e0` SWAT_FN_FN_5DC9E0
- `0x5de850` SWAT_FN_FN_5DE850
- `0x5e23f0` SWAT_FN_FN_5E23F0
- `0x5e2460` SWAT_FN_FN_5E2460
- `0x5e2cd0` SWAT_FN_FN_5E2CD0
- `0x5e2cf0` SWAT_FN_FN_5E2CF0
- `0x5e2d10` SWAT_FN_FN_5E2D10
- `0x5e2e50` SWAT_FN_FN_5E2E50
- `0x5e2ea0` SWAT_FN_FN_5E2EA0
- `0x5e2ef0` SWAT_FN_FN_5E2EF0
- `0x5e3330` SWAT_FN_FN_5E3330
- `0x5e5dd0` SWAT_FN_FN_5E5DD0
- `0x5e6310` SWAT_FN_FN_5E6310
- `0x5e8640` SWAT_FN_FN_5E8640
- `0x5e8760` SWAT_FN_FN_5E8760
- `0x5e87a0` SWAT_FN_FN_5E87A0
- `0x5e8900` SWAT_FN_FN_5E8900
- `0x5eb8c0` SWAT_FN_FN_5EB8C0
- `0x5ec030` SWAT_FN_FN_5EC030
- `0x5ec310` SWAT_FN_FN_5EC310
- `0x5ec670` SWAT_FN_FN_5EC670
- `0x5ecc00` SWAT_FN_FN_5ECC00
- `0x5ece10` SWAT_FN_FN_5ECE10
- `0x5ed8a0` SWAT_FN_FN_5ED8A0
- `0x5ee960` SWAT_FN_FN_5EE960
- `0x5f0000` SWAT_FN_FN_5F0000
- `0x5f06d0` SWAT_FN_DTOR_668158 — dtor (vptr 0x668158)
- `0x5f06f0` SWAT_FN_FN_5F06F0
- `0x5f0720` SWAT_FN_DTOR_668150 — dtor (vptr 0x668150)
- `0x5f0740` SWAT_FN_FN_5F0740
- `0x5f07e0` SWAT_FN_FN_5F07E0
- `0x5f0aa0` SWAT_FN_FN_5F0AA0
- `0x5f0b60` SWAT_FN_FN_5F0B60
- `0x5f0f10` SWAT_FN_FN_5F0F10
- `0x5f1050` SWAT_FN_FN_5F1050
- `0x5f11e0` SWAT_FN_FN_5F11E0
- `0x5f1680` SWAT_FN_FN_5F1680
- `0x5f1da0` SWAT_FN_FN_5F1DA0
- `0x5f2610` SWAT_FN_FN_5F2610
- `0x5f2d30` SWAT_FN_FN_5F2D30
- `0x5f2d80` SWAT_FN_FN_5F2D80
- `0x5f3070` SWAT_FN_FN_5F3070
- `0x5f3430` SWAT_FN_DTOR_668324 — dtor (vptr 0x668324)
- `0x5f3450` SWAT_FN_FN_5F3450
- `0x5f3480` SWAT_FN_DTOR_66831C — dtor (vptr 0x66831c)
- `0x5f34a0` SWAT_FN_FN_5F34A0
- `0x5f34d0` SWAT_FN_DTOR_668314 — dtor (vptr 0x668314)
- `0x5f34f0` SWAT_FN_FN_5F34F0
- `0x5f3520` SWAT_FN_FN_5F3520
- `0x5f35b0` SWAT_FN_FN_5F35B0
- `0x5f3670` SWAT_FN_FN_5F3670
- `0x5f36e0` SWAT_FN_FN_5F36E0
- `0x5f3720` SWAT_FN_FN_5F3720
- `0x5f3a30` SWAT_FN_FN_5F3A30
- `0x5f3ba0` SWAT_FN_FN_5F3BA0
- `0x5f3ce0` SWAT_FN_FN_5F3CE0
- `0x5f3d50` SWAT_FN_FN_5F3D50
- `0x5f3dd0` SWAT_FN_FN_5F3DD0
- `0x5f3f70` SWAT_FN_FN_5F3F70
- `0x5f3fb0` SWAT_FN_FN_5F3FB0
- `0x5f4210` SWAT_FN_FN_5F4210
- `0x5f42f0` SWAT_FN_FN_5F42F0
- `0x5f44f0` SWAT_FN_FN_5F44F0
- `0x5f4fd0` SWAT_FN_FN_5F4FD0
- `0x5f5040` SWAT_FN_FN_5F5040
- `0x5f5090` SWAT_FN_FN_5F5090
- `0x5f54e0` SWAT_FN_FN_5F54E0
- `0x5f5aa0` SWAT_FN_FN_5F5AA0
- `0x5f61e0` SWAT_FN_FN_5F61E0
- `0x5f6480` SWAT_FN_DTOR_668510 — dtor (vptr 0x668510)
- `0x5f64a0` SWAT_FN_FN_5F64A0
- `0x5f66b0` SWAT_FN_FN_5F66B0
- `0x5f6cd0` SWAT_FN_FN_5F6CD0
- `0x5f7260` SWAT_FN_FN_5F7260
- `0x5f7820` SWAT_FN_FN_5F7820
- `0x5f7b20` SWAT_FN_FN_5F7B20
- `0x5f8560` SWAT_FN_FN_5F8560
- `0x5f87c0` SWAT_FN_FN_5F87C0
- `0x5f8a70` SWAT_FN_FN_5F8A70
- `0x5f95e0` SWAT_FN_DTOR_668794 — dtor (vptr 0x668794)
- `0x5f9600` SWAT_FN_FN_5F9600
- `0x5f9630` SWAT_FN_DTOR_66878C — dtor (vptr 0x66878c)
- `0x5f9650` SWAT_FN_DTOR_668784 — dtor (vptr 0x668784)
- `0x5f9670` SWAT_FN_FN_5F9670
- `0x5f9710` SWAT_FN_FN_5F9710
- `0x5f97b0` SWAT_FN_FN_5F97B0
- `0x5f9b50` SWAT_FN_FN_5F9B50
- `0x5f9e20` SWAT_FN_DTOR_6687F8 — dtor (vptr 0x6687f8)
- `0x5f9e40` SWAT_FN_FN_5F9E40
- `0x5f9e70` SWAT_FN_DTOR_6687F0 — dtor (vptr 0x6687f0)
- `0x5f9e90` SWAT_FN_FN_5F9E90
- `0x5fa020` SWAT_FN_FN_5FA020
- `0x5fa340` SWAT_FN_FN_5FA340
- `0x5fa9c0` SWAT_FN_DTOR_66888C — dtor (vptr 0x66888c)
- `0x5fa9e0` SWAT_FN_FN_5FA9E0
- `0x5faa10` SWAT_FN_FN_5FAA10
- `0x5faaa0` SWAT_FN_FN_5FAAA0
- `0x5fb530` SWAT_FN_FN_5FB530
- `0x5fb590` SWAT_FN_FN_5FB590
- `0x5fd1c0` SWAT_FN_FN_5FD1C0
- `0x5fdb90` SWAT_FN_FN_5FDB90
- `0x5fe0a0` SWAT_FN_FN_5FE0A0
- `0x5fe130` SWAT_FN_FN_5FE130
- `0x5feaa0` SWAT_FN_FN_5FEAA0
- `0x5fedb0` SWAT_FN_FN_5FEDB0
- `0x5ff5b0` SWAT_FN_FN_5FF5B0
- `0x5ff720` SWAT_FN_FN_5FF720
- `0x5ffa50` SWAT_FN_FN_5FFA50
- `0x5ffa90` SWAT_FN_FN_5FFA90
- `0x600390` SWAT_FN_FN_600390
- `0x600c80` SWAT_FN_FN_600C80
- `0x600de0` SWAT_FN_FN_600DE0
- `0x600e10` SWAT_FN_FN_600E10
- `0x600e40` SWAT_FN_FN_600E40

662 functions Ghidra knows but rizin never promoted (same diff method as batch 112). 657 created in the project with `af @ addr` (5 overlap neighbours after creation: 0x513570, 0x571c70, 0x5c5040, 0x5c56c0, 0x5cd61e - registered by flag, function rename may not apply in-project). All 662 REA-decompiled in eight parallel chunks. Bulk are MSVC scalar-deleting dtors (130-unit byte-param pattern) and vptr dtors reachable only via vtables; a few Catch@ EH landing pads are named SWAT_FN_CATCH_*. Remaining: range3-sparse (162), then fragments/blobs.

## Batch 114 — pass 2 gap-code range 3 sparse (0x601000-0x639c60): Ghidra-only functions missed by rizin

- `0x6011a0` SWAT_FN_FN_6011A0
- `0x6011e0` SWAT_FN_FN_6011E0
- `0x601220` SWAT_FN_FN_601220
- `0x601370` SWAT_FN_FN_601370
- `0x6016b0` SWAT_FN_FN_6016B0
- `0x601870` SWAT_FN_FN_601870
- `0x601ac0` SWAT_FN_FN_601AC0
- `0x601b00` SWAT_FN_FN_601B00
- `0x601d30` SWAT_FN_FN_601D30
- `0x601f40` SWAT_FN_FN_601F40
- `0x601fb0` SWAT_FN_FN_601FB0
- `0x6023e0` SWAT_FN_FN_6023E0
- `0x6024d0` SWAT_FN_FN_6024D0
- `0x602f30` SWAT_FN_FN_602F30
- `0x603000` SWAT_FN_FN_603000
- `0x6031f0` SWAT_FN_FN_6031F0
- `0x603a80` SWAT_FN_FN_603A80
- `0x603aa0` SWAT_FN_FN_603AA0
- `0x603c00` SWAT_FN_FN_603C00
- `0x604290` SWAT_FN_FN_604290
- `0x604750` SWAT_FN_FN_604750
- `0x6047b0` SWAT_FN_FN_6047B0
- `0x604f80` SWAT_FN_FN_604F80
- `0x6052d0` SWAT_FN_FN_6052D0
- `0x6053a0` SWAT_FN_FN_6053A0
- `0x605c70` SWAT_FN_FN_605C70
- `0x605fb0` SWAT_FN_FN_605FB0
- `0x606460` SWAT_FN_FN_606460
- `0x6065b0` SWAT_FN_FN_6065B0
- `0x6065d2` SWAT_FN_FN_6065D2
- `0x606740` SWAT_FN_FN_606740
- `0x6067a0` SWAT_FN_DTOR_669208 — dtor (vptr 0x669208)
- `0x6067c0` SWAT_FN_FN_6067C0
- `0x6067f0` SWAT_FN_FN_6067F0
- `0x606b00` SWAT_FN_FN_606B00
- `0x608330` SWAT_FN_FN_608330
- `0x6088d0` SWAT_FN_FN_6088D0
- `0x609210` SWAT_FN_FN_609210
- `0x609e40` SWAT_FN_FN_609E40
- `0x60a5f0` SWAT_FN_FN_60A5F0
- `0x60a8f0` SWAT_FN_FN_60A8F0
- `0x60b030` SWAT_FN_FN_60B030
- `0x60b410` SWAT_FN_FN_60B410
- `0x60ba00` SWAT_FN_FN_60BA00
- `0x60bcc0` SWAT_FN_FN_60BCC0
- `0x60bd00` SWAT_FN_FN_60BD00
- `0x60c290` SWAT_FN_FN_60C290
- `0x60c8e0` SWAT_FN_FN_60C8E0
- `0x60cef0` SWAT_FN_FN_60CEF0
- `0x60d670` SWAT_FN_FN_60D670
- `0x60d880` SWAT_FN_FN_60D880
- `0x60db60` SWAT_FN_FN_60DB60
- `0x60e020` SWAT_FN_FN_60E020
- `0x60e240` SWAT_FN_FN_60E240
- `0x60e2d0` SWAT_FN_FN_60E2D0
- `0x60e310` SWAT_FN_FN_60E310
- `0x60e630` SWAT_FN_FN_60E630
- `0x60eb70` SWAT_FN_FN_60EB70
- `0x60ec80` SWAT_FN_FN_60EC80
- `0x60f6a0` SWAT_FN_FN_60F6A0
- `0x60f820` SWAT_FN_FN_60F820
- `0x610fe0` SWAT_FN_FN_610FE0
- `0x611f70` SWAT_FN_FN_611F70
- `0x612000` SWAT_FN_FN_612000
- `0x6127d0` SWAT_FN_FN_6127D0
- `0x612a70` SWAT_FN_FN_612A70
- `0x612ac0` SWAT_FN_FN_612AC0
- `0x612ef0` SWAT_FN_FN_612EF0
- `0x613420` SWAT_FN_FN_613420
- `0x6153a0` SWAT_FN_FN_6153A0
- `0x6153f0` SWAT_FN_FN_6153F0
- `0x6157a0` SWAT_FN_FN_6157A0
- `0x6161b0` SWAT_FN_FN_6161B0
- `0x616840` SWAT_FN_FN_616840
- `0x616900` SWAT_FN_FN_616900
- `0x616a70` SWAT_FN_FN_616A70
- `0x616ac0` SWAT_FN_FN_616AC0
- `0x616b30` SWAT_FN_FN_616B30
- `0x616d30` SWAT_FN_FN_616D30
- `0x616fb0` SWAT_FN_FN_616FB0
- `0x617010` SWAT_FN_FN_617010
- `0x617080` SWAT_FN_FN_617080
- `0x6172a0` SWAT_FN_FN_6172A0
- `0x617500` SWAT_FN_FN_617500
- `0x617570` SWAT_FN_FN_617570
- `0x617e70` SWAT_FN_FN_617E70
- `0x617f10` SWAT_FN_FN_617F10
- `0x618180` SWAT_FN_FN_618180
- `0x618260` SWAT_FN_FN_618260
- `0x6183d0` SWAT_FN_FN_6183D0
- `0x618420` SWAT_FN_FN_618420
- `0x618660` SWAT_FN_FN_618660
- `0x6186a0` SWAT_FN_FN_6186A0
- `0x6186e0` SWAT_FN_FN_6186E0
- `0x618700` SWAT_FN_FN_618700
- `0x618750` SWAT_FN_FN_618750
- `0x618b20` SWAT_FN_FN_618B20
- `0x618b80` SWAT_FN_FN_618B80
- `0x619160` SWAT_FN_FN_619160
- `0x6191e0` SWAT_FN_FN_6191E0
- `0x619270` SWAT_FN_FN_619270
- `0x619320` SWAT_FN_FN_619320
- `0x619360` SWAT_FN_FN_619360
- `0x6193d0` SWAT_FN_FN_6193D0
- `0x619400` SWAT_FN_FN_619400
- `0x619ad0` SWAT_FN_FN_619AD0
- `0x619c80` SWAT_FN_FN_619C80
- `0x61d900` SWAT_FN_FN_61D900
- `0x61dfd0` SWAT_FN_FN_61DFD0
- `0x61e090` SWAT_FN_FN_61E090
- `0x61e150` SWAT_FN_FN_61E150
- `0x61f200` SWAT_FN_FN_61F200
- `0x61f230` SWAT_FN_FN_61F230
- `0x61f2b0` SWAT_FN_FN_61F2B0
- `0x61f590` SWAT_FN_FN_61F590
- `0x620590` SWAT_FN_FN_620590
- `0x6207e0` SWAT_FN_FN_6207E0
- `0x620b40` SWAT_FN_FN_620B40
- `0x620e60` SWAT_FN_FN_620E60
- `0x620f50` SWAT_FN_FN_620F50
- `0x6210c0` SWAT_FN_FN_6210C0
- `0x6214f0` SWAT_FN_FN_6214F0
- `0x621670` SWAT_FN_FN_621670
- `0x6217e0` SWAT_FN_FN_6217E0
- `0x621830` SWAT_FN_FN_621830
- `0x621bf0` SWAT_FN_FN_621BF0
- `0x621de0` SWAT_FN_FN_621DE0
- `0x621e10` SWAT_FN_FN_621E10
- `0x621f70` SWAT_FN_FN_621F70
- `0x622010` SWAT_FN_FN_622010
- `0x622080` SWAT_FN_FN_622080
- `0x622210` SWAT_FN_FN_622210
- `0x6222c0` SWAT_FN_FN_6222C0
- `0x622310` SWAT_FN_FN_622310
- `0x622430` SWAT_FN_FN_622430
- `0x623fe0` SWAT_FN_FN_623FE0
- `0x624b10` SWAT_FN_FN_624B10
- `0x624b40` SWAT_FN_FN_624B40
- `0x624be0` SWAT_FN_FN_624BE0
- `0x624d90` SWAT_FN_FN_624D90
- `0x625a30` SWAT_FN_FN_625A30
- `0x6266d0` SWAT_FN_FN_6266D0
- `0x6270c0` SWAT_FN_FN_6270C0
- `0x627110` SWAT_FN_FN_627110
- `0x627a70` SWAT_FN_FN_627A70
- `0x627ac0` SWAT_FN_FN_627AC0
- `0x628080` SWAT_FN_FN_628080
- `0x628970` SWAT_FN_DTOR_66AECC — dtor (vptr 0x66aecc)
- `0x628990` SWAT_FN_FN_628990
- `0x6289c0` SWAT_FN_FN_6289C0
- `0x629c3b` SWAT_FN_FN_629C3B
- `0x629c95` SWAT_FN_FN_629C95
- `0x629d4b` SWAT_FN_FN_629D4B
- `0x629e33` SWAT_FN_FN_629E33
- `0x629eba` SWAT_FN_WRAP_62A776_B — 0x62a776 registration wrapper
- `0x629feb` SWAT_FN_FN_629FEB
- `0x62a0c6` SWAT_FN_FN_62A0C6
- `0x62a477` SWAT_FN_FN_62A477
- `0x62a48e` SWAT_FN_NULLSUB_62A48E — empty
- `0x62aafd` SWAT_FN_FN_62AAFD
- `0x636ca3` SWAT_FN_AMSG_EXIT_2 — __amsg_exit(2) wrapper
- `0x637570` SWAT_FN_FN_637570

162 functions Ghidra knows but rizin never promoted (same diff method). 160 created in the project with `af @ addr` (2 overlap neighbours after creation: 0x6065d2, 0x606740 - registered by flag). All 162 REA-decompiled in two parallel chunks. Bulk are again scalar-deleting dtors and vptr dtors reachable only via vtables, plus state-check helpers around +0x428/+0x4a4/+0x290 and the 0x62a776 registration wrappers. Remaining pass 2: 12 fragments + 23 merged blobs (notes/swat-gaps.md); >=0x639c60 Unwind@ fragments excluded.

## Batch 115 - pass 2 fragments resolved (12)

- REA `resolve_containing_procedure` + incoming references: all 12 fragments are `not_in_procedure` in Ghidra with zero incoming references. Rizin disassembly shows real code Ghidra never analyzed (only reachable via EH/unwind or vtable paths Ghidra skipped).
- `0x56adf0`: real game function - three `[+0x14]` vtable calls with EM_ALLOC/EM_FREE (load helper, ret 4).
- `0x583dd0`: real game function - reads a 0x18 record via `[+0x14]`, builds an entry from table lookups (`[edi+0x34]`, `[edi+0x4c]`), calls 0x571030 + VEC_PUSH_BACK, sets flag bit 4 (ret 8).
- `0x62c844`: CRT wrapper `push 1; call 0x62c84d; ret`.
- `0x62e7e8` / `0x62e994`: EH filter fragments - compare exception code `0xe06d7363` ('msc'); the latter also checks throw-info magic `0x19930520`.
- `0x632670`: CRT float helper core (`fld xword` pair, exponent mask `0xe000000`); `0x632c26`/`0x632c39` are its x87-register-storing wrappers.
- `0x63312e`: CRT fragment (status-word test `0x700`); `0x633334`: float-to-int helper (exponent test `0x7fff0000`).
- `0x63477e`: fabs/compare fragment vs `[0x6c01de]`; `0x6347c1`: `frndint` rounding fragment (_ftol style).
- Registry comments updated; FRAG names kept (pass 3 naming can refine). Pass 2 then has only the 23 merged blobs left, plus the 7 overlap entries whose in-project rename couldn't apply.

## Batch 3A-1 — pass 3A-1: rename top centrality hubs (confident subset)

- `0x534430` SWAT_FN_ARRAY_GET_CHECKED_534430 — was SWAT_FN_FN_534430 - bounds-checked array get (+0x30)
- `0x55fe30` SWAT_FN_PUSH_PTR_55FE30 — was SWAT_FN_FN_55FE30 - append ptr to +0x18 array (cap 500)
- `0x5b9c40` SWAT_FN_DTOR_66684C — was SWAT_FN_FN_5B9C40 - dtor (vptr 0x66684c)
- `0x5cc2f0` SWAT_FN_RELEASE_REF_5CC2F0 — was SWAT_FN_FN_5CC2F0 - interlocked release (tentative)
- `0x62ab18` SWAT_FN_CRT_SPRINTF — was SWAT_FN_FN_62AB18 - sprintf (651 callers)
- `0x6316f1` SWAT_FN_CRT_ENTER_CRITICAL_SECTION — was SWAT_FN_FN_6316F1 - EnterCriticalSection by index
- `0x631752` SWAT_FN_CRT_LEAVE_CRITICAL_SECTION — was SWAT_FN_FN_631752 - LeaveCriticalSection by index
- `0x6389e0` SWAT_FN_CRT_STRCMP2 — was SWAT_FN_FN_6389E0 - strcmp impl (1159 callers)

In-degree computed from rizin `aaa; axlj` on a disposable copy (112745 xrefs; projects don't persist xrefs and `aa` alone creates none). Queue: 3487 placeholders, score = 2*CALL + refs. Top hubs are mostly CRT (0x6389e0 strcmp with 1159 callers, 0x62ab18 sprintf-family with 651). Only confidently identified entries renamed here; the rest stay queued for 3B. rz-ghidra plugin present but fails on Ghidra 12.2 sleigh XML, so REA remains the decompiler - see notes/pass3-naming.md.

## Batch 3A-2 — pass 3A-2: rename next-40 centrality hubs (confident subset)

- `0x406d90` SWAT_FN_DTOR_406D90 — was SWAT_FN_FN_406D90 - releases both members
- `0x5b6760` SWAT_FN_RELEASE_REFCOUNT_5B6760 — was SWAT_FN_FN_5B6760 - InterlockedDecrement release + vcall delete
- `0x5b6c20` SWAT_FN_TIMER_REMAINING_5B6C20 — was SWAT_FN_FN_5B6C20 - ms remaining to deadline (+0x28/+0x2c)
- `0x5b9bf0` SWAT_FN_CTOR_66684C — was SWAT_FN_FN_5B9BF0 - ctor (vptr 0x66684c), pair of DTOR_66684C
- `0x5b9d60` SWAT_FN_APPEND_BYTE_5B9D60 — was SWAT_FN_FN_5B9D60 - append 1 byte via 0x5b9d20
- `0x5b9d90` SWAT_FN_APPEND_WORD_5B9D90 — was SWAT_FN_FN_5B9D90 - append 2 bytes via 0x5b9d20
- `0x5b9da0` SWAT_FN_APPEND_DWORD_5B9DA0 — was SWAT_FN_FN_5B9DA0 - append 4 bytes via 0x5b9d20
- `0x629d9c` SWAT_FN_CRT_THROW_INVALID_STRING_POSITION — was SWAT_FN_FN_629D9C - throws "invalid string position"
- `0x62bbb1` SWAT_FN_CRT_FCLOSE — was SWAT_FN_FN_62BBB1 - locked fclose wrapper (__fclose_lk)
- `0x62ecc3` SWAT_FN_CRT_TLS_BLOCK_62ECC3 — was SWAT_FN_FN_62ECC3 - CRT TLS get block (TlsGetValue)

Ranks 41-80 of the centrality queue decompiled with deeper reads (1500-char heads). Renamed only the confidently identified subset; the rest stay queued for 3B. Notable: 0x62ecc3 is the CRT TLS block getter (GetLastError + TlsGetValue), 0x629d9c throws 'invalid string position', 0x62bbb1 is the locked fclose wrapper, 0x5b6c20 returns ms remaining to a GetTickCount deadline.

## Batch 3A-3 — pass 3A-3: rename ranks 81-120 centrality hubs (confident subset)

- `0x4756b0` SWAT_FN_VEC3_NEAR_4756B0 — was SWAT_FN_FN_4756B0 - vec3 vs vec3: all |diff| < eps
- `0x55ff40` SWAT_FN_OPEN_FILE_55FF40 — was SWAT_FN_FN_55FF40 - fclose old handle, fopen by mode 1/2/3, store handle (tentative)
- `0x56af20` SWAT_FN_FIND_BY_STRCMP_56AF20 — was SWAT_FN_FN_56AF20 - linear search of ptr array via CRT_STRCMP2
- `0x5aea00` SWAT_FN_WSTR_COMPARE_5AEA00 — was SWAT_FN_FN_5AEA00 - wide-string compare (-1/0/1, length tie-break)
- `0x5b7f80` SWAT_FN_CTOR_66680C — was SWAT_FN_FN_5B7F80 - ctor (vptr 0x66680c)
- `0x5dae20` SWAT_FN_MD5_F_5DAE20 — was SWAT_FN_FN_5DAE20 - MD5 round-1 F((x^z)&y^z) + rol + B
- `0x5dae60` SWAT_FN_MD5_G_5DAE60 — was SWAT_FN_FN_5DAE60 - MD5 round-2 G((x^y)&z^y) + rol + B
- `0x5daea0` SWAT_FN_MD5_H_5DAEA0 — was SWAT_FN_FN_5DAEA0 - MD5 round-3 H(x^y^z) + rol + B
- `0x5daee0` SWAT_FN_MD5_I_5DAEE0 — was SWAT_FN_FN_5DAEE0 - MD5 round-4 I(y^(x|~z)) + rol + B
- `0x5ed8c0` SWAT_FN_CTOR_6680A0 — was SWAT_FN_FN_5ED8C0 - ctor (vptr 0x6680a0)
- `0x62bcae` SWAT_FN_CRT_FGETS_62BCAE — was SWAT_FN_FN_62BCAE - fgets impl (stops at newline/EOF, null-terminates)
- `0x62c531` SWAT_FN_CRT_WCSLEN — was SWAT_FN_FN_62C531 - wcslen (count wide chars to null)
- `0x6320b0` SWAT_FN_CRT_STRCPY — was SWAT_FN_FN_6320B0 - strcpy (dword-at-a-time, 0x7efefeff zero-byte trick)
- `0x63221c` SWAT_FN_CRT_TLS_PLUS_C_63221C — was SWAT_FN_FN_63221C - returns CRT_TLS_BLOCK_62ECC3() + 0xc

Ranks 81-120 decompiled (REA heads, 1500-char pages; fuller second pages for 0x62bcae/0x55ff40/0x5aea00). Renamed only the confidently identified subset (14); the other 26 stay queued. Deferred: 5b9xxx serializer/stream family (0x5b9f20, 0x5b97a0, 0x5b9df0, 0x5cea90, 0x5cead0) and 55xxxx get-or-create map family (0x55db90, 0x55e060, 0x55a520) and 4e7xxx spatial-grid family (0x4e7050, 0x4e72c0, 0x503d20) go to 3B subsystem clusters; event-state setter 0x5e2d50, string-insert core 0x5aa060, ctor 0x5ed8c0-adjacent members and other ambiguous mid-size hubs go to 3C deep reads. MD5 round functions identified by their exact Boolean/rotate formulas. Phase definitions updated in notes/pass3-naming.md: 3B = subsystem clusters (rizin + REA + rz-ghidra), 3C = deep full-body + procedure_callers reads for ambiguous hubs (REA + Ghidra).

## Batch 3A-4 — pass 3A-4: rename ranks 121-160 centrality hubs (confident subset)

- `0x401fb0` SWAT_FN_RELEASE_MEMBER_401FB0 — was SWAT_FN_FN_401FB0 - if flag byte and member ptr set, vcall member[0](1) (tentative)
- `0x44ee60` SWAT_FN_VECTOR_GROW_44EE60 — was SWAT_FN_FN_44EE60 - alloc new buffer, copy old, free old, capacity = size
- `0x54bd10` SWAT_FN_DTOR_6649C8 — was SWAT_FN_FN_54BD10 - multi-vptr dtor (first vptr 0x6649c8, final 0x65d6cc)
- `0x5af8e0` SWAT_FN_HAS_ID_5AF8E0 — was SWAT_FN_FN_5AF8E0 - return *(this+0x20) != -1 (tentative)
- `0x5b2020` SWAT_FN_COMPARE_6B_5B2020 — was SWAT_FN_FN_5B2020 - lexicographic compare of 6 bytes at +0x16 (-1/0/1)
- `0x5b5800` SWAT_FN_ADDREF_COPY_5B5800 — was SWAT_FN_FN_5B5800 - copy shared ptr, InterlockedIncrement refcount at +4
- `0x5b64c0` SWAT_FN_ADDREF_ASSIGN_5B64C0 — was SWAT_FN_FN_5B64C0 - assign shared ptr with InterlockedIncrement
- `0x5c0850` SWAT_FN_LIST_ERASE_5C0850 — was SWAT_FN_FN_5C0850 - unlink list node, release, free, count--, return next
- `0x5e70e0` SWAT_FN_SET_STANCE_BY_NAME_5E70E0 — was SWAT_FN_FN_5E70E0 - posture/stance string lookup ("standing" table) sets byte +0xdf0, 0 on miss (tentative)
- `0x622ab0` SWAT_FN_FIND_INDEX_BY_NAME_622AB0 — was SWAT_FN_FN_622AB0 - find by vcall-name strcmp, return index or -1
- `0x622b00` SWAT_FN_FIND_BY_NAME_622B00 — was SWAT_FN_FN_622B00 - find by vcall-name strcmp, return object ptr
- `0x62c3d9` SWAT_FN_CRT_ITOA_62C3D9 — was SWAT_FN_FN_62C3D9 - _itoa wrapper (sign flag when radix==10 and value<0)
- `0x62d225` SWAT_FN_CRT_TIME_62D225 — was SWAT_FN_FN_62D225 - CRT time helper: caches local/system time + DST flag, converts to time_t

Ranks 121-160 decompiled (REA heads, 1500-char pages; fuller second pages for 0x54bd10/0x62d225/0x5e70e0/0x44ee60). Renamed only the confidently identified subset (13); the other 27 stay queued. Deferred: 0x5aa270 joins the 0x5aa060 string family and 0x622b80 the 0x622xxx find-family (3B clusters); huge init bodies 0x5ece40/0x5dca00 (which calls 0x5ece40 first) and other ambiguous mid-size hubs go to 3C deep reads. 0x54bd10 confirmed as a multi-vptr destructor from its EH frame, member releases and final vptr 0x65d6cc.

## Batch 3A-5 — pass 3A-5: rename ranks 161-200 centrality hubs (confident subset)

- `0x5053e0` SWAT_FN_ROLL_PERCENT_5053E0 — was SWAT_FN_FN_5053E0 - roll _rand()%100 vs percent short |count| times, sign = any/all (tentative)
- `0x536ab0` SWAT_FN_MOVE_ITEM_536AB0 — was SWAT_FN_FN_536AB0 - swap array item at +0x34 with neighbour by mode 0/1/2 (tentative)
- `0x560780` SWAT_FN_LOOKUP_BY_ID_560780 — was SWAT_FN_FN_560780 - lookup via 0x57f5d0, 0xffff sentinel -> 0, else array[+0x110][id] (tentative)
- `0x56b670` SWAT_FN_MAP_FIND_56B670 — was SWAT_FN_FN_56B670 - BST/hash find by string key (strcmp walk, 0xffff sentinel links)
- `0x5ab6f0` SWAT_FN_STRING_ERASE_5AB6F0 — was SWAT_FN_FN_5AB6F0 - string erase(pos,count): bounds throw, detach-on-shared
- `0x5abcb0` SWAT_FN_LIST_POP_FRONT_5ABCB0 — was SWAT_FN_FN_5ABCB0 - pop list head: *this = head->next, return old head
- `0x62b2c8` SWAT_FN_CRT_FTELL_62B2C8 — was SWAT_FN_FN_62B2C8 - locked _ftell wrapper (inner _lseek SEEK_CUR)
- `0x62b44b` SWAT_FN_CRT_FSEEK_62B44B — was SWAT_FN_FN_62B44B - locked _fseek wrapper (whence check, errno EINVAL)
- `0x62befa` SWAT_FN_CRT_STRLWR_62BEFA — was SWAT_FN_FN_62BEFA - _strlwr (in-place A-Z to a-z, locale-lock path)
- `0x62d919` SWAT_FN_CRT_EXCEPTION_DTOR — was SWAT_FN_FN_62D919 - std::exception dtor (Library Function match, VS2003/2005)
- `0x6321a0` SWAT_FN_CRT_ERRNO_LOOKUP_6321A0 — was SWAT_FN_FN_6321A0 - store errno to TLS, map via 0x6bfd90 table (tentative)
- `0x634055` SWAT_FN_CRT_LCMAPSTRING_634055 — was SWAT_FN_FN_634055 - LCMapStringA/W wrapper (LCID/DWORD/LPCSTR signature)

Ranks 161-200 decompiled (REA heads, 1500-char pages; inner-callee heads for 0x62b2ea/0x62b477 and tail page for 0x5053e0). Renamed only the confidently identified subset (12); the other 28 stay queued. Deferred: 0x5a9950/0x5b7600 shared-ptr node family (vptr 0x6665fc), 0x5d4bf0/0x5d5690 compare family and the 0x536ab0-adjacent UI list family go to 3B; spatial-grid bodies (0x4e0bf0, 0x4efdc0, 0x4f2090) and other ambiguous hubs go to 3C. 0x62d919 is a Ghidra Library Function match (VS2003/2005 exception::~exception). The locked CRT wrappers were identified from their inner callees: 0x62b477 validates whence 0/1/2 and sets errno 0x16 (EINVAL) via 0x632213, i.e. _fseek; 0x62b2ea is its _ftell-style inner (_lseek(fd,0,SEEK_CUR)).

## Batch 3A-6 — pass 3A-6: rename ranks 201-240 centrality hubs (confident subset)

- `0x51fd50` SWAT_FN_CLAMPED_ADD_51FD50 — was SWAT_FN_FN_51FD50 - field += arg clamped to [0, vcall-max - base] (tentative)
- `0x557540` SWAT_FN_VECTOR_ASSIGN_557540 — was SWAT_FN_FN_557540 - free old buffer, alloc count*32, copy elements, store count/tag
- `0x571a70` SWAT_FN_RESET_AABB_571A70 — was SWAT_FN_FN_571A70 - reset bounds to +/-1e8 sentinel triplets (tentative)
- `0x59db40` SWAT_FN_DTOR_666470 — was SWAT_FN_FN_59DB40 - dtor (vptr 0x666470), releases member refcount
- `0x5d48c0` SWAT_FN_FIND_LAST_BIT_5D48C0 — was SWAT_FN_FN_5D48C0 - (idx-1)*32 + bit-length of word[idx] (tentative)
- `0x5d4f20` SWAT_FN_BITSET_CLEAR_5D4F20 — was SWAT_FN_FN_5D4F20 - zero word ptr, count short and flag byte (tentative)
- `0x5e0db0` SWAT_FN_SET_BIT_5E0DB0 — was SWAT_FN_FN_5E0DB0 - clamp n to 24, store 1<<n at +0xc and pack into +10 low bits (tentative)
- `0x62b078` SWAT_FN_CRT_FREAD_62B078 — was SWAT_FN_FN_62B078 - locked _fread wrapper (inner reads size*count from FILE)
- `0x62c02e` SWAT_FN_CRT_TOUPPER_62C02E — was SWAT_FN_FN_62C02E - _toupper (a-z -> A-Z, locale-lock fallback)
- `0x633be8` SWAT_FN_CRT_LSEEK_633BE8 — was SWAT_FN_FN_633BE8 - _lseek (fd->HANDLE, SetFilePointer, errno EBADF=9)

Ranks 201-240 decompiled (REA heads, 1500-char pages; inner-callee head for 0x62b0a7 and tail page for 0x557540). Renamed only the confidently identified subset (10); the other 30 stay queued. Deferred: string family (0x5a9f90, 0x5b9900, 0x5a8ea0, 0x5dbf60), 5d4xxx bitset family beyond the two named helpers (0x5d55d0, 0x5d5820), twin ctors 0x5b2f70/0x5b3680 (both vptr 0x666588, different overloads - 3B cluster) and 5b9d00 serializer companion go to 3B; spatial-grid bodies and other ambiguous hubs go to 3C. Queue estimate (computed this batch): score>=10 ends at rank 584 (~9 more 40-batches after this one), score>=5 ends at rank 1217 (~25 more), score>=3 bulk ends ~rank 2366; 925 score-0 entries have no xrefs at all and are not 3A material.

## Batch 3A-7 — pass 3A-7: rename ranks 241-280 hubs - score>=20 tier cleared (confident subset)

- `0x5564d0` SWAT_FN_DTOR_665734 — was SWAT_FN_FN_5564D0 - component dtor (vptrs 0x665734/0x66572c) (tentative)
- `0x5594e0` SWAT_FN_INIT_INI_PATH_5594E0 — was SWAT_FN_FN_5594E0 - builds .ini path (module filename ext swap / cwd) (tentative)
- `0x5732d0` SWAT_FN_CTOR_665A80 — was SWAT_FN_FN_5732D0 - ctor (vptr 0x665a80), pair of DTOR_665A80
- `0x5733a0` SWAT_FN_DTOR_665A80 — was SWAT_FN_FN_5733A0 - dtor (vptr 0x665a80), pair of CTOR_665A80
- `0x57f5d0` SWAT_FN_BSP_LOOKUP_57F5D0 — was SWAT_FN_FN_57F5D0 - BSP tree point lookup (plane dot vs -0.01, stride-0x10 nodes) (tentative)
- `0x5ab690` SWAT_FN_MEMMOVE_5AB690 — was SWAT_FN_FN_5AB690 - overlap-safe byte copy (memmove)
- `0x5af1a0` SWAT_FN_GET_SINGLETON_5AF1A0 — was SWAT_FN_FN_5AF1A0 - Meyers singleton getter (static-init guard, atexit 0x62a776) (tentative)
- `0x5b0c70` SWAT_FN_GET_ADDREF_5B0C70 — was SWAT_FN_FN_5B0C70 - copy *(this+0x70) with InterlockedIncrement
- `0x5b59e0` SWAT_FN_MAKE_NODE_5B59E0 — was SWAT_FN_FN_5B59E0 - alloc 12-byte list node (value, next=self if null) (tentative)
- `0x5b9240` SWAT_FN_DTOR_666820 — was SWAT_FN_FN_5B9240 - dtor (vptr 0x666820), RegCloseKey + releases
- `0x6003b0` SWAT_FN_CTOR_668AD0 — was SWAT_FN_FN_6003B0 - ctor (vptr 0x668ad0), sibling of CTOR_6680A0
- `0x618940` SWAT_FN_CTOR_65DCDC — was SWAT_FN_FN_618940 - ctor (vptr 0x65dcdc) (tentative)
- `0x62b18f` SWAT_FN_CRT_FWRITE_62B18F — was SWAT_FN_FN_62B18F - locked _fwrite wrapper (inner writes size*count to FILE)
- `0x62b94e` SWAT_FN_CRT_ISCTYPE_BIT4_62B94E — was SWAT_FN_FN_62B94E - __isctype(c, 4) table/bit test (digit-class bit)
- `0x62d865` SWAT_FN_CRT_EXCEPTION_CTOR — was SWAT_FN_FN_62D865 - std::exception ctor (vptr 0x66b14c), pair of CRT_EXCEPTION_DTOR
- `0x62e0c0` SWAT_FN_CRT_MEMMOVE_62E0C0 — was SWAT_FN_FN_62E0C0 - CRT memmove (dword backward path for overlap)
- `0x6374a6` SWAT_FN_CRT_FD_TO_HANDLE_6374A6 — was SWAT_FN_FN_6374A6 - fd to HANDLE lookup (fd table stride 0x24, errno EBADF)

Ranks 241-280 decompiled (REA heads, 1500-char pages; inner-callee heads for 0x62b1be/0x62f831). Renamed 17 confidently identified; 23 deferred (rank 280 at 0x4e9cd0 is the first sub-20 entry and was included in the sweep). This clears the score>=20 tier (ends rank 279); remaining 3A by score: >=15 ends rank 431 (~4 batches), >=10 ends rank 584 (~8 batches), >=5 ends rank 1217 (~24 batches). Deferred notable: 0x534ae0 ctor pairs with the 3A-4 DTOR_6649C8 class (same final vptr 0x65d6cc) - deferred to the 3B cluster pass; 0x55f8f0 is another 0x55xxxx get-or-create map sibling; 0x62bd5e/0x62f831 locked-wrapper pair too ambiguous from heads (3C). Ctor/dtor pairs identified this batch: 0x5732d0/0x5733a0 share vptr 0x665a80; 0x62d865 exception ctor pairs with 3A-5 CRT_EXCEPTION_DTOR (vptr 0x66b14c).

## Batch 3B-1 — pass 3B-1: 0x5b9xxx serializer/stream cluster (25 named) - cost-per-name comparison vs 3A

- `0x5b97a0` SWAT_FN_WSTR_FROM_STR_5B97A0 — was SWAT_FN_FN_5B97A0 - wide-string ctor converting narrow src via MB_TO_WIDE_5B98D0
- `0x5b9900` SWAT_FN_STR_FROM_WSTR_5B9900 — was SWAT_FN_FN_5B9900 - narrow-string ctor converting wide src via WIDE_TO_MB_5B9A50
- `0x5b9a90` SWAT_FN_TIMER_CTOR_5B9A90 — was SWAT_FN_FN_5B9A90 - timer/event ctor (CreateEventA, vptr 0x6667dc)
- `0x5b9b00` SWAT_FN_TIMER_DTOR_5B9B00 — was SWAT_FN_FN_5B9B00 - timer/event dtor (CloseHandle)
- `0x5b9b80` SWAT_FN_STREAM_FLUSH_5B9B80 — was SWAT_FN_FN_5B9B80 - if flag byte+5 set, vcall slot+8 (tentative)
- `0x5b9b90` SWAT_FN_STREAM_FINISH_5B9B90 — was SWAT_FN_FN_5B9B90 - flush via 5B9B80, on 0 vcall slot+4 (tentative)
- `0x5b9bb0` SWAT_FN_STREAM_RESET_5B9BB0 — was SWAT_FN_FN_5B9BB0 - free buffer, zero cap/cursor, cursor=type byte+4
- `0x5b9be0` SWAT_FN_STREAM_DETACH_RESET_5B9BE0 — was SWAT_FN_FN_5B9BE0 - null buffer then STREAM_RESET (ownership transferred out)
- `0x5b9c20` SWAT_FN_SCALAR_DTOR_5B9C20 — was SWAT_FN_FN_5B9C20 - scalar deleting dtor (DTOR_66684C + free if flag&1)
- `0x5b9c60` SWAT_FN_STREAM_RESERVE_5B9C60 — was SWAT_FN_FN_5B9C60 - ensure capacity >= cursor+n, doubling from 0x20
- `0x5b9c90` SWAT_FN_STREAM_GROW_5B9C90 — was SWAT_FN_FN_5B9C90 - grow buffer to n bytes, copy cursor bytes
- `0x5b9ce0` SWAT_FN_STREAM_RESIZE_5B9CE0 — was SWAT_FN_FN_5B9CE0 - grow(n) then cursor = n
- `0x5b9d00` SWAT_FN_STREAM_ADVANCE_5B9D00 — was SWAT_FN_FN_5B9D00 - reserve(n), cursor += n (skip gap)
- `0x5b9d20` SWAT_FN_STREAM_APPEND_5B9D20 — was SWAT_FN_FN_5B9D20 - append core: reserve, copy at buf+cursor, cursor += n
- `0x5b9d70` SWAT_FN_APPEND_BOOL_5B9D70 — was SWAT_FN_FN_5B9D70 - append normalized bool byte via STREAM_APPEND
- `0x5b9db0` SWAT_FN_STREAM_WRITE_TYPED_5B9DB0 — was SWAT_FN_FN_5B9DB0 - typed length-prefix dispatch (1=byte 2=word 4=dword appends)
- `0x5b9df0` SWAT_FN_STREAM_WRITE_BYTES_5B9DF0 — was SWAT_FN_FN_5B9DF0 - typed length prefix then raw bytes from src(+4/+8)
- `0x5b9e30` SWAT_FN_STREAM_WRITE_WIDE_5B9E30 — was SWAT_FN_FN_5B9E30 - typed length prefix then wide bytes (len*2)
- `0x5b9e70` SWAT_FN_STREAM_WRITE_STR_5B9E70 — was SWAT_FN_FN_5B9E70 - typed length prefix then bytes from string obj (+8/+0xc) (tentative)
- `0x5b9eb0` SWAT_FN_STREAM_PUT_AT_5B9EB0 — was SWAT_FN_FN_5B9EB0 - copy n bytes to buf+offset (absolute, no cursor)
- `0x5b9ee0` SWAT_FN_STREAM_PUT_BYTE_AT_5B9EE0 — was SWAT_FN_FN_5B9EE0 - put 1 byte at offset via STREAM_PUT_AT
- `0x5b9f00` SWAT_FN_STREAM_PUT_WORD_AT_5B9F00 — was SWAT_FN_FN_5B9F00 - put 2 bytes at offset via STREAM_PUT_AT
- `0x5b9f20` SWAT_FN_STREAM_DETACH_5B9F20 — was SWAT_FN_FN_5B9F20 - backpatch cursor at buf[0] (typed), wrap (buf,len) via CTOR_66680C into *param1
- `0x5cea90` SWAT_FN_PACKET_BEGIN_5CEA90 — was SWAT_FN_FN_5CEA90 - reset stream, append header bytes 3, 7+flag, arg (tentative)
- `0x5cead0` SWAT_FN_CTOR_666550 — was SWAT_FN_FN_5CEAD0 - stream-derived ctor (vptr 0x666550), finalizes via STREAM_DETACH (tentative)

Family layout recovered once, then every sibling readable from its head: stream object (vptr 0x66684c, ctor 0x5b9bf0 / dtor 0x5b9c40 already named) has type byte +0x4 (1/2/4 element codes), backpatch flag byte +0x5, capacity +0x8, cursor +0xc, buffer +0x10. Reserve doubles from 0x20 (5b9c60->5b9c90 grow); appends copy at buf+cursor (5b9d20 core; byte/word/dword wrappers named in 3A-2); typed writers emit a LENGTH prefix via 5b9db0 dispatch then raw bytes (5b9df0 bytes, 5b9e30 wide x2, 5b9e70 string obj); absolute-offset putters (5b9eb0/ee0/f00); detach backpatches the cursor at buf[0] and wraps (buf,len) into a shared holder via 3A-3 CTOR_66680C (5b9f20, with 5b9be0 detach-reset used by packet ctor 5cead0). Adjacent in the same sweep: timer/event ctor+dtor pair (CreateEventA/CloseHandle, vptr 0x6667dc) and the conversion-string pair (5b97a0 uses MB_TO_WIDE 0x5b98d0, 5b9900 uses WIDE_TO_MB 0x5b9a50, both already named). COST COMPARISON: 25 distinct functions decompiled (29 REA reads incl. 4 tail pages) -> 25 names (6 tentative) = 1.00 names/function, 0.86 names/REA-read. 3A measured ranks 1-280: 280 decompiles -> 84 names = 0.30 names/function. Cluster method yielded ~3.3x per decompile here, but this family was pre-selected dense (append anchors already named) and many members are one-line wrappers; opaque families (spatial grid) will yield less. Recommendation recorded in notes/pass3-naming.md: pivot to 3B as primary, ordered by deferred-hub score; do not run global 3A to >=15 or >=10.

## Batch 3B-2 — CRT string parsers and exit registration

- `0x62a37c` SWAT_FN_CRT_ATOF_62A37C — skips CRT whitespace then converts through the CRT strtod helper
- `0x62a3d3` SWAT_FN_CRT_STRTOK_62A3D3 — delimiter bitmap tokenizer with per-thread saved cursor; strtok behavior
- `0x62a627` SWAT_FN_CRT_ATOI_62A627 — skips CRT whitespace and parses optional sign plus decimal digits
- `0x62a6f8` SWAT_FN_CRT_ONEXIT_62A6F8 — appends callback to dynamic exit table under CRT lock; returns callback or null
- `0x62a776` SWAT_FN_CRT_ATEXIT_62A776 — adapts exit registration result to atexit 0/-1 convention

This cluster was anchored on the deferred 0x629f61 hub and the static-initializer registration path. REA/Ghidra 12.2 decompiles confirmed 0x62a37c skips whitespace then calls the CRT strtod-family helper and returns its double result (atof); 0x62a3d3 builds a delimiter bitmap and uses thread-local saved state at TLS+0x18 (strtok); 0x62a627 parses whitespace, sign and decimal digits (atoi); 0x62a6f8 grows/appends to the process exit-callback table under the CRT lock and returns the registered callback; 0x62a776 maps that result to 0 on success and -1 on failure (atexit). Rizin 0.8.1 disassembly corroborated the wrapper at 0x62a776 and its call to 0x62a6f8. Twelve cluster members plus supporting callee 0x62e3f5 were decompiled: 13 distinct reads, 5 names, 0.38 names/read (0.42 per cluster member). This is below the 0.4 threshold; apply the fallback by deferring the opaque exception-frame members 0x629f61, 0x629f97, 0x62a010, 0x62a0c6, 0x62a13b and adjacent wrapper 0x62a7b7 to 3C rather than forcing names. The rz-ghidra plugin was not used; this batch used the documented Cutter/Rizin project copy, Rizin disassembly and REA/Ghidra pseudocode.

## Batch 3C-1 — CRT EH handler and integer/string scan wrappers

- `0x629f61` SWAT_FN_CRT_CXX_FRAME_HANDLER_629F61 — MSVC C++ EH frame-handler adapter; core 0x62e3f5 validates EH magic 0x19930520; 2,208 incoming unconditional refs are thunk/landing-pad code, not data refs
- `0x62a6b2` SWAT_FN_CRT_ATOL_62A6B2 — one-argument wrapper to CRT atoi parser at 0x62a627; callers consume its signed 32-bit EAX result; inferred atol alias (tentative)
- `0x62a7b7` SWAT_FN_CRT_SSCANF_62A7B7 — string-input scanf wrapper over 0x62f831; callers consume the assignment count returned in EAX; mode marker 0x49

3C deep-read follow-up to 3B-2. REA MCP could not run because its Cutter session reported an unresolved command receipt; used local Ghidra 12.2 headless pseudocode/reference queries on swat_original.exe and read-only Rizin 0.8.1 against a disposable copy of swat-named126.rzdb. Fully read 0x629f61: it forwards four EH arguments plus saved EAX and zeroed slots to 0x62e3f5, which validates EH magic 0x19930520 and dispatches MSVC C++ exception handling. Ghidra found 2,208 incoming references, all UNCONDITIONAL_CALL edges from locations with no containing function; none were data refs. These thunk/landing-pad edges occur in the excluded >=0x639c60 Unwind region, so the old high centrality score was not data usage. 0x62a6b2 calls 0x62a627 and returns its EAX unchanged (pop ecx; ret); 399 call sites across 105 callers consume the result as an integer, consistent with atol, though the identical parser makes that alias inferred. 0x62a7b7 packages a string source and mode 'I' for the vsscanf-like core 0x62f831; 115 call sites across 74 callers include format-driven parses and consume the assignment count, while the wrapper preserves the core's EAX return. Three names from thirteen distinct target/helper/caller decompiles: 0.23 names/read; the atol alias remains tentative.

## Batch 3C-2 — actor, Char, and event-state initialization cluster

- `0x5dca00` SWAT_FN_CTOR_CHAR_5DCA00 — Char initializer/constructor; calls actor ctor, vptr 0x667f08; registers 91 Char fields
- `0x5e2d50` SWAT_FN_ACTOR_SET_EVENT_STATE_5E2D50 — resolves and dispatches event, updates state byte +0xdc4, schedules timer +0xf08
- `0x5ece40` SWAT_FN_CTOR_ACTOR_5ECE40 — actor initializer/constructor; vptr 0x6680a0; registers 36 actor fields over GameEntity

Deep-read all three target pseudocode bodies in Ghidra 12.2 and checked references/disassembly with Rizin 0.8.1. Char 0x5dca00 calls actor 0x5ece40 with the same this pointer; the reverse call is absent. actor and Char each register reflected member tables and class-info caches; the full offset/kind/flag maps, globals, and event-state field relationship are recorded in notes/actor-char-init.md. Char init chooses the difficulty-keyed SuspectFireDelay and stores it at global 0x740318; event-state helper 0x5e2d50 uses it to compute the timer at this+0xf08. Names: 3 / 3 deep reads.

## Batch 3C-3 — spatial hubs and coordinate-node list

- `0x4e0bf0` SWAT_FN_PROCESS_OFFICER_TARGET_POSITIONS_4E0BF0 — filters and scores officer target coordinates; updates target state
- `0x4efdc0` SWAT_FN_TRACE_SPATIAL_SEGMENT_4EFDC0 — world-space segment trace via engine query helpers; nontrivial return convention
- `0x4f2090` SWAT_FN_SCORE_SPATIAL_ROUTE_CANDIDATES_4F2090 — scores route candidates from validated coordinate triples
- `0x503d20` SWAT_FN_APPEND_SPATIAL_NODE_503D20 — appends 0x20-byte XYZ node to doubly-linked list

Static Ghidra 12.2 pseudocode and reference sweep centered on the 9999999 invalid-coordinate sentinel and the 0x503d20 node layout. 0x4e0bf0 scans 0x688/0x5e8 officer records and uses 0x4e1200/0x4eabe0; 0x4efdc0 converts/interpolates endpoint triples then calls engine spatial queries, with a non-plain-bool result; 0x4f2090 scores/reorders route candidates and calls 0x4f2580; 0x503d20 allocates 0x20-byte doubly-linked XYZ nodes. Full call relationships, globals, limitations, and field offsets are in notes/spatial-hubs.md.

## Batch 3C-4 — locked scan wrappers and UI widget base

- `0x534ae0` SWAT_FN_CTOR_UI_WIDGET_BASE_534AE0 — common UI widget base ctor; x/y and 1x1 initial rect; resource slot setup
- `0x62bd5e` SWAT_FN_CRT_FSCANF_LK_62BD5E — locked variadic file-scan wrapper; preserves scan assignment count
- `0x62f831` SWAT_FN_CRT_SCAN_FORMAT_CORE_62F831 — format conversion engine shared by file and string scan wrappers

Caller-led Ghidra 12.2 pseudocode/reference read plus Rizin disassembly. 0x62bd5e locks a FILE-like stream, takes the address of the first variadic argument, calls 0x62f831, unlocks, and returns the saved count; 0x5d0dc0 uses %d %[^_] / %s %[^_] formats and tests for two assignments. 0x62f831 is the common scanf conversion core, called by file wrapper 0x62bd5e and string wrapper 0x62a7b7; returns assignment count or -1 on pre-assignment input failure. 0x534ae0 is selected for sprite/vfsprite by UI loader 0x526a50 and is called by derived widget constructors. Its base cleanup family includes existing dtor 0x54bd10; full field offsets, vptr transitions, helper symmetry, and caller relationships are recorded in notes/locked-ui-scan.md.

## Batch 3C-5 — UI widget constructor and destructor family

- `0x534c10` SWAT_FN_DTOR_UI_WIDGET_BASE_534C10 — shared UI widget base destructor
- `0x537c10` SWAT_FN_CTOR_BUTTON_WIDGET_537C10 — button widget ctor initializer
- `0x538950` SWAT_FN_CTOR_PROGRESS_WIDGET_538950 — progress widget constructor
- `0x5389a0` SWAT_FN_DTOR_PROGRESS_WIDGET_DELETE_5389A0 — scalar deleting destructor; delete flag controls heap free
- `0x5389c0` SWAT_FN_DTOR_PROGRESS_WIDGET_5389C0 — progress widget destructor; chains to UI widget base
- `0x538ce0` SWAT_FN_CTOR_TEXT_WIDGET_BASE_538CE0 — text widget base constructor
- `0x539860` SWAT_FN_CTOR_EDITTEXT_WIDGET_539860 — edit-text widget constructor
- `0x53a9b0` SWAT_FN_CTOR_TEXTBUTTON_WIDGET_53A9B0 — text-button widget constructor
- `0x53b320` SWAT_FN_CTOR_CONTAINER_WIDGET_53B320 — container widget constructor initializer
- `0x53be10` SWAT_FN_CTOR_PULLDOWN_MENU_WIDGET_53BE10 — pulldown-menu widget constructor
- `0x53ee30` SWAT_FN_CTOR_TOGGLE_BUTTON_WIDGET_53EE30 — toggle-button widget constructor

Factory `0x526a50` dispatches class labels `button`, `progress`, `text`, `edittext`, `textbutton`, `container`, `pulldownmenu`, and `togglebutton` to these constructors/initializers. `0x537c10` and `0x53b320` initialize derived objects from UI widget base `0x534ae0`; `0x538ce0` initializes the shared text-widget base for edittext/textbutton. `0x534c10` is the shared destructor reached by progress dtor `0x5389c0`; its prior `CTOR` label was incorrect. Progress deleting dtor `0x5389a0` calls `0x5389c0` and invokes heap free only when its delete flag is set. Constructor labels derive from factory tags and inheritance/call relationships. Full field and vptr evidence is recorded in `notes/ui-widget-constructor-family.md`.

## Batch 3C-6 — control menu and loadout command family

- `0x4b4360` SWAT_FN_CMD_MENU_HANDLE_SHOW_OPTIONS_4B4360 — handles Show and Options control names
- `0x4b4510` SWAT_FN_CMD_REFRESH_PRIMARY_LOADOUT_ITEM_4B4510 — refreshes menu item after IncPrimary/DecPrimary
- `0x4b4630` SWAT_FN_CMD_REFRESH_TACTICAL_LOADOUT_ITEM_4B4630 — refreshes menu item after IncTactical/DecTactical
- `0x4b4750` SWAT_FN_REFRESH_SHOES_MENU_ITEM_4B4750 — rebuilds a menu item using the Shoes resource
- `0x4b4890` SWAT_FN_CTOR_CONTROL_MENU_4B4890 — constructs ControlDataTable-backed menu controller
- `0x4b4a70` SWAT_FN_DTOR_CONTROL_MENU_4B4A70 — control menu controller destructor
- `0x4b4e90` SWAT_FN_CONTROL_MENU_SELECT_ENTRY_4B4E90 — selects entry index and invokes its selection callback
- `0x4b4ed0` SWAT_FN_CONTROL_MENU_ENSURE_ENTRY_4B4ED0 — lazily creates the indexed entry object when absent
- `0x4b5000` SWAT_FN_CONTROL_MENU_ACTIVATE_ENTRY_4B5000 — dispatches activation to the selected entry
- `0x4b50d0` SWAT_FN_CONTROL_MENU_TICK_4B50D0 — updates menu dialog timer and selected entry
- `0x4b5220` SWAT_FN_CONTROL_MENU_FIND_MATCHED_ENTRY_4B5220 — matches three input strings to an entry and updates selection timing
- `0x4b53a0` SWAT_FN_CTOR_MENU_SPRITE_4B53A0 — MenuSprite constructor; validates sprite width
- `0x4b54e0` SWAT_FN_DTOR_MENU_SPRITE_DELETE_4B54E0 — scalar deleting destructor for MenuSprite
- `0x4b5500` SWAT_FN_DTOR_MENU_SPRITE_4B5500 — MenuSprite destructor
- `0x4b5650` SWAT_FN_MENU_ADVANCE_ANIMATION_FRAME_4B5650 — advances a bounded frame index at 200 ms intervals
- `0x4b6980` SWAT_FN_CONTROL_MENU_BUILD_SCROLL_CONTROLS_4B6980 — builds up/down scroll arrows and associated control entries
- `0x4b77d0` SWAT_FN_CONTROL_MENU_LAYOUT_SCROLL_CONTROLS_4B77D0 — positions scroll arrows and associated control entries
- `0x4ba210` SWAT_FN_EQUIPMENT_ACTION_STATE_DISPATCH_4BA210 — dispatches equipment/tool states by item id

This slice is mixed: the ControlDataTable menu controller and control widgets occupy the first part, while 0x4ba210 is an equipment-action state switch. Ghidra 12.2 pseudocode, incoming references and vtable data were read alongside Rizin disassembly. See notes/control-menu-command-family.md for the call chains, direct strings, field anchors and unresolved class identities.

## Batch 3C-7 — element and AI command state

- `0x4c0d50` SWAT_FN_AI_UPDATE_COMMAND_MODE_4C0D50 — dispatches actor-mode-specific command work from the command update path
- `0x4c1150` SWAT_FN_AI_SELECT_WEIGHTED_STATE_4C1150 — computes eight state weights, randomly selects a state, and dispatches its handler
- `0x4c2260` SWAT_FN_AI_UPDATE_FLEE_STATE_4C2260 — selects/updates flee destination; status string Fleeing
- `0x4c2af0` SWAT_FN_AI_UPDATE_WAITING_STATE_4C2AF0 — sets Waiting status and state 3; may issue DO_NOTHING
- `0x4c2ec0` SWAT_FN_AI_UPDATE_COVER_STATE_4C2EC0 — checks or searches cover destination and sets In_Cover status

See notes/element-ai-command-state.md for the field map, sentinel rules, callers, and remaining uncertainties.

## Batch 3C-8 — text input, grid, coordinates, and pathing

- `0x4c8c20` SWAT_FN_BUILD_CELL_GRID_4C8C20 — builds 0x68-stride cell records, parses transitions, assigns points, validates cover
- `0x4c9100` SWAT_FN_ASSIGN_POINTS_TO_CELLS_4C9100 — assigns waypoint and point-list entries to cell indices
- `0x4c9930` SWAT_FN_CALC_CELL_GRID_DIMS_4C9930 — derives cell-grid bounds, dimensions, and volume from child entities
- `0x4cbc70` SWAT_FN_CELL_COORDS_TO_LINEAR_INDEX_4CBC70 — row-major linear index from signed 16-bit cell coordinate triple
- `0x4cbcb0` SWAT_FN_WORLD_TO_CELL_INDEX_4CBCB0 — converts world position to cell triple and linear index
- `0x4cbe80` SWAT_FN_WORLD_TO_CELL_COORDS_4CBE80 — quantizes and clamps world position into cell coordinate triple
- `0x4d08d0` SWAT_FN_LOAD_CUBE_CELL_MAP_4D08D0 — loads Cube_Cell_Map entities and constructs map records

## Patterns worth remembering

- **Data-section loader idiom** (0x4015a0 / 0x4018b0 / 0x401a60): line
  reader + BST-of-8-byte-nodes key lookup + per-section token-count
  validation, error via out-param string pointer, return 1 on failure /
  0 on `}` terminator. Expect many more instances across the exe for other
  data files (weapons, characters, etc.) — same shape, different section
  name in the error string.
- `DAT_006c0d28` = shared empty-string sentinel used when a text pointer
  is null (candidate: SWAT_STR_EMPTY).
- `FUN_00559330` = buffered line reader used by the section parsers.

## Batch 3C-5 — UI widget constructor and destructor family

Class factory `0x526a50` maps the class tags `button`, `progress`, `text`,
`edittext`, `textbutton`, `container`, `pulldownmenu`, and `togglebutton` to
these widget constructors/initializers. The composed button/text subclasses
confirm base relationships, and final vptrs distinguish each derived widget.
`0x534c10` was incorrectly labeled as a constructor; its cleanup behavior and
incoming destructor calls establish it as the shared UI widget base destructor.
Progress deleting destructor `0x5389a0` honors the delete flag before freeing,
while `0x5389c0` installs the progress vptr and chains to the base destructor.
See `notes/ui-widget-constructor-family.md` for the full class-to-address table,
vptrs, and field/call details.

## Batch 3C-6 — control menu and command family

Read `[0x4b4360, 0x4bb000)` as a mixed UI/control region. Named the explicit
Show/Options menu handler, primary/tactical loadout item refresh paths, shoes
entry path, ControlDataTable-backed controller lifecycle and dispatch methods,
MenuSprite constructor/destructor pair, timed animation step, scroll control
builders, and equipment action state switch. Several vptr-based control
constructors remain generic until their table records and virtual slots identify
the concrete control types. Full behavior notes and the next caller/vtable
reads are in `notes/control-menu-command-family.md`.
