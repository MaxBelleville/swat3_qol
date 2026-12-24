# swat.exe function notes

Field notes from REA (Ghidra) decompilation cross-checked with Cutter/Rizin
on `swat_original.exe`. Addresses are VAs (image base 0x400000). Proposed
`SWAT_FN_*` registry names are listed but only added to
`shared/swat_symbols.h` on request.

## 0x004018b0 â€” AmmoVsBody section parser (proposed: SWAT_FN_AMMO_VS_BODY_PARSE)

Twin of 0x401a60. Reads a text data file section line by line
(`FUN_00559330` = line reader, 3000-char buffer) until EOF or a `}` line
(success, returns 0). Each line: first whitespace-delimited token is a key,
looked up in a BST keyed by string compare (`FUN_006389e0` â‰ˆ strcmp):
nodes are 8-byte records `{u16 value_id, u16 ?, u16 less_child, u16
greater_child}` rooted at `*(u16*)(this+8)`, node array at `this+0x10`,
string table objects at `this+0x24` (name at object+0x2a0, `DAT_006c0d28`
is the shared empty string). The rest of the line must contain numeric
tokens tokenized by `FUN_0046e880` and validated by `FUN_00401120`;
expected count runs to 0x21 (33 values). Any failure sets
`*param_3 = "Unable to read section 'AmmoVsBody'"` (0x694bd0) and returns 1.
No direct callers in Ghidra xrefs â€” reached indirectly (data-loader object).

## 0x00401a60 â€” AmmoVsMaterials section parser (proposed: SWAT_FN_AMMO_VS_MATERIALS_PARSE)

Identical structure to 0x4018b0; differs only in error string
(`"Unable to read section 'AmmoVsMaterials'"`, 0x694bf4), validator
(`FUN_00401260`), and expected token count (0xc = 12 values). The pair are
copy-pasted variants for the two ammo-damage tables (per-body-part and
per-material damage multipliers).

## 0x004015a0 â€” AmmoDefs section loader (proposed: SWAT_FN_AMMO_DEFS_LOAD)

Same BST-lookup loader pattern (error string "...section 'AmmoDefs'",
0x694bac). After a successful key lookup it copies **33 entries** of
20 bytes (5 dwords) each from the parsed table object into a local buffer
using 0x401ef0, then registers the section object (`FUN_004340d0`,
`FUN_00402080`, cleanup `FUN_00401c30`/`FUN_00555aa0`). This is the caller
that pins down 0x401ef0's role.

## 0x00401ef0 â€” 20-byte entry copy-assign (proposed: SWAT_FN_TABLE_ENTRY_COPY)

`this` (ecx) receives 3 dwords verbatim from `param_1[0..2]`; then
`param_1[3]` and `param_1[4]` (string pointers, null â†’ empty-string
sentinel `DAT_006c0d28`) are assigned into the object's two RMText members
via `FUN_00460fa0` = SWAT_FN_TEXT_SET (RMText::Assign). So the data-table
entry layout is: `{u32, u32, u32, RMText, RMText}` (20 bytes). Only caller:
0x4015a0 (AmmoDefs), 33 iterations stepping 5 dwords.

## 0x00401f40 â€” call-callback-N-times helper (proposed: SWAT_FN_CALL_N_TIMES)

Body is trivial: if `param_3 > 0`, call function pointer `param_4`
exactly `param_3` times. The first two parameters are unused in the body
(recovered from a call site: `FUN_00401f40(obj+0x78, 0xc, 10, callback)` in
0x45be10 â€” so the callback presumably consumes them via registers/stack
set up by the caller; Ghidra's no-arg rendering at other sites is wrong).
That call site allocates a 300-byte object, then initializes 10
sub-objects array-style â€” likely a "construct N elements in place" helper
for fixed arrays. 7 direct callers: 0x45be10, 0x45c2b0, 0x45ceb0, 0x45d210,
0x4c9020, 0x541350, 0x541dc0 (SWAT_FN_NET_FORWARD_BODY).

## Batch 2 â€” core container / utility classes (0x402xxxâ€“0x40axxx)

The early 0x40xxxx region is the engine's core class library (the "RM"
classes): a growable array, refcounted objects, RMText helpers, and UI
capture accessors. Rizin names below are `fcn.*` in Cutter until
registered.

### 0x00402160 â€” vector push_back of 8-byte elements (proposed: SWAT_FN_VEC8_PUSH_BACK)

`this` layout: `[0]=vtable, [1]=data ptr, [2]=count, [3]=capacity(count),
[4]=alloc size`. If `count >= capacity`, grow: new size =
`max(count+growth, 4*count+4)` (floor via the 0x80 check), then call
vtable slot 1 (`*(vtbl+4)`, a realloc/resize method) with the new size.
Appends the 8-byte pair at `arg` (`{u32,u32}` â€” e.g. a Vec2 or key/value
pair) at `data + count*8`, increments count. 24 callers incl. AmmoDefs
loader 0x4015a0.

### 0x004021e0 / 0x00402200 â€” that vector's dtor / scalar deleting dtor (SWAT_FN_VEC8_DTOR / SWAT_FN_VEC8_SCALAR_DELETING_DTOR)

Vtable `0x65d3b4`: slot0 = 0x402200 (scalar deleting dtor: dtor, then if
flag&1 `EM_FREE(this)`), slot1 = resize (0x4021f0 region), slots 1â€“3 of
the table as read include the purecall stub 0x629ec7, slot4 = 0x4021f0,
slot5 = 0x402270, slot6 = 0x402220. 0x4021e0 sets vptr back to 0x65d3b4
and frees the data buffer (`[1]`). Dozens of callers in 0x639xxxâ€“0x644xxx
are MSVC template instantiations of the same vector in the CRT region.

### 0x004022d0 â€” `*this = 0` (proposed: SWAT_FN_VEC8_RESET_VPTR?)

One-liner zeroing the first dword; no direct callers (vtable slot only).
Likely a detach/reset slot of the same vector class.

### 0x00403300 and 0x00405940 â€” empty no-op stubs (SWAT_FN_NOOP_A / SWAT_FN_NOOP_B)

Both are bare `ret`. 0x403300 has ~180 callers, 0x405940 ~70 â€” shared
empty callbacks/default virtuals across the exe. Two distinct stubs
(presumably different implicit-this conventions); treat as "do nothing"
markers when seen in vtables/call sites.

### 0x004037c0 â€” refcount Release (proposed: SWAT_FN_REF_RELEASE)

`if (--*(this+1) < 1 && this) (*(vtbl**))(*this)(1);` â€” classic COM-like
release: decrement refcount at +4, on zero call scalar-deleting-dtor(1).
Layout: `[0]=vtable, [1]=refcount`. ~55 callers (0x463xxxâ€“0x5d1xxx â€”
UI/net object code).

### 0x00405c10 / 0x00405c70 â€” capture holder set/get (SWAT_FN_CAPTURE_SET / SWAT_FN_CAPTURE_GET)

Setter: if `[this+0x4b8]==0`, `SetCapture(*(HWND*)(this+0x10))`; then
store param into `[this+0x4b8]`. Getter returns `[this+0x4b8]` (caller:
0x40e2f0). Part of a large UI control class (fields past +0x4b8): the
slot holds the element currently owning mouse capture.

### 0x00406300 â€” return-0 stub (proposed: SWAT_FN_RETURN0_STUB)

`return 0;` default virtual (e.g. "has X = false"). Callers 0x53b630,
0x53b680 (two adjacent small methods).

### 0x00406e10 â€” derived-class ctor tail (proposed: SWAT_FN_DERIVED_CTOR_406E10)

Sets vptr to base vtable 0x65d51c, zeroes `[6]` (+0x18), then calls
0x44ebc0 (which installs final vtable 0x65ecdc per the Rizin disassembly â€”
base-ctor chaining). Only caller is 0x406df0 (slot 0 of vtable 0x65d51c).
Vtable 0x65d51c slots: 406df0, 406c40, 406cc0, 406cd0, 406db0, 406dc0,
406c50, 406c60 â€” a small virtual interface cluster worth its own batch.

### 0x004093c0 â€” RMText assign from C string (proposed: SWAT_FN_RMTEXT_ASSIGN_CSTR)

Zeroes `*this`, then `SWAT_FN_TEXT_SET(arg ? *arg : empty-sentinel)`.
15 callers in UI code (0x49xxxxâ€“0x4bxxxx, 0x5280a0).

### 0x00409a90 / 0x00409ac0 â€” growable-buffer ctor/dtor pair (SWAT_FN_GROWBUF_CTOR / SWAT_FN_GROWBUF_DTOR)

Ctor (vtable 0x65d4ec): `[1]=[2]=[3]=0`, `[4]=max(param,1)` â€” param is an
initial allocation/chunk hint. Dtor: `[2]=0`; if deleting-flag != 0:
`EM_FREE([1])`, `[1]=[3]=0`. Both called only from 0x403dd0 (likely their
class's factory). Vtable 0x65d4ec: 409930, 40f620, 409960, 4468a0,
4098b0, 4468a0, 0, 0.

### 0x0040a040 â€” three-array name getter (proposed: SWAT_FN_NAME_TABLE_GET)

Selector param chooses one of three string arrays at `this+0x2c`,
`this+0xd4`, `this+0x17c` (stride 0xa8 = 42 pointers each); returns
`array[index]` or the empty sentinel; invalid selector â†’ NULL. **Only
caller: the bullet-hit handler 0x61cbb0** â€” so this object (passed into
hit resolution) carries three 42-entry name tables, plausibly
material/body/sound name lists indexed by hit IDs.

### 0x00629ec7 â€” MSVC purecall stub (proposed: SWAT_FN_PURECALL_STUB)

`__amsg_exit(0x19)` â€” the pure-virtual-function trap. Vtable slots
pointing here (e.g. slots 1â€“3 of vtable 0x65d3b4) are pure virtuals.

## Batch 3 â€” the 0x65d51c vtable cluster + CRT helpers

### Vtable 0x65d51c â€” a small cloneable base class (proposed prefix SWAT_FN_CLONEABLE_*)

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

Helpers: **0x406d00** = Clone factory â€” allocates 0x28 bytes
(`FUN_00555a50` = operator new), copies fields `[0..5]` (vtable, flag,
+8, +0xc u16 pair, +0x10, +0x14), zeroes +0x10/+0x14/+0x18, sets +0x1c =
0x80, constructs via 0x44e710. **0x555d10** = generic dword-vector
push_back (`{+4 data, +8 count, +0xc capacity, +0x10 grow}` â€” same
0x80-floor / Ã—4+4 growth as VEC8; ~200 callers). So slot 3 is
"if enabled, clone self and append clone to a list" â€” a spawnable/
command-object base. Derived vtable 0x65ecdc overrides slot0 (0x44eba0)
and slot2 (0x44eec0), inherits the rest.

### CRT batch (0x637xxxâ€“0x638xxx) â€” MSVC runtime, statically linked

- **0x638965** `CRT_FPU_CTRL_WORD` â€” returns FPU control word
  (`fstcw`); caller 0x6371b8.
- **0x638948 / 0x638956** `CRT_FPU_STATUS_WORD_A/B` â€” both return FPU
  status word (`fnstsw`); twin accessors used by 0x638453.
- **0x637e30 / 0x637e02** `CRT_BIGNUM_SHR1/SHL1` â€” shift a 3-dword
  (96-bit) integer by 1 across limbs; long-double/bignum helpers
  (callers 0x637e5d, 0x637f24, 0x6381c0).
- **0x637d83** `CRT_ADD_CARRY` â€” overflow-checked unsigned add:
  stores sum, returns 1 on carry.
- **0x637d46** `CRT_TABLE_FIND` â€” linear search of 12-byte records
  (`{?, key@+4, ?}`) bounded by global count at 0x6c02a4; returns
  record ptr or 0.
- **0x637a8d** `CRT_ISCTYPE` â€” ctype predicate: bit test in table at
  0x742280, mask table at 0x6bda62.
- **0x6378bd** `CRT_FPCLASSIFY` â€” double classification by exponent/
  mantissa bits (0 finite, 1 +inf, 2 âˆ’inf, 3 NaN, 4 denormal-ish).
- **0x637894** `CRT_LDEXP_HELPER` â€” rebuilds a double with biased
  exponent `exp + 0x3fe` (ldexp/scalbn core).
- **0x637547** `CRT_UNLOCK_HELPER` â€” `LeaveCriticalSection` on the
  CRT lock table (`DAT_007423a0[(id>>5)] + 0xc + (id&0x1f)*0x24`).

## Batch 4 â€” CRT leaf helpers (0x631xxxâ€“0x637xxx)

All MSVC CRT internals. Names registered with `SWAT_FN_CRT_*` prefix.

- **0x6370cd** `CRT_LOCK_HELD_QUERY` â€” returns lock-table byte
  `lock[id]+4 & 0x40` (held flag), 0 if id >= lock count (0x7424a0).
- **0x636100 / 0x6360f4 / 0x6360d9** â€” 96-bit (3Ã—u32) trio:
  `CRT_INT96_IS_ZERO`, `CRT_INT96_ZERO`, `CRT_INT96_COPY`. Single caller
  0x6361a8 (long-double helpers).
- **0x635fae** `CRT_MASK_EMPTY_FROM` â€” 1 if no bits set at-or-after a
  bit position across a 3-word mask (caller 0x63604d).
- **0x635f7f / 0x635f63 / 0x635f47** â€” `CRT_IS_GOOD_CODE_PTR` /
  `CRT_IS_GOOD_WRITE_PTR` / `CRT_IS_GOOD_READ_PTR`: thin wrappers over
  IsBadCodePtr/IsBadWritePtr/IsBadReadPtr returning true when the
  pointer is *good* (debug-heap validation helpers).
- **0x6353de** `CRT_CTYPE_TABLE_CLEAR` â€” zeroes the 256-byte ctype
  table at 0x742280 plus six CRT globals (0x742164â€¦0x742384); called
  from CRT init path 0x6351b4.
- **0x6353ab** `CRT_LOCK_MAP` (tentative) â€” maps four lock IDs
  (0x3a4â†’0x411, 0x3a8â†’0x804, 0x3b5â†’0x412, 0x3b6â†’0x404), else 0; called
  from the same CRT init path. Exact semantics unconfirmed.
- **0x634afa** `CRT_TABLE_FIND0` â€” sibling of 0x637d46: linear search
  of 12-byte records matching on field **+0** (vs +4), returns record
  ptr or NULL. Caller 0x6349bc.
- **0x634488** `CRT_GET_EXP_BITS` â€” double exponent-bits extractor
  (returns whole bits for inf/NaN). Callers in CRT printf region.
- **0x63442c** `CRT_FPU_STATUS_CLASSIFY` â€” maps FPU status bit 0x80000
  to 7, else 1 (part of `_statusfp`).
- **0x634279** `CRT_STRNLEN` â€” bounded strlen.
- **0x632079 / 0x632096** â€” stream-cursor readers (advance `*cursor`
  by 4, return the dword / a u16-packed value at the old cursor);
  only caller 0x63189a. 0x632096's exact packing is odd in decompile â€”
  verify in Cutter assembly if ever needed.
- **0x631767** `CRT_QUERY_HANDLER` â€” if global handler ptr at
  0x741ea4 is set, call it and return 1 on nonzero (new-handler query).

Fragments (noted, not registered): **0x6347c1** has no procedure in
Ghidra â€” it's an inlined fragment inside a larger CRT float routine
(round/scale classification). **0x632659** is mid-function inside
0x632646 (loads a 10-byte long-double global, sets a stack flag byte).

## Batch 5 â€” derived blob class behind the cloneable base (vtable 0x65ecdc)

The derived class is a 0x28-byte **blob object** with header fields plus an
embedded growable byte buffer:

```
+0x00 vptr            +0x10 data ptr
+0x04 flag (enabled)  +0x14 size (bytes)
+0x08 field           +0x18 capacity (bytes)
+0x0c u16 field       +0x1c growth chunk (clone sets 0x80)
                      +0x20 = -1 sentinel, +0x24 u16 = 0
```

- **0x44e710** `SWAT_FN_BLOB_APPEND` â€” init/append: stores header fields
  (vptr, +4, +8, u16@+0xc), grows the byte buffer at +0x10 (same
  0x80-floor/Ã—4+4 growth issue as the vector classes â€” actually alloc
  `size + capacity + chunk`, copies old, frees, `memcpy` appends
  `param_5`/`param_6` bytes), stamps +0x20=-1/+0x24=0. Despite the name
  it is really "set header + append bytes"; the clone factory 0x406d00
  uses it to deep-copy (new chunk split: capacity fields zeroed,
  chunk=0x80, then append source buffer).
- **0x44ebc0** `SWAT_FN_BLOB_SET_VPTR` â€” one-liner `*this = &vtable
  0x65ecdc`. Called at the end of every derived ctor (callers 0x406e10
  base tail, 0x462110, 0x4625b0, 0x4633d0, 0x464050, 0x464230, 0x464950,
  0x483cf0 â€” RM/UI region).
- **0x44eba0** `SWAT_FN_BLOB_SCALAR_DELETING_DTOR` â€” derived slot0:
  `*this = &0x65ecdc; if (flag&1) EM_FREE(this)`. Note it does **not**
  free the +0x10 buffer or call the base dtor 0x406df0 â€” buffer lifetime
  is managed by the owning list/cleanup, not the dtor.
- **0x44eec0** `SWAT_FN_BLOB_CLEAR` â€” derived slot2 override: zeroes the
  enabled flag at +4 (base slot2 zeroes +0x18 instead).
- **0x462110** â€” see Batch 6 correction: this is the mid-class **dtor
  body**, not a ctor (early misread; members are released, not built).

## Batch 6 â€” correction + mid class (vtable 0x65eecc, paired members)

**Correction to Batch 5:** 0x462110 is a destructor body, and 0x44ebe0 is
a release, not a member ctor. The 0x462xxx functions that end with
0x44ebc0 (installing vptr 0x65ecdc) are teardown paths stepping the vptr
down the hierarchy.

- **0x44ebe0** `SWAT_FN_BLOB_MEMBER_RELEASE` â€” refcount release variant:
  `--[this+0x14]`; at zero `vtable[0](1)`. The refcounted members of the
  mid class carry their count at +0x14 (vs +4 in SWAT_FN_REF_RELEASE's
  class â€” different object layout, same idiom).
- **Mid class** (vtable 0x65eecc, 10 slots) holds two refcounted member
  pointers at +0x18 and +0x1c and forwards most virtuals to them:
  - slot0 **0x4620f0** `SWAT_FN_MID_SCALAR_DELETING_DTOR` â€” calls dtor
    body 0x462110, frees if flag.
  - **0x462110** `SWAT_FN_BLOB_MID_DTOR_BODY` â€” vptr=mid; release both
    members via 0x44ebe0; vptr=blob (0x44ebc0).
  - slot2 **0x464100** `SWAT_FN_MID_CLEAR` â€” forward slot2 to both
    members, then `[this+4]=0`.
  - slot3 = 0x406300 return-0 (activate disabled at this level).
  - slot4 **0x4621b0** `SWAT_FN_MID_ANY_PRED` â€” `memberA.slot4(x) +
    memberB.slot4(x) > 0`.
  - slot5 **0x462050** `SWAT_FN_MID_FWD_A5` â€” forward slot5 (+0x14) to
    +0x18 member only.
  - slot7 **0x462060** `SWAT_FN_MID_FWD_A7` â€” forward slot7 (+0x1c) to
    +0x18 member only.
  - slot8 **0x462070** `SWAT_FN_MID_FWD_B8` â€” if +0x1c member null
    return 0, else forward slot8 (+0x20) to it.
  - slot9 **0x462080** `SWAT_FN_MID_FWD_BOTH9` â€” forward slot9 (+0x24)
    with 4 params to both members.
  - Inherited: slot1 set-enabled, slot6 get-enabled.
- Sibling teardown **0x4625b0** (vptr 0x65ef18 â†’ 0x65ef64 members,
  Winsock global refcount `DAT_006c4010` â†’ `WSACleanup()` at zero) shows
  a further-derived class with network members â€” same dtor shape.
  Hierarchy so far: cloneable base (0x65d51c) â†’ blob (0x65ecdc) â†’ mid
  paired-member (0x65eecc) â†’ net member class (0x65ef18).

## Startup chain: entry â†’ WinMain â†’ engine ctor â†’ message loop

Mapped top-down from the PE entry point (0x62cb1d):

1. **entry (0x62cb1d, `SWAT_FN_CRT_ENTRY`)** â€” MSVC WinMainCRTStartup:
   OS version globals, heap/lock init, `_acmdln`, `GetStartupInfoA`
   (our ASI hooks here), then calls WinMain and the CRT exit path.
2. **WinMain (0x4034d0, `SWAT_FN_WINMAIN`)**:
   - Single-instance: `CreateMutexA("Swat3Window")`; if
     ERROR_ALREADY_EXISTS, `FindWindow` + raise existing window, exit.
   - Loop: CD-key preflight `0x4037e0`; on failure show dialog
     resource 237 (proc 0x4039c0 â€” 5-segment key entry; cancel exits).
   - Defaults into engine globals (`SWAT_G_PENGINE` fields: w/h at
     +0x6c/+0x70 from `DAT_006c0d68/6c`, fullscreen flag at +100 = 1).
   - Parses lpCmdLine tokens (delim `" ,\t"`): `-window` â†’ +100=0,
     `-fullscreen` â†’ +100=1, `-screensize W H` (atoi pair, sanity
     >319Ã—>239) â†’ `SWAT_G_SCREENSIZE_W/H` (0x6c0d60/64).
   - Calls framework `0x557a20(..., init=0x403d60, ..., titleRes=1000,
     0xdf, "Swat3Window")`, then shutdown `0x5578c0`.
3. **CD-key preflight 0x4037e0** (`SWAT_FN_CDKEY_PREFLIGHT`) â€” copies
   the cached key global (`DAT_006c0d50`, via RMString assign 0x5a3620),
   validates it against the registry (`0x5a42c0(2)`), checks the
   validity flag (`0x5a4490`); returns 0 ok / -1 invalid flag / -2
   registry inaccessible. **Correction:** an early misread called this
   a video/DirectDraw preflight â€” it is the CD-key check (see Batch 7).
4. **Framework run 0x557a20** (`SWAT_FN_FRAMEWORK_RUN`):
   - `RegisterClassA("Swat3Window", style=CS_HREDRAW|CS_VREDRAW,
     WndProc=0x557f80)` â€” note: the *default* proc, not WinMain's
     callback. Window sized fullscreen (WS_POPUP|WS_EX_TOPMOST) or
     centered windowed per engine+100; title from string resource 1000
     into engine+0x74.
   - Tokenizes lpCmdLine (delim `" \t"`) into argv[20], calls the app
     callback `0x403d60(argv, argc)` â†’ stores result in
     `*SWAT_G_PENGINE` (the engine/app object).
   - **Message loop**: PeekMessage pump (accelerators, WM_QUIT 0x12);
     per iteration, if app+0x23c flag set and app+0x238 < 1:
     cursor update (`0x557ec0`), app **vtable+0x58** (mouse-move
     dispatch â€” Batch 9), then `0x5571a0` (calls app **vtable+0x70**
     frame update with `timeGetTime()`), frame counters
     engine+0x50/+0x4c++. Else `WaitMessage()`. On quit: app
     vtbl[0](1), free engine+8, return.
5. **App init 0x403d60** â€” `new(0x804)` â†’ engine ctor `0x403dd0`.
6. **Engine ctor 0x403dd0** (`SWAT_FN_ENGINE_CTOR`, obj size 0x804,
   vtable 0x65d444 `SWAT_VT_ENGINE`, published to `SWAT_G_ENGINE`):
   - Members: two vptr objects (0x65d4e4 at +0x488/+0x4a0), growbuf at
     +0x500 (`0x409a90(0x14)`), `0x43f930` call, fields at +0x740 area
     (vtable 0x65d4dc, sizes), another member vptr 0x65d4d4 at +0x7d8.
   - Deletes old `swat.log`, `timeGetTime()` stamp at +0x4e8, float 1.0
     at +0x4e4, argv/argc stored at +0x4ec/+0x4f0.
   - Alloc 0x374 subsystem object via `0x436a10` â†’ +0x4dc.
   - Winsock: dummy 1-byte alloc, global refcount `DAT_006c4010` â†’
     `WSAStartup(2.0)` on first.
   - Switch parse over argv: `-secondary`â†’adapter mode 1, `-software`â†’3,
     `-primary`â†’2 (global 0x6c0de4), `-nomultitex`â†’field+0x390=0,
     `-nointro` **and** `-map` â†’ global 0x69525c=0, `-console`â†’
     +0x4e3... (field flags), `-noai`â†’clear flag.
   - If adapter mode still 0: read adapter name from config
     (`0x4043b0`) and apply via `0x441210(name, 1)`.
   - Final member: alloc 0xd8 â†’ `0x5aeb80(1,1,0)` (WON.net client
     object â€” see Batch 8; **not** video, an early misread) at +0x800.
7. **Default WndProc 0x557f80** (`SWAT_FN_FRAMEWORK_WNDPROC`):
   WM_DESTROYâ†’PostQuitMessage; fullscreen paint msgs swallowed via
   ValidateRect; every message first offered to app **vtable+0x74**
   (return 1 = handled); mouse messages 0x201â€“0x209 (except 0x200
   move, swallowed) forwarded to vtable slots +0x34/+0x38 (L), +0x68/
   +0x6c (R), +0x3c/+0x40 (M), wheel 0x20a â†’ +0x5c (up, no args) /
   +0x60 (down), X-buttons 0x20b/0x20c â†’ +0x44/+0x48 or +0x4c/+0x50;
   keys: 0x101â†’+0x24, syskey F10 special-cased to +0x20/+0x24, others
   +0x28/+0x2c/+0x30; WM_CHAR localized via `GetKeyboardLayout`
   (German/Spanish/French/Italian remaps) â†’ +0x1c. Coordinates via
   `ClientToScreen` + `0x557ec0` when app+0x23c set.
8. **Shutdown 0x5578c0** (`SWAT_FN_FRAMEWORK_SHUTDOWN`) â€” fullscreen
   deactivate sub-object at app+0x41c (slot+0x28), app vtbl[0](1),
   DestroyWindow(app HWND at +0x10).

## Batch 7 â€” CD-key check chain (the WinMain "preflight")

- **0x4039c0** `SWAT_FN_CDKEY_DIALOG_PROC` â€” key-entry dialog (resource
  237): WM_COMMAND EN_CHANGE auto-advances across 5 edit controls
  (IDs 0x413/0x418/0x419/0x41a/0x41b) once a segment exceeds 3 chars;
  IDOK concatenates the 5 segments (`"%s%s%s%s%s"`), stores into the
  cached-key global via 0x5a3620, validates (0x5a3820), checks flag
  (0x5a4490), saves (0x5a4120); errors: "Invalid key value." /
  "Unable to access registry."; success path calls 0x403730.
- **0x5a42c0** `SWAT_FN_CDKEY_REGISTRY_CHECK` â€” opens registry path
  `SOFTWARE\WON\CDKeys` (string at 0x6b363c) through the reader object
  (ctor 0x5b91c0, fetch 0x5b9580), takes fetched fields [2]/[3] into
  validator 0x5a3f90; returns byte valid.
- **0x5a3f90** `SWAT_FN_CDKEY_VALIDATE` â€” key validator (per-segment
  check via 0x5a3720; exact checksum unconfirmed).
- **0x5a4490** `SWAT_FN_CDKEY_FLAG_GET` â€” validity-flag bit test on
  the fetched registry object (`**([this+0x10]+8) & 1`).
- **0x5b91c0** `SWAT_FN_REGISTRY_READER_CTOR` â€” registry reader object
  ctor (vtable 0x666820; opens via 0x5b9370).
- **0x5b9580** `SWAT_FN_REGISTRY_FETCH` â€” fetch named value into a
  smart object out-param (0 ok / 1 not-open / 2 error / 4 empty).
- **0x5a3620** `SWAT_FN_RMSTRING_ASSIGN` / **0x484a40**
  `SWAT_FN_RMSTRING_RELEASE` â€” the refcounted smart-string class used
  for the cached key (refcount byte at data[-1]; its empty sentinel is
  `DAT_0065f0b0`, distinct from RMText's `SWAT_STR_EMPTY`).

## Batch 8 â€” WON.net client object (engine+0x800, not video)

**Correction:** the 0xd8 object at engine+0x800 (`0x5aeb80`) is Sierra's
WON.net network client, not a video/DD object (the Batch 5/startup
wording inherited the same misread as the CD-key preflight).

- **0x5aeb80** `SWAT_FN_WON_CLIENT_CTOR` â€” ctor (params are feature
  bytes). Base ctors `0x5b6c50`/`0x5b77a0`/`0x5b9a90`, embedded sub-object
  vptr `0x666648` at +0xc0, main vptr `0x666638` (`SWAT_VT_WON_CLIENT`,
  slot1 = Initialize 0x5aef40), flag bytes at +0x9d/+0x9e. Backend at
  +0x98 chosen by param3: 0 â†’ list backend (0x48 bytes, vtable 0x666608,
  self-linked 0x14-byte sentinel nodes, critical section at +0x18 via
  ctor 0x5b40f0); â‰ 0 â†’ full backend (0xe0 bytes, ctor 0x5b4850: four
  container inits via 0x62a5a5, vtable 0x666794). Engine ctor passes
  (1,1,0) â†’ list backend.
- **0x5aeaa0** `SWAT_FN_WON_CLIENT_SETUP` â€” copies global string
  `DAT_006b3b20` into member +0xa4 (smart-string assign), publishes
  `DAT_0073f768 = this` (`SWAT_G_WON_CLIENT`), sets flags, calls
  refcounted `WSAStartup`.
- **0x5aef40** `SWAT_FN_WON_CLIENT_INIT` (vtable slot1) â€” one-time init
  (byte +0x9c): version check, ensure backend, backend+0x30 =
  (flag+0x9d==0); flag-driven `0x5b9b20` once-invocations.
- **0x5aee70** `SWAT_FN_WON_VERSION_CHECK` â€” reads `wonapiversion.txt`
  (string at 0x6b3c10), compares markers (0x69b258 / 0x69b484), formats
  result into member +0xa4. One-time guarded by `DAT_0073f76c`.
- **0x5af960** `SWAT_FN_WSASTARTUP_REFCOUNTED` â€” `WSAStartup(0x101)`
  (Winsock 1.1) guarded by counter `DAT_0073f794`.
- **0x5b9b20** `SWAT_FN_ONCE_INVOKE_VT0` â€” if byte+5 clear: set flags,
  call `vtable[0]()` (lazy once-init thunk).

The actual DirectDraw/video initialization has **not** been located yet
â€” candidates: the `0x436a10` subsystem object (engine+0x4dc) or the
engine tick (vtable+0x58). The 0x5axxxxâ€“0x5bxxxx region is the WON
network library (registry reader, CD-key, smart strings, Winsock).

## Batch 9 â€” engine vtable tick chain (0x65d444 slots)

- **+0x58 `0x405c90`** `SWAT_FN_ENGINE_MOUSE_TICK` â€” per-frame mouse
  dispatch (called by the framework loop with `&cursorPos`): copy the
  point; if capture holder `[this+0x4b8]` empty â†’ broadcast via
  `0x425070(point, 0x409d60)`; else call `0x409d60(point)` directly
  (captured element), plus a second dispatch if `[this+0x4c4]` set.
- **0x425070** `SWAT_FN_UI_DISPATCH_POINT` â€” iterate element list
  (`this+4` array, `this+8` count), call callback on each until handled.
- **0x409d60** `SWAT_FN_UI_ELEMENT_MOUSEMOVE` â€” tail-call element's
  vtable+0x20 (slot 8).
- **+0x70 `0x4059d0`** `SWAT_FN_ENGINE_FRAME_UPDATE` â€” the real frame
  tick (via `0x5571a0` `SWAT_FN_FRAMEWORK_FRAME` with `timeGetTime()`):
  dt clamp 0.1s, timescale float at +0x4e4 (0 = frozen), accumulates
  `DAT_006b044c` game-time seconds (`SWAT_G_GAME_TIME`), stores random
  to +0x3c4, calls subticks `0x424f30`/`0x424f60`, optional TraceRay
  avg/peak stats overlay (counters 0x6c0d78â€¦, 60 s reset, gated by
  +0x4cc), hitch recovery (>5 s frame â†’ reset two timers).
- **+0x74 `0x405900`** `SWAT_FN_ENGINE_MESSAGE` â€” WndProc pre-dispatch:
  WM_COMMAND only, menu id 0x9c50 â†’ PostQuitMessage; returns 1.
- **slot1 `0x407d10`** `SWAT_FN_ENGINE_COMMAND` â€” menu/command switch
  (1..0x22): display-mode sets (0x17/0x18 via vtbl+0x84 =
  `SWAT_FN_SET_MODE`), `run lanlobby_con` (0x14), `run wonhq_con`
  (0x16/0x20), `createcustom_con` (0x21), ControlDataTable unload
  (0x1f), case 2 = PostQuitMessage.
- **slot21 `0x557040`** `SWAT_FN_ENGINE_ERROR_POPUP` â€” MessageBox on
  engine HWND (+0x10) + frame-counter decrement with deferred cleanup
  at zero (0x559590, 0x566c40, vtbl+0x7c).

Engine vtable 0x65d444 slots of note: slot5/+0x14 = NOOP_B, slots
11â€“12 = RETURN0_STUB, slot33/+0x84 = `SWAT_FN_SET_MODE` (0x407c30),
slot36â€“38 = 0x409a10/0x409890/0x4099e0 (growbuf-adjacent, batch 2 class).

## Batch 10 â€” real DirectDraw init (0x55b6a0)

Found via `DirectDrawCreate` import xrefs (thunk at 0x639282; callers
0x55b6a0 and 0x55d690). This is the stock-engine video path our D3D11
renderer replaces.

- **0x55b6a0** `SWAT_FN_VIDEO_INIT` â€” mode select + DD create. Mode
  resolution from param/fields (+0x3ec, +0x3e8, current +0x244): modes
  1/2/3. `DirectDrawCreate(guid, &dd, 0)` with driver GUID buffer at
  0x6cae18 (BSS, filled by enumeration; used only when flag 0x6cae38
  set and mode==1, else NULL=default driver). On success QI's the
  object for **IID_IDirectDraw4** (GUID at 0x66b900 =
  9C59509A-39BD-11D1-8C4A-00C04FD930C5, verified against Wine's
  ddraw.h) into `this+0x41c`. Then destroys the old renderer at
  engine+0xc and allocates a new one: mode 3 â†’ 0x240ee8 bytes via
  `0x57ab10` (`SWAT_FN_RENDERER_MODE3_CTOR`); modes 1/2 â†’ 0x11fefc via
  `0x57a3e0` (`SWAT_FN_RENDERER_STD_CTOR`). Callers: 0x4049a0
  (engine method), 0x440af0.
- **0x55d690** `SWAT_FN_VIDEO_ENUM_MODES` â€” sets mode (+0x244,
  DAT_6cae3c), creates DD again, calls vtbl+0x20 =
  `EnumDisplayModes(desc@+0x3cc, flags=0, ctx, callback 0x55cfa0)`
  collecting modes into the list at +0x3d0/+0x3d4, then tests each
  mode with `0x55b890(w, h, ...)` surface probes (cleanup via
  `0x555f30` on failure), finalizes via `0x55ba20`. Only caller:
  0x55b4b0.
- **0x436a10** `SWAT_FN_SUBSYSTEM_CTOR` â€” the 0x374-byte composite
  subsystem from the engine ctor (engine+0x4dc): four embedded members
  (`0x555bd0(0x14)` ctors, vptrs 0x65e750/0x65d78c/0x65e748/0x65e440),
  a 13-entry Ã— 0x24-byte array at +0x120 with cleanup callbacks
  (0x436bc0 / thunk 0x460f90), assorted flags, seeded from
  engine+0x558. Also constructed at 0x43eec0 / 0x43f660. Not video â€”
  role still open (session/world-scale object).

## Batch 11 â€” mode-3 (software) vs standard (hardware) renderer ctors

Both objects share their header layout: an array of 100 Ã— 64-byte
elements constructed at +0x1da78 (`0x62a5a5(..., 0x40, 100, ctor
0x57a9e0, dtor 0x403300)`), a self-pointer at +0x1020, and two buffer
capacity fields. They differ in vtable, buffer sizes, and tail work:

- **0x57ab10** `SWAT_FN_RENDERER_MODE3_CTOR` (vtable 0x665b78,
  `SWAT_VT_RENDERER_SW`) â€” the **software renderer**. Capacities
  0x200000 (2 MB). After the common header it builds the pixel-format
  conversion tables: a 65536-entry loop translating RGB values through
  the current mode's masks/shifts (engine fields +0x14â€¦+0x48) into
  tables at 0x71e3c0 / 0x6fe3c0, plus 64Ã—64 dither tables at
  0x6fc3c0 / 0x6fa3c0 / 0x6f83c0, finishing with float 1.0 stamps near
  the object tail (+0x240ed8). This matches adapter mode 3 =
  `-software` (engine ctor switch: secondary=1, primary=2, software=3).
- **0x57a3e0** `SWAT_FN_RENDERER_STD_CTOR` (vtable 0x665b40,
  `SWAT_VT_RENDERER_HW`) â€” the **hardware renderer** (modes 1/2:
  primary/secondary DD). Capacities 0x100000 (1 MB); tail zeroes 8
  dwords and stamps -1 Ã—8 near +0x11fec0. No conversion tables â€”
  hardware blits do the work.

Vtables: HW `0x665b40` has 16 slots read (slot0 0x57ad30 shared with
SW, slots 10â€“13 = purecall stub â†’ abstract tail). SW `0x665b78`
appears to have only 7 method slots (0x57ad30, 0x57ad70, 0x57ae80,
0x57b760, 0x57b780, 0x57b1b0, 0x57afa0) followed by non-code data
(zeros / float 1.25 bits) â€” i.e. a shorter interface than HW.

## Batch 12 â€” renderer dtor (surface ownership answer)

- **0x57ad30** `SWAT_FN_RENDERER_SCALAR_DELETING_DTOR` (shared slot0 of
  both renderer vtables) â€” calls body 0x57ad50, frees self if flag&1.
- **0x57ad50** `SWAT_FN_RENDERER_DTOR_BODY` â€” sets vptr to base vtable
  **0x665b5c** (`SWAT_VT_RENDERER_BASE`, = HW vtable +7 slots, i.e. the
  shared base sub-interface starting at 0x57a9f0), then destroys the
  100-element array member at +0x1da78 via `0x62a4c7` (dtor-loop helper,
  counterpart of construct helper `0x62a5a5`).
- Element ctor `0x57a9e0` and dtor `SWAT_FN_NOOP_A` are both empty â€”
  the 100Ã—64-byte elements are POD; the helpers only do lifecycle
  bookkeeping.
- **Surface/DD ownership:** the renderer dtors release *nothing*
  graphical â€” no surfaces, no IDirectDraw. Lifetime of the DD object
  (+0x41c) and any surfaces lives in the video subsystem object behind
  `SWAT_FN_VIDEO_INIT` (0x55b6a0), which destroys/replaces the renderer
  at engine+0xc on mode change. Renderer objects are stateless
  converters (color tables / HW blit dispatch) plus the element array.

## Batch 13 â€” "who picks 1/2/3": engine video start (0x4049a0)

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
No probing/heuristic at video-start time â€” the choice is made in the
ctor, the start merely consumes it.

Immediately after `VIDEO_INIT`, `0x4049a0` calls vtable+0x84
(`SWAT_FN_SET_MODE`) with the configured resolution
(`DAT_006c0d68/6c`) â€” or **640Ã—480 fallback when the nointro/map
global `DAT_0069525c` is set** â€” then creates dialog resource 242
(proc `0x405810`, `SWAT_FN_SPLASH_DIALOG_PROC` tentative) on the
engine window: the "Loading Game Files.." splash. It loads string
1001 into it (`0x557010`) and allocates a small `0x55ada0` object
before the bulk of startup (the remaining ~24k units of decompile:
data/menu loading).

## Batch 14 â€” rest of 0x4049a0 startup (after the splash)

Ordered sequence after `VIDEO_INIT` + `SET_MODE` + splash creation:

1. **File managers from Swat.ini**: small object via `0x55ada0`
   (0x20 alloc), then `0x55aeb0("swat.ini", callback 0x4057e0, 3,
   pathbuf, 1)` builds the file-manager chain. Failure is fatal:
   log `"No file managers found. Check SW..."` + `exit(0)`
   (`0x62acf9`). Success hands the object to the framework
   (`0x5574e0`).
2. **Subsystem constructions** (each `new` + ctor, stored into engine
   fields): `0x446190` (0x34) â†’ +0x734, `0x446530` (0x34) â†’ +0x738,
   `0x421040` (0x107c, console), alloc â†’ `0x447320`, `0x427190`,
   `0x427390`, ini readers `0x45b740`/`0x45bb50` (second swat.ini
   pass), `0x46eb00`, alloc â†’ `0x54bfa0`, alloc â†’ `0x4511a0`,
   `0x410d30`+`0x410e40` pair. Console banner printed:
   `"Welcome to SWAT3 EE build %s"` / `"Nov 12 2001"` (via
   `SWAT_FN_CONSOLE_PRINT` 0x421e50). Three vector registrations
   (`0x556070` + push_back `0x555d10` + `0x5560a0`).
3. **Adapter re-apply + console script**: config adapter re-read
   (`0x4043b0` â†’ `0x441210`), then console-execute `0x4218d0` runs
   `"run console_con"`.
4. **Second argv pass** (stricmp `0x6389e0`): `-start_single %s` /
   `-script` â†’ console `"run %s"`; `-ptfile %s` â†’ `"ptfile %s"`;
   texture forcing (`-lowrestex`/`-hirestex` log lines), `-lineskip`,
   `-nomirrors`, `-join`/`-host`, `-monolmaps`, `-deathmatch`,
   `-paintball`, `-modem N`, `-seed N` (atoi), `-verifyanims`,
   `-nointro`, `-nomultitex`, adapter re-apply, `-window`/
   `-fullscreen`, `-screensize W H` (invalid â†’
   `"Error: invalid size specified..."`), `-primarygun`/`-skinname`/
   `-officername`/`-camoname` (next arg via TEXT_SET), `-wonunreliable`,
   `-udpreliable`, `-nop2p`, `-editprompts`, `-nosysmsg`, `-handsup`;
   anything else â†’ `"Invalid command line parameter '%s'"`.
5. **Memory limits from ini** (`0x42d8b0` = ini int getter with
   default): `LightmapCacheSize` (tier-scaled Ã—1/Ã—2/Ã—4, clamped),
   `SpriteMemLimit2D` (24 MB), `SpriteMemLimit3D` (4 MB),
   `SkelAnimMemLimit` (4 MB) â†’ engine fields.
6. **Finish**: `0x5377e0("Heat_Cue", â€¦)`, dismiss splash
   (`SendMessageA(splash, WM_COMMAND, 2)`), enter initial state via
   `0x4082e0(1)` â€” or state 8 when nointro/map global set (skipped
   entirely for join/host), `0x4420e0()`, and seed:
   `srand((subsystem+0xa8 == -1) ? timeGetTime() & 0x7fff : stored)`
   via `SWAT_FN_SRAND`.

**Noop-stub insight:** `SWAT_FN_NOOP_A/B` are called all over this
function with printf-style arguments (`"Forcing low res textures"`,
error formats) despite having empty bodies â€” in the retail build
they are debug-log macros compiled to no-op calls (arguments are
literals, so nothing observable happens). In a debug build the same
call sites presumably printed. Either way: treat NOOP_A/B call sites
as log statements when reading decompiles.

## Batch 15 â€” 0x436a10 is a JoinRoster entry (not a generic subsystem)

The 0x374-byte object at engine+0x4dc is a **JoinRoster entry**
(per-player/server roster slot; renamed from the placeholder
`SWAT_FN_SUBSYSTEM_CTOR`, kept as alias):

- Ctor `0x436a10`: embedded members (vptrs 0x65e750 @+0x28,
  0x65d78c @+0x54, 0x65e748 @+0x310, 0x65e440 @+0x340/+0x358),
  a 13-entry Ã— 0x24-byte sub-array at +0x120, flags at
  +0x3c/+0x98/+0x9c/+0x324/+0x354/+0x36c, field +0x48 seeded from
  engine+0x558, +0xa8 = -1.
- Sub-entry init **0x436bc0** `SWAT_FN_JOIN_ROSTER_SUBENTRY_CTOR`:
  zeroes the 0x24-byte entry, `[6]=-1`, RMText field := empty.
- **Field cross-check:** `SWAT_FN_ENGINE_COMMAND` case 0x12 writes
  entry+0x84=1, +0x88=0, +0x8c=value â€” the same fields
  `SWAT_FN_JOIN_ROSTER_READ_MISSION` (0x436fc0) manages (+0x84=0,
  +0x88=1 on mission read). The engine holds one entry directly at
  +0x4dc (local roster slot); remote entries live in the manager's
  pointer-list.
- **0x43eec0** `SWAT_FN_ROSTER_FIND_OR_CREATE` â€” packet handler on
  the roster manager (list at +0xc3c, count +0xc40): message type
  must be 0xc (else log "Ignoring invalid game version %râ€¦");
  searches entries by name (+0x40) / id (+0x78) / second name
  (+0x50); on miss allocates 0x374 â†’ ctor 0x436a10 â†’ push_back
  (`0x555d10`) â†’ register (`0x483fe0`); then applies
  (`0x4377e0(...,1)`), sets +0x84=0/+0x88=1, and stamps
  +0xac = timeGetTime() + manager timeout (+0x40).

Vtable-adjacent data: the floats between the member tables
(0x3c888889 â‰ˆ 1/60, 0x478ca000) are embedded constants, not slots â€”
those "vtables" are short (2â€“3 methods) with data following.

## Batch 16 â€” address-order sweep 0x401120â€“0x402080 (AmmoDefs internals)

- **0x401120** `SWAT_FN_AMMOVSBODY_TOKEN_PARSE` (only caller 0x4018b0):
  parses a parenthesized token `"(a, b, SIZE)"` â€” strips parens,
  strtok on `","` then `")"`; stores `atof(a)*0.01` â†’ [0],
  `atof(b)*0.01` â†’ [2], and size word â†’ [1] as raw bits
  (`"LTL"`â†’0, `"small"`â†’1, `"large"`â†’2). So an AmmoVsBody value is
  (pct, size-class, pct).
- **0x401260** `SWAT_FN_AMMOVSMATERIALS_TOKEN_PARSE` (only caller
  0x401a60): same `(a, b, c)` shape; stores `atof(a)*0.01` â†’ [0] and
  TEXT_SETs the other two parts (material names, empty if `"0"`).
- **0x401350** `SWAT_FN_DATATABLE_FIND` â€” standalone BST key lookup
  (same 8-byte node walk as the parsers) returning the object ptr or
  0. Only caller 0x444e70.
- **0x401c30** `SWAT_FN_AMMODEFS_CLEANUP` (caller 0x4015a0) â€” destroys
  the 33-entry (0x21) Ã— 0x14 array at this+4 (`0x62a4c7` with elem
  dtor 0x401c10) plus two smart-string releases.
- **0x401ca0** `SWAT_FN_AMMODEFS_LINE_PARSE` (caller 0x4015a0) â€” tokenizes
  an AmmoDefs line into 9 tokens: name (TEXT_SET; `"_throw_"` prefix â†’
  flag at +700), then float/int fields at +0x298â€¦+0x2b8 (atof/atoi,
  one Ã—0.01), final computed/group token via `0x42d830` if `$`-prefixed
  else literal, TEXT_SET.
- **0x402020** `SWAT_FN_VEC8_BASE_DTOR` (caller 0x402000) â€” base-class
  dtor for VEC8's parent: vptr=`0x65d3a4` (`SWAT_VT_VEC8_BASE`:
  [0x402000, 0x401f90, 0x401fd0, 0x40f620, then derived slot0...]),
  conditional `0x555c80(1)` free, `0x555c50()`. Derived VEC8 vtable
  0x65d3b4 = base+0x10.
- **0x402080** `SWAT_FN_BST_INSERT` (caller 0x4015a0) â€” inserts a u16
  node index into the loader's BST (root at +0, nodes +8-byte stride,
  names via object table at +0x1c/+0x2a0), linking parent/child
  (`[2]`/`[3]` slots) â€” the builder counterpart to DATATABLE_FIND.

## Batch 17 â€” sweep 0x402310â€“0x4043b0 (animation loader + vec8 subclasses)

- **0x402610** `SWAT_FN_ANIMATION_SECTION_LOAD` â€” reads lines until the
  `Animation` section header (fatal `"Section [Animation] not found"`
  / `"Error reading animation data line %d"` via `0x556e70`), then per
  line: alloc â†’ entry ctor `0x4029c0` â†’ line parse `0x402b00` â†’
  BST-register (`0x4340b0`) + `SWAT_FN_VEC8_PUSH_BACK`. Cleanup via
  entry dtor `0x402a40` + `0x555aa0`.
- **0x4029c0** `SWAT_FN_ANIMATION_ENTRY_CTOR` â€” zeroes fields, member
  `0x555bd0(2)`, sub-vptr `0x65d3fc` at +0x18, `[0xb]=1`.
- **0x402a40** `SWAT_FN_ANIMATION_ENTRY_DTOR` â€” releases members
  (`0x460f90` Ã—5), sub-vptr reset, conditional frees.
- **0x402b00** `SWAT_FN_ANIMATION_LINE_PARSE` â€” sscanf
  `"%s %s %s %s %d %s %s %s %s %s %s %s"` (expects 11 conversions):
  name fields (TEXT_SET, `"0"` skipped), equality flag at +0x1c,
  **region** enum at +8 (`full`=0, `lower`=1, `upper`=2; else
  `"invalid animation region"`), **type** enum at +0xc
  (`0`=0, `run`=1, `walk`=2, `aim`=3, `abs`=4, `rel`=5; else
  `"invalid animation type"`), remaining fields follow in the tail.
- **0x4024d0** `SWAT_FN_DATATABLE_FIND_EX` â€” BST find variant:
  names via object-first-dword (vs +0x2a0 in 0x401350), optional
  node-index out-param. Callers: 0x42d630, 0x5e2650, 0x5eaa30,
  0x61a1f0, 0x622dc0.
- **VEC8 subclass dtors** (all step vptrs down to 0x65d3b4 and call
  `0x460f90`): `0x402310` (vptrs 0x65d390/0x65d3ac, frees [4]),
  `0x4031a0` (0x65d3d8/0x65d3f4), plus sub-object dtors `0x402fe0`
  (0x65d3fc) and `0x4030f0` (0x65d3ec) â€” paired-member classes around
  the animation entries.
- **0x403730** `SWAT_FN_SMARTOBJ_RESET` â€” release refcounted object at
  +0x10 (InterlockedDecrement â†’ vtbl[0](1)) and smart-string at +4,
  zero +4/+8/+0xc. Many CRT-template callers (0x639xxxâ€“0x650xxx).
- **0x4043b0** `SWAT_FN_INI_GET_STRING` â€” ini string getter: TEXT_SET
  key name, `0x461010` reads the value, returns the string object.
  Callers incl. engine ctor, 0x4049a0, keymap apply/reset
  (0x4400a0/0x4401e0), 0x446190/0x446530.

## Batch 18 â€” sweep 0x404530â€“0x406ff0 (engine dtor, screens, mission start)

- **0x404630** `SWAT_FN_ENGINE_DTOR_BODY` (caller slot0 0x404510) â€”
  engine teardown: vptr=engine, destroy WON client (+0x800) first,
  `0x42ad40`, `0x4420e0`, then ~20 member objects each `vtbl[0](1)`
  (roster sub-objects at +0x4dc via `0x436e30`, +0x734/+0x738, â€¦).
- **0x404530** `SWAT_FN_VEC8_SUBCLASS_DTOR_C` â€” another vec8-family
  dtor body (vptr 0x65d4fc).
- **0x405810** `SWAT_FN_SPLASH_DIALOG_PROC` **confirmed**: WM_INITDIALOG
  stores HWND to `SWAT_G_SPLASH_HWND`, sets progress-bar range
  (item 0x414: `PBM_SETRANGE` 0x401 with 0x640000 = 0..100, pos 0);
  WM_COMMAND id 2 clears global + EndDialog(1).
- **Pause counter** at engine+0x530: **0x405950** `SWAT_FN_PAUSE_ENTER`
  (++counter; on 0â†’1: if state==6 sound-pause `0x55dee0/0x55dae0`,
  disable 65 channels flagged at subsystem+0xc0d0 via `0x41d3d0(i,0)`);
  **0x4059b0** `SWAT_FN_PAUSE_LEAVE` (--counter; at 0 resume sounds).
- **0x405c50** `SWAT_FN_CAPTURE_RELEASE` â€” clear capture slot +0x4b8,
  `ReleaseCapture()`.
- **List slot helpers** (on engine lists via `0x556070` find-free /
  `0x5560a0` set-slot): **0x406310** `SWAT_FN_LIST_INSERT` (push_back
  via `0x555d10` when full), **0x406350** `SWAT_FN_LIST_REMOVE`
  (zero slot), **0x406380** `SWAT_FN_LIST_REMOVE_RELEASE` (zero +
  destroy object).
- **0x4063c0** `SWAT_FN_ENGINE_COND_FORWARD` â€” if `[this+0x4c4]`
  forwards param to `0x46ece0` (world-region helper).
- **0x406520 / 0x406550** `SWAT_FN_BRIGHTNESS_UP/DOWN` (tentative) â€”
  field +0x778 Â±10 clamped 0..100, apply via `0x55acd0(0,1,1)`, then
  `SWAT_FN_VIEW_UPDATE_VIEWPORT`.
- **0x406580** `SWAT_FN_STRING_INTERN` â€” BST insert-or-find over the
  engine string table (+0x740 root, +0x748 nodes, +0x75c objects):
  hit â†’ return object; miss â†’ alloc 8-byte string object
  (`0x431e70`), push_back, append BST node, register (`0x4a8550`).
- **Screen stack** (object at engine+0x73c: array +0x34, count +0x38):
  **0x406720** `SWAT_FN_SCREEN_STACK_OP` (push/activate transition:
  pause-enter block, drain +0x4c4 queue, software-mode branch
  `0x41ce00/0x424f60/0x41cdf0`, screen vtbl+0x58/+0x60/+0x54 calls,
  `0x54c140`), **0x4068f0** `SWAT_FN_SCREEN_POP` (deactivate top via
  vtbl+0x6c, resume previous, pause-leave at zero), **0x4069d0**
  `SWAT_FN_SCREEN_STACK_CLEAR` (pop until empty).
- **0x406a00** `SWAT_FN_START_SINGLE_PLAYER` â€” mission launch:
  `STATE_ENTER(0)`, path check (`[engine+4]` vtbl+0xc + mods
  registered `0x42abc0`), roster entry fields (+0x88=0/+0x84=1),
  `"player0"` object setup (`0x435b10(...,4,...)`), world init
  `0x406ff0`, then two 0x1c-byte **cloneable-base** objects
  (vptr 0x65d51c, `0x44eb80` ctor) bound to engine+0x4d8/+0x4d4 via
  vtbl+0x48 and registered (`0x4368b0`/`0x436910`).
- **0x406e30** `SWAT_FN_START_FROM_PARAMS` â€” param-struct variant of
  the same launch (roster fields from param[2], same two cloneables).
- **0x406ff0** `SWAT_FN_WORLD_INIT` â€” seed (`0x42dc90` config seed â†’
  `srand`, logged `"Application seed is %d"`), roster flags
  (+0xec/+0xdc), game-time reset to 0.01f, `STATE_ENTER(7)`, allocs:
  0xc14c â†’ `0x41b4e0` (engine+0x4d4), 0x140dc â†’ `0x45ed70`
  (engine+0x4d8, when roster active), 0x60 â†’ `0x4491e0`
  (engine+0x770, vtbl+0x58 called, list-registered, +0x38=6).

## Batch 19 â€” sweep 0x4071d0â€“0x4093f0 (lazy data tables, stop/mission flow)

**Lazy data-table getters** on the engine object â€” two patterns:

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
- Trivial getters: `0x407c00` â†’ [this+0x7f8], `0x407c10` â†’ [+0x7fc],
  `0x407c20` â†’ [+0x7ac]. Destroy pair: `0x407710` releases the
  String + Config tables.

**Stop/mission flow:**

- `0x4071d0` `SWAT_FN_STOP_GAME` â€” log "Stopping game", destroy the
  +0x4d8/+0x4d4 world objects (list-remove + destroy + zero), roster
  cleanup (0x4368b0/0x436910/0x45f0e0). Callers: STATE_ENTER,
  DISCONNECT, 0x44a780.
- `0x407430` `SWAT_FN_STOP_GAME_CLEANUP` / `0x4075a0`
  `SWAT_FN_MENU_TEARDOWN` â€” release +0x4f8 pair, destroy +0x4c8 menu
  object (ControlDataTable unload via `0x433d80("menu.dat")`), zero
  the table fields +0x7b0â€¦+0x7d8 (the lazy-table slots above).
- `0x407410` â€” tail-thunk forwarding 3 args to `0x449a90`.
- `0x4081a0` `SWAT_FN_ENSURE_MENU_SCREEN` â€” create Menu.dat screen
  (0x98 via `0x4b4890("Menu.dat")`) if absent, register, activate;
  push a `prompt_nosound` prompt screen once (flag +0x1e2).
- `0x408a30`/`0x408ad0` â€” two-string entry ctor (type=5)/dtor pair.
- `0x408b50` `SWAT_FN_DISCONNECT_TO_MENU` â€” STOP_GAME â†’ STATE_ENTER(0)
  â†’ drain screens â†’ SET_MODE â†’ roster reset; LAN drop â†’
  `"run lanlobby_con"`; shows BOOTED / LostServerConn /
  LostGameConn prompt (0x78 alloc â†’ `0x5474c0` â†’ screen push).
- `0x408c90` `SWAT_FN_RETURN_TO_MENU` â€” drain screens, SET_MODE,
  state resolution by roster/mission probes â†’ STATE_ENTER(2/3/13/14)
  or mission reload path (`0x4548f0`, name check at 0x696558).
- `0x409070` `SWAT_FN_BUILD_DEBRIEF_SCREEN` â€” mission-end probes
  (`0x42e1f0/230/250`); picks CareerDebrief / CareerDead /
  CareerLoseDebrief screens by casualty state checks.
- `0x4093f0` `SWAT_FN_POST_MISSION_DISPATCH` (tentative) â€” probes
  mission state; world byte 3/4 â†’ queues a 0x1c command object
  (vptr 0x65d568) via `0x55fe30`, else 0x74 alloc path `0x54c6c0`.

## Batch 20 â€” sweep 0x409680â€“0x40bee0 (smart-string core, name tables, font loader)

- **0x409680** `SWAT_FN_POSTMISSION_ACTOR_MARK` (tentative; only caller
  0x4093f0) â€” iterates actors via `0x430fe0`, matches byte+0xb1c
  against a 0x28-stride table at 0x6952bc, sets +0xa90 flags.
- **Vec8-subobject dtors** (one-liners, vptr step-down + conditional
  free): `0x4098d0` (0x65d4fc), `0x409980` (0x65d4f4), `0x409a30`
  (0x65d4d4), `0x40a9d0` (0x65d5bc); list dtor `0x40a120` (destroys
  ptr-list at [9]/count[0xa], special [0xe] entry, buffer [4]).
- **0x409af0** `SWAT_FN_GROWBUF_SUBCTOR` â€” growbuf member ctor
  (`0x555bd0(param)`, vptr 0x65d4f4); engine ctor calls both
  0x409a90 and this for its two growbuf members.
- **Smart-string core**: **0x409b10** `SWAT_FN_RMSTRING_RESERVE` â€”
  ensure/assign buffer (refcount byte at data[-1], small-string
  â‰¤0x20 inline fast path, mode byte semantics); **0x409c30**
  `SWAT_FN_RMSTRING_ALLOC` â€” rounded-up allocation ((n|0x1f)+2) via
  `0x555a50` + registry `0x409cb0`.
- **0x409d40â€“0x409e00** â€” block of thirteen 5-byte **forwarder
  thunks** (sample 0x409d40 tail-jumps `vtable+0x3c`): UI element
  action forwarders, one per slot. Not individually registered.
- **0x40a0a0** `SWAT_FN_NAME_TABLE_GET2` â€” sibling of 0x40a040 with
  arrays at +0x80/+0x128/+0x1d0; *only caller is again the bullet-hit
  handler* â€” the handler consults two such three-array tables.
- **0x40aa70** `SWAT_FN_NAMETABLE_DTOR` â€” destroys six 21-entry
  string arrays (offsets +0x17â€¦+0x80 dwords) via `0x62a4c7`.
- **0x40a280** `SWAT_FN_ARMOR_FIND_OR_LOAD` â€” BST find in
  ArmorDataTable; on miss, checks `"%s\\armor.dat"` exists (engine+4
  vtbl+0xc), inserts via slot1, re-finds; fallback = default entry
  [0xe]. Caller 0x42dac0.
- **0x40ad20** `SWAT_FN_FONT_TABLE_LOAD` (tentative) â€” huge, poor
  decompile: interns strings, loads font descriptions
  (`"Arial 15pt WHITE Vest"`, `"Hel 11pt Tan inventory"`), calls the
  8.4 KB **0x40bee0** (not decompiled; only caller is 0x40ad20 â€”
  likely the font-table parser body). Font-loader pair, low priority.

## Batch 21 â€” sweep 0x40e000â€“0x40ffd0 (dualobj family, Camos parsers, nested lists)

A family of paired-member classes (vtables 0x65d5f0â€“0x65d734) plus more
section parsers:

- **Dual-object ctor/dtor**: `0x40e000` `SWAT_FN_DUALOBJ_CTOR`
  (vptr chain 0x65d6ccâ†’0x65d65câ†’0x65d5f0, member `0x555bd0(0x14)`,
  radii max via `0x55f4b0` into +0x40/+0x44); dtors `0x40e140`
  (full), `0x40e3b0` (tail), twins `0x40e5c0`/`0x40e670`, and
  `0x40fdf0` (vptr 0x65d734, frees [0] + [6]). All end with
  `0x55fe10(this)` unregister when engine+8 exists.
- **Clone variant** `0x40e420` `SWAT_FN_CLONEABLE_CLONE2` â€” 0x1c-byte
  clone (vptr 0x65d568) with deep-copied buffer; caller 0x40e2f0.
- **Sub-object dtors** (one-liners): `0x40e4f0` (0x65d6c4),
  `0x40f7c0` (0x65d704), `0x40f870` (0x65d6f4); multi-member dtor
  `0x40e960` (vptrs 0x65d6e0/0x65d6f4/0x65d6fc/0x65d704/0x65d70c â†’
  VEC8 base). Buffer release helper `0x40e570`
  (`EM_FREE([+0x10])`, zero +0x10/14/18).
- **Section parsers**: `0x40ebc0` `SWAT_FN_CAMOS_SECTION_PARSE`
  ("Unable to read section 'Camos'": alloc entry â†’ tokenize
  `0x46e880` â†’ validate `0x40f3b0` â†’ push_back `0x555d10` +
  `SWAT_FN_VEC8_PUSH_BACK` node + `0x40f920` BST insert);
  `0x40ee90` `SWAT_FN_CAMOTEX_SECTION_PARSE` (twin, validator
  `0x46dd40`, inline BST insert-or-find).
- **0x40f1a0** `SWAT_FN_WILDCARD_MATCH` (tentative) â€” `*`-wildcard
  matcher expanding a pattern over an entry array, writing match
  indices into objects (+0x20 fields). Caller 0x475700.
- **0x40f330** `SWAT_FN_PICK_RANDOM_BY_BYTE` â€” collect â‰¤100 indices
  whose entry byte+4 equals the key byte, return `rand() % count`
  pick. Caller 0x4396a0 (JoinRoster region â€” random server/player
  pick?).
- **0x40f3b0** `SWAT_FN_BST_REMOVE` â€” BST node removal with child
  transplant (used by Camos parser).
- **0x40f920** `SWAT_FN_BST_INSERT2` â€” BST insert flavor #2 (names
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

## Batch 22 â€” sweep 0x410120â€“0x413470 (campaigns loader, dualobj subclasses)

- **Campaigns**: `0x410e40` `SWAT_FN_CAMPAIGNS_SCAN` (startup caller
  0x4049a0) â€” `_findfirst(".\\campaigns\\*.dat")` loop building the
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
  (engine dtor) â€” member with vptr 0x65d784, sub-object chain
  0x65d73c.
- **0x410c20** `SWAT_FN_NESTEDLIST_APPLY2` (tentative) â€” nested-list
  match + alloc/push of matching entries.
- **0x411d10** `SWAT_FN_ENTRY_PREDICATE` â€” flag-inverted
  `vtable[0]()` boolean (used by CYCLE_SELECTION).
- **0x411d50** `SWAT_FN_STRING_ASSIGN_OR_EMPTY` â€” TEXT_SET(param or
  empty) + release helper.
- **0x411db0** `SWAT_FN_SMARTOBJ_DESTROY` â€” destroy *this via
  slot+4(1) + string release.
- **0x412340** `SWAT_FN_PICK_RANDOM_FILTERED` â€” collect â‰¤100 entries
  passing two predicate helpers (`0x430080`/`0x430010` on +0x1c),
  excluding a given index list, return `rand() % count` pick.
- **0x412480** `SWAT_FN_WEAPON_LINE_PARSE` (tentative) â€” sscanf
  `"%s %s %d %d %d %d %d %s %s %câ€¦"` with bounds (<12, <11, <11,
  <0x29), `"0"`â†’empty normalization, `$`-resolve; error
  `"Invalid parameter"`. Caller 0x411ff0.
- **Dualobj subclasses**: ctor2 `0x4127e0` (vptr 0x65d828, sscanf line
  into +0x40â€¦ fields, STRING_INTERN name), ctor3 `0x413470`
  (0x65d9f0); subclass ctors `0x412f70` (0x65d898), `0x4131f0`
  (0x65d910), `0x413310` (0x65d980) all tail-call ctor2; dtors
  `0x412740`, `0x413020`, and twins `0x4129a0`/`0x413230`/`0x413350`;
  sub-dtors `0x411b20` (0x65d784), `0x411ba0` (0x65d734),
  `0x411c20` (0x65d73c), `0x412690` (0x65d818).
- **0x412de0** `SWAT_FN_SCROLL_CLAMP_ADJUST` (tentative) â€” clamped
  counter += param against `[vtbl+0x68() âˆ’ base]` range.
- **0x4130f0** `SWAT_FN_TIMED_ENTRY_STAMP` â€” find-or-create entry by
  id (+0x24), stamp name (strncpy 0x20) + `timeGetTime()`; if the
  stamp slot is already set, destroy the entry instead (toggle).

## Batch 23 â€” sweep 0x413910â€“0x416f40 (chat/font widgets, dualobj variants)

- **Font singletons Ã—2**: `0x414790`/`0x414910` lazily create (0xa4
  alloc â†’ ctor `0x414a90`) and refresh two global font objects
  (`DAT_006c0fd0`/`DAT_6c0fd4`); reuse path copies metrics from
  param+0x60..0x6c and sscanf-refreshes when param2 set.
  `0x414a90` `SWAT_FN_FONT_CTOR` registers seven fonts via
  `0x431e70` ("Hel 11pt blue general text", "Hel 11pt gold",
  "Hel 11pt gray general text", "Hel 11pt red geâ€¦", â€¦) over member
  base `0x414c80` (vptr 0x65d6cc + `0x55fdb0`). Dtor `0x414cd0`
  clears both globals and releases the font registrations.
  Member ctor helper `0x416d40` (555bd0 + vptr 0x65d6c4), also used
  by the console ctor 0x421040.
- **Chat**: `0x415860` `SWAT_FN_CHAT_APPEND` (tentative) â€” capacity-
  gated line append/tokenize/render into the chat list;
  `0x415ea0` formats `"NET_ME_ENTER_ROOM"` via string resolve +
  append; `0x4168f0` chat refresh/redraw (scroll reset, per-line
  font ensure `0x414a90`, append, cloneable queue `0x55fe30`).
  `0x414540` `SWAT_FN_RING_PUSH` (tentative) â€” 50-slot ring buffer
  push with memmove shift and string release.
- **List layout**: `0x414000` `SWAT_FN_LIST_LAYOUT_DRAW` (tentative)
  â€” iterates 0x128-byte entries at +0xb4 (count +0xc24), SetRect per
  entry, calls entry fn ptrs with color by state flag.
- **Scroll clamps**: `0x4144f0` (field +0x34), `0x415ef0` (field
  +0x6c) â€” same clamp idiom as batch 22's 0x412de0.
- **Dualobj variants**: ctor `0x414270` (vptr 0x65da58, sscanf
  `"%s %d %d %d %d %s"`, STRING_INTERN), dtor `0x414410` (string
  array release); ctor `0x415f30` (vptr 0x65db30, gold font member,
  `"%d %d %d %d %d"` sscanf, 0x101 buffer), dtor `0x4160a0`;
  ctor `0x416f40` (vptr 0x65db98, `0x4778e0` + `0x55f110` init).
  Dtor/sub-dtors: `0x413910` (twin), `0x416d60` (0x65db28),
  `0x416e00` (0x65d908), two-string dtors `0x416e80`.
- **0x4154c0** `SWAT_FN_INI_GET_STRING2` â€” ini getter variant used by
  the Pattern-A post-load hooks (0x42a4a0/0x42a680).

## Batch 24 â€” sweep 0x417000â€“0x41b000 (factory thunks + dualobj6 dtor)

Rizin's analysis missed most functions in 0x417450â€“0x41aab0; Ghidra
walk (containing-procedure probes) recovered them. The range is
dominated by **object factories** at 0x540 stride â€” each is
`alloc(size); return Ctor(ptr)` for a large RM class in
0x5fxxxxâ€“0x61xxxx (products have member ctors and static-init-guarded
named members like `mTimer` / `mSelection`):

| factory | alloc | product ctor |
|---|---|---|
| 0x417850 | 0x8c | 0x5f08b0 (vptr 0x668168, "mTimer") |
| 0x417d90 | 0xf0 | 0x5f5200 |
| 0x4182d0 | 0x48 | 0x5f9890 (vptrs 0x6687f8â€¦) |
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
(dualobj6 teardown: 0x65db98 â†’ â€¦ â†’ 0x65d6cc + unregister),
`0x417400` `SWAT_FN_TWOSTRING_DTOR6` (460f90 Ã—2 + vptr 0x65d56c),
`0x41aab0` `SWAT_FN_MULTI_VPTR_RESET` (sets seven sub-vptrs to
0x65d56c, main vptr 0x65dcdc).

## Batch 25 â€” sweep 0x41b0f0â€“0x41ec80 (world/session, actors, vec helpers)

This range is live game logic (world object at engine+0x4d4):

- **World object**: ctor `0x41b4e0` `SWAT_FN_WORLD_CTOR` (0xc14c,
  vptrs 0x65e140/0x65e22c, `+0x88` u16 = 0x721 â€” port/flags seed),
  dtor `0x41b640`, cleanup parts `0x41b730` (called by STOP_GAME and
  mission-start paths), `0x41b780` `SWAT_FN_MISSION_START_SEQUENCE`
  ("swt_start"/"char_start" loops over string tables), blob attach
  `0x41b950` and join step `0x41bf40` (both UndefinedFunction-named
  gap finds; blob append + list register), blob init wrapper
  `0x41c2b0` (zero buffer fields, chunk 0x80, `SWAT_FN_BLOB_APPEND`).
- **Entity spawn**: twins `0x41ca60`/`0x41cb80` + by-name
  `0x41cca0` â€” alloc 0x88 (`0x4310a0` ctor), create-by-type
  `0x459a30`, unknown type â†’ log "Ignoring unknown entity type %u",
  GameEventSender registration (`0x434780` IS_KIND_OF check,
  `0x42c0a0`, 1000 ms stamp `0x4347c0`). Roster unlink `0x41c9d0`.
- **World tick** `0x41ce10` `SWAT_FN_WORLD_TICK` (tentative) â€” screen
  clear + list release + actor iteration (`0x430fe0`) + vec math.
- **Vec helpers**: `0x41d380` add-scalar, `0x41e950` sub,
  `0x41e980` length (empty decompile â€” ST0 return lost),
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
- `0x41d5d0` `SWAT_FN_GATHER_STRINGS` â€” concatenates list strings
  into global buffers (0x6c1f54/0x6c1754) and publishes via `0x55e690`.
- `0x41d400` `SWAT_FN_MESH_RESOLVE` (tentative) â€” stringâ†’mesh lookup
  (`0x42d810`) + member ctors + create/push.

## Coverage caveat â€” analyzer gaps

Rizin project analysis misses whole regions (notably most of
0x417450â€“0x41aab0 in Batch 24, plus 0x41b950/0x41bf40 in Batch 25);
Ghidra also misses unreferenced entry-adjacent functions. Gap finds
by containing-procedure walk:

- **0x401000** `SWAT_FN_VEC8_SUBCLASS_CTOR` â€” first function in
  `.text` (SEH frame, alloc 0x38, vptr chain 0x65d3b4 â†’ sub-objects
  0x65d3ac/0x65d3a4 â†’ 0x65d390, root index 0xffff, +0x34=1). The ctor
  for the class whose dtor is `SWAT_FN_VEC8_SUBCLASS_DTOR_A`
  (0x402310). No callers â€” likely a static/global initializer
  referenced only from CRT init tables. Neither analyzer created a
  procedure here; found by raw-byte inspection + forced `af`.
- **0x41bf20** `SWAT_FN_SUBOBJ_SCALAR_DTOR_65E234` â€” scalar-deleting
  wrapper for dtor body 0x41bef0 (vptr 0x65e234), missed by Rizin.

Sweep method note: when a range looks sparse in Rizin's `afl`, verify
with a Ghidra containing-procedure walk before concluding it's data.

## Batch 26 â€” sweep 0x41f2f0â€“0x421890 (physics, console object)

- **Collision/LOS**: `0x41fcc0` `SWAT_FN_COLLISION_RESOLVE` ("Limiting
  collision detection recâ€¦" log; self-recursive; radii default
  0x4cbebc20 float bits), sweep `0x41fb60` (per-actor position-delta
  â‰¥0.001 â†’ resolve; byte+0x334==2 capsule test), segment cache
  lookup `0x4200f0` (twin table view of `SWAT_FN_LOS_CACHE_LOOKUP`),
  blend weights `0x4201d0` (complementary pair weights from +0x184
  fields, random tie-break), raymarch steppers `0x420320`/`0x420460`
  (trace-step loop advancing by radiusâˆ’dist+0.001).
- **Vec3 kit**: `0x420b30` add-assign, `0x420b60` scale-out,
  `0x420bc0` distance, `0x420c00` normalize-in-place.
- **Actor physics**: step `0x420590` (trace + normalize + scale +
  random), move variant `0x420c50` (2304.0 teleport threshold â†’
  collision resolve).
- **Console object**: ctor `0x421040` `SWAT_FN_CONSOLE_CTOR` (0x107c:
  font base, 512-entry Ã—4B array construct at +0x20d with elem ctor
  `0x4022d0`/dtor `0x460f90`, members 0x65e440/0x65e438, vptr
  0x65e3d0), dtor `0x421240`, render lines `0x4214a0` (ring list at
  +0x34, scroll offsets +0x828/+0x830, separator draw), key dispatch
  `0x421890` (engine vtbl slots 8/9 callers; table at +0x834 indexed
  by (param3*0x100+param1) â†’ `SWAT_FN_CONSOLE_EXECUTE`).
- **Forwards**: `0x41f2f0` (vtbl+0x24/+0x30 on [+0x7c] + post-check
  `0x439340`/`0x4368e0`), `0x41f350` (vtbl+0x28). Throttled
  dispatcher `0x41fa20` (type 0x58 + time-window gate â†’ `0x433810`
  schedule; same scheduler as `SWAT_FN_TIMED_ACTION`).
- Dtor one-liners: `0x41fab0` (0x65e38c), `0x4211c0` (0x65d784).

## Batch 27 â€” sweep 0x422aa0â€“0x425260 (bindings, string map, UI broadcasts)

- **0x422aa0** `SWAT_FN_EXEC_SCRIPT_FILE` â€” resolves a file via the
  file manager ([engine+4] vtbl+4), missing â†’ `"%s - file not found"`
  console print; else executes each line via `SWAT_FN_CONSOLE_EXECUTE`.
  Callers incl. keymap reset 0x4400a0.
- **0x422e50** `SWAT_FN_BINDING_SET` â€” nameâ†’object table at
  +0x1038/+0x103c: set value (TEXT_SET Ã—2) or destroy entry when
  value empty.
- **String map pair**: `0x4231e0` `SWAT_FN_STRINGMAP_FIND` (search
  +0x1050 keys, miss â†’ insert `0x423260`, return value string from
  parallel +0x1068 list); `0x423260` `SWAT_FN_STRINGMAP_UPSERT`.
- **0x4244b0** `SWAT_FN_LOOKAT_COMPUTE` (tentative) â€” flag-gated
  vec-delta log between engine object +0x3a4 and param fields.
- **0x424c90** `SWAT_FN_OPEN_WITH_SHELL` â€” `ShellExecuteA` in cwd,
  returns success byte.
- **UI broadcasts** over the element list (`this+4` array, `this+8`
  count): `0x424f30` vtbl+0x4c forward-order (frame subtick A);
  `0x424f60` vtbl+0x60 reverse-order (subtick B â€” called from
  FRAME_UPDATE and SCREEN_STACK_OP); short-circuit dispatchers
  `0x424f80` (â†’`0x409d60` mousemove), `0x424fd0` (â†’`0x409da0`),
  `0x425020` (â†’`0x409d90`); two-param broadcasts `0x4250c0`
  (vtbl+0x40, caller engine key slot8), `0x425110` (vtbl+0x44,
  caller slot9), `0x425160` (vtbl+0x48); void broadcasts `0x4251e0`
  (vtbl+0x58), `0x425210` (vtbl+0x54).
- **0x425260** `SWAT_FN_TEXT_LAYOUT` (tentative) â€” string measure/
  layout into a RECT via font metrics (`0x55f520`, `0x568710`).
- Sub-dtors: `0x424e00` (0x65e438); two-string dtors `0x424e80`.

## Batch 28 â€” sweep 0x425780â€“0x4278f0 (file managers, SCI messages)

- **File-manager subsystem** (startup path): `0x427390`
  `SWAT_FN_FILEMGR_BUILD` (caller 0x4049a0) â€” exe-dir path build
  (trailing backslash fix), allocs, opens via `0x4278f0`
  `SWAT_FN_FILEMGR_OPEN` (findfirst `0x62ae5f`, register `0x5688c0`/
  `0x568ae0`), registers dirs via `0x427670`
  `SWAT_FN_REGISTER_SEARCH_DIRS` (strtok on `","`, trim, trailing
  backslash strip; clears + re-adds the search list, then teardown
  calls `0x4075a0`/`0x407710`/`0x55df70`/`0x55e310`).
- **0x426650** `SWAT_FN_SCI_MESSAGE_PARSE` â€” Sierra SCI message-file
  parser: line reader via vtbl+0x28 (2999 chars), state field +0x50
  (EOFâ†’5), formfeed/`"SCI Message Editor"` header skip, per-line
  sscanf into message entries. Caller 0x425ac0. (SWAT 3 dialog text
  uses SCI message resources.)
- **0x425780** `SWAT_FN_COMPOSITE_KEY_FIND` â€” sprintf-composed key
  (`"%s%s%s%s"`) BST lookup returning object + index out-param.
- **0x426ca0** `SWAT_FN_BST_FIND_INDEX` â€” BST find returning u16
  index or âˆ’1 (names at object+4).
- **0x426bc0** `SWAT_FN_DIALOG_LINE_CHECK` (tentative) â€” last-char
  `'!'` test on a name string (dialog priority marker?).
- **0x427140** `SWAT_FN_INDEXED_STRING_COPY` â€” bounded copy of
  list[idx] string to caller buffer.
- **Startup members**: ctor `0x427190` (two `0x555bd0(0x14)` members,
  vptrs 0x65e4a0/0x65e498/0x65e490, root u16 0xffff) â€” called from
  engine-startup 0x4049a0; dtor `0x4272d0`. Ctor `0x426f80`
  (vptr 0x65e488) / dtor `0x427030`.
- **Dtors**: big list dtor `0x425900` (0x65e454 chain, nested list
  `0x55e250` per entry), `0x426ad0` (0x65e480), clear helper
  `0x426b80`, sub-dtors `0x426c20` (0x65e480), `0x426d70` (0x65e468),
  `0x426e60` (0x65e470), two-string dtors `0x426ee0`.
- `0x426f40` (8 bytes) has no Ghidra procedure (mid-function/thunk) â€”
  noted, not registered.

## Batch 29 â€” sweep 0x429290â€“0x42cfb0 (mod applicators, entity list, mission params)

- **Mod-file applicators** (Pattern-B post-loads from Batch 19):
  `0x42a200` ammo, `0x42a260` camo, `0x42a2c0` mpmodels, `0x42a320`
  guns, `0x42a380` skins, `0x42a3e0` effects, `0x42a440` sprites,
  `0x42a7f0` config â€” each walks the mod-source list
  (this+0x38/+0x3c), finds `"mod<file>.dat"` via source vtbl+4, loads
  it into the table (vtbl+8), releases the handle. Pattern-A
  variants `0x42a4a0` (strings) / `0x42a680` (menustrings) use
  `SWAT_FN_INI_GET_STRING2` + `0x46d890`. Generic:
  `0x42ab60` `SWAT_FN_MOD_FILE_APPLY` (filename param).
  Items variant: `0x42a850` â†’ `0x42a8b0` `SWAT_FN_ITEMS_SECTION_PARSE`
  (reads until `Items` header, allocs entries `0x494510`, BST-registers).
- **Entity list** (0x1000-slot pointer array, count at +0x1001
  dwords, mode at +0x1002): ctor `0x42bf50` (vptr 0x65e4e0; world
  ctor builds three), dtor `0x42bfe0`, add `0x42c030` (free-slot or
  append; full â†’ `"Entity list is full"` fatal), set-at `0x42c0a0`,
  remove-at `0x42c0f0`, remove-by-value `0x42c120`, index-of
  `0x42c160`, name-find-from-cursor `0x42c190` (returns entry+0x34
  object), plus per-entry broadcast helpers `0x42c210`
  (gated `0x4711b0`), `0x42c270`, `0x42c2b0`, `0x42c360`, `0x42c3a0`,
  `0x42c3e0`, `0x42c420` (gated `0x4711d0` â†’ `0x431350`), gather
  `0x42c4b0`, two-phase sweep `0x42c2f0` (431450 â†’ ACTOR_SWEEP â†’
  431490).
- **Roster activate/deactivate**: `0x42acc0` (BST index â†’ entry,
  roster+0xc4 = entry, `0x55b2d0(1, entry+0x78)`; miss â†’ NULL +
  `0x55b2d0(1,0)`), `0x42ad40` (deactivate).
- **Params parsers**: `0x42b800` (sscanf `"%s %s %s"`, '(' section
  check, `"invalid parameters"` / `"no parameters sectionâ€¦"` errors),
  `0x42cbb0` (sibling mission-params parse with trim/resolve).
- **Misc**: mission-name matcher `0x429290` ("Mission_Main" compare
  loop; wrapper `0x429470` = GET_FIELD_7F8 + it, callers incl.
  `0x42d830` string resolve), BST numeric insert `0x42b060`
  (short-key compare), find-or-error `0x42c650` (`"%s entry %s not
  found"` â†’ default [9]), indexed getter `0x42b320`, BST find `0x42b260`,
  string-id resolve `0x42b9c0` (tentative), u16Ã—4 init `0x42be30`.
- **0x429490** (3366 bytes, 22k decompile units) exceeded fetch caps â€”
  unmapped, registered tentatively as `SWAT_FN_BIG_FN_429490`.
- Sub-dtors: `0x42ae50` (0x65e4a8), `0x42af00` (0x65e498),
  `0x42af80` (0x65e490), `0x42bdd0` (0x65e4d0), `0x42ce80`
  (0x65e508), `0x42cfb0` (0x65e4f8), `0x42beb0` subclass dtor,
  `0x42bf50`-pair `0x42bfe0` above; two-string dtors `0x42afe0`.

## Batch 30 â€” sweep 0x42d010â€“0x42fda0 (config getters, facades, state predicates, colors)

- **Config value getters** via finder `0x56af20` (key â†’ entry, value
  string at +4, empty sentinel on miss): `0x42d270` string (+found
  out-flag), `0x42d2b0` int, `0x42d300` float, `0x42d360` float
  variant, `0x42d400` multi-out. Plus `0x42d230`/`0x42d250`
  bounds-checked indexed getters.
- **Table facades** (GET_TABLE(); forward): skin `0x42d530`
  (â†’461240) / `0x42d550` (â†’443ca0), char `0x42d570` (â†’443be0),
  direct `0x42d590` (â†’465f10), `0x42d5b0` (â†’443ca0), `0x42d5d0`
  (â†’55e060), bool `0x42d5f0` (â†’465f10 out-flag), datatable-find-ex
  `0x42d630`, `0x42d650` (â†’443ca0); effect `0x42d7f0` (â†’BST find-or-
  default 42b260) / `0x42d810` (â†’indexed getter2 42b320); mapload
  `0x42d970` (â†’443ca0) / `0x42d990` (â†’448400); officer `0x42d9c0`
  (â†’44fea0); sprite `0x42da60` (â†’443be0) / `0x42da80` (â†’443ca0);
  ensure-only `0x42daa0` (ammo) / `0x42dab0` (camo) / `0x42dae0`
  (gun); gun `0x42daf0` (â†’443be0) / `0x42db10` (â†’443ca0); dialog
  `0x42db30` (â†’composite-key find 425780). Armor facade
  `0x42dac0` = GET_ARMOR + FIND_OR_LOAD.
- **Mod-aware table loaders**: `0x42d670` AnimDataTable, `0x42d6f0`
  TransDataTable, `0x42d770` ScriptDataTable, `0x42d9e0`
  ItemDataTable â€” exists-check (`0x433b70`) then create
  (`0x433c30`), `"mod%s"` fallback filename, delegates
  (`0x407c0â€¦` tail truncated in heads).
- **Localized/config getters**: `0x42d860` (MenuStrings resolve +
  TEXT_SET), `0x42d900` (Config float with default).
- **World trace forwards**: `0x42db80`/`0x42dbb0` â†’ world-obj
  ([engine+0x4f4]+0x60) vtbl+0x34/+0x38 (the raymarch steps' traces).
- **State predicates/getters** (engine/roster fields): mode checks
  `0x42e080` (engine+0x244â‰ 3), `0x42e2e0`/`300`/`320`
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
  (â†’5f3120 if +0x14088), `0x42f330` (â†’5f9c00 if +0x1408c);
  client-obj guards (`DAT_006c9888`) `0x42ebb0`, `0x42f740`,
  `0x42f760`, `0x42f780`, `0x42f7a0`, `0x42f7c0`, predicate
  `0x42fbd0`.
- **Files/textures**: exists-or-append-ext `0x42dcc0`, bitmap
  resolver `0x42dd70` (".bmp" append), texture ensure `0x42de30`/
  `0x42dea0`, `CreateTexture %d` maker `0x42def0` (counter
  0x69a690), textured quad `0x42dfa0` (intern + draw).
- **Colors**: enumâ†’name `0x42fd20` (purple/green/yellow/ltblue/
  copper/pstlgreen/ltgrayâ€¦), nameâ†’RGB floats `0x42fda0` (purple â†’
  {0x3f1c28f6, 0x3eeb851f, 1.0}â€¦), actor-state color name
  `0x42fc10` (mode2 + byte+0xd6c==1 â†’ "green"â€¦), color packer
  `0x42f4f0` (bytes from +0xb08 fields â†’ `0x6066660`).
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

## Batch 31 â€” sweep 0x430010â€“0x433fb0 (entity iterators, font/text, table factory)

- **Prefix classifiers**: `0x430010`/`0x430080` â€” 2-char strnicmp
  chains over DAT_0069a868â€¦ returning enum indices (actor/name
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
  `0x55df20`), micro-forwards `0x430450` (â†’55deb0),
  `0x430470` (bool 55df40==0), `0x430490` (â†’55de50), get-or-create
  `0x4304b0` (55df40â†’55de70). Stats bump `0x4304e0` (TraceRay
  counters DAT_6c0d9c/a0/a4 + find `0x55e860`).
- **World forwards**: `0x430620` (guarded TEXT_SET + `0x499d30`),
  `0x4306c0` (â†’55e9a0), getter `0x430720` (world+0xc114), chooser
  `0x430770` (472920 vs 472880 by world presence).
- **Entity base**: ctor `0x4310a0` (0x88, three `0x555bd0(0x14)`
  members vptr 0x65e5b0, main 0x65e5ac), dtors `0x4311e0`
  (0x65e5ac chain) / `0x431160` (0x65e5b8), release `0x4312c0`
  (--[+0xc] â†’ destroy at 0), push-or-add `0x4312f0` (555d10 â†’
  ENTITYLIST_ADD), `0x431320` (push or `0x460c00`).
- **Entity forwards** on [this+0x34] sub-object: `0x4313d0`
  (+0x14 + collect), thunks `0x431420` (+0x18), `0x431430` (+0x1c),
  `0x431440` (+0x28), `0x431490` (+0x24), `0x4316d0` (+0x4c);
  broadcasts over [+0x70] list `0x431450` (+0x1c(â€¦,1) then +0x20),
  `0x431570` (+0x1c(â€¦,0) then +0x44); id==65000 specials
  `0x4314a0`/`0x4315b0` (â†’`0x471110` + refresh), plain `0x4314e0`
  (â†’471110), `0x431500` (â†’471070(p,10,p,3)); dual-path apply
  `0x431350`; target-name set `0x431390` ("TargetName" ini â†’
  strncpy +0x12, vtbl+0x10); timestamped refresh `0x431520`/
  `0x431650` (vtbl+0x40 + timeGetTime stamp +0x38 + collect);
  u16-pair init `0x4316f0`, 4Ã—u16 copy `0x431720`.
- **Data-file loop** `0x4319b0` (tentative; 3000-char line reader
  core), linear name find `0x431b70` (entry+0xc), params parse
  `0x431cb0` (sscanf 4 tokens â†’ `0x44d2a0`).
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
  `0x433f50` ("Loaded game data tables:â€¦"), BST insert `0x433fb0`.
- **Scheduler**: enqueue `0x433810` (timed-action list insert used
  by TIMED_ACTION/THROTTLED_DISPATCH), conditional forwards
  `0x433980` (vtbl+0x18 test â†’ +0xc else fallback obj),
  seq-numbered `0x4339c0`/`0x433a30` (short counter at +100 â†’
  `0x450de0`/`0x44f970`), dual forward `0x433aa0`, can-continue
  `0x433ad0`.
- **Base/sub dtors**: `0x432d20` base ctor tail (65d6cc),
  `0x432de0` subclass dtor (65e5e0: destroy members + 2 releases),
  refcounted setters `0x432ed0` (triple), `0x432f90` (+0x78),
  `0x432fc0` (+0x7c), `0x432ff0` (+0x80); sub-dtors `0x431770`
  (0x65e5b8), `0x4318a0` (0x65e5c0), `0x431df0` (0x65e5d4);
  two-string dtors `0x431c50`, `0x412410`-family.

## Batch 32 â€” sweep 0x4340b0â€“0x436e30 (spawn registry, join entries, gun stats)

- **Node helpers**: ptr getter `0x4340b0` (nodes+idx*8), set
  `0x4340d0` (grow via vtbl+4, store pair, count=max), name/id
  getters `0x434730`/`0x434740`/`0x434750` (+0x12 name), name setter
  `0x434760` (strncpy 0x20), linked-list contains `0x4347c0`,
  conditional destroy `0x4347f0` (type1 â†’ `0x460a60` else roster
  unlink `0x41c9d0`), special-id dispatch `0x4341f0`
  (0xfde9â†’vtbl+0x34, 0xfdeaâ†’vtbl+0x3c), log helper `0x434160`
  ("Client %s" / "Server entity %s: %s").
- **Spawn-class registry**: init `0x4342e0` (one-time DAT_6c3878
  guard; fills table at 0x69a93c with ctor/name pairs incl.
  "trigger"), count-walk `0x4345a0` (collect â‰¤100 via vtbl+4 chain).
- **JoinPlayer/entry**: reset `0x4351e0`, ctor `0x435430`, dtor
  `0x4354b0`, configure `0x435b10`, assign-from-packet `0x435db0`,
  copy-assign `0x435ee0`, big apply `0x435580`, big setter
  `0x435210`. Roster-entry dtor `0x436c30`, reset `0x436e30`.
- **Gun stat setters** (GunDataTable `0x443ca0` lookups, type==2
  field pair +0x30/+0x40 vs +0x2c/+0x3c): select A `0x436070`
  (store +0x40, clamp-apply via `0x436100`/`0x4361b0`), select B
  `0x436260` (store +0x46, via `0x4362f0`/`0x4363a0`); dimension
  setters `0x436450` (w: clamp 1..0x13, partner sum â‰¤0x14),
  `0x4364d0` (clamp 1..10), `0x436530` (h); apply-to-entry
  `0x4365b0` (MPModel table index â†’ fields by roster mode);
  camo setter `0x436840` (index â†’ CamoDataTable name TEXT_SET).
- **Refcounted setters**: `0x4368b0` (+0x28), `0x4368e0` (+0x2c),
  `0x436910` (+0x30), `0x436940` (+0x34) â€” release/addref pattern.
- **Buffer copy** `0x436970` (count<<5 alloc + memcpy from param+0x50),
  string find in 0x20-stride buffer `0x4369c0`.
- **0x4349a0** (2107 B) â€” big unmapped function between IS_KIND_OF
  and the entry setters; registered tentatively.
- Global destroy `0x434980` (DAT_6c3abc vtbl[0](1) + zero).

## Batch 33 â€” sweep 0x4371e0â€“0x439d90 (roster entries, briefing, screens)

- **Roster entry ops**: copy-from-packet `0x4371e0` (10-dword block +
  2 TEXT_SETs, adjusted u8/u16 fields), apply-from-packet
  `0x4377e0` (ushort packet: 3 strings, flag bytes/bits, mod-list
  `0x437510`, blob `0x438500`, sublist rebuild `0x4376a0`),
  copy `0x437d10` (entry copy incl. sublist via JOINENTRY_COPY),
  set-current `0x437380` (entry+0x304 from param[4], buffer rebuild),
  create-from-packet `0x4396a0` (alloc 100 â†’ JOINENTRY_CTOR, packet
  field getters `0x470890`/`0x452180`/`0x4523e0`, configure
  `0x435b10`), register `0x439490` (push + index store +
  GUN_APPLY_ENTRY + net refresh), unregister `0x439540` (destroy +
  slot âˆ’1 + reselect first-flagged), remove+destroy `0x439a60`,
  set-field `0x439be0` (mode-based gun apply), activate-by-index
  `0x439d90` (current DAT_6ca708 switch), sweep `0x437970`, prune
  `0x437c20` (remove flagged, rebuild counts, refresh).
- **Validate-all** `0x4374d0` (every +0x58 entry passes
  `0x4476e0`), sublist rebuild `0x4376a0` (free buffer, per-entry
  alloc+configure+push, 0x22 stride).
- **Mission init** `0x437f00` (tentative) â€” sets +0x104 index,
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
  `0x465800` send) â€” net command packet builders.
- **Ini getter III** `0x439240` (this-string + param2 lookup).
- Conditional text/forward `0x438720`, entry init2 `0x438750`
  (TEXT_SET + sublist rebuild from +0x80/+0x84).

## Batch 33 â€” sweep 0x4371e0â€“0x43bac0 (roster slots, clamps, packet build)

- **Slot pickers/validators**: slot picker `0x43a320` (mode 0/2 scan
  0..9 or 5..9), team-count recompute `0x43a380` (slots with
  byte+0x56==0; net refresh on change), slot label `0x43a440`
  ("OPS_SLOT_AI" localized fallback).
- **Entry queries by slot** (entry+0xc key): exists `0x43a750`,
  mpmodel object `0x43a790`/`0x43a800` (via u16+0x52),
  name `0x43a860`, camo object `0x43a8b0` (via u16+0x54), field+4
  w/ fallback `0x43a920`, field+8 `0x43a970`, stats copy-out
  `0x43a690` (8 u16 fields +0x40â€¦), screen name `0x43a9b0`
  (GET_FIELD_7FC table). Subtype label `0x43a4e0`
  ("OPS_GAMESUBTYPE_SCENARIO"/"STANDARD").
- **Sync sweep** `0x43aa00` (actor iterator + roster-mode checks).
- **Bitfield unpack** `0x43acd0` ([this+0x2fc] â†’ 4 flag bytes).
- **Paired clamp adjusters** (fields +0xf0/+0xf4, sum â‰¤ 0x1e via core
  `0x43ae00`): `0x43ad10`, `0x43ae50`, `0x43af40` (negate-toggle),
  `0x43afd0`, `0x43b0c0`, `0x43b1b0` (negate). Single-field clamps:
  +0xf8 setter/inc/dec/negate (`0x43b240`â€“`0x43b2f0`, range
  0..0x78), +0x100 Â±1 (`0x43b330`/`0x43b360`, 0..100),
  +0xe0 inc/dec w/ wraps (`0x43b390`/`0x43b3c0`).
- **Mode setter** `0x43b4a0`: [this+0x44]=param; mode 0 â†’ clear via
  `0x437f00(-2)` unless `0x42e250`, modes 1â€“3 â†’ `0x437f00(-1)`,
  mode 3 â†’ [+0xe0]=1. Mode validator `0x43b400`, gun-validity
  `0x43b450`, find-with-fallback `0x43b500`.
- **Packet pack/unpack**: entryâ†’packet fields `0x43b590`,
  entryâ†’this copy `0x43b660` (3 strncpy + fields via `0x43b590`),
  roster packet build `0x43b910` (type word **0xc** â€” matches
  FIND_OR_CREATE's packet type â€” 3 strings, byte diffs), apply
  wrapper `0x43ba70` (u16 tag or 0x7fff sentinel).
- **0x43bac0** (5825 B, 33k decompile units) â€” unmapped, registered
  tentatively.

## Batch 34 â€” sweep 0x43d190â€“0x43ee60 (name dispatch, roster purge, layouts)

- **Nameâ†’handler dispatch** `0x43d280` `SWAT_FN_NAME_DISPATCH` â€”
  linear search over stacked {name, fn} pairs ("status"â†’0x43d3f0,
  "scene"â†’0x43d490, "players"â†’0x43d4c0, â€¦), registers via
  `0x483fe0` on match.
- **Roster purge** `0x43e160` â€” with net client present
  (`DAT_006c9268`), removes entries whose sub-object fails the
  `vtbl+0x10(client)` test (unregister `0x555f30`, pair-release
  `0x43d940`, free), then roster-entry dtor sweep
  (`0x436c30` + `0x43f410`).
- **List removals**: by-id `0x43d730` (entry+8 match â†’ unregister +
  pair-release + free), by-field[2] `0x43d960` (twin), member-pair
  release `0x43d940`, current-index clear `0x43ee60`
  (idx at +0x30, list +0xc3c, high-water +0x38 adjust).
- **Layout draw variant** `0x43e760` â€” entries at +0xc0 (count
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

## Batch 35 â€” sweep 0x43f0c0â€“0x441210 (roster removal, preferences UI)

- **Roster removals**: by-id `0x43f0c0` (entry+0x78 match â†’ list
  remove-at `0x555f90` + entry dtor + current-index adjust),
  set-current-if-exists `0x43f150`, purge-by-id `0x43f1a0`
  (unregister + pair-release + free), find-or-remove-by-name
  `0x43f330` (strcmp entry+0x40), stale purge `0x43f410`
  (zero-flag entries â†’ remove-by-id via `0x43d730` with id fallback
  +0x78â†’+0x7c, else `0x438720`).
- **Packet type 0x6d handler** `0x43f660` â€” version check
  ("Ignoring invalid game version %r", expected 0x6d), find-or-create
  entry by id (alloc 0x374 â†’ JOIN_ROSTER_ENTRY_CTOR â†’ push â†’
  register `0x483fe0`), apply READ_MISSION.
- **Video/preferences apply chain**: mode apply `0x440420`
  (KEYMAP_APPLY-named `0x4401e0` + engine mode fields), adjusters
  `0x440520`/`0x4407a0` (switch: resolution cycle, adapter cycle,
  mode cycle 0..2, value Â±5 clamp 0..100), resolution picker
  `0x440a20` (mode table at engine+0x3d0, fallback 640Ã—480),
  adapter cycler `0x440af0` (state 1/2/3 + VIDEO_INIT re-call).
- **Preference labels** dispatcher `0x440bd0` (category switch â†’
  label getters): resolution `0x440d40` ("%d X %d"), adapter
  `0x440d90` ("pref_adapter_software" / engine fields), detail
  `0x440e10` (low/med/high), numerics `0x440e60`/`0x440eb0`/
  `0x440f00` (fields +0x14/+0x18/+0x1c), difficulty `0x440f50`
  (easy/med/hard), blood `0x440fa0`, invert-mouse `0x440fe0`,
  field+0x13c `0x441020`, float `0x441070` (__ftol), milliseconds
  `0x4410d0`/`0x441130` (+0x148/+0x14c), dual-table string
  `0x441190`. String resetter `0x440d20`.
- **Keybind capture** `0x43fe30` â€” key-code switch (digits/TAB/
  special-cased), name lookup via engine+0x734 table, bind via
  `SWAT_FN_CFG_SET_BUCKET` (0x422a20) + apply `0x4401e0`.
- **Ctor/dtor tails**: dualobj ctor4 tail `0x43f4d0`
  (`0x43d9c0(30000, 3000, â€¦)` + vptr 0x65e7e4), subclass dtor
  `0x43f520` (65e76c chain, clears DAT_6c3ac0), member ctor
  `0x43f930` (startup; member vptr 0x65e878), dtor `0x43fc20`
  (array destroy 0x32 elems + string releases), sub-dtor
  `0x43f7d0` (0x65e7dc), indexed getter `0x43fe20`.
- **0x441210** (3765 B, 31k units) â€” the config apply/persist giant
  called from the engine ctor (adapter-name apply); unmapped,
  registered tentatively.

## Batch 36 â€” sweep 0x4425d0â€“0x444fe0 (MP profiles, gun picks, parsers)

- **MP officer profiles** (mpofc.dat): loader `0x4425d0`
  (fopen "mpofc.dat", line loop, tokenize, TEXT_SET fields, alloc
  entries via `0x4436f0`), defaults `0x442f60` (random
  DfltFirstName/DfltLastName/DfltNickName via `0x470890` ranges +
  localized lookup), apply/defaults `0x442cb0` (empty nick â†’
  generated "DfltNickName %d"), ensure `0x443350` (empty list â†’
  defaults + 0x40 profile alloc + push_back).
- **Current profile**: getter `0x442e60` (local embedded profile at
  +0x1c0 when roster inactive), set-by-ptr `0x442eb0`, set-by-index
  `0x442f20` (both TEXT_SET the profile name at +8).
- **Profile names table** (50Ã—16B at this+0x154): load `0x4430a0`
  (destroy old array, construct 50, file read), field setters
  triplet `0x443170`/`0x4431b0`/`0x4431f0`, field set `0x443230`
  (+0xc), getters `0x443260` (+0), `0x4432a0` (+4), `0x4432e0` (+8),
  `0x443320` (+0xc) â€” all indexed `(idx*10+sub)*0x10`, sub<10.
- **Name fallbacks** `0x4435c0` (empty field â†’ `"0"` sentinel
  DAT_694d7c), line parser `0x4436f0` (4 tokens + `"%d %d"` sscanf).
- **Random gun picks**: weighted `0x444280` (rand%20 bucket table
  8â€“16 when param set; else uniform over â‰¤100 gun indices),
  filtered `0x444470` (entries with +0xc==0, gun table).
- **Parsers**: paren float-list `0x444cc0` ("()" â†’ flag 0, else
  atof fields +0x88/+0x8câ€¦), ammo format `0x444e70`
  ("invalid ammo format"; "()" â†’ {-1,0,0}), token-chain validator
  `0x444660` (10Ã— chained `0x46e880` checks).
- **Finds**: BST find-or-error `0x443be0` (nameâ†’obj + idx out),
  indexed getter w/ default `0x443ca0`, BST find-or-create
  `0x4440f0` (`0x621ef0`/`0x6205f0`/`0x621340` path helpers).
- **Gun name by index** `0x444fe0` ("<unknown>" fallback).
- Struct reset `0x444590` (self-ref at +0x2b), twostring dtor
  `0x4445c0` (7 releases), sub-dtor `0x4439e0` (0x65e878).

## Batch 37 â€” sweep 0x445020â€“0x447ff0 (startup subsystems, Lines3D, parsers)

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
  countÃ—0xc + memcpy + `0x56b9c0` finalize), sub-dtors `0x4471f0`
  (0x65e944) / `0x447270` (0x65e94c).
- **BST finds**: gun-table find-or-error `0x445020` (idx out-param,
  "entry %s not found" log), find-or-error twin `0x447640`,
  find-object `0x4476e0`, gun validity `0x4450e0` (entry+0xc==0),
  BST insert `0x446970` (names at obj+8).
- **Parsers**: big officer-item line `0x4459e0` (13Ã—300 token
  buffers, sscanf â€” tentative), officer-item format `0x447e60`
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

## Batch 38 â€” sweep 0x448190â€“0x44ad50 (BST core, screen modes, big dispatcher)

- **BST core** `0x448d90` `SWAT_FN_BST_FIND` â€” root `*this` (u16),
  nodes at `[this+4]`, objects at `[this+0xe]` (dword-scaled),
  names via object-first-dword; returns index or âˆ’1. Wrappers:
  `0x448400` find+object (idx out-param), `0x448440`
  find-or-log (`"%s entry %s not found"`), count-by-name `0x4484e0`.
- **Screen mode switch** `0x4498a0` â€” [this+0x34]=param; param1:
  activate sub-screen at +0x40 (vtbl+0x58); param2: `SET_MODE(800,
  600, 0, 0)` + activate +0x48 screen; param3: flag +0x4c=1 +
  `SET_MODE(cfgW, cfgH, 1, 0)` + mission-start sequence.
- **Gamma/brightness setter** `0x449970` (tentative) â€” scaled value
  recompute on sub-object +0x44, present call unless value==100.
- **Big command dispatcher** `0x449a90` (2353 B) â€” localized-string
  + ini-get + computed-value (`0x44a3d0` = (aÂ·b)/c+d) command
  handling; unmapped in detail.
- **Actor activate** `0x44a580` â€” roster find, byte+0x56 gate,
  random packet send (`0x470890`/`0x452180`), first-flagged getter.
- **Stop-and-restart** `0x44a780` â€” screen deactivate, cloneable
  queue packet (`0x55fe30`), STOP_GAME, STATE_ENTER(0).
- **Profile refresh** `0x449620` â€” if tables unloaded: roster name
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
  `0x449a50` (â†’ `0x44bac0`/`0x44bbc0`, next sweep), flag setter
  `0x449a80` ([this+0x50]=1), name resolver `0x4499c0`
  (FIND_BY_FIELD_C â†’ empty if byte+0x56 set, else table string).

## Batch 39 â€” sweep 0x44b740â€“0x44de80 (stream deserialize, objective checks)

- **Profile apply** `0x44b740` â€” clear refs at +0x48/+0x4c
  (`0x55deb0`), queue cloneable packet (0x1c, vptr 0x65d568) from
  [this+0x34], profile refresh (0x449620).
- **Ctor/dtor** `0x44b800` (vptr 0x65eb8c, 10-elem array construct,
  name obj at +0xc) / `0x44b940`; entry field setter `0x44ba40`
  (conditional fields, localized TEXT_SET, scaled recompute +
  vtbl+0x60 refresh + present unless 100).
- **Static type tables**: lookup twins `0x44bac0` (table at
  0x69c718) / `0x44bbc0` (0x69c788) â€” 16-byte records keyed by id,
  param3 selects value column, tag 3/6 stored at +0x9c, localized
  name TEXT_SET + strncpy into slot.
- **Ctor/dtor pair** `0x44c130` (mission-active inverted flag into
  `0x536350`, vptr 0x65ebf8, 10-entry zero block) / `0x44c1c0`.
- **Stream format**: read-validate `0x44ccc0` (count header +
  per-entry `0x44d330` deserialize + 0xc4-byte records), read
  entries `0x44cd50` (count via vtbl+0x14, alloc 0x2c entries,
  `0x44d420` deserialize, BST register, push_back), deserialize
  `0x44d330` / serialize `0x44d3b0` (field block +0x64â€¦+0x88 with
  TEXT_SET name), record reader `0x44d420` (0xc4-byte read).
- **File loader** `0x44c920` â€” open via file manager, line loop,
  tokenize, alloc entries, parse `0x44d050`, apply `0x44d4d0`,
  register `0x44d910`, push_back + VEC8_PUSH_BACK.
- **Line parser** `0x44d050` â€” sscanf `"%s %s %s %d %s"`, name-table
  lookup (pairs at 0x69cc54), secondary parses `0x44d7a0`/`0x44d890`.
  Nameâ†”value tables: `0x44d2a0` (find value in 0x69cb6c table),
  `0x44d2e0` (indexâ†’name), `0x44d2f0` (find in 0x69cc54 table).
- **Objective check** `0x44d4d0` â€” roster-active gated: type 1/2
  requires name "suspect" else fatal-style log
  "ARREST_NEUTRALIZE objective mustâ€¦", then mission-object scan.
- **Actor counters**: `0x44d7a0` (iterator 4307e0, kind byte+0xb30==3
  with +0x8a8/+0x8bc flags), trigger-flag count `0x44d890`
  (u16+0x43c & 0x400 via "Trigger" iterator `0x430790`).
- **BST core variant** `0x44d910` (find returning index, param2
  mode) + wrappers `0x44c880` (findâ†’object) / `0x44c8b0`
  (TEXT_SET + find). BST insert `0x44db10` (obj+0xe names).
- **Pair comparator** `0x44dc20` (strcmp then int tiebreak â€” qsort
  comparator for {string,int} pairs).
- Reset pair `0x44cf90`/`0x44d000`; sub-dtors `0x44dab0`
  (0x65eca4), subclass dtors `0x44dca0` (0x65ec90 chain),
  `0x44de80` (0x65ecb4 chain).

## Batch 40 â€” sweep 0x44f000â€“0x451fd0 (wheel payloads, big buffer, loadout tables)

- **Wheel net payloads**: `0x44f3d0` (build packet from `0x472780`
  4-arg init: `0x431720` + `0x44ec90(9, â€¦, 8, â€¦)` + per-entry
  append), `0x44f590` (variant: `0x44fc00` buffer writes + `-1`
  marker), dispatched by `0x44f130`/`0x44f170`; `0x44f970`
  (`0x450de0` send wrapper w/ 0x65e38c member), `0x44f7d0`
  (blob-buffer ctor).
- **Big growable buffer** `0x44fc00` `SWAT_FN_BIGBUF_WRITE` â€”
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
  arrays via `0x62a5a5(â€¦,0x5b5940)`), `0x451430` dtor,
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

## Batch 41 â€” sweep 0x452120â€“0x454ff0 (loadout UI slot meta, menu flow)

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
  `0x4529b0` set row, `0x4529e0` reverse-map 0x4e..0x55 â†’ 0x45..0x48.
- **Slot swap** `0x452960` (two 0x44+ slots exchange via resolve).
- **Wheel-entry string classify** `0x452b40` (strcmp chain â†’ RM_OPTIONS
  table).
- **Menu screen helpers**: `0x452c70` return +0x10 (mission name),
  `0x452c80` store +0xc, `0x452c90`/`0x452cb0` pair set/get
  +0x34/+0x38 (two columns), `0x452cd0` copy column string,
  `0x452d10`/`0x452d80` column index next/prev with count wrap.
- **Entry active flag / model dims**: `0x452e00` (+0x70 of entry),
  `0x452e30` per-slot 0x38-stride field get, `0x452e60`/`0x452e90`
  rotate 0..3, `0x452ec0` ring copy, `0x452f60` field selector
  (case 6/7/8/9 â†’ dims at +4/+8/+0xcâ€¦), setters `0x452f30`,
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
  slotâ†’screen coords pair.

## Batch 42 â€” sweep 0x455770â€“0x457e90 (weapons/loadout stats, leadership)

- **Element table finders**: by id `0x455770` (+8), by name
  `0x4557b0` (strcmp).
- **Stat aggregation** `0x4559a0` (big switch: field id â†’ table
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
- **Leadership stats** `0x4576d0`/`0x457730` â€” ini-backed init of
  five stats ("Leadership_Init_Surv/Force/Respect/Rescue") with
  lazy recompute guard and `__ftol`.
- **Slot element snapshot** `0x455f40` (copy 4 dwords to +0xb14,
  realloc pair array +0xb18) and dump `0x455fd0` (per-element pack
  into fresh array); `0x456860` calls the font-table loader
  `0x40ad20` with the snapshot.

## Batch 43 â€” sweep 0x455000â€“0x45b000 (plugin registry, game-rule tables)

- **Plugin registry** (global 0x6c3c54, count `DAT_006c3f74`):
  `0x459b10` register (log "Registering plugin type %d class %s" to
  the debugger, cap 200, dispatch vtbl+4 then vtbl[0] per registered
  plugin), `0x459bb0` dump ("Loaded plugins: %d", class-type labels
  entity/data_table/effect/charitem/unknown), `0x459c50`
  find-by(type,class) â†’ plugin+0x10 or 0.
- **Game-rule table object** (vptr 0x65ed7c; the table whose entries
  feed batches 41â€“42): ctor `0x459da0` parses its ini file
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

## Batch 44 â€” sweep 0x45b040â€“0x45dce0 (deathmatch scoring, entity factories)

- **Deathmatch score config** (ini getters `0x42d8b0`): init-A
  `0x45b040` (+0x118â€¦+0x128: EnemyKill=1, FriendlyKill=-1,
  UnarmedKill=-1, Capture=2, Death=-1), init-B `0x45baf0`
  (+0x28â€¦+0x38 same keys), ctor `0x45b740` (vptr 0x65edb0,
  inline copies of the same ini reads).
- **Random spawn-point pick** `0x45b250` (static string guard,
  list[param] â†’ random element of entry's list).
- **Entity factory family** (vptr 0x65edb0/0x65edb8/0x65edc0):
  ctor `0x45b7f0` (members 0x60/0x48 vptr 0x65edc0, 0x30 vptr
  0x65edb8, `0x45e360`), dtor `0x45b980`, spawn builders
  `0x45b2e0`/`0x45b540` (alloc entries via `0x45e320`, vptr
  0x65e440, push_back), region log `0x45b0b0` ("Origin (%f,%f,%f)"
  / "Angle %f" formats).
- **Actor descriptor ctor** `0x45be10` (0x12c alloc, five member
  ctors `0x45e340/440/570` via CALL_N_TIMES `0x401f40`, deathmatch
  scores `0x45b040`, big script parse `0x45a5c0`).
- **Spawn-table build** `0x45bb50` (big: parse tables, `0x469ba0â€¦`).
- **Name-linked list** `0x45bfe0` (find by name chain, set +0x1c).
- **Big functions (tentative)**: `0x45c060` (entry create), `0x45c2b0`
  (6k units), `0x45c830` (rebuild list + deathmatch init), `0x45c9e0`
  (actor spawn big), `0x45cd00`, `0x45ceb0`, `0x45d210` (6.3k),
  `0x45d720`, `0x45da00` (4.2k), `0x45dce0` (6.3k, entity create
  from params).
- Small: `0x45bad0` indexed getter (+0x1c list), `0x45c7c0` init
  9999999 triple, `0x45c7e0` init {-1}, `0x45c800` index*0x3a0 +
  base.

## Batch 45 â€” sweep 0x45e000â€“0x460f90 (server object, entry-list helpers)

- **Server object** (0x140dc, engine+0x4d8; ctor `0x45ed70`, dtor
  `0x45ef80`): `0x45f140` `SWAT_FN_SERVER_START` (log "Server
  started", seed init, `0x407410` dispatch, actor/timer setup,
  `0x42c160` entity lookups); `0x45fb30` server per-frame (stat
  gather `0x4560e0`, snapshots `0x455fd0`/`0x455f40`);
  `0x460d70` (snapshot send via `0x41fa20` type 0x19/â€¦) plus
  wrappers `0x460e20` (type 0x19 loop), `0x460740`/`0x4606d0`/
  `0x460080` (type dispatch loops over `[+0x140d0]` player list).
- **Entry-list helpers** (player list at +0x140d0): find-by-id
  `0x4607a0`, forward `0x4607e0` (to 0x41f2f0), `0x460840` (to
  0x41f350), destroy-entry `0x460890`, score get `0x460bb0`,
  add-if-absent `0x460a60` (entity list + 1000ms stamp),
  `0x460c00` (add when +0x84==0), `0x460c30` (create actor for
  client, log "Client %d does not haveâ€¦").
- **Critter actor finders**: `0x460b20` (surfaceâ†’actor via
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
- **0x460f90** `SWAT_FN_RMTEXT_RELEASE` `{ EM_FREE(*this) }` â€”
  partner of `SWAT_FN_TEXT_SET` (RMText release).

## Batch 46 â€” sweep 0x461010â€“0x463f20 (net client object, WSA errors)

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
  formatter** (switch over WSAGetLastError codes â†’ human strings,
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

## Batch 47 â€” sweep 0x464050â€“0x466fb0 (WON sockets, smart-string ops)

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
- `0x466fb0` (5 bytes) has no Ghidra procedure (thunk) â€” noted.

## Batch 48 â€” sweep 0x467030â€“0x469e30 (sprite3D / viewport widgets)

A family of renderer widgets built on a shared base `0x467180`
("sprite3D" registered via `0x56b930`, vptr 0x65f10c, sprites from
`GET_SPRITE_TABLE(param)`):

- Base `0x467180`, and many subclasses that each install their own
  vptr and then step down through the shared chain
  `0x65e94c`/`0x65e944` â†’ `0x65e924` (the dtor pattern at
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
  `0x562ff0`), worldâ†’screen `0x468490` (12-dword transform copy,
  project, `0x564510`), draw-with-camera `0x468800` (orient,
  project, `0x56ca30`).
- Vec add `0x469ce0`; widescreen/aspect setter `0x467350`.
- Sub-dtors: `0x467030` (0x65f0f4), `0x4670e0` (0x65f0e0 chain),
  `0x469d30` (0x65f3bc).

## Batch 49 â€” sweep 0x46a000â€“0x46cfd0 (vec math, line tables, sprite cache)

- **Vec math kit**: dot `0x46a0b0`, billboard orient `0x46a190`
  (same idiom as `0x467790`), matrixÂ·vec `0x46a8b0` (12-dword
  matrix), bbox include `0x46afd0` (min/max 6 floats),
  floatâ†’global rounded int `0x46b050` (DAT_006cc254),
  cross product `0x46b060`, vec add `0x469ce0` (batch 48).
- **Sprite3D subclass** `0x46a410` (vptr 0x65f41c, 3Ã—2 twelve-dword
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
  parser (12 token buffers â†’ `0x46bd10`), `0x46bd10` texture ensure/
  create (checks engine+0x388, `0x5667a0`/`0x566860`).
- **String-keyed BST helpers**: find-by-name `0x46caa0` ([+8] root,
  numeric compare), `0x46cb60` ([+0xc] root, signed compare),
  `0x46cc20` ([+4] root), `0x46ccb0` ([+0] root), indexed string
  getters `0x46cd40` / `0x46cd70` (via +0x1c table, +0x20 count),
  BST insert `0x46cda0` (names at entry+8).
- Sub-dtor `0x46bec0` (0x65f494), `0x46cfd0` (0x65f4b4).

## Batch 50 â€” sweep 0x46d000â€“0x46fdb0 (string toolkit, trace dispatch)

- **String toolkit** (used across the exe): token-aware table find
  `0x46d280` (split via 0x46dd40, then BST; callers 0x42d860
  localized, 0x42d900 config), BST find by name `0x46dd40`,
  BST insert `0x46d890` (alloc + TEXT_SET name), indexed string
  getter `0x46d470`, standard BST find `0x46d3e0`.
  - multiline text parse `0x46db10` ("Error reading multiline text",
    `[tag]` lines until terminator, escape-expand `0x46dc90`
    (char-pair table â†’ control chars)).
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
  (normalize â†’ `0x46fa90`), trace core `0x46fa90`, path-segment
  find `0x46fdb0` (BST find + node ptr â†’ float10).

## Batch 51 â€” sweep 0x470000â€“0x472fd0 (entity iterators, entity base, 3D draw)

- **Entity iterators** (the core of every actor walk): four next-fns
  over the four entity lists, each `entity = list[idx++]` until past
  count: `0x472830` server players ([engine+0x4d8]+0x34/0x4034),
  `0x472880` server actors (+0x4040/0x8040), `0x4728d0` world
  entries ([engine+0x4d4]+0x90/0x4090), `0x472920` world actors
  (+0x409c/0x809c). Lookups: by u16 id pair `0x472780`
  (count at +0x4004), world entry by short id `0x4727f0`
  (â†’ +0x34), lookup+log `0x472970`.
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
  `0x472b10` epsilon compare (|[+0x10] âˆ’ x| < eps),
  `0x4724f0` clamp index +0x18, `0x471ac0` set member + float.
- **Type-stream parser** `0x471110` (u16 pairs until -1; bounds check
  logs "Client server variable types outâ€¦"), list broadcast
  `0x471070` (per-entry conditional vtbl â†’ `0x44efc0`), array ctor
  `0x4712e0` (0x400 Ã— 0x14 elements).
- **3D draw**: `0x471af0` dispatch (camo table â†’ big draw), `0x471b40`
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

## Batch 52 â€” sweep 0x473000â€“0x475f50 (sub-object wrappers, model object)

- **Sub-object wrappers** on `[this+0x10]` (a model-ish object with
  type dword at +8): `0x473000` forward `0x570da0`, `0x473120`
  forward `0x571040`, `0x473140` flag `|= 4` at +0xc; vec getters
  `0x473020` (+0x10), `0x473060` (+0x28), `0x4730a0` (+0x1c when
  type 1), float `0x4730e0` (+0x54 when type 1), type predicate
  `0x473100`, `0x4732a0` set +0x84, `0x4732b0` PTR get.
- **Matrix helper forwards** (to `0x562a40`â€¦`0x562ca0`):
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
  - `0x474be0` select by table find (`0x42d530`) â†’ `0x474c20`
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
  **0x473bb0** (latest timer by game time, sentinel âˆ’4.0),
  **0x473c90** (copy from param), **0x473f40** (add with clamp),
  **0x4735d0** (copy â‰¤100 entries) registered by role.
- **0x474710** (1,037,758 bytes) is an analysis-merged blob spanning
  the rest of the section (same artifact class as earlier giant
  spans) â€” not a real function; registered as a blob marker only.

## Batch 53 â€” sweep 0x476000â€“0x477f40 (model slot ops, widget controller)

- **Model object slot ops** (`[this+0x10]` model, current slot
  `[+0x28]`, entries `[+0x10+idx*4]`): float get `0x476000`
  (entry+0x64), slot ptr `0x476030` (âˆ’1 = current), first actor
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
  mask, `0x4776b0` enable (â†’467540), `0x4776d0` stop flag2
  (â†’4675b0), `0x477710` stop flag1 (â†’467580), `0x477730` set +0x88,
  `0x477750` scale (â†’467350), `0x477770` +0x78, `0x477780`/`0x4777a0`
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

## Batch 54 â€” sweep 0x478000â€“0x47b000 (WON.net client object, message senders)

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
  ensure `0x47ab40` (alloc 0x1c8 â†’ ctor â†’ vtbl+0x14), destroy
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

## Batch 55 â€” sweep 0x47b000â€“0x47e000 (WON UI screens, connection timeout)

Again a Rizin-sparse WON region: 22 listed, 11 recovered by Ghidra walk.

- **WON client/session class chain** around vptr 0x65faa8/0x65fa7c:
  base tail `0x47b070`, dtor `0x47b150` (+scalar `0x47b130`), WON
  client dtor `0x47b1e0` (+scalar `0x47b360`), big dtor `0x47b3e0`
  (+scalar `0x47b3c0`), timer-member init `0x47b2d0` (0x30 alloc â†’
  `SWAT_FN_TIMER_GLOBAL_SET`), global release `0x47b340` /
  `0x47b380` (stops two members' vtbl+0x18).
- **Connection timeout** `0x47be20`: in state 6, if `[+0x150]`
  timestamp is older than 240000 ms â†’ `0x480b50` on both members.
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

## Batch 56 â€” sweep 0x47e000â€“0x481000 (WON connection/session internals)

WON networking again: 26 listed by Rizin, 4 more recovered by walk.

- Refcount release `0x47e0d0` ([+0x5c]); dtor chain
  `0x47e170` (+scalar `0x47e150`); WON client ctor #2 `0x47f0a0`
  (reuses 0x4493c0 base, vptr 0x65faa8, members 0x65fbâ€¦); big dtor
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
  `0x4806c0`, `0x4808d0`, `0x480b50`, `0x480c10`, `0x480e40` â€”
  WON session/connection protocol functions whose exact roles need
  targeted follow-ups (notably they cluster around the WON client at
  `DAT_006c9268` and the socket object at +0x80).

## Batch 57 â€” sweep 0x481000â€“0x484000 (WON chat/join/create screens)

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
- `0x482ae0` set game info (names TEXT_SETÃ—2, +0xac, u16 id +0xd4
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

## Batch 58 â€” sweep 0x484000â€“0x487000 (MSVC STL instantiations)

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

## Batch 59 â€” sweep 0x487000â€“0x48a000 (RM render/UI drawing layer)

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
  â†’ type 0x27 â†’ `0x4093f0`, else `0x5e9eb0` with 7 params; then
  unlink+free). This is the queue that `0x4093f0`'s post-mission
  dispatch feeds.
- **Renderer state**: `0x4870c0` big setup (viewport fields
  +0x90â€¦+0x9c from +0xf8/+0xfc/+0x108, modulo flags), `0x4872e0`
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

## Batch 60 â€” sweep 0x48a000â€“0x48d000 (HUD/render object, text list, screen main)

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
  (Enter/Space â†’ command 4 + 1.0 when not paused/in mission).
- **Big geometry/draw functions (tentative)**: `0x48a3f0`
  (draw call with string+id), `0x48a740` (hit/rect test),
  `0x48ac20` (rect clip + list), `0x48b190` (draw variant),
  `0x48b870` (rect setup), `0x48bcd0` (big), `0x48c0f0`
  (key switch incl. command 0x13 toggling `0x48bc40`/`0x48bbc0`).
- `0x48c380` team/name label lookup ("PLAYER", "RED_TEAM1",
  "RED_TEAM2", â€¦ by index).
- **Centered position compute** `0x48c690` (mode switch on `[0xe]`
  using engine screen dims from `PTR_DAT_006b0448`).
- `0x48c8b0` ctor (reuses `0x4493c0` base); `0x48c070` clear + draw
  call; `0x48b840`/`0x48b850`/`0x48b860` ptr getters (+4/+0x24/+0x3c).

## Batch 61 â€” sweep 0x48d000â€“0x490000 (RM draw/list objects, UI elements)

Rizin listed 16 of ~20; walk added the rest.

- `0x48dee0` init from params (stores rect/coords + list ptr +
  count); `0x48df50` big 3D-ish draw/transform (float math, trig,
  matrix helpers); `0x48e340` draw text into a 150Ã—21 rect;
  `0x48e7d0` big draw variant.
- Object `0x48e440` dtor (vptr 0x66010c) + scalar `0x48e420`;
  `0x48e4e0` mode-gated vtbl dispatch (checks roster/world state
  then calls slot +0x54/+0x58 and `0x4918d0`).
- Array-backed UI objects (element 0xcÃ—0x19 arrays with elem ctor
  `0x5b5940` / dtor thunk `0x503ca0`): `0x48ea30` construct,
  `0x48ec00` ctor, `0x48eca0` dtor, `0x48ed20` destroy helper,
  `0x48ea60` ctor (`0x4f1300` + member vptr 0x66033c), `0x48eae0`
  dtor, `0x48eba0` sub-dtor (0x660344), `0x48ed30`/`0x48eeb0` big
  dtors (+scalar `0x48ee90`).
- `0x48f510` big render/list function; `0x48fbe0` big render with
  local tables (4576 units); `0x48fff0` validity check against the
  9999999 sentinel and global `DAT_006c9394`.
- `0x48ea20` is a 5-byte thunk to `0x503ca0` (not registered).

## Batch 62 â€” sweep 0x490000â€“0x493000 (HUD UI elements, wheel list drawing)

The widget cluster behind `SWAT_FN_SCREEN_MAIN_UPDATE` (0x48ce20):
several UI-element classes sharing vptr 0x660440 with identical big
dtors (`0x490ea0`, `0x491b60`, `0x491d50`, `0x491ff0`, `0x4922f0`;
each frees its font/text handle and unregisters) plus scalar-deleting
wrappers (`0x490e80`, `0x491b40`, `0x491d30`, `0x491fd0`,
`0x4922d0`).

- **Text-in-rect draws** (150Ã—21 rect via SetRect): `0x490a20`,
  `0x491a90`, `0x491ca0`, `0x491f20` (four variants, likely
  label/value/units/status fields).
- **Wheel/menu list drawing**: `0x4915f0` (rect from +0x78
  column width Ã— +0x84 index), `0x4916c0` (variant), `0x491770`
  (draw with 0xff00ff color when +0xa8 set, mode +0xb4==2),
  `0x4918d0` (state update: mission-active check `0x477240`,
  wheel sound stop `0x476fb0`, +0x104 flag).
- **Position adjust** `0x4919c0` (switch on [0xe]: 6 alignment
  modes adjusting x by half/full width).
- **Entry equality** `0x490030` (same x and z, |y diff| < 0x12).
- **Per-frame poll** `0x490290` (any-input or 1 s elapsed â†’
  `0x490440` with throttle field +0x50).
- **Cursor handling**: `0x4929f0` (set cursor 0x506d40 when
  actor byte +0xb1c > 4) and `0x492a80` (widget-type byte +0x42 â†’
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

## Batch 63 â€” sweep 0x493000â€“0x496000 (trace test, UI objects, clamp setter)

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
  Â±DAT_006c9488)`.

## Batch 64 â€” sweep 0x496000â€“0x499000 (view object family, renderer element)

Small gaps deferred (second pass). 13 listed, one already named
(`SWAT_FN_VIEW_ELEMENT_LOOK` 0x496ff0).

- **Actor mask helper** `0x4966c0`: `0x49a7b0(param, 1 << actorByte[+0xaf4])`
  with SEH frame (986 units).
- **View object dtor family** (vptr 0x66099c, member at +0x88 vptr
  0x660994, release at +0x9c): three identical variants `0x496860`,
  `0x496960`, `0x496a40`; sub-dtor `0x4971e0` (0x660994).
- **Vec3 pair setter** `0x496f30`: `[+0xe4..+0xec] = p1`, `[+0xd8..+0xe0] = p2`.
- **Vptr reset** `0x497280`: `[+0x20] = 0x65e924`, u16 `[+0x44] = 0`.
- **Huge merged blob** `0x497390` (5659 bytes, 27504 decompile units) â€”
  registered by address; likely several functions merged by analysis.
- `0x498a30` ctor (0x65d6cc base tail), `0x498b60`/`0x498c30` dtor
  twins (0x65d6d4 chain), `0x498de0` ctor (vptr 0x660d60, renderer
  vtbl+0x58 call, member 0x660788).

## Batch 65 â€” sweep 0x499000â€“0x49c000 (wheel/inventory HUD screen)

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
  â†’ format "RANDOM %d" â†’ set PLAYER text.
- **Color mask** `0x499fb0`: engine byte +0x7a4 == 0 â†’
  `0x5e9c70(~(1 << actorByte[+0xaf4] & 0x1f) & 0xffffff)` else all-white.
- **Timed u16 set** `0x49a610` (2 s since [+0x110] â†’ set [+0x108],
  reset [0x84], vtbl+0x58) and timer update `0x49a660`
  (`0x5e9d80((idx+1)*10)`, stamp, vtbl+0x54).
- **Draw functions**: text-in-150Ã—21 `0x49a2d0`; full draw `0x49a3b0`;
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
  `0x42fc10`; `0x49a920` copies +0xfc/+0x100 â†’ +0xf4/+0xf8 and
  clears +0x24; big `0x49bdf0` (find type 0x17, flag +0x69,
  vtbl+0x54...).
- `0x49a4e0` is a 5-byte thunk to the UI element dtor `0x490ea0`
  (batch 62) â€” not registered.

## Batch 66 â€” sweep 0x49c000â€“0x49f000 (wheel HUD objects continued, fade/clamp, killcmd)

Moderate gaps deferred (second pass). 23 listed.

- **HUD element objects** (arrays of 4Ã—5 strings at +0x10c torn down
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
  [0x1c] = -1), fade update `0x49dc40` ([2] += dtÂ·[1]; below 1.0 â†’
  full reset), clamp update `0x49dc90` ([8] += dtÂ·[4]; floor 0).
- **List release update** `0x49de80`: iterate +0x8c list, release
  entries whose object is null (`0x555f30`, `0x497280`, `0x555aa0`).
- Ctor `0x49e860` (0x65d6cc base tail); dtor chain `0x49d3e0`
  (0x65d6d4 family).

## Batch 67 â€” sweep 0x49f000â€“0x4a2000 (menu list iteration, UI object setup)

Gaps deferred (notably ~3.5 KB after 0x4a0300) for the second pass.

- **Container iteration helpers** (begin/end pairs): `0x49f120`
  (`0x4a23e0`..`0x4a2420`), `0x4a0250` (`0x4a2960`..`0x4a29a0`);
  similar big walkers `0x49f1d0`, `0x49f320`, `0x49f490`,
  `0x49f590` (param), plus near-identical twin pairs `0x49fa20`/
  `0x49fcc0` (1478) and `0x49fb40`/`0x49fde0` (1888) â€” likely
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

## Batch 68 â€” sweep 0x4a2000â€“0x4a5000 (selection container, 28 iterators, template run)

- **Selection container** (index at +0x3c, entry array at +0x24,
  entry field +0xb0): set index `0x4a2350` (returns 1),
  resolve-selection `0x4a2a60` (2088 units, find-or-insert by name),
  get-by-index `0x4a2bb0`, get-selected `0x4a2c10`, selected name
  `0x4a2c60`, name find `0x4a2280` (1500 units), dtor `0x4a20c0`
  (vptr 0x661380).
- **28 identical selection getters** `0x4a2360`â€“`0x4a2a20` (28 Ã—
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
  `0x4a4940`, `0x4a4ba0`, `0x4a4e00` (~600 bytes each, 2693â€“2744
  units, same u16-loop body) â€” registered as `SWAT_FN_TMPL_<addr>`.

## Batch 69 â€” sweep 0x4a5000â€“0x4a8000 (container chain iteration, dtor family)

- **Big container functions**: `0x4a5060` (2741), `0x4a52c0`
  (4103, char param), `0x4a55f0` (2669), `0x4a5850` (3157, 4 params)
  â€” same u16-loop shape as the batch-68 templates; registered by
  address.
- **Chain iteration over the selection container** (entry chain via
  `[+0x28]`, next = `entry[0xb0]`): getter `0x4a5a40`, variants
  `0x4a5a90` (1625), `0x4a5b90` (1272), then **30 identical
  ~55-byte methods** `0x4a5d30`â€“`0x4a6470` (`SWAT_FN_CHAIN_ITER_1..30`;
  the last returns the entry name). One per derived class, same
  template body.
- **Text/parse**: `0x4a64b0` (2171, two params), `0x4a6610` (2274,
  one param) â€” u16-loop text handling.
- **Ctor/dtor family**: ctors `0x4a6770`, `0x4a6800`, `0x4a6a50`
  (8 params), `0x4a7e50`; init `0x4a7e10` (zeros + vptr); ten dtor
  variants `0x4a6ae0`â€“`0x4a7be0` (400â€“492 units each, vptr resets).

## Batch 70 â€” sweep 0x4a8000â€“0x4ab000 (string registry, debrief dispatch)

Sparse range (13 listed; most bytes are the 7.8 KB merged blob at
`0x4a8790`). Gaps deferred to the second pass.

- **String registry** around the interned-string table: lookup
  `0x4a8720` (intern via `0x407750` + token table find `0x46d280`),
  register `0x4a8770` (intern + BST insert `0x46d890`), BST u16
  find/insert `0x4a8550` (0xffff sentinel), wrapper `0x4a86f0`
  around the big string parse `0x46e230` (returns its first arg).
- **Name-keyed lookups**: `0x4aa710` (3489 units, strcmp on the
  interned string), `0x4aa9a0` (838, compares name against
  "DebriefMain" â†’ debrief dispatch), `0x4aaa20` (2642, resolves
  attribute names like "Years" via the PTR_s_Years table),
  `0x4aac90` (3732, same param shape, second attribute resolver).
- Init `0x4a86d0` ([0]=0x44, rest 0); stub `0x4aac80` (return 1).
- Sub-dtors `0x4a8440` (0x6613a8), `0x4a84f0` (0x661370).
- **`0x4a8790`** is a 7835-byte analysis-merged blob (36272 units) â€”
  registered as a blob marker only.

## Batch 71 â€” sweep 0x4ab000â€“0x4ae000 (officer equipment UI: toolkit/shoes)

- **Equipment name getters**: class name `0x4ab070`
  (`PTR_DAT_006a5098[0x452e30(id)]`), toolkit `0x4ab090`
  (`PTR_s_Toolkit_006a5040[[+4]*2]`), shoes `0x4ab0a0`
  (`PTR_s_Shoes_006a5080[[+8]]`).
- **Equipment cycling**: toolkit next `0x4ab0b0` / prev `0x4ab0e0`
  (strcmp-based wrap), shoes next `0x4ab210` / prev `0x4ab240`.
- **Slot meta 0xc cycling**: inc `0x4ab1a0` / dec `0x4ab1d0`
  (wrap 0..5, via batch-41 `0x451f20`/`0x451ef0`).
- **Three identical 1687-unit functions** `0x4ab300`, `0x4ab480`,
  `0x4ab600` (same param shape) â€” template instantiations.
- **Value formatting**: `0x4ab780` id compare (`0x4529e0`, special
  ids 0x45/0x46), `0x4ab8c0` (string via `0x452760(param-10)`),
  `0x4ab930` (`0x452f30`), `0x4ab980` (`0x4522a0`),
  `0x4ab9d0` (`0x4559a0`, 3 params), `0x4aba30` (`0x455d80`) â€”
  all format the value to decimal into a 100-byte buffer.
- **`0x4aba80`** is a 6288-byte analysis-merged blob (19546 units) â€”
  marker only. Big `0x4ad310` (10395 units) and `0x4adfc0` (932)
  registered by address / tentative.

## Batch 72 â€” sweep 0x4ae000â€“0x4b1000 (big UI/session functions)

Sparse range (9 listed). Gaps deferred to the second pass.

- BST chain find `0x4ae0a0` (u16 key walk, same shape as 0x46d040).
- Ctor `0x4ae150` (0x65d6cc base tail), dtor `0x4ae1f0`
  (vptr 0x6614bc). `0x4ae280` is a 5-byte thunk to `0x460f90`
  (not registered).
- **Big functions**: `0x4af4b0` (9198 units, 260/1024-char buffers),
  `0x4afa90` (5723), `0x4aff00` (12061), `0x4b0690` (2620 bytes,
  15290 units) â€” registered by address.
- **`0x4ae900`** (2992 bytes, 39643 units) is an analysis-merged
  blob marker.

## Batch 73 â€” sweep 0x4b1000â€“0x4b4000 (command handlers, big UI updates)

Sparse-ish range (13 listed); gaps deferred to the second pass.

- **Packet copy ctor** `0x4b10d0`: builds a cloneable queue packet
  (vptr 0x65d568) from another packet's fields + buffer params.
- **Name-compared command handlers** (dispatch on the string at
  `[[this+0x10]+4]`): `0x4b1150` (compares "Incâ€¦", 4560 units),
  `0x4b1560` (compares "IncTactical"), `0x4b2880` (compares
  `DAT_006a4804`) â€” the officer/equipment increment commands.
- **Big UI/update functions registered by address (tentative)**:
  `0x4b1780` (5363), `0x4b1ad0` (5239), `0x4b1e60` (11031),
  `0x4b2560` (3704), `0x4b2a50` (3317), `0x4b2cc0` (8715),
  `0x4b3450` (5934), `0x4b3920` (10847).
- Out-param helper `0x4b33a0` (996 units, returns param_1).

## Batch 74 â€” sweep 0x4b4000â€“0x4b7000 (command class family)

25 listed; gaps deferred.

- **Command-class family** (each with its own vtable and a big method
  taking the same param shapes): dtors `0x4b4a70` (0x6614c4),
  `0x4b5500` (0x66152c), `0x4b5790` (0x661594), `0x4b5ba0`
  (0x6615fc), `0x4b5ec0` (0x661664), `0x4b6130` (0x6616cc),
  `0x4b6500` (0x661734); matching methods `0x4b5690`, `0x4b5d60`,
  `0x4b5fc0`, `0x4b6370`, `0x4b6f90` (all `(paramâ€¦, char, paramâ€¦)`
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

## Batch 75 â€” sweep 0x4b7000â€“0x4bb000 (command family continues, switch dispatch)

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

## Batch 76 â€” sweep 0x4bb000â€“0x4bf000 (element/AI command helpers)

28 listed (0x4bb500 already named). 0x4000-wide batch; gaps deferred.

- **Element helpers**: `0x4bb1e0` get element field (via 0x624620, returns +0x38 by +0x70 flag); `0x4bb220` reset element state (clears indices, calls 0x471250/0x472670); `0x4bb260` select nearest element indices (9999999 sentinel).
- **Mode/command checks**: `0x4bb390` applies action (0x505110/0x4ea830); `0x4bb410` validates selected element indices vs globals; `0x4bb540` is-in-element-mode flag check (+0x278/+0xdf0==5); `0x4bbee0` is mode 1..3.
- **Big element/command logic (tentative names)**: `0x4bb570` (4753), `0x4bb8a0` (7240), `0x4bbf00` (10231), `0x4bc9c0` (4040), `0x4bcd10` (6394), `0x4bd310` (3502), `0x4bd670` (1556), `0x4bd7c0` (1797), `0x4bd940` (2253), `0x4bde50` (2678), `0x4be170` (5120), `0x4be550` (1451), `0x4bea30` (8996).
- **State stores/helpers**: `0x4bccd0` store command params (+0x558..+0x564); `0x4bdb20` reset/clear substate; `0x4bdc10`/`0x4bdce0` similar param-apply helpers (different EH labels); `0x4bddb0` reset command state (+0x58a/0x518/0x51c); `0x4be0a0` angle/distance calc.
- Smaller: `0x4bc870` (1347), `0x4be170`/etc. as above.

## Batch 77 â€” sweep 0x4bf000â€“0x4c3000 (AI command/door logic continuation)

30 listed. 0x4000-wide batch; gaps deferred.

- **Small helpers/ctors**: `0x4c0a50` reset (calls 0x471250/0x472670); `0x4c0a80` ctor (vptr 0x65d56c, inits 0x558); `0x4c0b10` ctor/vptr set (0x66033c); `0x4c10c0` normalize 3-int index triple (9999999 sentinel).
- **State/flag helpers**: `0x4c1020` set pending action (+0x46e/+0x474/+0x4a0); `0x4c1830` pending-action timer check (+0x46c vs _DAT_006a76cc).
- **Decision/step functions (tentative, entity+command context)**: `0x4bf140`, `0x4bf210` (4416), `0x4bf4d0` (3689), `0x4bf7a0`, `0x4bf9e0` (6028), `0x4bfe90`, `0x4bfff0`, `0x4c00f0`, `0x4c01a0` (distance/type gate), `0x4c0200`, `0x4c0920`, `0x4c0d50` (3794), `0x4c1150` (7760), `0x4c1880/1990/1af0/1bc0/1c80` (float-param selectors returning int), `0x4c1d90` (5856), `0x4c2260` (3708), `0x4c2530` (5771), `0x4c2af0` (2732), `0x4c2d80`, `0x4c2ec0` (5266).
- This range is dense AI/command/element logic; names kept conservative (tentative) pending deeper second-pass labeling.

## Batch 78 â€” sweep 0x4c3000â€“0x4c7000 (AI cmd tail + UI/text input)

17 listed (0x4c5f20/0x4c5f60 already named wheel rotate). 0x4000-wide batch; gaps deferred.

- **AI/command tail (tentative)**: `0x4c3320` (3547), `0x4c35e0` (3791), `0x4c5400` (1690, builds 240-byte local), `0x4c55c0` (10136, big param-heavy fn).
- **`0x4c39e0`** (6398 bytes, 39159 units) is an analysis-merged blob â€” marker only.
- **Wheel/UI helpers**: `0x4c5f90` wheel/action dispatch (DAT_006c9888, param2/3/4 cases); `0x4c6330` trig vector calc (fsin, builds vec); `0x4c63b0` reset+setup (471250/472670); `0x4c64c0` init/copy from params (sets +0x18/0x1a etc.); `0x4c6610` char-allowed check (backspace/range); `0x4c6660` text input handler (3498); `0x4c68f0` small state step (7->8->9, calls 0x4d69e0); `0x4c6920` text input/validate (4089); `0x4c6c60` text input helper (2457); `0x4c6e60` text parse/advance (2645).

## Batch 79 â€” sweep 0x4c7000â€“0x4cf000 (text input/char handling + grid/coord/path helpers)

74 functions (0x8000 window; classified via rizin disasm, no trivial thunks/dtors found; REA decompiled in parallel). Gaps deferred.

- **Text/char input (0x4c7060â€“0x4c8290):** `0x4c7060/7100/71d0/7340/73c0/7460/7530/7760/7b50/7d00/7da0/7e40/7ee0/7fe0/8110/81c0/8290/87e0` text-field/key handlers (char codes 8/9/backspace/tab, local buffers; tentative). Helpers: `0x4c72f0` char-class lookup, `0x4c7310` bit-test allowed, `0x4c7690` input state helper, `0x4c7740` copy 3 dwords, `0x4c8240` bool wrapper for `0x4e72c0`, `0x4c8270` vcall `[*+0x18]` if slot set.
- **Element/grid selection (0x4c89e0â€“0x4cc4a0):** `0x4c89e0` find by param (`0x42ebd0`), `0x4c8a20` contains-id, `0x4c8a50` index-of, `0x4c8aa0` apply-to-all, `0x4c8bf0` reset (9999999 sentinels), `0x4c8c20` big grid/select (4590), `0x4c8fe0` ftol helper, `0x4c9020` init table (loops/LAB), `0x4c9100` big init (5564), `0x4c94e0` store 3 shorts, `0x4c9500` iterate/apply, `0x4c95e0` big query (4212), `0x4c9930/9c80` big grid ops (4044/8173), `0x4ca1e0` char offset, `0x4ca200` bit unpack, `0x4ca2e0` bounds check 3 shorts, `0x4ca320/ a430/a4e0` nearest/score helpers, `0x4caa50` two-call helper (0x4d6b60/0x4d7340), `0x4caa80` copy 3 shorts, `0x4caaa0/cac70/aeb0/b2b0/b990/bab0` grid/path search fns (tentative), `0x4cbc70` linear index (3 shorts), `0x4cbcb0` index via decompose, `0x4cbd10/be80` coord decompose/compose, `0x4cbfe0/c190/c4a0` grid query fns, `0x4cc160` 3-short lt compare.
- **Path/visibility/AI movement (0x4cc6d0â€“0x4cef60):** `0x4cc6d0` big path/move (5993), `0x4ccbc0` normalize 3-int 9999999 triple, `0x4ccc90` big path fn (5714), `0x4cd180/380/430/880/ddb0/e0b0/e360/e760` path/LOS/step functions (tentative), `0x4cedc0` copy 6 dwords+byte, `0x4cee10/ef60` collect/select from list.

## Batch 80 â€” sweep 0x4cf000â€“0x4d7000 (grid occupancy + direction/octant kit + debug log)

77 listed (0x8000 window); rizin pre-classify found no trivial thunks/getters/dtors; all REA'd in parallel. Gaps deferred.

- **Grid/cell records** (arrays at +0x370 with 0x18-byte stride): `0x4cf4b0`/`0x4cf600` cell lookup by index, `0x4cf460` init 9999999 triple, `0x4cf950` 3-short greater-equal compare, plus big grid fns `0x4cf0a0` (3214), `0x4cf300` (1800), `0x4cf500` (1383), `0x4cf660` (4145), `0x4cf980`/`0x4cfa00`/`0x4cfaa0` iterators, `0x4cfaf0` (4625), `0x4cfed0` (6256), `0x4d0410` (4200), `0x4d08d0` (8493).
- **Loop-call helpers**: `0x4cfe90` (calls 0x4c8270), `0x4d2c60` (calls 0x4c9500), `0x4d35e0` (calls 0x4cfed0).
- **Array helpers**: `0x4d0850` push record (max 99 at +0x320), `0x4d0890` find record.
- **Message/UI**: `0x4d0f50` message dialog (tagMSG + CHAR[152]), `0x4d1040`, `0x4d1370` (10 params), `0x4d16c0`, `0x4d1690` reads flags +0x128/+0x114.
- **Grid/planning fns**: `0x4d1200`/`0x4d1260` contains/index loops, `0x4d12c0`, `0x4d17a0`, `0x4d1a20`, `0x4d1c60`, `0x4d1e50`/`0x4d1f00` near-identical pair (624), `0x4d1fb0` (4723), `0x4d24e0`, `0x4d27d0`, `0x4d2930`, `0x4d2cb0`/`0x4d2d50`/`0x4d2e00`/`0x4d2eb0`/`0x4d2f50` sentinel-triple guarded ops, `0x4d3090` bool, `0x4d30f0` returns ptr, `0x4d32c0` (8 params), `0x4d3620` (6551), `0x4d3b70`, `0x4d3f40`, `0x4d40b0`, `0x4d43b0` (10 params), `0x4d46c0` (8907), `0x4d4d60`, `0x4d4f50` (9265, 12 params), `0x4d5660`, `0x4d5930`, `0x4d5d30`, `0x4d5e60`, `0x4d6110`.
- **Setter**: `0x4d4f40` `[+8] = param ?: *this`.
- **Tile/direction kit**: `0x4d6460` index switch (strides 5/2/3), `0x4d6680` planning helper (3273), `0x4d69c0` 9x9 table lookup, `0x4d69e0`/`0x4d6a20` dir mod 8 pair, `0x4d6a60`/`0x4d6ae0` near-identical can-move checks, `0x4d6b60` dir â†’ dx/dy switch, `0x4d6c60` dir add (bounds -1..1), `0x4d6cf0` angle â†’ octant (pi/8 sectors), `0x4d6e40` octant â†’ angle table (pi/4), `0x4d6ef0` dir compare/step, `0x4d6f40` dir rotate by 4, `0x4d6f60` dir mod 8.
- **Debug log**: `0x4d64f0` lazy open AIDebug.txt, `0x4d6510` close, `0x4d6530` write+flush; `0x4d6640` clear 9-byte array (skips index 7).

## Batch 81 â€” sweep 0x4d7000â€“0x4df000 (officer arrays + timers + ctors)

53 listed (0x4dd3e0, 0x4defb0 already named). 0x8000 window; rizin pre-classify found no trivial thunks/getters/dtors; 51 REA'd in parallel. Gaps deferred.

- **Officer arrays** (counts at +0x48c0 / +0x278f0, 0x688/0x5e8 strides): iterate `0x4dc5e0`, find by id `0x4dda30`, flag check `0x4dd410` (`DAT_006c9888+0x278fa+idx`), loops `0x4de4b0`/`0x4de5b0`/`0x4de6d0`, plus members `0x4ddb50` (4727), `0x4ddf40` (4813), `0x4de340` (1830), `0x4de770` (5297), `0x4deb60` (2762), `0x4dee00` (1798).
- **Timers (GetTickCount)**: `0x4dc9b0` (4193), `0x4dce00` (2407), `0x4dcff0` (2025), `0x4dd190` (3224, updates `DAT_006c988c+0x18`).
- **Ctors/resets/dtors**: `0x4d74c0` init, `0x4d74e0` releases +[4]/+[2] (0x555aa0), `0x4d9f60` ctor (vptr 0x662d00 + sentinels), `0x4d9fa0` reset, `0x4d9fc0` cleanup (vtable +0x514, clears +0x558), `0x4da6d0` reset, `0x4da710` ctor, `0x4da8a0` reset pair (0x4e9410 + 0x472670/0x472640), `0x4da8d0` init (float -1000.0 at +0x10), `0x4dc2c0` ctor (vptr 0x65d56c, [3]=0xfff), `0x4d9410` (4970), `0x4d99a0` (2247), `0x4d9b80` (1957), `0x4db230` (1159), `0x4dc2e0` (2855), `0x4dc4f0` (1039).
- **Small state/angle kit**: `0x4d7080` clear 9-array (dup of 0x4d6640), `0x4d71a0` toggle state, `0x4d7340` state â†’ out (0xffff/0/â€¦), `0x4d7380` angle â†’ facing (-1/0/1 at Â±pi/2).
- **Big/mid functions (tentative)**: `0x4d71e0`, `0x4d7540` (bool, 2307), `0x4d76b0` (9316), `0x4d7d20`, `0x4d7e60`, `0x4d7f90`, `0x4d8110`, `0x4d8230` (11340), `0x4d8910`, `0x4d8950` small range getter, `0x4d8970`/`0x4d8d40`/`0x4d9020` (7-8 param send style), `0x4db360` (13862 units).

## Batch 82 â€” sweep 0x4df000â€“0x4e7000 (officer AI handlers + 0x30-array + path kit)

78 listed (5 already named), 73 REA'd in parallel; rizin pre-classify found no trivial matches. Gaps deferred.

- **Officer slot table** (`DAT_006c9888 + 0x278fa`, 0x688 stride): `0x4e5a60`/`0x4e5aa0`/`0x4e5ae0`/`0x4e5b20` slot ptr/get/set (fallbacks +0x77c/+0x7ac/+0x7c0), `0x4e0820` find officer + RESTRAIN command, `0x4e4b70` find-officer loop, near-identical trio `0x4e3940`/`0x4e3970`/`0x4e39a0` + `0x4e39d0` ([2]==3 action), `0x4e4850` (3488), `0x4e4c40` (3067).
- **Per-type handler family** `(param_1, param_2*, float)`: `0x4e1390`, `0x4e16e0`, `0x4e1840`, `0x4e19d0`, `0x4e1b20`, `0x4e1ca0`, `0x4e1df0`, `0x4e1f40`, `0x4e20c0`, `0x4e2410`, `0x4e26b0`, `0x4e2950`, `0x4e2c30`, `0x4e2e40`, `0x4e3000`.
- **Big functions**: `0x4df520` (11189), `0x4dffa0` (5562), `0x4e0bf0` (7462), `0x4e1200` (2108), `0x4e3210` (swap loop via 0x4727b0/0x4d1200), `0x4e32e0` (2027), `0x4e3450` (1931), `0x4e3590` (2331), `0x4e3740` (2689), `0x4e38f0` (render, DAT_00697a30), `0x4e5b70`/`0x4e5ce0`/`0x4e5ed0` path fns.
- **Setters/resets**: `0x4df270` set byte +0x10, `0x4dff80` (0x472640), `0x4df440` reset loop, `0x4e6440` sentinel reset, `0x4e03d0` wrapper (0x4e03f0).
- **Vector/misc kit**: `0x4e6110` 3-int subtract, `0x4e6140` direction-add switch, `0x4e6280` clamp/wrap, `0x4e62b0` compare (1296), `0x4e6400` debug print triple ("%d %d %d" â†’ debug log write), `0x4e6470` (908), `0x4e6ef0`/`0x4e6f80` sentinel checks (-1000.0 = 0x4cbebc20).
- **0x30-stride array family**: `0x4e65b0` alloc count*0x30, `0x4e6630` realloc, `0x4e66c0` free, `0x4e66e0` (4119), `0x4e69b0` find free, `0x4e6a40` first used, `0x4e6a80` next free, `0x4e6ac0` first free, `0x4e6af0` find, `0x4e6b50` (1567), `0x4e6ca0` apply, `0x4e6d10` (1908), `0x4e6e60` (990).
- `0x4e3a10` (3646 B, 14039 units) and `0x4e4f00` (2847 B, 16485 units) are analysis-merged blobs â€” markers only.

## Batch 83 â€” sweep 0x4e7000â€“0x4ef000 (team/officer AI core + element state machine)

72 listed (0x4e9480 already named). 0x8000 window; pre-classify no trivial matches; 71 REA'd in parallel. Gaps deferred.

- **Officer/team core around `DAT_006c9888`** (+0x1519c officer count): `0x4e8510` team iterate, `0x4e72c0` (3227, the fn wrapped by batch-79 `0x4c8240`), `0x4e7050` (1946), `0x4e7780` (3025), `0x4e7bc0` (6441), `0x4e8600` (10506), `0x4e8dd0` (2078), `0x4e8f80` (1106), `0x4e8fd0` char getter (switch, reads +0x1f), `0x4e9030` wrapper â†’ `0x4e90b0` (3596), `0x4e92f0`, `0x4e93b0`.
- **Element state machine** (state byte at [0], float at +8): `0x4e9410` reset (14 bytes), `0x4e9420` state-4 float compare, `0x4e9460` init state 1, `0x4e94a0` (799), `0x4e9500` reset (+0x358.. via 0x503ca0), `0x4ea450` check (state 2/4), `0x4ea480` apply, `0x4eaa10` set +0x478, `0x4eaa80` timer (`_DAT_006a76d0+0x448`), `0x4eaae0`/`0x4eab50` ftol compares, `0x4ec4b0` set 0xfe/0xfb.., `0x4ed030` reset (3x 0x503ca0).
- **Big functions (tentative)**: `0x4e9560` (3178), `0x4e9820` (3264), `0x4e9aa0` (2342), `0x4e9cd0` (7445), `0x4ea4e0` (3562), `0x4ea670` (3457), `0x4ea830` (3887), `0x4eabe0` (1852), `0x4ead40` (1712), `0x4eaec0` (3707), `0x4ebc80` (2612), `0x4ebf60` (5524), `0x4ec950` (9069), `0x4ed060` (3876), `0x4ed470` (3165), `0x4ed6e0` (5065), `0x4edc20` (5897), `0x4ee130` (4601), `0x4ee360` (3370), `0x4ee540` (2646), `0x4ee760` (2723), `0x4ee960` (2866), `0x4eeb70` (6269), `0x4eef60` (2466, name-command fn).
- **Small helpers**: `0x4e7570`/`0x4e7680` near-identical pair, `0x4e9c90` range get (4..6 â†’ 0x502ff0), `0x4ea310` dir clamp -2..2 â†’ +0x35c, `0x4ebc30` mode check (+0x300 1..3, not 3/4), `0x4ebc60` [+4] byte getter, `0x4ec6c0`/`0x4ec780`/`0x4ec820`/`0x4ec8b0` four near-identical 10000/40000 scale ladders, `0x4ec350` sentinel triple check, `0x4ec570` (1107), `0x4ed3d0` float compare vs `DAT_006c9888+0x278`, `0x4edb30` returns 0, `0x4edb40` (1257), `0x4ee100` init pair 0/1, `0x4ee110` calls angle helpers 0x4d6cf0/0x4d7380.
- **`0x4eb0b0`** (2744 B, 15079 units) is an analysis-merged blob â€” marker only.

## Batch 84 â€” sweep 0x4ef000â€“0x4f7000 (cover-choice AI + list class + cleanup)

53 listed (9 already named). 0x8000 window; pre-classify no trivial matches; 44 REA'd in parallel. Gaps deferred.

- **Dynamic list class** (calls 0x555bd0/0x555ce0/0x555d10/0x555d70, vptr 0x660344): `0x4f1300` ctor, `0x4f1f90` ctor head, `0x4f1320` (780), `0x4f13b0` clear+loop, `0x4f1400`/`0x4f1430` near-identical find-from-end, `0x4f1470` insert (memmove), `0x4f15a0` apply loop, `0x4f15e0` (2121), `0x4f17a0` reset, `0x4f17c0` (8030), plus `0x4f0690` vptr pair init and `0x4f0e70` sentinel reset.
- **Cover-choice AI continuation** (after the named 0x4f45b0 family): `0x4ef070` (calls 0x4e90b0), `0x4ef100` (3256, bool), `0x4ef3c0`/`0x4ef480`/`0x4ef5d0`/`0x4ef670` (send-style family), `0x4ef7e0` (1942), `0x4ef9d0`, `0x4efa40`, `0x4efbd0`, `0x4efdc0` (3467), `0x4f0200` (1149), `0x4f0540` (1094), `0x4f07e0` (3016), `0x4f0ac0` (846), `0x4f0ec0` (5164), `0x4f1280` list find, `0x4f2090` (6702), `0x4f2580` (12808), `0x4f2cf0`/`0x4f2d70`/`0x4f2de0`/`0x4f2f60`/`0x4f2fd0`, `0x4f3060` (9850), `0x4f4580` mode check (+0x594 in {5,1,0x1c,0}), `0x4f6b60` (12936).
- **Ctors/dtors/cleanup**: `0x4f0690` vptr pair (0x65d56c/0x65e6cc), `0x4f3040` dtor (0x48eba0 + conditional delete), `0x4f37e0` cleanup (same shape as 0x4d9fc0).
- **`0x4f39d0`** (2979 B, 18809 units) is an analysis-merged blob â€” marker only.

## Batch 85 â€” sweep 0x4f7000â€“0x4ff000 (cover-choice AI tail + officer command state)

34 listed (3 already named: ACT5/ACT6/IDLE cover choice). 0x8000 window; pre-classify no trivial matches; 31 REA'd in parallel. Gaps deferred.

- **Cover-choice / officer command AI**: `0x4f77d0` (1681, 5 params), `0x4f82b0` (574, float10 result), `0x4f9360` (1986, mode +0x59c check), `0x4f94c0` (2965), `0x4f9720` (13032), `0x4fa170` (9828), `0x4fa940` (4214), `0x4fae70` (3073, 7 params), `0x4fb220` (4654), `0x4fb6a0` (9441), `0x4fbe70` (1826), `0x4fc010` (3201), `0x4fc2e0` (2116), `0x4fc4d0` (10937), `0x4fcd90` (5489), `0x4fd190` (2662), `0x4fd3a0` (1281), `0x4fd5a0` (4232), `0x4fd900` (5806), `0x4fde50` (875), `0x4fdef0` (2649), `0x4fe630` (2575), `0x4fe840` (6523), `0x4fee00` (2940).
- **Mode field +0x594 kit**: `0x4fbda0` (mode 0x1d check), `0x4fd510` (mode + +0x590 compare), `0x4fa870` (switch on `[+4]+0xb1c`).
- **Command name/log**: `0x4fe160` switch on `[0x165]` formatting command names via sprintf (`0x62ab18`); `0x4fe120` logs "Officer %d changed to command st..." through `0x403300`.
- **`0x4f8330`** (3131 B, 14857 units) is an analysis-merged blob â€” marker only. `0x4fb160` stores a pair at +0x187/+0x188.

## Batch 86 â€” sweep 0x4ff000â€“0x507000 (officer command view class + state switches)

76 listed (0x506d40 already named). 0x8000 window; pre-classify no trivial matches (small fns here are branchy guards, spot-checked 0x503fa0/0x504080/0x5040b0 by hand); 75 REA'd in parallel. Gaps deferred.

- **State switches on +0x2f0**: `0x502ff0` dispatch, `0x5037a0` dispatch, `0x501ea0` (state 5 â†’ 0x501ef0(0,1)), `0x501ef0` (2865), `0x503050` nearest (9999999 locals).
- **Linked-list kit** (next at +0x14): `0x503ca0` release head, `0x503ce0` recursive release, `0x503fa0` tail call, `0x503fb0`/`0x503ff0` sentinel init (9999999 triple), `0x504030` pop, `0x504080` advance, `0x504090` u16 get, `0x5040b0` [+4]+0x1c get, `0x5040c0` read +0x18, `0x5040e0` walk, `0x504120` find.
- **0xc-stride array**: `0x5042e0` lookup, `0x504360` loop (count at +0x300), `0x504270` next index (from +0x12e), `0x504250` reset +0x12e.
- **Bitset**: `0x504720` bit get, `0x504750` bit set.
- **Percent/clamp pair**: `0x5050f0` clamp 0..100, `0x505110` set+clamp, `0x505140`/`0x505290` near-identical 912-unit fns, `0x5053e0` (910).
- **Switch accessor family** (param switch â†’ member ptr / value): `0x5068c0` (+0xc/+0x24), `0x506910` (+0x9c/+0xb4), `0x506970` (+0x1b4/+0x1dc), `0x5069d0` (bool), `0x506a50` (+0x3ac/+0x3d4), `0x506ab0`, `0x506b50`, `0x506bc0`, `0x506630` setter switch.
- **Vtable/reset**: `0x5063a0` vtable init (0x65d56c at 0x14x..0x156), `0x5064e0` reset (release +0x534, clears +0x540).
- **Other big functions**: `0x4ff560` (6009), `0x5006d0` (5709), `0x501180` (5743), `0x502990` (6379), `0x506e00` (4919), plus the 0x4ff/0x500/0x501 mid-size fns registered by address.
- **`0x505620`** (3333 B, 15733 units) is an analysis-merged blob â€” marker only.

## Batch 87 â€” sweep 0x507000â€“0x50f000 (officer AI command continuation + queue appends)

43 listed (0x507680 already named). 0x8000 window; pre-classify no trivial matches; 42 REA'd in parallel. Gaps deferred.

- **Officer AI command continuation (tentative by address)**: `0x5070e0` (4415), `0x507a20` (3673), `0x507db0` (2016), `0x507f40` (6619), `0x508590` (1848), `0x508750` (1641), `0x5088a0` (829, count +0x127 > 99 clamp), `0x508970`/`0x508a60`/`0x508b50` float-param selectors (1227/1255/1585), `0x508cd0` (786), `0x508d80` (2063), `0x508f40` (2585), `0x509170` (3994), `0x5094a0` (4969), `0x5098f0` (5432), `0x509d70` (10381), `0x50af70` (2223), `0x50b190` (3624), `0x50b4d0` (7233), `0x50bd70` (5066), `0x50c440` (2932), `0x50c6c0` (5064), `0x50cbc0` (4849), `0x50cfe0` (3078), `0x50d520` (2660), `0x50d9a0` (2758), `0x50dd80` (5929), `0x50e2e0` (9156), `0x50eb20` (1137), `0x50ec30` (3677, bool), `0x50ef10` (2353).
- **Queue/record list** (count byte at +0x1d, entries from +0x19): `0x50bcc0` sentinel init, `0x50bce0` append (count++), `0x50c290` iterate.
- **Command setters through 0x512ed0**: `0x50d300` (0xc), `0x50d900` (0x10), `0x50d950` (6).
- **Switch dispatch**: `0x507480` (switch on param_2). `0x50e250` sentinel check. `0x50a6f0` calls `0x4e9030`.
- **`0x50a710`** (2129 B, 14842 units) is an analysis-merged blob â€” marker only.

## Batch 88 â€” sweep 0x50f000â€“0x517000 (officer HUD panel + per-officer accessors)

72 listed (0x512e40 already named). 0x8000 window; pre-classify no trivial matches; 71 REA'd in parallel. Gaps deferred.

- **Command panel class** (0x138-stride officer records under `DAT_006c9888`): `0x512ed0` stores command id at +0x24 (used by batch-87 setters), `0x5124f0` sets +0x108/+0xfe flags, `0x512660` resets +0x65 to -1, `0x513fd0` init (0xff + sentinel triple), `0x513ff0` field copy, `0x5149e0` dword copy (0,1,2,4), plus big members `0x50f900`/`0x50ffd0`/`0x510310` (3673 each), `0x50fc30` (4078), `0x510640` (4235), `0x511090` (7060), `0x511710` (8664), `0x5126e0` (6586), `0x513010` (5906), `0x513730` (3513), `0x513a00` (7927), `0x514080` (12396), `0x5153c0` (6071), `0x515eb0` (3930).
- **Per-officer guard wrappers** (`-1 < idx < 6`): `0x516410`â†’0x513010, `0x516450`â†’0x513570, `0x5165b0`â†’0x50eb20, `0x516620`â†’0x514080, `0x516870`â†’0x514c10, `0x5168a0`â†’0x514ce0, `0x5168d0`â†’0x514de0, `0x516910`/`0x516990`â†’0x5153c0, `0x516a30`â†’0x515a40, `0x516a70`â†’0x515b20; loops `0x516480`/`0x516660`; flag set `0x5167d0` (+0x154 + i*0x138); get officer `0x516800` (0x4e5a60).
- **Per-officer getters** (i*0x138 from `DAT_006c9888`): `0x516b60` u16 +0x58, `0x516b90` u16 +0x6c, `0x516bc0` dword +0x80, `0x516bf0` dword +0x34 (all return defaults out of range); `0x5165e0` checks +0x34.
- **Misc**: `0x50f760` (calls 0x4e5a20), `0x515dd0` (0x4e6ef0 + 0x42ebd0), `0x5161e0` sprintf switch on +0x14, `0x516c20` (603), `0x516d80` ctor with EH.

## Batch 89 â€” sweep 0x517000â€“0x527000 (0x10000 window; UI/MissionPack class family)

87 listed (1 named). First run of the `tools/sweep_plan.py` fast pass: no trivial stubs, no byte-hash duplicates (DB seeded with 2833 hashes from 0x401000â€“0x517000). 86 REA'd in parallel. Gaps deferred.

- ~25 EH ctors with vptr stores (`0x5172b0`â€¦`0x523120`) registered `CTOR_<addr>`.
- Big workers: `0x518350` (5775), `0x518080` (3419), `0x51aab0` (2124), `0x51ace0` (3349), `0x51caa0` (4415), `0x51e9d0` (5572), `0x526a50` (5853), plus mid-size fns by address.
- Math/vector kit: `0x51ce50` 3-float scale, `0x51f590` float pair op, `0x51fd50` accumulator (+0xd), `0x51af80` 5-dword copy.
- Small dtors setting vptrs: `0x522550` (0x66363c), `0x522a00` (0x6636f4), `0x525970` (0x663844), each calling a base dtor.
- String/parse: `0x522700` _strstr wrapper, `0x522780`/`0x522800` param-in-{0,3} checks.
- `0x5214e0` GetTickCount timer.

## Batch 90 â€” sweep 0x527000â€“0x537000 (0x10000 window; UI widget class + 0xc array family)

68 listed (2 named). sweep_plan: 2 trivial setters (+0x24) auto-classified, no hash dups. 64 REA'd in parallel. Gaps deferred.

- UI widget class: ~8 EH ctors, vtable stubs dispatching through `[*+0x80]` (six `VCALL80_*`) and `[*+0x68]`, window/client-rect accessors (LPRECT), `0x536440` base dtor (called by batch-89 dtors 0x522550/0x522a00), big workers `0x5350f0` (4545), `0x535cc0` (5605), `0x536d30` (7205), `0x535710` (4865).
- 0xc-stride array family: `0x5342f0` ptr lookup + six element getters (`0x534310`â€¦`0x5343b0`, 0..0xc clamp), `0x5343d0`/`0x5343f0` (bool).
- Misc: `0x534450` bounds-9 get (default 0xfffffffe), `0x534710` clamp(count-1), `0x534aa0` dtor (0x43fb90), `0x534ac0` ctor (0x555bd0(0x14), vptr 0x663434), `0x5356d0` rect store, `0x5354c0` loop (+0x98 count), `0x536720` flag test (0xa0000000), `0x536880`/`0x5368c0`/`0x536970`/`0x536a10` callback wrappers (0x54be60 / 0x425070 with FUN_409d.. callbacks), `0x536ab0` switch (0x556070).
- `0x527140` (26378 units) marker only.

## Batch 91 â€” sweep 0x537000â€“0x547000 (0x10000 window; UI class family continued)

83 listed (3 named). sweep_plan: 1 thunk (`0x540a00` â†’ 0x44ebc0) auto-classified, no hash dups. 79 REA'd in parallel. Gaps deferred.

- UI widget classes continued: ~20 EH ctors (`0x537a90`â€¦`0x546be0`), vptr dtors (`0x5389c0` @0x663c40 â†’ 0x534c10, `0x53f8c0` @0x664218 â†’ 0x536440, `0x545e30` @0x664570 â†’ 0x54d980), vptr ctors (`0x538950` @0x663c40, `0x541540` @0x664418).
- Global list iteration over `DAT_006ca388`: `0x5377e0`, `0x537840`.
- Big workers: `0x537240` (5667), `0x5378a0` (4475), `0x538500` (3920), `0x53b9d0` (6503), `0x53c340` (5365), `0x53fa40` (6942), `0x5403b0` (5713), `0x543000` (5778, GetTickCount), `0x545e40` (2958).
- Misc: `0x537c10`/`0x53ee30` init helpers (0x534ae0 + zeroed slots), `0x537db0` (+0xbc compare), `0x539a40` memcpy-ish, `0x53c7c0` stores +0x108, `0x53e260` (+0x34 â†’ 0x536ab0), `0x53e2e0` (+0x44/+0x45 pair), `0x542940` 10-iter loop, `0x542b90` CHAR[2048] buffer, `0x542ca0` (0x439340), `0x545d60` (+0xa0/+0x94).
- `0x53c800` (20707 units) marker only.

## Batch 92 â€” sweep 0x547000â€“0x557000 (0x10000 window; UI classes + custom heap manager)

124 listed (9 named). sweep_plan: no trivial stubs, no hash dups. 115 REA'd in parallel (split into two calls). Gaps deferred.

- UI class family continues: ~20 EH ctors, ~8 vptr dtors all calling `0x536440` (`0x54b700` @0x664930, `0x54d980` @0x664bc0, `0x54edd0` @0x664d90, `0x54f2a0` @0x664e28, `0x551020` @0x664ff0, `0x5549c0` @0x665448, `0x555380` @0x665580), vptr ctor `0x54c840` @0x664ad0 â†’ `0x54bd10`.
- **Custom heap manager** at 0x555xxx: `0x555bc0` global get, `0x555bd0` init (vptr 0x665690), `0x555c50` dtor, `0x555ce0` reset, `0x555ad0` (1537), `0x555dc0` (1352), `0x555e50` (1725), `0x555f90`, `0x555fd0` (1514), `0x556070` find, `0x5560a0` (1269), `0x556130` (3799) â€” the allocator the UI list classes call.
- Winsock `__WSAFDIsSet` at `0x555a40` (flirt-recognized name kept).
- Big workers: `0x549050` (8206), `0x549fd0` (6237), `0x54aa80` (6294), `0x54e740` (7515), `0x551b70` (6658), `0x556550` (5943), `0x551510` (3582), `0x553fa0` (3409), `0x54ba00` (3395).
- Callback registrar `0x54be60` (used by batch-90 wrappers), `0x54c140` vcall [*+0x58], `0x552380` calls 0x47ca40, `0x54bf70` clears +0x24, `0x54be10`/`0x54be20` +0x24 guards, `0x54b710`/`0x54d990` identical param-store pairs.
- No merged blob in this range.

## Batch 93 â€” sweep 0x557000â€“0x567000 (0x10000 window; audio/UI wrappers + float math)

283 listed (22 named). sweep_plan: 1 trivial getter (`0x55a1b0` â†’ +0x3c), no hash dups. 260 REA'd in parallel in five chunks of 52. Gaps deferred.

- **Wrapper-heavy zone**: dozens of thin wrappers forwarding to 0x56xxx/0x57xxx (registered `WRAP_<target>`), plus vcall stubs on fixed member offsets (`VCALL_90/150/180/1B0/30/60/F0`, `VCALL_150_A/B` pairs).
- **Ctor swarm** (~8 EH ctors + heap-base ctors via `0x555bd0`).
- **Float/vector math kit**: `0x560c00`/`0x560e00` (2.2k each), `0x562960` length, `0x562b30`/`0x562be0`/`0x562ca0` (1.1â€“1.6k), `0x562d50`/`0x562e70`, `0x563070` cross, `0x563240`, `0x563360`, `0x5635b0`/`0x5636b0` (5 float* params), `0x563770` (float10), `0x563a10` (3.6k), `0x563d40` double*, `0x564080` (3.1k), `0x564260` (3.1k), `0x565100`/`0x565260`; `0x564060` counts trailing zeros.
- **Big workers**: `0x559ab0` (6960), `0x55cb70` (4704), `0x55bd80` (4447), `0x564910` (11135), `0x561310` (9977), `0x565950` (5920), `0x565730` (3996).
- **UI/misc**: cursor show `0x559590` (ShowCursor), mouse `0x557ec0` (HWND/LPPOINT), string kit `0x5591e0`/`0x559230`/`0x559280`/`0x559300`, `0x55f750` (RECT), `0x566b30` (RECT).
- **Pairs/twins**: many functions registered as A/B pairs with identical shapes (e.g. `0x55a520`/`0x55a8a0`, `0x55da e0`/`0x55db10`, `0x566580`/`0x566690`) â€” template instantiations.
- **Merged blobs**: `0x55c350` (15899 units), `0x561c60` (21121 units) â€” markers only.

## Batch 94 â€” sweep 0x567000-0x577000 (0x10000 window; audio/UI wrappers + float math)

- `0x567020` SWAT_FN_FN_567020 â€” loop over count (322)
- `0x5670b0` SWAT_FN_FN_5670B0 â€” timeGetTime timer (368)
- `0x5670f0` SWAT_FN_FN_5670F0 â€” vcall + store (517)
- `0x567140` SWAT_FN_FN_567140 â€” find + call (200)
- `0x567170` SWAT_FN_FN_567170 â€” returns ptr (1420)
- `0x567240` SWAT_FN_FN_567240 â€” calls 0x585cb0 + heap funcs (133)
- `0x567270` SWAT_FN_FN_567270 â€” float* compare/set (858)
- `0x567330` SWAT_FN_FN_567330 â€” compare + set (429)
- `0x567370` SWAT_FN_FN_567370 â€” field get (125)
- `0x567380` SWAT_FN_FN_567380 â€” store into object (584)
- `0x5673d0` SWAT_FN_CTOR_5673D0 â€” ctor with EH (401)
- `0x567430` SWAT_FN_CTOR_567430 â€” ctor with EH (401)
- `0x5674d0` SWAT_FN_FN_5674D0 â€” two-param init (672)
- `0x567560` SWAT_FN_FN_567560 â€” init with EH (634)
- `0x567610` SWAT_FN_FN_567610 â€” array index compare (433)
- `0x567660` SWAT_FN_FN_567660 â€” array store (974)
- `0x5676f0` SWAT_FN_FN_5676F0 â€” set field (246)
- `0x567710` SWAT_FN_FN_567710 â€” copy from param (224)
- `0x567730` SWAT_FN_FN_567730 â€” set fields from param (562)
- `0x5677d0` SWAT_FN_FN_5677D0 â€” store pair (190)
- `0x5677f0` SWAT_FN_FN_5677F0 â€” copy pair to out (194)
- `0x567840` SWAT_FN_FN_567840 â€” compare char at +0x60 (453)
- `0x567880` SWAT_FN_FN_567880 â€” timeGetTime based (1125)
- `0x5679b0` SWAT_FN_FN_5679B0 â€” timer/update (2900)
- `0x567c20` SWAT_FN_FN_567C20 â€” flags +0x54 check (528)
- `0x567c70` SWAT_FN_FN_567C70 â€” float calc (1187)
- `0x567d10` SWAT_FN_FN_567D10 â€” index/float calc (1950)
- `0x567e70` SWAT_FN_FN_567E70 â€” float calc (2179)
- `0x568180` SWAT_FN_CTOR_568180 â€” ctor via 0x56b5d0 (187)
- `0x5681d0` SWAT_FN_FN_5681D0 â€” dtor-ish with EH (701)
- `0x568280` SWAT_FN_FN_568280 â€” vcall wrapper (391)
- `0x5682d0` SWAT_FN_FN_5682D0 â€” fn (793)
- `0x568360` SWAT_FN_FN_568360 â€” fn (793, pair of 0x5682d0)
- `0x5684e0` SWAT_FN_FN_5684E0 â€” fn (490, int*)
- `0x568540` SWAT_FN_FN_568540 â€” fn (490, pair of 0x5684e0)
- `0x5685a0` SWAT_FN_FN_5685A0 â€” bool fn (1752)
- `0x5686b0` SWAT_FN_FN_5686B0 â€” vcall result (249)
- `0x5686e0` SWAT_FN_FN_5686E0 â€” returns u16 (280)
- `0x568710` SWAT_FN_FN_568710 â€” returns u16 (280, pair)
- `0x568740` SWAT_FN_FN_568740 â€” returns u16 (280, pair)
- `0x568770` SWAT_FN_FN_568770 â€” vcall + heap (123)
- `0x568790` SWAT_FN_FN_568790 â€” heap + vcall (123)
- `0x5687b0` SWAT_FN_FN_5687B0 â€” fn (334)
- `0x5687f0` SWAT_FN_FN_5687F0 â€” fn (361, 3 params)
- `0x5688c0` SWAT_FN_CTOR_5688C0 â€” ctor with EH (960)
- `0x568a30` SWAT_FN_CTOR_568A30 â€” ctor with EH (713)
- `0x568ae0` SWAT_FN_FN_568AE0 â€” fn (3537)
- `0x568ca0` SWAT_FN_FN_568CA0 â€” fn (11189)
- `0x5696f0` SWAT_FN_FN_5696F0 â€” fn (1396)
- `0x569980` SWAT_FN_CTOR_569980 â€” ctor with EH (401)
- `0x5699e0` SWAT_FN_FN_5699E0 â€” ushort param fn (1231)
- `0x569ab0` SWAT_FN_FN_569AB0 â€” ushort param fn (979)
- `0x569ba0` SWAT_FN_CTOR_569BA0 â€” ctor with EH (911)
- `0x569d20` SWAT_FN_CTOR_569D20 â€” ctor with EH (768)
- `0x569e00` SWAT_FN_FN_569E00 â€” CHAR param fn (4358)
- `0x56a000` SWAT_FN_BIG_56A000 â€” merged blob marker (18653 units)
- `0x56a890` SWAT_FN_CTOR_56A890 â€” ctor with EH (423)
- `0x56a9d0` SWAT_FN_FN_56A9D0 â€” returns int* (2171)
- `0x56ad20` SWAT_FN_CTOR_56AD20 â€” ctor with EH (401)
- `0x56ad80` SWAT_FN_FN_56AD80 â€” string fn (1138)
- `0x56ae90` SWAT_FN_FN_56AE90 â€” two-string fn (1851)
- `0x56af20` SWAT_FN_FN_56AF20 â€” fn (444)
- `0x56af70` SWAT_FN_CTOR_56AF70 â€” ctor (vptr 0x665968)
- `0x56b010` SWAT_FN_FN_56B010 â€” fn (554)
- `0x56b070` SWAT_FN_FN_56B070 â€” fn (465)
- `0x56b0c0` SWAT_FN_FN_56B0C0 â€” fn (604)
- `0x56b120` SWAT_FN_FN_56B120 â€” 3 uint* compare (368)
- `0x56b160` SWAT_FN_FN_56B160 â€” fn (532)
- `0x56b1c0` SWAT_FN_FN_56B1C0 â€” fn (355)
- `0x56b1f0` SWAT_FN_FN_56B1F0 â€” fn (2500, RECT)
- `0x56b3c0` SWAT_FN_FN_56B3C0 â€” fn (842, 3 params)
- `0x56b440` SWAT_FN_FN_56B440 â€” set field (311)
- `0x56b470` SWAT_FN_FN_56B470 â€” COLORREF fn (1258)
- `0x56b550` SWAT_FN_FN_56B550 â€” fn (669, int*)
- `0x56b5d0` SWAT_FN_CTOR_56B5D0 â€” ctor (char*)
- `0x56b650` SWAT_FN_FN_56B650 â€” fn (190)
- `0x56b670` SWAT_FN_FN_56B670 â€” fn (1347)
- `0x56b740` SWAT_FN_FN_56B740 â€” fn (2919)
- `0x56b8f0` SWAT_FN_NULLSUB_56B8F0 â€” empty
- `0x56b930` SWAT_FN_CTOR_56B930 â€” ctor with EH (698)
- `0x56b9c0` SWAT_FN_FN_56B9C0 â€” fn (1462)
- `0x56bb10` SWAT_FN_FN_56BB10 â€” calls heap reset/alloc (135)
- `0x56bb40` SWAT_FN_FN_56BB40 â€” fn (1006)
- `0x56bca0` SWAT_FN_FN_56BCA0 â€” fn (2434, 5 params)
- `0x56bf30` SWAT_FN_FN_56BF30 â€” float* fn (3479)
- `0x56c2b0` SWAT_FN_FN_56C2B0 â€” fn (10249)
- `0x56c880` SWAT_FN_FN_56C880 â€” fn (1423, 2 params)
- `0x56c960` SWAT_FN_FN_56C960 â€” char fn (985)
- `0x56ca30` SWAT_FN_FN_56CA30 â€” float* fn (4876)
- `0x56cd10` SWAT_FN_FN_56CD10 â€” fn (662)
- `0x56cd90` SWAT_FN_FN_56CD90 â€” fn (4057, ushort*)
- `0x56d010` SWAT_FN_FN_56D010 â€” fn (2322)
- `0x56d150` SWAT_FN_FN_56D150 â€” fn (952, uint*)
- `0x56d290` SWAT_FN_FN_56D290 â€” uint* fn (731)
- `0x56d370` SWAT_FN_FN_56D370 â€” fn (5587, 6+ params)
- `0x56d6e0` SWAT_FN_FN_56D6E0 â€” fn (4403)
- `0x56d980` SWAT_FN_FN_56D980 â€” float* fn (2248)
- `0x56dae0` SWAT_FN_FN_56DAE0 â€” copy to out (210)
- `0x56db00` SWAT_FN_FN_56DB00 â€” array get (283)
- `0x56db90` SWAT_FN_FN_56DB90 â€” fn (1678)
- `0x56dcb0` SWAT_FN_FN_56DCB0 â€” fn (1752)
- `0x56de30` SWAT_FN_FN_56DE30 â€” fn (3994)
- `0x56e0c0` SWAT_FN_GET_A0 â€” getter +0xa0
- `0x56e0d0` SWAT_FN_FN_56E0D0 â€” fn (576)
- `0x56e110` SWAT_FN_FN_56E110 â€” fn (1518)
- `0x56e1f0` SWAT_FN_FN_56E1F0 â€” fn (2202, int*)
- `0x56e3a0` SWAT_FN_FN_56E3A0 â€” store from param (686)
- `0x56e3f0` SWAT_FN_FN_56E3F0 â€” fn (638)
- `0x56e460` SWAT_FN_FN_56E460 â€” bool fn (613)
- `0x56e4f0` SWAT_FN_GET_7C â€” get +0x7c (184)
- `0x56e510` SWAT_FN_FN_56E510 â€” fn (470, int*)
- `0x56e570` SWAT_FN_SET_8C â€” store +0x8c (126)
- `0x56e580` SWAT_FN_FN_56E580 â€” heap append + store (218)
- `0x56e5b0` SWAT_FN_FN_56E5B0 â€” heap append + store (218, pair)
- `0x56e5e0` SWAT_FN_FN_56E5E0 â€” bool fn (1493)
- `0x56e6c0` SWAT_FN_FN_56E6C0 â€” set (318)
- `0x56e6e0` SWAT_FN_CTOR_56E6E0 â€” ctor with EH (401)
- `0x56e760` SWAT_FN_CTOR_56E760 â€” ctor with EH (401)
- `0x56e7e0` SWAT_FN_FN_56E7E0 â€” fn with EH (505)
- `0x56e8b0` SWAT_FN_CTOR_56E8B0 â€” ctor with EH (401)
- `0x56e910` SWAT_FN_FN_56E910 â€” fn (1049, 2 params)
- `0x56ea20` SWAT_FN_CTOR_56EA20 â€” ctor with EH (697)
- `0x56ed80` SWAT_FN_FN_56ED80 â€” float* fn (1429)
- `0x56f070` SWAT_FN_MATH_56F070 â€” float math (4353)
- `0x56faa0` SWAT_FN_FN_56FAA0 â€” float* fn (2991)
- `0x56fd80` SWAT_FN_FN_56FD80 â€” float* fn (353)
- `0x56fdd0` SWAT_FN_MATH_56FDD0 â€” float math (1425)
- `0x56ff50` SWAT_FN_FN_56FF50 â€” float* fn (2857)
- `0x570270` SWAT_FN_FN_570270 â€” fn (2094)
- `0x570410` SWAT_FN_FN_570410 â€” float* fn (2042)
- `0x570580` SWAT_FN_FN_570580 â€” fn (717, 4 params)
- `0x570610` SWAT_FN_OUT_0C â€” out param + 0xc (90)
- `0x570630` SWAT_FN_FN_570630 â€” fn (687)
- `0x5706e0` SWAT_FN_FN_5706E0 â€” fn (6248)
- `0x570ca0` SWAT_FN_CTOR_570CA0 â€” ctor with EH (986)
- `0x570da0` SWAT_FN_FN_570DA0 â€” float* fn (2604)
- `0x570fc0` SWAT_FN_FN_570FC0 â€” loop (271)
- `0x571000` SWAT_FN_FN_571000 â€” loop (265)
- `0x571030` SWAT_FN_FN_571030 â€” heap call (88)
- `0x571040` SWAT_FN_FN_571040 â€” fn (908)
- `0x5710d0` SWAT_FN_FN_5710D0 â€” fn (2694, uint*)
- `0x5712d0` SWAT_FN_FN_5712D0 â€” float* fn (1984)
- `0x571560` SWAT_FN_MATH_571560 â€” float math (3062)
- `0x5717f0` SWAT_FN_FN_5717F0 â€” fn (502, int*)
- `0x571850` SWAT_FN_FN_571850 â€” loop (365)
- `0x5718b0` SWAT_FN_FN_5718B0 â€” fn (1033)
- `0x571960` SWAT_FN_FN_571960 â€” loop (595)
- `0x5719c0` SWAT_FN_CTOR_5719C0 â€” ctor with EH (401)
- `0x571a40` SWAT_FN_FN_571A40 â€” float* scale (269)
- `0x571a70` SWAT_FN_FN_571A70 â€” set (282)
- `0x571aa0` SWAT_FN_FN_571AA0 â€” copy (248)
- `0x571ad0` SWAT_FN_FN_571AD0 â€” returns ptr (858)
- `0x571ba0` SWAT_FN_FN_571BA0 â€” fn (952)
- `0x571cd0` SWAT_FN_FN_571CD0 â€” bool fn (2530)
- `0x571e80` SWAT_FN_FN_571E80 â€” fn (672, 5 params)
- `0x571f10` SWAT_FN_FN_571F10 â€” fn (1194)
- `0x572040` SWAT_FN_FN_572040 â€” fn with EH (523)
- `0x5725a0` SWAT_FN_CTOR_5725A0 â€” ctor with EH (401)
- `0x5726c0` SWAT_FN_FN_5726C0 â€” fn (700, 4 params)
- `0x572750` SWAT_FN_FN_572750 â€” fn (1094, 5 params)
- `0x572870` SWAT_FN_FN_572870 â€” fn (649)
- `0x572d10` SWAT_FN_FN_572D10 â€” fn (673, 4 params)
- `0x572da0` SWAT_FN_FN_572DA0 â€” fn (903, 4 params)
- `0x572e90` SWAT_FN_FN_572E90 â€” fn (618)
- `0x5732d0` SWAT_FN_FN_5732D0 â€” fn (728)
- `0x5733a0` SWAT_FN_FN_5733A0 â€” fn (827)
- `0x573460` SWAT_FN_FN_573460 â€” fn (884)
- `0x573510` SWAT_FN_FN_573510 â€” fn (3110)
- `0x5736c0` SWAT_FN_FN_5736C0 â€” u16 get (188)
- `0x5736f0` SWAT_FN_GET_9C â€” get +0x9c (104)
- `0x573700` SWAT_FN_FN_573700 â€” fn (1301)
- `0x573800` SWAT_FN_FN_573800 â€” fn (450)
- `0x573850` SWAT_FN_FN_573850 â€” fn (4975, int*)
- `0x573e00` SWAT_FN_FN_573E00 â€” set pair (235)
- `0x573e70` SWAT_FN_FN_573E70 â€” float store (253)
- `0x573ea0` SWAT_FN_FN_573EA0 â€” copy +0x78 (557)
- `0x573f00` SWAT_FN_FN_573F00 â€” 0x562a40 + 0x5873c0 (336)
- `0x573f40` SWAT_FN_FN_573F40 â€” set with default (169)
- `0x573fb0` SWAT_FN_FN_573FB0 â€” fn (778, 4 params)
- `0x574090` SWAT_FN_FN_574090 â€” fn (1533)
- `0x5756d0` SWAT_FN_FN_5756D0 â€” fn (11810)
- `0x5760d0` SWAT_FN_FN_5760D0 â€” float* fn (5510)
- `0x576580` SWAT_FN_FN_576580 â€” float* fn (3306)
- `0x576850` SWAT_FN_MATH_576850 â€” float math (6671)
- `0x576de0` SWAT_FN_FN_576DE0 â€” uint/float* fn (2034)
- `0x576fa0` SWAT_FN_FN_576FA0 â€” fn (502)

190 listed (3 named); sweep_plan: no trivial stubs, no hash dups; 186 REA'd in parallel in four chunks. Gaps deferred.

- Wrapper-heavy zone again: many thin forwards into 0x56xxx/0x57xxx (`WRAP_<target>`), vcall + table-get stubs, HEAP-based ctors.
- Float/vector kit: `0x568ca0` (11189), `0x56f070` (4353), `0x576850` (6671), `0x5756d0` (11810), `0x56c2b0` (10249), plus ~15 mid-size float* math fns.
- `0x56a000` (18653 units) is an analysis-merged blob - marker only.
- `0x56adf0` could not be decompiled: REA reports it as a mapped analysis address, not a function entry - deferred to the gap/second pass.

## Batch 95 â€” sweep 0x577000-0x587000 (0x10000 window; 3D math + file/UI classes)

- `0x577060` SWAT_FN_FN_577060 â€” fn (1657, ushort*/uint*)
- `0x5771d0` SWAT_FN_CTOR_5771D0 â€” ctor EH (401)
- `0x577270` SWAT_FN_NORMALIZE_3F â€” normalize 3 floats (1/z)
- `0x5772d0` SWAT_FN_FN_5772D0 â€” bool fn (1173)
- `0x5773c0` SWAT_FN_FN_5773C0 â€” fn (1958, 4 params)
- `0x5775a0` SWAT_FN_CTOR_5775A0 â€” ctor EH (389)
- `0x577610` SWAT_FN_CTOR_577610 â€” ctor EH (507)
- `0x577670` SWAT_FN_FN_577670 â€” fn (1741)
- `0x5777f0` SWAT_FN_RESET_5777F0 â€” zeros +0x88..
- `0x5779d0` SWAT_FN_BIG_5779D0 â€” merged blob marker (22670 units)
- `0x5783e0` SWAT_FN_FN_5783E0 â€” fn (456)
- `0x578440` SWAT_FN_FN_578440 â€” fn (456, pair)
- `0x5784a0` SWAT_FN_FN_5784A0 â€” fn (591)
- `0x5785b0` SWAT_FN_FN_5785B0 â€” fn (877, LONG*)
- `0x5789d0` SWAT_FN_INIT_5789D0 â€” init (-1000.0 at +0x1c)
- `0x578a70` SWAT_FN_SET_578A70 â€” set from param
- `0x578aa0` SWAT_FN_RPM_578AA0 â€” rpm = 60/param
- `0x578ad0` SWAT_FN_ANGLE_NORM_A â€” normalize angle to 2pi
- `0x578b30` SWAT_FN_ANGLE_NORM_B â€” normalize angle (pair)
- `0x578b90` SWAT_FN_ANGLE_NORM_C â€” normalize angle (pair)
- `0x578bf0` SWAT_FN_MATH_578BF0 â€” float math (5076)
- `0x579060` SWAT_FN_FN_579060 â€” 3 ptr params (398)
- `0x5790a0` SWAT_FN_MATH_5790A0 â€” float math (575)
- `0x579210` SWAT_FN_MATH_579210 â€” float math (3271)
- `0x579480` SWAT_FN_MATH_579480 â€” float math (500)
- `0x5794c0` SWAT_FN_MATH_5794C0 â€” float math (3549)
- `0x579710` SWAT_FN_MATH_579710 â€” float math (1682)
- `0x5798b0` SWAT_FN_MATH_5798B0 â€” float math (4961)
- `0x579b40` SWAT_FN_MATH_579B40 â€” float math (1847)
- `0x579d00` SWAT_FN_MATH_579D00 â€” float math bool (3213)
- `0x579f60` SWAT_FN_MATH_579F60 â€” float math bool (3479)
- `0x57a1b0` SWAT_FN_FN_57A1B0 â€” fn (1463)
- `0x57a2b0` SWAT_FN_DTOR_57A2B0 â€” releases +0xc
- `0x57a2d0` SWAT_FN_FN_57A2D0 â€” fn (456)
- `0x57a310` SWAT_FN_FN_57A310 â€” jumptable dispatch (272)
- `0x57a320` SWAT_FN_COPY_57A320 â€” copies dwords to out (955)
- `0x57a650` SWAT_FN_FN_57A650 â€” fn (3503)
- `0x57a870` SWAT_FN_FN_57A870 â€” fn (969)
- `0x57aa10` SWAT_FN_DTOR_57AA10 â€” vptr 0x665b5c
- `0x57b390` SWAT_FN_FN_57B390 â€” fn (4518)
- `0x57b640` SWAT_FN_MATH_57B640 â€” float math (1284)
- `0x57bc50` SWAT_FN_FN_57BC50 â€” fn (690, 2 params)
- `0x57bd00` SWAT_FN_CTOR_57BD00 â€” ctor EH (507)
- `0x57bd60` SWAT_FN_FN_57BD60 â€” fn (965)
- `0x57c150` SWAT_FN_FN_57C150 â€” fn (3136)
- `0x57c2d0` SWAT_FN_FN_57C2D0 â€” fn (838)
- `0x57c360` SWAT_FN_FN_57C360 â€” fn (2805)
- `0x57c4b0` SWAT_FN_FN_57C4B0 â€” fn (421)
- `0x57c4f0` SWAT_FN_FN_57C4F0 â€” fn (1872)
- `0x57c660` SWAT_FN_FN_57C660 â€” fn (1443)
- `0x57c730` SWAT_FN_CTOR_57C730 â€” ctor via 0x56b5d0
- `0x57c780` SWAT_FN_CTOR_57C780 â€” ctor EH (701)
- `0x57ca10` SWAT_FN_FN_57CA10 â€” fn (979)
- `0x57cab0` SWAT_FN_MATH_57CAB0 â€” float10 fn (293)
- `0x57caf0` SWAT_FN_FN_57CAF0 â€” fn (3102, returns int*)
- `0x57cd60` SWAT_FN_CTOR_57CD60 â€” ctor EH (825)
- `0x57ce40` SWAT_FN_SET_57CE40 â€” copy +0x10
- `0x57ce70` SWAT_FN_FN_57CE70 â€” fn (6026)
- `0x57d240` SWAT_FN_FN_57D240 â€” fn (5317, 3 params)
- `0x57d420` SWAT_FN_CTOR_57D420 â€” ctor EH (1015)
- `0x57d540` SWAT_FN_CTOR_57D540 â€” ctor EH (1204)
- `0x57d680` SWAT_FN_FN_57D680 â€” fn (940)
- `0x57df30` SWAT_FN_FN_57DF30 â€” fn (5897)
- `0x57e410` SWAT_FN_FN_57E410 â€” fn (2899)
- `0x57e610` SWAT_FN_GET_6C â€” get +0x6c
- `0x57e640` SWAT_FN_FN_57E640 â€” fn (621, 2 params)
- `0x57e6c0` SWAT_FN_FN_57E6C0 â€” fn (1793, 4 params)
- `0x57e800` SWAT_FN_FN_57E800 â€” fn (319)
- `0x57e840` SWAT_FN_FN_57E840 â€” fn (2346)
- `0x57eaf0` SWAT_FN_FN_57EAF0 â€” fn (1824)
- `0x57ec00` SWAT_FN_CTOR_57EC00 â€” ctor EH (401)
- `0x57ec60` SWAT_FN_CTOR_57EC60 â€” ctor EH (401)
- `0x57ed20` SWAT_FN_FN_57ED20 â€” fn (1372, 2 params)
- `0x57ee80` SWAT_FN_CTOR_57EE80 â€” ctor EH (1535)
- `0x57f010` SWAT_FN_FN_57F010 â€” bool fn (5270)
- `0x57f3e0` SWAT_FN_FN_57F3E0 â€” fn (3099, int*)
- `0x57f5d0` SWAT_FN_FN_57F5D0 â€” fn (678, float*)
- `0x57f650` SWAT_FN_FN_57F650 â€” fn (3139)
- `0x57fd50` SWAT_FN_MATH_57FD50 â€” float math (4455)
- `0x580210` SWAT_FN_MATH_580210 â€” float math (3743)
- `0x580530` SWAT_FN_MATH_580530 â€” float math (4039)
- `0x580880` SWAT_FN_MATH_580880 â€” float math (2277)
- `0x580a70` SWAT_FN_FN_580A70 â€” fn (575, 5 params)
- `0x580ac0` SWAT_FN_MATH_580AC0 â€” float math (3374)
- `0x580e90` SWAT_FN_MATH_580E90 â€” float math (1737)
- `0x581090` SWAT_FN_FN_581090 â€” fn (983, byte* x3)
- `0x581150` SWAT_FN_FN_581150 â€” fn (1064, int*)
- `0x5811f0` SWAT_FN_FN_5811F0 â€” fn (1085, int*)
- `0x581290` SWAT_FN_BIG_581290 â€” merged blob marker (17313 units)
- `0x581cb0` SWAT_FN_FN_581CB0 â€” fn (9450)
- `0x582310` SWAT_FN_FN_582310 â€” fn (5187)
- `0x5825f0` SWAT_FN_FN_5825F0 â€” fn (4258)
- `0x582860` SWAT_FN_MATH_582860 â€” float math (8664)
- `0x582da0` SWAT_FN_FN_582DA0 â€” fn (1085, int*)
- `0x582e60` SWAT_FN_FN_582E60 â€” fn (1261, 4 params)
- `0x582f00` SWAT_FN_DTOR_582F00 â€” releases +8
- `0x582f20` SWAT_FN_FN_582F20 â€” fn (485, 2 params)
- `0x582f90` SWAT_FN_FN_582F90 â€” fn (1733, 3 params)
- `0x5830e0` SWAT_FN_FN_5830E0 â€” fn (8701)
- `0x583680` SWAT_FN_FN_583680 â€” fn (3325, 4 params)
- `0x583910` SWAT_FN_CTOR_583910 â€” ctor EH (401)
- `0x583990` SWAT_FN_FN_583990 â€” vcall result (292)
- `0x5839c0` SWAT_FN_FN_5839C0 â€” fn (387, 4 params)
- `0x583a10` SWAT_FN_SET_9C â€” stores +0x9c
- `0x583b30` SWAT_FN_FN_583B30 â€” fn (467)
- `0x583b80` SWAT_FN_FN_583B80 â€” fn (2020, int*)
- `0x583cf0` SWAT_FN_FN_583CF0 â€” fn (503, int*)
- `0x583d50` SWAT_FN_FN_583D50 â€” fn (389, 4 params)
- `0x583d90` SWAT_FN_FN_583D90 â€” heap op (186)
- `0x583db0` SWAT_FN_FN_583DB0 â€” heap op (186, pair)
- `0x583e70` SWAT_FN_FN_583E70 â€” bool fn (644, int*)
- `0x583f10` SWAT_FN_OUT_14 â€” out param + 0x14 (91)
- `0x583f30` SWAT_FN_CTOR_583F30 â€” ctor (0x56af70)
- `0x583f70` SWAT_FN_CTOR_583F70 â€” ctor EH (519)
- `0x583fe0` SWAT_FN_FN_583FE0 â€” fn (1826, 3 params)
- `0x584200` SWAT_FN_FN_584200 â€” fn (2324, byte*)
- `0x584320` SWAT_FN_FN_584320 â€” fn (2305, uint)
- `0x584530` SWAT_FN_FN_584530 â€” fn (2264, byte*, 3 params)
- `0x5847a0` SWAT_FN_FN_5847A0 â€” fn (1792)
- `0x584900` SWAT_FN_FN_584900 â€” fn (1792, pair)
- `0x584a60` SWAT_FN_FN_584A60 â€” fn (2749)
- `0x584c40` SWAT_FN_FN_584C40 â€” fn (2731)
- `0x584e70` SWAT_FN_CTOR_584E70 â€” ctor EH (519)
- `0x584f70` SWAT_FN_CTOR_584F70 â€” ctor (0x56af70, pair)
- `0x584fb0` SWAT_FN_CTOR_584FB0 â€” ctor EH (519, pair)
- `0x585240` SWAT_FN_FN_585240 â€” fn (1800, int, byte*)
- `0x585360` SWAT_FN_FN_585360 â€” fn (2071, int, uint)
- `0x585950` SWAT_FN_CRIT_INIT â€” InitializeCriticalSection
- `0x5859a0` SWAT_FN_CRIT_FN_5859A0 â€” critical section fn (869)
- `0x585a40` SWAT_FN_CRIT_FN_585A40 â€” critical section fn (2359)
- `0x585bc0` SWAT_FN_FN_585BC0 â€” fn (1643, 5 params)
- `0x585cb0` SWAT_FN_FN_585CB0 â€” fn (1284)
- `0x585d60` SWAT_FN_FN_585D60 â€” fn (661)
- `0x585dd0` SWAT_FN_FN_585DD0 â€” fn (661, pair)
- `0x585e40` SWAT_FN_FN_585E40 â€” fn (2808)
- `0x586100` SWAT_FN_CTOR_586100 â€” ctor (0x56af70)
- `0x586140` SWAT_FN_DTOR_586140 â€” vptr 0x665d88
- `0x5861e0` SWAT_FN_FN_5861E0 â€” fn (520, int*)
- `0x586360` SWAT_FN_FN_586360 â€” fn (918, int*)
- `0x586440` SWAT_FN_FN_586440 â€” fn (3200, byte*, ushort*)
- `0x5865d0` SWAT_FN_FN_5865D0 â€” fn (3184, int, uint)

151 listed (8 named); sweep_plan: 1 nullsub (`0x585560`), no hash dups; 142 REA'd in parallel in three chunks. Gaps deferred.

- Merged blobs: `0x5779d0` (22670 units), `0x581290` (17313 units) - markers only.
- `0x583dd0` could not be decompiled: REA reports it as a mapped analysis address, not a function entry - deferred (second occurrence of this pattern, after 0x56adf0).
- 3D/vector math kit: `0x578bf0` (5076), `0x579210`, `0x5794c0`, `0x5798b0`, `0x579d00`/`0x579f60` (bool), `0x57b640`, `0x57fd50`, `0x580210`, `0x580530`, `0x580880`, `0x580ac0`, `0x580e90`, `0x582860` (8664); `0x577270` normalizes 3 floats by 1/z; `0x578ad0`/`0x578b30`/`0x578b90` normalize angles into [-2pi, 2pi].
- File/stream + UI class members: `0x577060`, `0x57caf0`, `0x57ce70`, `0x57d240`, `0x5830e0` (8701), `0x581cb0` (9450), `0x582310`, `0x5825f0`, `0x586440`, `0x5865d0`.
- Critical-section kit: `0x585950` InitializeCriticalSection, `0x5859a0` (869), `0x585a40` (2359).
- Ctors/dtors: ~20 EH ctors, `0x57aa10` (vptr 0x665b5c), `0x586140` (vptr 0x665d88), plus vptr pairs.

## Batch 96 â€” sweep 0x587000-0x597000 (0x10000 window; sparse: file mapping + float kit)

- `0x587070` SWAT_FN_RESET_587070 â€” reset fields
- `0x5870a0` SWAT_FN_FILE_OPEN â€” CreateFile wrapper
- `0x587160` SWAT_FN_FILE_MAP â€” MapViewOfFile wrapper
- `0x5871f0` SWAT_FN_FILE_UNMAP â€” UnmapViewOfFile
- `0x587250` SWAT_FN_FILE_RELEASE â€” release via 0x59b530
- `0x587270` SWAT_FN_MATH_587270 â€” float math (1389)
- `0x5873c0` SWAT_FN_MATH_5873C0 â€” float math (1067)
- `0x5874c0` SWAT_FN_INIT_5874C0 â€” init (+0x28 = 1)
- `0x5874f0` SWAT_FN_FN_5874F0 â€” bool fn (6206)
- `0x5878c0` SWAT_FN_MATH_5878C0 â€” float math (2766)
- `0x587a80` SWAT_FN_DEC_14 â€” decrements +0x14
- `0x587ea0` SWAT_FN_HANDLER_587EA0 â€” int-param handler (tentative)
- `0x587fd0` SWAT_FN_HANDLER_587FD0 â€” int-param handler (tentative)
- `0x588530` SWAT_FN_HANDLER_588530 â€” int-param handler (tentative)
- `0x588670` SWAT_FN_HANDLER_588670 â€” int-param handler (tentative)

15 listed; sweep_plan: no trivial stubs or hash dups; all 15 REA'd. This window is mostly empty address space (only 15 functions in 64 KB) - remaining gaps noted for the second pass.

- File-mapping kit: `0x5870a0` open (CreateFile), `0x587160` map (MapViewOfFile), `0x5871f0` unmap (UnmapViewOfFile), `0x587250` release via 0x59b530, `0x587070` field reset.
- Float math: `0x587270` (1389), `0x5873c0` (1067), `0x5878c0` (2766).
- Int-param handler family (tentative): `0x587ea0`, `0x587fd0`, `0x588530`, `0x588670`.
- `0x5874f0` bool fn (6206), `0x5874c0` init (+0x28 = 1), `0x587a80` decrements +0x14.

## Batch 97 â€” sweep 0x597000-0x5a7000 (0x10000 window; crit-section manager + file/stream)

- `0x59a570` SWAT_FN_FN_59A570 â€” fn (260, int*)
- `0x59ac90` SWAT_FN_FN_59AC90 â€” fn (2040)
- `0x59ae00` SWAT_FN_CTOR_59AE00 â€” ctor EH (513)
- `0x59af50` SWAT_FN_FN_59AF50 â€” fn (438)
- `0x59afa0` SWAT_FN_FN_59AFA0 â€” fn (460)
- `0x59aff0` SWAT_FN_FN_59AFF0 â€” fn (1468, 4 params)
- `0x59b100` SWAT_FN_FN_59B100 â€” fn (6387, int*)
- `0x59b530` SWAT_FN_FN_59B530 â€” fn (1313, byte*)
- `0x59b670` SWAT_FN_FN_59B670 â€” fn (643, 3 params)
- `0x59b6f0` SWAT_FN_FN_59B6F0 â€” fn (982, returns ptr)
- `0x59b790` SWAT_FN_BIG_59B790 â€” merged blob marker (18242 units)
- `0x59c490` SWAT_FN_WRAP_59C490 â€” 0x59b670 + vcall
- `0x59c630` SWAT_FN_FN_59C630 â€” fn (483, 5 params)
- `0x59c670` SWAT_FN_FN_59C670 â€” fn (12116)
- `0x59ce20` SWAT_FN_VCALL_24 â€” vcall [param+0x24]
- `0x59ce40` SWAT_FN_FN_59CE40 â€” fn (826, 5 params)
- `0x59cef0` SWAT_FN_FN_59CEF0 â€” fn (7648, 6 params)
- `0x59d3c0` SWAT_FN_FN_59D3C0 â€” fn (2122, 6 params)
- `0x59d550` SWAT_FN_FN_59D550 â€” fn (246, 4 ptr params)
- `0x59d580` SWAT_FN_FN_59D580 â€” fn (2977, 3 params)
- `0x59d6c0` SWAT_FN_FN_59D6C0 â€” fn (6354, 6 params)
- `0x59da50` SWAT_FN_FN_59DA50 â€” fn (1231, 2 params)
- `0x59db40` SWAT_FN_FN_59DB40 â€” fn (598)
- `0x59dbb0` SWAT_FN_FN_59DBB0 â€” fn (851)
- `0x59dc40` SWAT_FN_FN_59DC40 â€” fn (400)
- `0x59dcb0` SWAT_FN_FN_59DCB0 â€” bool fn (225)
- `0x59dce0` SWAT_FN_FN_59DCE0 â€” fn (326)
- `0x59dd10` SWAT_FN_CTOR_59DD10 â€” ctor EH (1444)
- `0x59de80` SWAT_FN_CTOR_59DE80 â€” ctor EH (1444, pair)
- `0x59dfc0` SWAT_FN_FN_59DFC0 â€” fn (1234, +0xbc)
- `0x59e110` SWAT_FN_FN_59E110 â€” fn (1772)
- `0x59e900` SWAT_FN_FN_59E900 â€” fn (3314, crit section)
- `0x59eb20` SWAT_FN_GET_59EB20 â€” returns ptr (lazy global)
- `0x59eb70` SWAT_FN_FN_59EB70 â€” fn (1862)
- `0x59f130` SWAT_FN_FN_59F130 â€” fn (2014, crit)
- `0x59f380` SWAT_FN_FN_59F380 â€” fn (2522, crit, int param)
- `0x59f580` SWAT_FN_FN_59F580 â€” fn (1321, crit)
- `0x59f670` SWAT_FN_FN_59F670 â€” fn (896, crit)
- `0x59f700` SWAT_FN_FN_59F700 â€” fn (2374, char param)
- `0x59f8c0` SWAT_FN_FN_59F8C0 â€” fn (2331, int param)
- `0x59fa80` SWAT_FN_FN_59FA80 â€” fn (1072)
- `0x59fb40` SWAT_FN_FN_59FB40 â€” fn (2767, 2 params, crit)
- `0x59fd10` SWAT_FN_FN_59FD10 â€” fn (2521, int*)
- `0x59feb0` SWAT_FN_WRAP_5D8D10 â€” 0x5d8d10(&DAT_006b32fc, 0x331, 0)
- `0x59ff00` SWAT_FN_FN_59FF00 â€” fn (1550)
- `0x5a0020` SWAT_FN_FN_5A0020 â€” fn (1024, crit)
- `0x5a00d0` SWAT_FN_CRIT_WRAP_A â€” EnterCriticalSection + fn
- `0x5a0130` SWAT_FN_FN_5A0130 â€” fn (2379, int param)
- `0x5a02c0` SWAT_FN_FN_5A02C0 â€” fn (2167, int param)
- `0x5a0400` SWAT_FN_FN_5A0400 â€” fn (2171, int param, pair of 0x5a02c0)
- `0x5a0540` SWAT_FN_FN_5A0540 â€” fn (1367, local buffer)
- `0x5a06f0` SWAT_FN_FN_5A06F0 â€” fn (1688, crit)
- `0x5a07d0` SWAT_FN_FN_5A07D0 â€” fn (1511)
- `0x5a08b0` SWAT_FN_WRAP_5A3600 â€” calls 0x5a3600
- `0x5a08e0` SWAT_FN_FN_5A08E0 â€” fn (2246)
- `0x5a0a40` SWAT_FN_FN_5A0A40 â€” fn (1944, 2 params, crit)
- `0x5a0bd0` SWAT_FN_FN_5A0BD0 â€” fn (1301, crit)
- `0x5a0ca0` SWAT_FN_FN_5A0CA0 â€” fn (1295, crit)
- `0x5a0d70` SWAT_FN_WRAP_5A0CA0 â€” 0x5a0ca0 + 0x5a0bd0
- `0x5a0d90` SWAT_FN_FN_5A0D90 â€” fn (1397, 2 params)
- `0x5a0e80` SWAT_FN_FN_5A0E80 â€” fn (4507, 2 params)
- `0x5a11f0` SWAT_FN_FN_5A11F0 â€” fn (3115, 2 params)
- `0x5a1420` SWAT_FN_FN_5A1420 â€” fn (5147, int param)
- `0x5a1820` SWAT_FN_FN_5A1820 â€” fn (2852)
- `0x5a1a40` SWAT_FN_FN_5A1A40 â€” fn (1421, crit)
- `0x5a1b30` SWAT_FN_FN_5A1B30 â€” fn (1294, uint param)
- `0x5a1c20` SWAT_FN_FN_5A1C20 â€” fn (1809)
- `0x5a1d60` SWAT_FN_FN_5A1D60 â€” fn (1718, crit, int*)
- `0x5a1e50` SWAT_FN_FN_5A1E50 â€” fn (1885, 2 params, crit)
- `0x5a1fa0` SWAT_FN_CRIT_WRAP_B â€” EnterCriticalSection + int*
- `0x5a1ff0` SWAT_FN_FN_5A1FF0 â€” fn (1243, crit)
- `0x5a20b0` SWAT_FN_FN_5A20B0 â€” fn (1301, crit, pair of 0x5a0bd0)
- `0x5a2180` SWAT_FN_FN_5A2180 â€” fn (2741)
- `0x5a24c0` SWAT_FN_FN_5A24C0 â€” fn (2758, 5 params)
- `0x5a2720` SWAT_FN_FN_5A2720 â€” fn (1434, crit)
- `0x5a2860` SWAT_FN_WRAP_5A2C50 â€” calls 0x5a2c50
- `0x5a2870` SWAT_FN_WRAP_59DCB0 â€” calls 0x59dcb0
- `0x5a2890` SWAT_FN_FN_5A2890 â€” fn (294)
- `0x5a28c0` SWAT_FN_FN_5A28C0 â€” fn (306)
- `0x5a2900` SWAT_FN_FN_5A2900 â€” fn (761)
- `0x5a2c50` SWAT_FN_FN_5A2C50 â€” fn (514)
- `0x5a2ca0` SWAT_FN_FN_5A2CA0 â€” fn (711)
- `0x5a2d10` SWAT_FN_FN_5A2D10 â€” fn (3908)
- `0x5a3030` SWAT_FN_CTOR_5A3030 â€” ctor (vptr + 729 units)
- `0x5a30b0` SWAT_FN_FN_5A30B0 â€” fn (3026, int*)
- `0x5a32d0` SWAT_FN_FN_5A32D0 â€” fn (3993, int*)
- `0x5a3600` SWAT_FN_FN_5A3600 â€” fn (339)
- `0x5a3720` SWAT_FN_FN_5A3720 â€” fn (1418, crit)
- `0x5a3820` SWAT_FN_FN_5A3820 â€” fn (4321)
- `0x5a3ac0` SWAT_FN_FN_5A3AC0 â€” fn (929, 3 params)
- `0x5a3bd0` SWAT_FN_FN_5A3BD0 â€” fn (661, 4 params)
- `0x5a3c30` SWAT_FN_FN_5A3C30 â€” fn (415, 3 params)
- `0x5a3cc0` SWAT_FN_FN_5A3CC0 â€” fn (273, 3 params)
- `0x5a3d00` SWAT_FN_FN_5A3D00 â€” fn (2079)
- `0x5a3e90` SWAT_FN_FN_5A3E90 â€” fn (1488, returns ptr)
- `0x5a4120` SWAT_FN_FN_5A4120 â€” fn (2129)
- `0x5a44b0` SWAT_FN_FN_5A44B0 â€” fn (1295, crit)
- `0x5a45b0` SWAT_FN_FN_5A45B0 â€” fn (2216, crit)
- `0x5a47a0` SWAT_FN_FN_5A47A0 â€” fn (1889, crit)
- `0x5a48f0` SWAT_FN_FN_5A48F0 â€” fn (1214)
- `0x5a49e0` SWAT_FN_FN_5A49E0 â€” fn (1134, crit)
- `0x5a4ad0` SWAT_FN_FN_5A4AD0 â€” fn (2437, crit)
- `0x5a54a0` SWAT_FN_BIG_5A54A0 â€” merged blob marker (14696 units)
- `0x5a61b0` SWAT_FN_FN_5A61B0 â€” fn (434)
- `0x5a6210` SWAT_FN_FN_5A6210 â€” fn (1839, ptr param)
- `0x5a65d0` SWAT_FN_CTOR_5A65D0 â€” ctor EH (498)
- `0x5a6650` SWAT_FN_CLEAR_217C â€” clears +0x217c
- `0x5a6660` SWAT_FN_FN_5A6660 â€” fn (4639, 2 params)
- `0x5a69a0` SWAT_FN_FN_5A69A0 â€” fn (2769, int*)
- `0x5a6bc0` SWAT_FN_FN_5A6BC0 â€” fn (3818, ptr param)
- `0x5a6e30` SWAT_FN_FN_5A6E30 â€” fn (3484, ptr param)

115 listed (4 named); sweep_plan: no trivial stubs or hash dups; 111 REA'd in parallel in three chunks. Gaps deferred.

- Heavy critical-section usage everywhere (Enter/LeaveCriticalSection, LPCRITICAL_SECTION members) - a thread-safe manager class.
- File/stream kit: `0x59b530` (release used by batch 96), `0x59b670`, `0x59b6f0`, `0x59c490` wrapper.
- Big workers: `0x59c670` (12116), `0x59cef0` (7648), `0x59d6c0` (6354), `0x59b100` (6387), `0x5a6660` (4639), `0x5a3820` (4321), `0x5a0e80` (4507), `0x5a1420` (5147).
- Ctors: `0x59dd10`/`0x59de80` identical pair (1444), `0x59ae00`, `0x5a3030` (vptr), `0x5a65d0`.
- Lazy global getter `0x59eb20`; vcall `0x59ce20`; `0x5a6650` clears +0x217c.
- Merged blobs: `0x59b790` (18242 units), `0x5a54a0` (14696 units) - markers only.

## Batch 98 â€” sweep 0x5a7000-0x5b7000 (0x10000 window; net/socket layer + thread-safe manager)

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
- `0x5ab6e0` SWAT_FN_RETCONST_5AB6E0 â€” returns 0xfffffffd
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
- `0x5ae3f0` SWAT_FN_GET_ARG0 â€” returns arg0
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
- `0x5af8c0` SWAT_FN_WSA_ERROR_5AF8C0 â€” WSAGetLastError wrapper
- `0x5af8e0` SWAT_FN_FN_5AF8E0
- `0x5af8f0` SWAT_FN_FN_5AF8F0
- `0x5af900` SWAT_FN_FN_5AF900
- `0x5af910` SWAT_FN_FN_5AF910
- `0x5af9a0` SWAT_FN_FN_5AF9A0
- `0x5af9c0` SWAT_FN_GET_24 â€” getter +0x24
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
- `0x5b1d40` SWAT_FN_NTOHL_WRAP â€” ntohl(+0x18)
- `0x5b1d50` SWAT_FN_FN_5B1D50
- `0x5b1ec0` SWAT_FN_FN_5B1EC0
- `0x5b1ff0` SWAT_FN_NTOHS_WRAP â€” ntohs(+0x16)
- `0x5b2000` SWAT_FN_FN_5B2000
- `0x5b2010` SWAT_FN_GET_14 â€” returns +0x14
- `0x5b2020` SWAT_FN_FN_5B2020
- `0x5b2050` SWAT_FN_FN_5B2050
- `0x5b2080` SWAT_FN_CRIT_INIT_5B2080 â€” InitializeCriticalSection (global)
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
- `0x5b4160` SWAT_FN_THUNK_5B9B00 â€” thunk -> 0x5b9b00
- `0x5b4170` SWAT_FN_FN_5B4170
- `0x5b41b0` SWAT_FN_FN_5B41B0
- `0x5b41f0` SWAT_FN_FN_5B41F0
- `0x5b43e0` SWAT_FN_FN_5B43E0
- `0x5b4cb0` SWAT_FN_FN_5B4CB0
- `0x5b4da0` SWAT_FN_FN_5B4DA0
- `0x5b51c0` SWAT_FN_FN_5B51C0
- `0x5b5650` SWAT_FN_FN_5B5650
- `0x5b57f0` SWAT_FN_GET_0 â€” getter [ecx]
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
- `0x5b6bf0` SWAT_FN_WRAP_5B6AF0_A â€” 0x5b6af0(1,param)
- `0x5b6c00` SWAT_FN_WRAP_5B6AF0_B â€” 0x5b6af0(2,param) bool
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

## Batch 99 â€” sweep 0x5b7000-0x5c7000 (0x10000 window; net/manager continuation + MD5 + Unicode helpers)

- `0x5b7160` SWAT_FN_FN_5B7160
- `0x5b7310` SWAT_FN_CRIT_FN_5B7310 â€” PRTL_CRITICAL_SECTION_DEBUG (2273)
- `0x5b7480` SWAT_FN_CRIT_FN_5B7480 â€” LPCRITICAL_SECTION (2080)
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
- `0x5b80c0` SWAT_FN_MD5_RESET â€” wrapper -> 0x5b80d0
- `0x5b80d0` SWAT_FN_MD5_INIT â€” MD5 init (0x67452301...)
- `0x5b8100` SWAT_FN_MD5_UPDATE â€” MD5 block update (2190, tentative)
- `0x5b81e0` SWAT_FN_MD5_FINAL â€” MD5 finalize (1360, tentative)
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
- `0x5b96d0` SWAT_FN_REG_QUERY â€” registry value query (lpValueName)
- `0x5b97a0` SWAT_FN_FN_5B97A0
- `0x5b98d0` SWAT_FN_MB_TO_WIDE â€” MultiByteToWideChar wrapper
- `0x5b9900` SWAT_FN_FN_5B9900
- `0x5b9a50` SWAT_FN_WIDE_TO_MB â€” WideCharToMultiByte wrapper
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
- `0x5bf890` SWAT_FN_RET_186D7 â€” 0x5bf850(0x186dd); return 0x186d7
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
- `0x5c6430` SWAT_FN_BIT_TEST_5C6430 â€” ~param >> 1 & 1
- `0x5c6440` SWAT_FN_BIT_TEST_5C6440 â€” (param & 5) == 0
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

## Batch 100 â€” sweep 0x5c7000-0x5d7000 (0x10000 window; manager/net continuation)

- `0x5c7050` SWAT_FN_FN_5C7050
- `0x5c7360` SWAT_FN_SET_94_4 â€” stores +0x94 = 4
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
- `0x5d4b80` SWAT_FN_DTOR_667ED8_A â€” vptr 0x667ed8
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
- `0x5d6df0` SWAT_FN_WRAP_5D6ED0_A â€” 0x5d6ed0(0)
- `0x5d6e40` SWAT_FN_WRAP_5D6ED0_B â€” 0x5d6ed0(1)
- `0x5d6e80` SWAT_FN_DTOR_667ED8_B â€” vptr 0x667ed8
- `0x5d6ea0` SWAT_FN_DTOR_667ED8_C â€” vptr 0x667ed8
- `0x5d6ed0` SWAT_FN_CTOR_667ED8 â€” vptr 0x667ed8
- `0x5d6f20` SWAT_FN_FN_5D6F20
- `0x5d6f40` SWAT_FN_FN_5D6F40

220 listed (0 named, 4 library auto-filtered); sweep_plan: no trivial stubs, no hash dups; 216 REA'd in parallel in five chunks. Gaps deferred.

- Continuation of the crit-section manager / net layer; many near-identical ~667/1082-unit locked members.
- Nine more ~9.7k-unit near-identical worker instantiations (`0x5c7f80`, `0x5d2a10`, `0x5d2e30`, `0x5d3470`, `0x5d3d30`, ...).
- Big workers: `0x5d0dc0` (8188), `0x5cda70` (4973), `0x5d0840`/`0x5d3890` (5440), `0x5d4150` (5492), `0x5d69f0` (4364), `0x5d6160` (4276).
- CTOR/DTOR family at vptr 0x667ed8: `0x5d6ed0` ctor, `0x5d4b80`/`0x5d6e80`/`0x5d6ea0` dtors, wrappers `0x5d6df0`/`0x5d6e40`.
- Filler auto-named `SWAT_FN_FN_<addr>` for the naming pass.

## Batch 101 â€” catch-up: 70 unprocessed functions below 0x5d7000 (pass-1 rescan)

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
- `0x40bee0` SWAT_FN_BIG_40BEE0 â€” merged blob marker (65233 units)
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
- `0x44e880` SWAT_FN_CRIT_INIT_44E880 â€” InitializeCriticalSection
- `0x44e8d0` SWAT_FN_FN_44E8D0
- `0x44e930` SWAT_FN_FN_44E930
- `0x44ea50` SWAT_FN_FN_44EA50
- `0x44eab0` SWAT_FN_FN_44EAB0
- `0x44eb80` SWAT_FN_CTOR_65ECDC â€” ctor (vptr 0x65ecdc)
- `0x44ebd0` SWAT_FN_DEC_14_44EBD0 â€” decrement pair (+0x14)
- `0x44ec00` SWAT_FN_TIMER_44EC00 â€” timeGetTime based
- `0x44ec50` SWAT_FN_FN_44EC50
- `0x44ec90` SWAT_FN_FN_44EC90
- `0x44ee60` SWAT_FN_FN_44EE60
- `0x44eed0` SWAT_FN_CTOR_HEAP_44EED0 â€” ctor (0x555bd0(0x14) + vptr)
- `0x44eef0` SWAT_FN_FN_44EEF0
- `0x44ef50` SWAT_FN_WRAP_555C80 â€” 0x555c80(1)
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
- `0x49a4e0` SWAT_FN_THUNK_490EA0 â€” thunk -> 0x490ea0
- `0x4ae280` SWAT_FN_THUNK_460F90 â€” thunk -> 0x460f90
- `0x4f1470` SWAT_FN_FN_4F1470
- `0x55a1b0` SWAT_FN_GET_3C â€” getter +0x3c
- `0x5af9c0` SWAT_FN_GET_24 â€” getter +0x24

Rescan of `swat-named103.rzdb` found exactly 70 unnamed non-library functions below 0x5d7000 (no whole region was missing). Handling: 62 swept here; 5 refused by REA as mapped non-function addresses (`0x426f40`, `0x466fb0`, `0x46d030`, `0x56adf0`, `0x583dd0`) - deferred to a manual/analysis pass; 2 giant analysis artifacts kept as blob markers (`0x4306e0` spans 1.9 MB, `0x4312e0` spans 262 KB); `0x40bee0` decompiled to 65233 units and is a merged blob marker too.

- `0x409d40`-`0x409e00` are 12 near-identical 268-unit dispatch stubs (the callback targets referenced by batch-90 wrappers).
- `0x44e000` cluster: crit-section kit (`0x44e880` InitializeCriticalSection, `0x44e930`/`0x44ea50`/`0x44eab0` locked fns), heap ctor `0x44eed0` (0x555bd0(0x14)), vptr ctor `0x44eb80` (0x65ecdc), `timeGetTime` `0x44ec00`, `0x44efc0` (1469).
- Thunks: `0x49a4e0` -> 0x490ea0, `0x4ae280` -> 0x460f90.
- Two 4-byte getters missed earlier: `0x55a1b0` (+0x3c), `0x5af9c0` (+0x24).

## Batch 102 â€” sweep 0x5d7000-0x5e7000 (0x10000 window; manager continuation + repeated worker families)

- `0x5d7000` SWAT_FN_WRAP_5D4A20 â€” calls 0x5d4a20
- `0x5d7040` SWAT_FN_FN_5D7040
- `0x5d70c0` SWAT_FN_WRAP_5D48C0 â€” calls 0x5d48c0
- `0x5d70d0` SWAT_FN_FN_5D70D0
- `0x5d7160` SWAT_FN_FN_5D7160
- `0x5d71e0` SWAT_FN_FN_5D71E0
- `0x5d7260` SWAT_FN_FN_5D7260
- `0x5d72e0` SWAT_FN_FN_5D72E0
- `0x5d7360` SWAT_FN_WRAP_5D5690 â€” calls 0x5d5690
- `0x5d7380` SWAT_FN_WRAP_5D5820 â€” calls 0x5d5820
- `0x5d73a0` SWAT_FN_BOOL_5D73A0 â€” bool (calls 0x5d7360)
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
- `0x5d8df0` SWAT_FN_CLEAR_1A0 â€” clears +0x1a0
- `0x5d8e00` SWAT_FN_GET_5D8E00 â€” byte getter
- `0x5d8e10` SWAT_FN_GET_5D8E10 â€” byte getter (pair)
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
- `0x5da7c0` SWAT_FN_SET_50 â€” stores +0x50
- `0x5da7f0` SWAT_FN_FN_5DA7F0
- `0x5da8f0` SWAT_FN_WRAP_5DAC00 â€” calls 0x5dac00
- `0x5da920` SWAT_FN_FN_5DA920
- `0x5dac00` SWAT_FN_FN_5DAC00
- `0x5dac20` SWAT_FN_FN_5DAC20
- `0x5dae20` SWAT_FN_FN_5DAE20
- `0x5dae60` SWAT_FN_FN_5DAE60
- `0x5daea0` SWAT_FN_FN_5DAEA0
- `0x5daee0` SWAT_FN_FN_5DAEE0
- `0x5daf20` SWAT_FN_WRAP_5DAF40 â€” 0x5db710 + 0x5daf40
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
- `0x5e3040` SWAT_FN_COPY_9F0 â€” copies into +0x9f0
- `0x5e3270` SWAT_FN_CLEAR_9F0 â€” clears +0x9f0
- `0x5e32c0` SWAT_FN_CHECK_9F4 â€” checks +0x9f4
- `0x5e32f0` SWAT_FN_CHECK_9EC_A â€” checks +0x9ec
- `0x5e3310` SWAT_FN_CHECK_9EC_B â€” checks +0x9ec
- `0x5e3380` SWAT_FN_CLEAR_9EC â€” clears +0x9ec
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

## Batch 103 â€” sweep 0x5e7000-0x5f7000 (0x10000 window; sound/UI wrappers + math)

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
- `0x5e86c0` SWAT_FN_WRAP_623040 â€” calls 0x623040
- `0x5e86d0` SWAT_FN_WRAP_622F30 â€” calls 0x622f30
- `0x5e86e0` SWAT_FN_WRAP_623250 â€” calls 0x623250
- `0x5e86f0` SWAT_FN_WRAP_623150 â€” calls 0x623150
- `0x5e8700` SWAT_FN_WRAP_623E30 â€” calls 0x623e30
- `0x5e8710` SWAT_FN_WRAP_623E40 â€” calls 0x623e40
- `0x5e8720` SWAT_FN_WRAP_623B40 â€” calls 0x623b40
- `0x5e8830` SWAT_FN_FN_5E8830
- `0x5e8d60` SWAT_FN_ANGLE_NORM_D â€” normalize angle to 2pi
- `0x5e93d0` SWAT_FN_FN_5E93D0
- `0x5e9a60` SWAT_FN_FN_5E9A60
- `0x5e9c50` SWAT_FN_FN_5E9C50
- `0x5e9c70` SWAT_FN_FN_5E9C70
- `0x5e9cc0` SWAT_FN_FN_5E9CC0
- `0x5e9ce0` SWAT_FN_WRAP_622A30 â€” calls 0x622a30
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
- `0x5eb350` SWAT_FN_CTOR_HEAP_5EB350 â€” ctor (0x555bd0(0x14) + vptr)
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
- `0x5ef4d0` SWAT_FN_LOG_5EF4D0 â€” calls 0x403300 (log)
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

## Batch 104 â€” sweep 0x5f7000-0x607000 (0x10000 window; class member families)

- `0x5f75a0` SWAT_FN_FN_5F75A0
- `0x5f7840` SWAT_FN_CTOR_668620 â€” ctor (vptr 0x668620)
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
- `0x5fce80` SWAT_FN_VPTR_SET_D56C_ALIAS â€” byte-identical to 0x4719c0 (hash dup)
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
- `0x6016d0` SWAT_FN_CTOR_668B98 â€” ctor (vptr 0x668b98)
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
- `0x6042b0` SWAT_FN_CTOR_668FE0 â€” ctor (vptr 0x668fe0)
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

## Batch 105 â€” sweep 0x607000-0x617000 (0x10000 window; class members + math kit)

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
- `0x60a250` SWAT_FN_MATH_60A250 â€” float10 dot-ish
- `0x60a280` SWAT_FN_FN_60A280
- `0x60a610` SWAT_FN_FN_60A610
- `0x60a6c0` SWAT_FN_FN_60A6C0
- `0x60ab20` SWAT_FN_FN_60AB20
- `0x60ae80` SWAT_FN_FN_60AE80
- `0x60b050` SWAT_FN_CTOR_6694EC â€” ctor (vptr 0x6694ec)
- `0x60ba80` SWAT_FN_FN_60BA80
- `0x60bce0` SWAT_FN_CTOR_6695B4 â€” ctor (vptr 0x6695b4)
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
- `0x6127f0` SWAT_FN_CTOR_6699EC â€” ctor (vptr 0x6699ec)
- `0x612b30` SWAT_FN_FN_612B30
- `0x612f10` SWAT_FN_CTOR_669AD8 â€” ctor (vptr 0x669ad8)
- `0x614100` SWAT_FN_FN_614100
- `0x614330` SWAT_FN_FN_614330
- `0x614580` SWAT_FN_FN_614580
- `0x615100` SWAT_FN_SUB_3F â€” subtract 3 floats
- `0x615130` SWAT_FN_FN_615130
- `0x615350` SWAT_FN_FN_615350
- `0x6153c0` SWAT_FN_VPTR_INIT_65E6CC â€” vptr 0x65e6cc
- `0x615420` SWAT_FN_FN_615420
- `0x6157c0` SWAT_FN_CTOR_669BE4 â€” ctor (vptr 0x669be4)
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

## Batch 106 â€” sweep 0x617000-0x627000 (0x10000 window; repeated EH families + officer lookups)

- `0x6175c0` SWAT_FN_FN_6175C0
- `0x617620` SWAT_FN_FN_617620
- `0x6176d0` SWAT_FN_THUNK_5DE4D0 â€” thunk -> 0x5de4d0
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
- `0x619be0` SWAT_FN_VPTR_INIT_65DCDC â€” vptr 0x65dcdc
- `0x619da0` SWAT_FN_FN_619DA0
- `0x619f00` SWAT_FN_FN_619F00
- `0x619fa0` SWAT_FN_FN_619FA0
- `0x61a0e0` SWAT_FN_FN_61A0E0
- `0x61a100` SWAT_FN_FN_61A100
- `0x61a120` SWAT_FN_FN_61A120
- `0x61a140` SWAT_FN_FN_61A140
- `0x61a160` SWAT_FN_WRAP_6271A0 â€” calls 0x6271a0
- `0x61a170` SWAT_FN_FN_61A170
- `0x61a1f0` SWAT_FN_FN_61A1F0
- `0x61a220` SWAT_FN_FN_61A220
- `0x61a3b0` SWAT_FN_FN_61A3B0
- `0x61a550` SWAT_FN_FN_61A550
- `0x61a560` SWAT_FN_FN_61A560
- `0x61a570` SWAT_FN_FN_61A570
- `0x61a5b0` SWAT_FN_WRAP_627840 â€” 0x627840(0.1f)
- `0x61a5c0` SWAT_FN_FN_61A5C0
- `0x61a870` SWAT_FN_FN_61A870
- `0x61a990` SWAT_FN_FN_61A990
- `0x61ab60` SWAT_FN_WRAP_6274C0 â€” calls 0x6274c0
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
- `0x622a30` SWAT_FN_ARRAY_GET_ALIAS â€” byte-identical to 0x48c550 (hash dup)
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
- `0x624620` SWAT_FN_OFC_LOOKUP_A â€” find officer by param (called from 0x4bb1e0)
- `0x624650` SWAT_FN_OFC_LOOKUP_B â€” find current officer
- `0x624680` SWAT_FN_FN_624680
- `0x6247d0` SWAT_FN_FN_6247D0
- `0x624810` SWAT_FN_FN_624810
- `0x624890` SWAT_FN_FN_624890
- `0x6248c0` SWAT_FN_FN_6248C0
- `0x624950` SWAT_FN_FN_624950
- `0x624b00` SWAT_FN_CTOR_66AED4 â€” ctor (vptr 0x66aed4)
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

## Batch 107 â€” sweep 0x627000-0x637000 (0x10000 window; CRT region)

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
- `0x62a1fa` SWAT_FN_CRT_LOCAL_UNWIND2 â€” __local_unwind2
- `0x62a262` SWAT_FN_CRT_ABNORMAL_TERMINATION â€” __abnormal_termination
- `0x62a285` SWAT_FN_CRT_NLG_NOTIFY1 â€” __NLG_Notify1
- `0x62a28e` SWAT_FN_FN_62A28E
- `0x62a2c0` SWAT_FN_CRT_STRCHR â€” _strchr
- `0x62a37c` SWAT_FN_FN_62A37C
- `0x62a3d3` SWAT_FN_FN_62A3D3
- `0x62a48f` SWAT_FN_FN_62A48F
- `0x62a547` SWAT_FN_FN_62A547
- `0x62a627` SWAT_FN_FN_62A627
- `0x62a6b2` SWAT_FN_FN_62A6B2
- `0x62a6c0` SWAT_FN_CRT_STRNCMP â€” _strncmp
- `0x62a6f8` SWAT_FN_FN_62A6F8
- `0x62a776` SWAT_FN_FN_62A776
- `0x62a7b7` SWAT_FN_FN_62A7B7
- `0x62a813` SWAT_FN_FN_62A813
- `0x62a87d` SWAT_FN_FN_62A87D
- `0x62a8d5` SWAT_FN_FN_62A8D5
- `0x62a8fc` SWAT_FN_CRT_MALLOC â€” _malloc
- `0x62a90e` SWAT_FN_CRT_NH_MALLOC â€” __nh_malloc
- `0x62a93a` SWAT_FN_FN_62A93A
- `0x62a9a1` SWAT_FN_FN_62A9A1
- `0x62aa00` SWAT_FN_FN_62AA00
- `0x62ab18` SWAT_FN_FN_62AB18
- `0x62ab6a` SWAT_FN_FN_62AB6A
- `0x62ab91` SWAT_FN_FN_62AB91
- `0x62ac66` SWAT_FN_FN_62AC66
- `0x62accc` SWAT_FN_FN_62ACCC
- `0x62acf9` SWAT_FN_FN_62ACF9
- `0x62ad0a` SWAT_FN_CRT_EXIT â€” __exit
- `0x62ad1b` SWAT_FN_FN_62AD1B
- `0x62adc0` SWAT_FN_FN_62ADC0
- `0x62adc9` SWAT_FN_FN_62ADC9
- `0x62add2` SWAT_FN_FN_62ADD2
- `0x62adfa` SWAT_FN_FN_62ADFA
- `0x62ae30` SWAT_FN_FN_62AE30
- `0x62ae5f` SWAT_FN_FN_62AE5F
- `0x62af2c` SWAT_FN_FN_62AF2C
- `0x62aff4` SWAT_FN_FN_62AFF4
- `0x62b014` SWAT_FN_CRT_TIMET_FROM_FT â€” ___timet_from_ft
- `0x62b078` SWAT_FN_FN_62B078
- `0x62b0a7` SWAT_FN_FN_62B0A7
- `0x62b18f` SWAT_FN_FN_62B18F
- `0x62b1be` SWAT_FN_FN_62B1BE
- `0x62b2c8` SWAT_FN_FN_62B2C8
- `0x62b2ea` SWAT_FN_FN_62B2EA
- `0x62b44b` SWAT_FN_FN_62B44B
- `0x62b477` SWAT_FN_FN_62B477
- `0x62b510` SWAT_FN_FN_62B510
- `0x62b850` SWAT_FN_CRT_STRNCPY â€” _strncpy
- `0x62b94e` SWAT_FN_FN_62B94E
- `0x62b976` SWAT_FN_FN_62B976
- `0x62b99e` SWAT_FN_FN_62B99E
- `0x62b9d0` SWAT_FN_FN_62B9D0
- `0x62bae0` SWAT_FN_CRT_STRSTR â€” _strstr
- `0x62bbb1` SWAT_FN_FN_62BBB1
- `0x62bbe2` SWAT_FN_CRT_FCLOSE_LK â€” __fclose_lk
- `0x62bc2e` SWAT_FN_FN_62BC2E
- `0x62bc6a` SWAT_FN_FN_62BC6A
- `0x62bc9b` SWAT_FN_FN_62BC9B
- `0x62bcae` SWAT_FN_FN_62BCAE
- `0x62bd10` SWAT_FN_FN_62BD10
- `0x62bd5e` SWAT_FN_FN_62BD5E
- `0x62bd90` SWAT_FN_CRT_STRNCAT â€” _strncat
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
- `0x62c4b0` SWAT_FN_CRT_STRREV â€” __strrev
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
- `0x62cc25` SWAT_FN_CRT_AMSG_EXIT â€” __amsg_exit
- `0x62cc4a` SWAT_FN_FN_62CC4A
- `0x62cc6e` SWAT_FN_CRT_CXX_THROW_EXCEPTION â€” __CxxThrowException
- `0x62ccb0` SWAT_FN_CRT_STRRCHR â€” _strrchr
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
- `0x62d4cf` SWAT_FN_THUNK_62D919 â€” thunk -> 0x62d919
- `0x62d4ec` SWAT_FN_FN_62D4EC
- `0x62d506` SWAT_FN_FN_62D506
- `0x62d560` SWAT_FN_FN_62D560
- `0x62d659` SWAT_FN_FN_62D659
- `0x62d791` SWAT_FN_FN_62D791
- `0x62d7c0` SWAT_FN_CRT_MEMCHR â€” _memchr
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
- `0x62e020` SWAT_FN_CRT_STRLEN â€” _strlen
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
- `0x632230` SWAT_FN_CRT_CINTRINDISP2 â€” __cintrindisp2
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
- `0x633d3b` SWAT_FN_CRT_FREEBUF â€” __freebuf
- `0x633d66` SWAT_FN_FN_633D66
- `0x633df3` SWAT_FN_FN_633DF3
- `0x633e1d` SWAT_FN_FN_633E1D
- `0x633f8d` SWAT_FN_FN_633F8D
- `0x634055` SWAT_FN_FN_634055
- `0x6343a0` SWAT_FN_FN_6343A0
- `0x6343b7` SWAT_FN_CRT_START_ONE_ARG_ERROR â€” __startOneArgErrorHandler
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
- `0x6356c0` SWAT_FN_CRT_MEMSET â€” _memset
- `0x635720` SWAT_FN_CRT_STRCMP â€” _strcmp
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

## Batch 108 â€” sweep 0x637000-0x647000 (0x10000 window; CRT tail + import thunks)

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
- `0x637da4` SWAT_FN_CRT_ADD_12 â€” ___add_12
- `0x637e5d` SWAT_FN_FN_637E5D
- `0x637f24` SWAT_FN_FN_637F24
- `0x638144` SWAT_FN_FN_638144
- `0x6381c0` SWAT_FN_FN_6381C0
- `0x638453` SWAT_FN_FN_638453
- `0x638706` SWAT_FN_FN_638706
- `0x63891d` SWAT_FN_FN_63891D
- `0x638945` SWAT_FN_RET0_638945 â€” returns 0
- `0x638988` SWAT_FN_FN_638988
- `0x6389e0` SWAT_FN_FN_6389E0
- `0x638ab0` SWAT_FN_FN_638AB0
- `0x638bd5` SWAT_FN_CRT_MBSNBICOLL â€” __mbsnbicoll
- `0x638c14` SWAT_FN_FN_638C14
- `0x638c82` SWAT_FN_FN_638C82
- `0x638ce3` SWAT_FN_FN_638CE3
- `0x638f60` SWAT_FN_FN_638F60
- `0x6390e7` SWAT_FN_FN_6390E7
- `0x63913f` SWAT_FN_FN_63913F
- `0x6391a6` SWAT_FN_FN_6391A6
- `0x63923d` SWAT_FN_FN_63923D
- `0x639270` SWAT_FN_RTLUNWIND â€” RtlUnwind
- `0x639276` SWAT_FN_DSOUND_CREATE_THUNK â€” DirectSoundCreate thunk
- `0x63927c` SWAT_FN_DDRAW_ENUM_THUNK â€” DirectDrawEnumerateA thunk
- `0x639282` SWAT_FN_DDRAW_CREATE_THUNK â€” DirectDrawCreate thunk
- `0x639290` SWAT_FN_CRT_MEMCCPY â€” __memccpy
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

## Batch 112 â€” pass 2 gap-code range 1 (0x401000-0x501000): Ghidra-only functions missed by rizin

- `0x401f70` SWAT_FN_DTOR_65D3AC â€” dtor (vptr 0x65d3ac, releases +4)
- `0x401fb0` SWAT_FN_FN_401FB0
- `0x401fd0` SWAT_FN_FN_401FD0
- `0x402000` SWAT_FN_FN_402000
- `0x4022a0` SWAT_FN_FN_4022A0 â€” registers callbacks (0x62a5a5)
- `0x4022f0` SWAT_FN_FN_4022F0
- `0x4023b0` SWAT_FN_FN_4023B0
- `0x403040` SWAT_FN_DTOR_65D3F4 â€” dtor (vptr 0x65d3f4)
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
- `0x409640` SWAT_FN_FN_409640 â€” dtor-ish (vptr 0x65d568)
- `0x409810` SWAT_FN_FN_409810
- `0x409850` SWAT_FN_DTOR_65D4EC â€” dtor (vptr 0x65d4ec)
- `0x409870` SWAT_FN_DTOR_65D4DC â€” dtor (vptr 0x65d4dc)
- `0x4098b0` SWAT_FN_FN_4098B0
- `0x409930` SWAT_FN_FN_409930
- `0x409960` SWAT_FN_FN_409960
- `0x4099e0` SWAT_FN_FN_4099E0
- `0x409a10` SWAT_FN_FN_409A10
- `0x409f10` SWAT_FN_FN_409F10
- `0x40a100` SWAT_FN_FN_40A100
- `0x40a200` SWAT_FN_FN_40A200
- `0x40a960` SWAT_FN_DTOR_65D5C4 â€” dtor (vptr 0x65d5c4)
- `0x40a980` SWAT_FN_FN_40A980
- `0x40a9b0` SWAT_FN_FN_40A9B0
- `0x40aa50` SWAT_FN_FN_40AA50
- `0x40e120` SWAT_FN_FN_40E120
- `0x40e2f0` SWAT_FN_FN_40E2F0
- `0x40e360` SWAT_FN_FN_40E360
- `0x40e3e0` SWAT_FN_DTOR_65D6CC_B â€” dtor (vptr 0x65d6cc)
- `0x40e4d0` SWAT_FN_FN_40E4D0
- `0x40e5a0` SWAT_FN_FN_40E5A0
- `0x40e650` SWAT_FN_FN_40E650
- `0x40e710` SWAT_FN_FN_40E710
- `0x40e720` SWAT_FN_FN_40E720
- `0x40e740` SWAT_FN_FN_40E740
- `0x40e8c0` SWAT_FN_FN_40E8C0
- `0x40e8e0` SWAT_FN_FN_40E8E0
- `0x40f600` SWAT_FN_DTOR_65D70C â€” dtor (vptr 0x65d70c)
- `0x40f730` SWAT_FN_DTOR_65D6FC â€” dtor (vptr 0x65d6fc)
- `0x40f770` SWAT_FN_FN_40F770
- `0x40f7a0` SWAT_FN_FN_40F7A0
- `0x40f820` SWAT_FN_FN_40F820
- `0x40f850` SWAT_FN_FN_40F850
- `0x410ab0` SWAT_FN_FN_410AB0
- `0x410ad0` SWAT_FN_FN_410AD0
- `0x410af0` SWAT_FN_FN_410AF0
- `0x410b10` SWAT_FN_FN_410B10
- `0x4110f0` SWAT_FN_FN_4110F0
- `0x411260` SWAT_FN_VPTR_SET_65D794 â€” vptr store 0x65d794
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
- `0x412600` SWAT_FN_DTOR_65D820 â€” dtor (vptr 0x65d820)
- `0x412640` SWAT_FN_FN_412640
- `0x412670` SWAT_FN_FN_412670
- `0x412720` SWAT_FN_FN_412720
- `0x412980` SWAT_FN_FN_412980
- `0x413000` SWAT_FN_FN_413000
- `0x413190` SWAT_FN_TIMER_413190 â€” timeGetTime based (525)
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
- `0x426d30` SWAT_FN_DTOR_65E478 â€” dtor (vptr 0x65e478)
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
- `0x42ad70` SWAT_FN_DTOR_65E4B0 â€” dtor (vptr 0x65e4b0)
- `0x42ad90` SWAT_FN_VPTR_SET_65E4B8 â€” vptr store 0x65e4b8
- `0x42adc0` SWAT_FN_DTOR_65E4A0 â€” dtor (vptr 0x65e4a0)
- `0x42ae00` SWAT_FN_FN_42AE00
- `0x42ae30` SWAT_FN_FN_42AE30
- `0x42aeb0` SWAT_FN_FN_42AEB0
- `0x42aee0` SWAT_FN_FN_42AEE0
- `0x42af60` SWAT_FN_FN_42AF60
- `0x42b140` SWAT_FN_FN_42B140
- `0x42b400` SWAT_FN_FN_42B400
- `0x42bd40` SWAT_FN_DTOR_65E4D8 â€” dtor (vptr 0x65e4d8)
- `0x42bd80` SWAT_FN_FN_42BD80
- `0x42bdb0` SWAT_FN_FN_42BDB0
- `0x42be90` SWAT_FN_FN_42BE90
- `0x42bf80` SWAT_FN_FN_42BF80
- `0x42c530` SWAT_FN_FN_42C530
- `0x42c7a0` SWAT_FN_FN_42C7A0
- `0x42cf00` SWAT_FN_DTOR_65E500 â€” dtor (vptr 0x65e500)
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
- `0x472b70` SWAT_FN_FN_472B70 â€” via 0x62a7b7 (308)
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
- `0x47b060` SWAT_FN_CRIT_DELETE_WRAPPER â€” DeleteCriticalSection wrapper
- `0x4842f0` SWAT_FN_FN_4842F0
- `0x4846d0` SWAT_FN_FN_4846D0
- `0x4846f0` SWAT_FN_FN_4846F0
- `0x484710` SWAT_FN_FN_484710
- `0x484790` SWAT_FN_FN_484790
- `0x486d30` SWAT_FN_FN_486D30
- `0x486e00` SWAT_FN_FN_486E00
- `0x486e20` SWAT_FN_FN_486E20
- `0x48ea20` SWAT_FN_THUNK_503CA0 â€” thunk -> 0x503ca0
- `0x493330` SWAT_FN_FN_493330
- `0x4940b0` SWAT_FN_FN_4940B0
- `0x4943f0` SWAT_FN_FN_4943F0
- `0x494c70` SWAT_FN_FN_494C70
- `0x494cf0` SWAT_FN_DTOR_660780 â€” dtor (vptr 0x660780)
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
- `0x49a0d0` SWAT_FN_DTOR_660A54 â€” dtor (vptr 0x660a54)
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
- `0x4a83b0` SWAT_FN_DTOR_6613B0 â€” dtor (vptr 0x6613b0)
- `0x4a83d0` SWAT_FN_DTOR_661378 â€” dtor (vptr 0x661378)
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
- `0x4bc860` SWAT_FN_THUNK_4E66C0 â€” thunk -> 0x4e66c0
- `0x4c0c10` SWAT_FN_RAND_FN_4C0C10 â€” uses _rand (1351)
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
- `0x4e11f0` SWAT_FN_VPTR_SET_65E6CC_B â€” vptr store 0x65e6cc
- `0x4f04e0` SWAT_FN_FN_4F04E0
- `0x4f0670` SWAT_FN_FN_4F0670
- `0x4f0780` SWAT_FN_FN_4F0780
- `0x4f0aa0` SWAT_FN_FN_4F0AA0

396 functions Ghidra knows but rizin never promoted (diffed REA list_procedures vs rizin aflj, excluding entries inside rizin function bodies). Functions created in the project with `af @ addr`, then REA-decompiled. The bulk are MSVC scalar-deleting dtors (130-unit byte-param pattern: call base dtor, free if flag&1) and vptr dtors/dtors reachable only via vtables, plus a run of ~60 identical 456/457-unit EH ctor instantiations at 0x4174d0-0x41a870. Remaining candidates: range2 (662) and range3-sparse (162) follow in later batches; the >=0x639c60 Unwind@ fragment region is excluded as EH landing pads, not functions.

## Batch 113 â€” pass 2 gap-code range 2 (0x501000-0x601000): Ghidra-only functions missed by rizin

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
- `0x51f5c0` SWAT_FN_DTOR_6632C8 â€” dtor (vptr 0x6632c8)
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
- `0x5362b0` SWAT_FN_VPTR_SET_663AFC â€” vptr store 0x663afc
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
- `0x53ad40` SWAT_FN_THUNK_5356B0 â€” thunk -> 0x5356b0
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
- `0x5576a0` SWAT_FN_DTOR_66572C â€” dtor (vptr 0x66572c)
- `0x557780` SWAT_FN_FN_557780
- `0x5577b0` SWAT_FN_FN_5577B0
- `0x5577d0` SWAT_FN_FN_5577D0
- `0x55794e` SWAT_FN_CATCH_55794E â€” EH catch handler -> 0x55793d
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
- `0x5698f0` SWAT_FN_DTOR_665908 â€” dtor (vptr 0x665908)
- `0x569930` SWAT_FN_FN_569930
- `0x569960` SWAT_FN_FN_569960
- `0x569b70` SWAT_FN_DTOR_665910 â€” dtor (vptr 0x665910)
- `0x569c80` SWAT_FN_FN_569C80
- `0x569ca0` SWAT_FN_FN_569CA0
- `0x56a8f0` SWAT_FN_FN_56A8F0
- `0x56a910` SWAT_FN_FN_56A910
- `0x56ac90` SWAT_FN_DTOR_66592C â€” dtor (vptr 0x66592c)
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
- `0x572640` SWAT_FN_DTOR_665A2C â€” dtor (vptr 0x665a2c)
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
- `0x5860c0` SWAT_FN_CRIT_DELETE_WRAPPER_B â€” DeleteCriticalSection wrapper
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
- `0x5a358f` SWAT_FN_CATCH_5A358F â€” EH catch handler
- `0x5a4780` SWAT_FN_FN_5A4780
- `0x5a4ab0` SWAT_FN_FN_5A4AB0
- `0x5a4e90` SWAT_FN_FN_5A4E90
- `0x5a4fa0` SWAT_FN_FN_5A4FA0
- `0x5a52c0` SWAT_FN_FN_5A52C0
- `0x5a7355` SWAT_FN_CATCH_5A7355 â€” EH catch handler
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
- `0x5af3e0` SWAT_FN_RET1_5AF3E0 â€” returns 1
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
- `0x5b6ce0` SWAT_FN_DTOR_6667DC â€” dtor (vptr 0x6667dc)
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
- `0x5bc5f5` SWAT_FN_CATCH_5BC5F5 â€” EH catch handler
- `0x5bd0f0` SWAT_FN_FN_5BD0F0
- `0x5bd4c0` SWAT_FN_FN_5BD4C0
- `0x5bd690` SWAT_FN_FN_5BD690
- `0x5bd890` SWAT_FN_FN_5BD890
- `0x5bdd00` SWAT_FN_FN_5BDD00
- `0x5be1b0` SWAT_FN_FN_5BE1B0
- `0x5be390` SWAT_FN_FN_5BE390
- `0x5bf260` SWAT_FN_FN_5BF260
- `0x5bfc10` SWAT_FN_FN_5BFC10
- `0x5bfe62` SWAT_FN_CATCH_5BFE62 â€” EH catch handler
- `0x5c0471` SWAT_FN_CATCH_5C0471 â€” EH catch handler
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
- `0x5cad95` SWAT_FN_CATCH_5CAD95 â€” EH catch handler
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
- `0x5cde0a` SWAT_FN_CATCH_5CDE0A â€” EH catch handler
- `0x5cdf00` SWAT_FN_FN_5CDF00
- `0x5ce500` SWAT_FN_FN_5CE500
- `0x5ce640` SWAT_FN_FN_5CE640
- `0x5ce900` SWAT_FN_FN_5CE900
- `0x5ce9f0` SWAT_FN_FN_5CE9F0
- `0x5cee30` SWAT_FN_FN_5CEE30
- `0x5cf2a0` SWAT_FN_FN_5CF2A0
- `0x5cf3da` SWAT_FN_CATCH_5CF3DA â€” EH catch handler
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
- `0x5d9fcb` SWAT_FN_CATCH_5D9FCB â€” EH catch handler
- `0x5da0a8` SWAT_FN_CATCH_5DA0A8 â€” EH catch handler
- `0x5da26d` SWAT_FN_CATCH_5DA26D â€” EH catch handler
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
- `0x5f06d0` SWAT_FN_DTOR_668158 â€” dtor (vptr 0x668158)
- `0x5f06f0` SWAT_FN_FN_5F06F0
- `0x5f0720` SWAT_FN_DTOR_668150 â€” dtor (vptr 0x668150)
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
- `0x5f3430` SWAT_FN_DTOR_668324 â€” dtor (vptr 0x668324)
- `0x5f3450` SWAT_FN_FN_5F3450
- `0x5f3480` SWAT_FN_DTOR_66831C â€” dtor (vptr 0x66831c)
- `0x5f34a0` SWAT_FN_FN_5F34A0
- `0x5f34d0` SWAT_FN_DTOR_668314 â€” dtor (vptr 0x668314)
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
- `0x5f6480` SWAT_FN_DTOR_668510 â€” dtor (vptr 0x668510)
- `0x5f64a0` SWAT_FN_FN_5F64A0
- `0x5f66b0` SWAT_FN_FN_5F66B0
- `0x5f6cd0` SWAT_FN_FN_5F6CD0
- `0x5f7260` SWAT_FN_FN_5F7260
- `0x5f7820` SWAT_FN_FN_5F7820
- `0x5f7b20` SWAT_FN_FN_5F7B20
- `0x5f8560` SWAT_FN_FN_5F8560
- `0x5f87c0` SWAT_FN_FN_5F87C0
- `0x5f8a70` SWAT_FN_FN_5F8A70
- `0x5f95e0` SWAT_FN_DTOR_668794 â€” dtor (vptr 0x668794)
- `0x5f9600` SWAT_FN_FN_5F9600
- `0x5f9630` SWAT_FN_DTOR_66878C â€” dtor (vptr 0x66878c)
- `0x5f9650` SWAT_FN_DTOR_668784 â€” dtor (vptr 0x668784)
- `0x5f9670` SWAT_FN_FN_5F9670
- `0x5f9710` SWAT_FN_FN_5F9710
- `0x5f97b0` SWAT_FN_FN_5F97B0
- `0x5f9b50` SWAT_FN_FN_5F9B50
- `0x5f9e20` SWAT_FN_DTOR_6687F8 â€” dtor (vptr 0x6687f8)
- `0x5f9e40` SWAT_FN_FN_5F9E40
- `0x5f9e70` SWAT_FN_DTOR_6687F0 â€” dtor (vptr 0x6687f0)
- `0x5f9e90` SWAT_FN_FN_5F9E90
- `0x5fa020` SWAT_FN_FN_5FA020
- `0x5fa340` SWAT_FN_FN_5FA340
- `0x5fa9c0` SWAT_FN_DTOR_66888C â€” dtor (vptr 0x66888c)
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

## Batch 114 â€” pass 2 gap-code range 3 sparse (0x601000-0x639c60): Ghidra-only functions missed by rizin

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
- `0x6067a0` SWAT_FN_DTOR_669208 â€” dtor (vptr 0x669208)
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
- `0x628970` SWAT_FN_DTOR_66AECC â€” dtor (vptr 0x66aecc)
- `0x628990` SWAT_FN_FN_628990
- `0x6289c0` SWAT_FN_FN_6289C0
- `0x629c3b` SWAT_FN_FN_629C3B
- `0x629c95` SWAT_FN_FN_629C95
- `0x629d4b` SWAT_FN_FN_629D4B
- `0x629e33` SWAT_FN_FN_629E33
- `0x629eba` SWAT_FN_WRAP_62A776_B â€” 0x62a776 registration wrapper
- `0x629feb` SWAT_FN_FN_629FEB
- `0x62a0c6` SWAT_FN_FN_62A0C6
- `0x62a477` SWAT_FN_FN_62A477
- `0x62a48e` SWAT_FN_NULLSUB_62A48E â€” empty
- `0x62aafd` SWAT_FN_FN_62AAFD
- `0x636ca3` SWAT_FN_AMSG_EXIT_2 â€” __amsg_exit(2) wrapper
- `0x637570` SWAT_FN_FN_637570

162 functions Ghidra knows but rizin never promoted (same diff method). 160 created in the project with `af @ addr` (2 overlap neighbours after creation: 0x6065d2, 0x606740 - registered by flag). All 162 REA-decompiled in two parallel chunks. Bulk are again scalar-deleting dtors and vptr dtors reachable only via vtables, plus state-check helpers around +0x428/+0x4a4/+0x290 and the 0x62a776 registration wrappers. Remaining pass 2: 12 fragments + 23 merged blobs (notes/process/swat-gaps.md); >=0x639c60 Unwind@ fragments excluded.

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

## Batch 3A-1 â€” pass 3A-1: rename top centrality hubs (confident subset)

- `0x534430` SWAT_FN_ARRAY_GET_CHECKED_534430 â€” was SWAT_FN_FN_534430 - bounds-checked array get (+0x30)
- `0x55fe30` SWAT_FN_PUSH_PTR_55FE30 â€” was SWAT_FN_FN_55FE30 - append ptr to +0x18 array (cap 500)
- `0x5b9c40` SWAT_FN_DTOR_66684C â€” was SWAT_FN_FN_5B9C40 - dtor (vptr 0x66684c)
- `0x5cc2f0` SWAT_FN_RELEASE_REF_5CC2F0 â€” was SWAT_FN_FN_5CC2F0 - interlocked release (tentative)
- `0x62ab18` SWAT_FN_CRT_SPRINTF â€” was SWAT_FN_FN_62AB18 - sprintf (651 callers)
- `0x6316f1` SWAT_FN_CRT_ENTER_CRITICAL_SECTION â€” was SWAT_FN_FN_6316F1 - EnterCriticalSection by index
- `0x631752` SWAT_FN_CRT_LEAVE_CRITICAL_SECTION â€” was SWAT_FN_FN_631752 - LeaveCriticalSection by index
- `0x6389e0` SWAT_FN_CRT_STRCMP2 â€” was SWAT_FN_FN_6389E0 - strcmp impl (1159 callers)

In-degree computed from rizin `aaa; axlj` on a disposable copy (112745 xrefs; projects don't persist xrefs and `aa` alone creates none). Queue: 3487 placeholders, score = 2*CALL + refs. Top hubs are mostly CRT (0x6389e0 strcmp with 1159 callers, 0x62ab18 sprintf-family with 651). Only confidently identified entries renamed here; the rest stay queued for 3B. rz-ghidra plugin present but fails on Ghidra 12.2 sleigh XML, so REA remains the decompiler - see notes/process/pass3-naming.md.

## Batch 3A-2 â€” pass 3A-2: rename next-40 centrality hubs (confident subset)

- `0x406d90` SWAT_FN_DTOR_406D90 â€” was SWAT_FN_FN_406D90 - releases both members
- `0x5b6760` SWAT_FN_RELEASE_REFCOUNT_5B6760 â€” was SWAT_FN_FN_5B6760 - InterlockedDecrement release + vcall delete
- `0x5b6c20` SWAT_FN_TIMER_REMAINING_5B6C20 â€” was SWAT_FN_FN_5B6C20 - ms remaining to deadline (+0x28/+0x2c)
- `0x5b9bf0` SWAT_FN_CTOR_66684C â€” was SWAT_FN_FN_5B9BF0 - ctor (vptr 0x66684c), pair of DTOR_66684C
- `0x5b9d60` SWAT_FN_APPEND_BYTE_5B9D60 â€” was SWAT_FN_FN_5B9D60 - append 1 byte via 0x5b9d20
- `0x5b9d90` SWAT_FN_APPEND_WORD_5B9D90 â€” was SWAT_FN_FN_5B9D90 - append 2 bytes via 0x5b9d20
- `0x5b9da0` SWAT_FN_APPEND_DWORD_5B9DA0 â€” was SWAT_FN_FN_5B9DA0 - append 4 bytes via 0x5b9d20
- `0x629d9c` SWAT_FN_CRT_THROW_INVALID_STRING_POSITION â€” was SWAT_FN_FN_629D9C - throws "invalid string position"
- `0x62bbb1` SWAT_FN_CRT_FCLOSE â€” was SWAT_FN_FN_62BBB1 - locked fclose wrapper (__fclose_lk)
- `0x62ecc3` SWAT_FN_CRT_TLS_BLOCK_62ECC3 â€” was SWAT_FN_FN_62ECC3 - CRT TLS get block (TlsGetValue)

Ranks 41-80 of the centrality queue decompiled with deeper reads (1500-char heads). Renamed only the confidently identified subset; the rest stay queued for 3B. Notable: 0x62ecc3 is the CRT TLS block getter (GetLastError + TlsGetValue), 0x629d9c throws 'invalid string position', 0x62bbb1 is the locked fclose wrapper, 0x5b6c20 returns ms remaining to a GetTickCount deadline.

## Batch 3A-3 â€” pass 3A-3: rename ranks 81-120 centrality hubs (confident subset)

- `0x4756b0` SWAT_FN_VEC3_NEAR_4756B0 â€” was SWAT_FN_FN_4756B0 - vec3 vs vec3: all |diff| < eps
- `0x55ff40` SWAT_FN_OPEN_FILE_55FF40 â€” was SWAT_FN_FN_55FF40 - fclose old handle, fopen by mode 1/2/3, store handle (tentative)
- `0x56af20` SWAT_FN_FIND_BY_STRCMP_56AF20 â€” was SWAT_FN_FN_56AF20 - linear search of ptr array via CRT_STRCMP2
- `0x5aea00` SWAT_FN_WSTR_COMPARE_5AEA00 â€” was SWAT_FN_FN_5AEA00 - wide-string compare (-1/0/1, length tie-break)
- `0x5b7f80` SWAT_FN_CTOR_66680C â€” was SWAT_FN_FN_5B7F80 - ctor (vptr 0x66680c)
- `0x5dae20` SWAT_FN_MD5_F_5DAE20 â€” was SWAT_FN_FN_5DAE20 - MD5 round-1 F((x^z)&y^z) + rol + B
- `0x5dae60` SWAT_FN_MD5_G_5DAE60 â€” was SWAT_FN_FN_5DAE60 - MD5 round-2 G((x^y)&z^y) + rol + B
- `0x5daea0` SWAT_FN_MD5_H_5DAEA0 â€” was SWAT_FN_FN_5DAEA0 - MD5 round-3 H(x^y^z) + rol + B
- `0x5daee0` SWAT_FN_MD5_I_5DAEE0 â€” was SWAT_FN_FN_5DAEE0 - MD5 round-4 I(y^(x|~z)) + rol + B
- `0x5ed8c0` SWAT_FN_CTOR_6680A0 â€” was SWAT_FN_FN_5ED8C0 - ctor (vptr 0x6680a0)
- `0x62bcae` SWAT_FN_CRT_FGETS_62BCAE â€” was SWAT_FN_FN_62BCAE - fgets impl (stops at newline/EOF, null-terminates)
- `0x62c531` SWAT_FN_CRT_WCSLEN â€” was SWAT_FN_FN_62C531 - wcslen (count wide chars to null)
- `0x6320b0` SWAT_FN_CRT_STRCPY â€” was SWAT_FN_FN_6320B0 - strcpy (dword-at-a-time, 0x7efefeff zero-byte trick)
- `0x63221c` SWAT_FN_CRT_TLS_PLUS_C_63221C â€” was SWAT_FN_FN_63221C - returns CRT_TLS_BLOCK_62ECC3() + 0xc

Ranks 81-120 decompiled (REA heads, 1500-char pages; fuller second pages for 0x62bcae/0x55ff40/0x5aea00). Renamed only the confidently identified subset (14); the other 26 stay queued. Deferred: 5b9xxx serializer/stream family (0x5b9f20, 0x5b97a0, 0x5b9df0, 0x5cea90, 0x5cead0) and 55xxxx get-or-create map family (0x55db90, 0x55e060, 0x55a520) and 4e7xxx spatial-grid family (0x4e7050, 0x4e72c0, 0x503d20) go to 3B subsystem clusters; event-state setter 0x5e2d50, string-insert core 0x5aa060, ctor 0x5ed8c0-adjacent members and other ambiguous mid-size hubs go to 3C deep reads. MD5 round functions identified by their exact Boolean/rotate formulas. Phase definitions updated in notes/process/pass3-naming.md: 3B = subsystem clusters (rizin + REA + rz-ghidra), 3C = deep full-body + procedure_callers reads for ambiguous hubs (REA + Ghidra).

## Batch 3A-4 â€” pass 3A-4: rename ranks 121-160 centrality hubs (confident subset)

- `0x401fb0` SWAT_FN_RELEASE_MEMBER_401FB0 â€” was SWAT_FN_FN_401FB0 - if flag byte and member ptr set, vcall member[0](1) (tentative)
- `0x44ee60` SWAT_FN_VECTOR_GROW_44EE60 â€” was SWAT_FN_FN_44EE60 - alloc new buffer, copy old, free old, capacity = size
- `0x54bd10` SWAT_FN_DTOR_6649C8 â€” was SWAT_FN_FN_54BD10 - multi-vptr dtor (first vptr 0x6649c8, final 0x65d6cc)
- `0x5af8e0` SWAT_FN_HAS_ID_5AF8E0 â€” was SWAT_FN_FN_5AF8E0 - return *(this+0x20) != -1 (tentative)
- `0x5b2020` SWAT_FN_COMPARE_6B_5B2020 â€” was SWAT_FN_FN_5B2020 - lexicographic compare of 6 bytes at +0x16 (-1/0/1)
- `0x5b5800` SWAT_FN_ADDREF_COPY_5B5800 â€” was SWAT_FN_FN_5B5800 - copy shared ptr, InterlockedIncrement refcount at +4
- `0x5b64c0` SWAT_FN_ADDREF_ASSIGN_5B64C0 â€” was SWAT_FN_FN_5B64C0 - assign shared ptr with InterlockedIncrement
- `0x5c0850` SWAT_FN_LIST_ERASE_5C0850 â€” was SWAT_FN_FN_5C0850 - unlink list node, release, free, count--, return next
- `0x5e70e0` SWAT_FN_SET_STANCE_BY_NAME_5E70E0 â€” was SWAT_FN_FN_5E70E0 - posture/stance string lookup ("standing" table) sets byte +0xdf0, 0 on miss (tentative)
- `0x622ab0` SWAT_FN_FIND_INDEX_BY_NAME_622AB0 â€” was SWAT_FN_FN_622AB0 - find by vcall-name strcmp, return index or -1
- `0x622b00` SWAT_FN_FIND_BY_NAME_622B00 â€” was SWAT_FN_FN_622B00 - find by vcall-name strcmp, return object ptr
- `0x62c3d9` SWAT_FN_CRT_ITOA_62C3D9 â€” was SWAT_FN_FN_62C3D9 - _itoa wrapper (sign flag when radix==10 and value<0)
- `0x62d225` SWAT_FN_CRT_TIME_62D225 â€” was SWAT_FN_FN_62D225 - CRT time helper: caches local/system time + DST flag, converts to time_t

Ranks 121-160 decompiled (REA heads, 1500-char pages; fuller second pages for 0x54bd10/0x62d225/0x5e70e0/0x44ee60). Renamed only the confidently identified subset (13); the other 27 stay queued. Deferred: 0x5aa270 joins the 0x5aa060 string family and 0x622b80 the 0x622xxx find-family (3B clusters); huge init bodies 0x5ece40/0x5dca00 (which calls 0x5ece40 first) and other ambiguous mid-size hubs go to 3C deep reads. 0x54bd10 confirmed as a multi-vptr destructor from its EH frame, member releases and final vptr 0x65d6cc.

## Batch 3A-5 â€” pass 3A-5: rename ranks 161-200 centrality hubs (confident subset)

- `0x5053e0` SWAT_FN_ROLL_PERCENT_5053E0 â€” was SWAT_FN_FN_5053E0 - roll _rand()%100 vs percent short |count| times, sign = any/all (tentative)
- `0x536ab0` SWAT_FN_MOVE_ITEM_536AB0 â€” was SWAT_FN_FN_536AB0 - swap array item at +0x34 with neighbour by mode 0/1/2 (tentative)
- `0x560780` SWAT_FN_LOOKUP_BY_ID_560780 â€” was SWAT_FN_FN_560780 - lookup via 0x57f5d0, 0xffff sentinel -> 0, else array[+0x110][id] (tentative)
- `0x56b670` SWAT_FN_MAP_FIND_56B670 â€” was SWAT_FN_FN_56B670 - BST/hash find by string key (strcmp walk, 0xffff sentinel links)
- `0x5ab6f0` SWAT_FN_STRING_ERASE_5AB6F0 â€” was SWAT_FN_FN_5AB6F0 - string erase(pos,count): bounds throw, detach-on-shared
- `0x5abcb0` SWAT_FN_LIST_POP_FRONT_5ABCB0 â€” was SWAT_FN_FN_5ABCB0 - pop list head: *this = head->next, return old head
- `0x62b2c8` SWAT_FN_CRT_FTELL_62B2C8 â€” was SWAT_FN_FN_62B2C8 - locked _ftell wrapper (inner _lseek SEEK_CUR)
- `0x62b44b` SWAT_FN_CRT_FSEEK_62B44B â€” was SWAT_FN_FN_62B44B - locked _fseek wrapper (whence check, errno EINVAL)
- `0x62befa` SWAT_FN_CRT_STRLWR_62BEFA â€” was SWAT_FN_FN_62BEFA - _strlwr (in-place A-Z to a-z, locale-lock path)
- `0x62d919` SWAT_FN_CRT_EXCEPTION_DTOR â€” was SWAT_FN_FN_62D919 - std::exception dtor (Library Function match, VS2003/2005)
- `0x6321a0` SWAT_FN_CRT_ERRNO_LOOKUP_6321A0 â€” was SWAT_FN_FN_6321A0 - store errno to TLS, map via 0x6bfd90 table (tentative)
- `0x634055` SWAT_FN_CRT_LCMAPSTRING_634055 â€” was SWAT_FN_FN_634055 - LCMapStringA/W wrapper (LCID/DWORD/LPCSTR signature)

Ranks 161-200 decompiled (REA heads, 1500-char pages; inner-callee heads for 0x62b2ea/0x62b477 and tail page for 0x5053e0). Renamed only the confidently identified subset (12); the other 28 stay queued. Deferred: 0x5a9950/0x5b7600 shared-ptr node family (vptr 0x6665fc), 0x5d4bf0/0x5d5690 compare family and the 0x536ab0-adjacent UI list family go to 3B; spatial-grid bodies (0x4e0bf0, 0x4efdc0, 0x4f2090) and other ambiguous hubs go to 3C. 0x62d919 is a Ghidra Library Function match (VS2003/2005 exception::~exception). The locked CRT wrappers were identified from their inner callees: 0x62b477 validates whence 0/1/2 and sets errno 0x16 (EINVAL) via 0x632213, i.e. _fseek; 0x62b2ea is its _ftell-style inner (_lseek(fd,0,SEEK_CUR)).

## Batch 3A-6 â€” pass 3A-6: rename ranks 201-240 centrality hubs (confident subset)

- `0x51fd50` SWAT_FN_CLAMPED_ADD_51FD50 â€” was SWAT_FN_FN_51FD50 - field += arg clamped to [0, vcall-max - base] (tentative)
- `0x557540` SWAT_FN_VECTOR_ASSIGN_557540 â€” was SWAT_FN_FN_557540 - free old buffer, alloc count*32, copy elements, store count/tag
- `0x571a70` SWAT_FN_RESET_AABB_571A70 â€” was SWAT_FN_FN_571A70 - reset bounds to +/-1e8 sentinel triplets (tentative)
- `0x59db40` SWAT_FN_DTOR_666470 â€” was SWAT_FN_FN_59DB40 - dtor (vptr 0x666470), releases member refcount
- `0x5d48c0` SWAT_FN_FIND_LAST_BIT_5D48C0 â€” was SWAT_FN_FN_5D48C0 - (idx-1)*32 + bit-length of word[idx] (tentative)
- `0x5d4f20` SWAT_FN_BITSET_CLEAR_5D4F20 â€” was SWAT_FN_FN_5D4F20 - zero word ptr, count short and flag byte (tentative)
- `0x5e0db0` SWAT_FN_SET_BIT_5E0DB0 â€” was SWAT_FN_FN_5E0DB0 - clamp n to 24, store 1<<n at +0xc and pack into +10 low bits (tentative)
- `0x62b078` SWAT_FN_CRT_FREAD_62B078 â€” was SWAT_FN_FN_62B078 - locked _fread wrapper (inner reads size*count from FILE)
- `0x62c02e` SWAT_FN_CRT_TOUPPER_62C02E â€” was SWAT_FN_FN_62C02E - _toupper (a-z -> A-Z, locale-lock fallback)
- `0x633be8` SWAT_FN_CRT_LSEEK_633BE8 â€” was SWAT_FN_FN_633BE8 - _lseek (fd->HANDLE, SetFilePointer, errno EBADF=9)

Ranks 201-240 decompiled (REA heads, 1500-char pages; inner-callee head for 0x62b0a7 and tail page for 0x557540). Renamed only the confidently identified subset (10); the other 30 stay queued. Deferred: string family (0x5a9f90, 0x5b9900, 0x5a8ea0, 0x5dbf60), 5d4xxx bitset family beyond the two named helpers (0x5d55d0, 0x5d5820), twin ctors 0x5b2f70/0x5b3680 (both vptr 0x666588, different overloads - 3B cluster) and 5b9d00 serializer companion go to 3B; spatial-grid bodies and other ambiguous hubs go to 3C. Queue estimate (computed this batch): score>=10 ends at rank 584 (~9 more 40-batches after this one), score>=5 ends at rank 1217 (~25 more), score>=3 bulk ends ~rank 2366; 925 score-0 entries have no xrefs at all and are not 3A material.

## Batch 3A-7 â€” pass 3A-7: rename ranks 241-280 hubs - score>=20 tier cleared (confident subset)

- `0x5564d0` SWAT_FN_DTOR_665734 â€” was SWAT_FN_FN_5564D0 - component dtor (vptrs 0x665734/0x66572c) (tentative)
- `0x5594e0` SWAT_FN_INIT_INI_PATH_5594E0 â€” was SWAT_FN_FN_5594E0 - builds .ini path (module filename ext swap / cwd) (tentative)
- `0x5732d0` SWAT_FN_CTOR_665A80 â€” was SWAT_FN_FN_5732D0 - ctor (vptr 0x665a80), pair of DTOR_665A80
- `0x5733a0` SWAT_FN_DTOR_665A80 â€” was SWAT_FN_FN_5733A0 - dtor (vptr 0x665a80), pair of CTOR_665A80
- `0x57f5d0` SWAT_FN_BSP_LOOKUP_57F5D0 â€” was SWAT_FN_FN_57F5D0 - BSP tree point lookup (plane dot vs -0.01, stride-0x10 nodes) (tentative)
- `0x5ab690` SWAT_FN_MEMMOVE_5AB690 â€” was SWAT_FN_FN_5AB690 - overlap-safe byte copy (memmove)
- `0x5af1a0` SWAT_FN_GET_SINGLETON_5AF1A0 â€” was SWAT_FN_FN_5AF1A0 - Meyers singleton getter (static-init guard, atexit 0x62a776) (tentative)
- `0x5b0c70` SWAT_FN_GET_ADDREF_5B0C70 â€” was SWAT_FN_FN_5B0C70 - copy *(this+0x70) with InterlockedIncrement
- `0x5b59e0` SWAT_FN_MAKE_NODE_5B59E0 â€” was SWAT_FN_FN_5B59E0 - alloc 12-byte list node (value, next=self if null) (tentative)
- `0x5b9240` SWAT_FN_DTOR_666820 â€” was SWAT_FN_FN_5B9240 - dtor (vptr 0x666820), RegCloseKey + releases
- `0x6003b0` SWAT_FN_CTOR_668AD0 â€” was SWAT_FN_FN_6003B0 - ctor (vptr 0x668ad0), sibling of CTOR_6680A0
- `0x618940` SWAT_FN_CTOR_65DCDC â€” was SWAT_FN_FN_618940 - ctor (vptr 0x65dcdc) (tentative)
- `0x62b18f` SWAT_FN_CRT_FWRITE_62B18F â€” was SWAT_FN_FN_62B18F - locked _fwrite wrapper (inner writes size*count to FILE)
- `0x62b94e` SWAT_FN_CRT_ISCTYPE_BIT4_62B94E â€” was SWAT_FN_FN_62B94E - __isctype(c, 4) table/bit test (digit-class bit)
- `0x62d865` SWAT_FN_CRT_EXCEPTION_CTOR â€” was SWAT_FN_FN_62D865 - std::exception ctor (vptr 0x66b14c), pair of CRT_EXCEPTION_DTOR
- `0x62e0c0` SWAT_FN_CRT_MEMMOVE_62E0C0 â€” was SWAT_FN_FN_62E0C0 - CRT memmove (dword backward path for overlap)
- `0x6374a6` SWAT_FN_CRT_FD_TO_HANDLE_6374A6 â€” was SWAT_FN_FN_6374A6 - fd to HANDLE lookup (fd table stride 0x24, errno EBADF)

Ranks 241-280 decompiled (REA heads, 1500-char pages; inner-callee heads for 0x62b1be/0x62f831). Renamed 17 confidently identified; 23 deferred (rank 280 at 0x4e9cd0 is the first sub-20 entry and was included in the sweep). This clears the score>=20 tier (ends rank 279); remaining 3A by score: >=15 ends rank 431 (~4 batches), >=10 ends rank 584 (~8 batches), >=5 ends rank 1217 (~24 batches). Deferred notable: 0x534ae0 ctor pairs with the 3A-4 DTOR_6649C8 class (same final vptr 0x65d6cc) - deferred to the 3B cluster pass; 0x55f8f0 is another 0x55xxxx get-or-create map sibling; 0x62bd5e/0x62f831 locked-wrapper pair too ambiguous from heads (3C). Ctor/dtor pairs identified this batch: 0x5732d0/0x5733a0 share vptr 0x665a80; 0x62d865 exception ctor pairs with 3A-5 CRT_EXCEPTION_DTOR (vptr 0x66b14c).

## Batch 3B-1 â€” pass 3B-1: 0x5b9xxx serializer/stream cluster (25 named) - cost-per-name comparison vs 3A

- `0x5b97a0` SWAT_FN_WSTR_FROM_STR_5B97A0 â€” was SWAT_FN_FN_5B97A0 - wide-string ctor converting narrow src via MB_TO_WIDE_5B98D0
- `0x5b9900` SWAT_FN_STR_FROM_WSTR_5B9900 â€” was SWAT_FN_FN_5B9900 - narrow-string ctor converting wide src via WIDE_TO_MB_5B9A50
- `0x5b9a90` SWAT_FN_TIMER_CTOR_5B9A90 â€” was SWAT_FN_FN_5B9A90 - timer/event ctor (CreateEventA, vptr 0x6667dc)
- `0x5b9b00` SWAT_FN_TIMER_DTOR_5B9B00 â€” was SWAT_FN_FN_5B9B00 - timer/event dtor (CloseHandle)
- `0x5b9b80` SWAT_FN_STREAM_FLUSH_5B9B80 â€” was SWAT_FN_FN_5B9B80 - if flag byte+5 set, vcall slot+8 (tentative)
- `0x5b9b90` SWAT_FN_STREAM_FINISH_5B9B90 â€” was SWAT_FN_FN_5B9B90 - flush via 5B9B80, on 0 vcall slot+4 (tentative)
- `0x5b9bb0` SWAT_FN_STREAM_RESET_5B9BB0 â€” was SWAT_FN_FN_5B9BB0 - free buffer, zero cap/cursor, cursor=type byte+4
- `0x5b9be0` SWAT_FN_STREAM_DETACH_RESET_5B9BE0 â€” was SWAT_FN_FN_5B9BE0 - null buffer then STREAM_RESET (ownership transferred out)
- `0x5b9c20` SWAT_FN_SCALAR_DTOR_5B9C20 â€” was SWAT_FN_FN_5B9C20 - scalar deleting dtor (DTOR_66684C + free if flag&1)
- `0x5b9c60` SWAT_FN_STREAM_RESERVE_5B9C60 â€” was SWAT_FN_FN_5B9C60 - ensure capacity >= cursor+n, doubling from 0x20
- `0x5b9c90` SWAT_FN_STREAM_GROW_5B9C90 â€” was SWAT_FN_FN_5B9C90 - grow buffer to n bytes, copy cursor bytes
- `0x5b9ce0` SWAT_FN_STREAM_RESIZE_5B9CE0 â€” was SWAT_FN_FN_5B9CE0 - grow(n) then cursor = n
- `0x5b9d00` SWAT_FN_STREAM_ADVANCE_5B9D00 â€” was SWAT_FN_FN_5B9D00 - reserve(n), cursor += n (skip gap)
- `0x5b9d20` SWAT_FN_STREAM_APPEND_5B9D20 â€” was SWAT_FN_FN_5B9D20 - append core: reserve, copy at buf+cursor, cursor += n
- `0x5b9d70` SWAT_FN_APPEND_BOOL_5B9D70 â€” was SWAT_FN_FN_5B9D70 - append normalized bool byte via STREAM_APPEND
- `0x5b9db0` SWAT_FN_STREAM_WRITE_TYPED_5B9DB0 â€” was SWAT_FN_FN_5B9DB0 - typed length-prefix dispatch (1=byte 2=word 4=dword appends)
- `0x5b9df0` SWAT_FN_STREAM_WRITE_BYTES_5B9DF0 â€” was SWAT_FN_FN_5B9DF0 - typed length prefix then raw bytes from src(+4/+8)
- `0x5b9e30` SWAT_FN_STREAM_WRITE_WIDE_5B9E30 â€” was SWAT_FN_FN_5B9E30 - typed length prefix then wide bytes (len*2)
- `0x5b9e70` SWAT_FN_STREAM_WRITE_STR_5B9E70 â€” was SWAT_FN_FN_5B9E70 - typed length prefix then bytes from string obj (+8/+0xc) (tentative)
- `0x5b9eb0` SWAT_FN_STREAM_PUT_AT_5B9EB0 â€” was SWAT_FN_FN_5B9EB0 - copy n bytes to buf+offset (absolute, no cursor)
- `0x5b9ee0` SWAT_FN_STREAM_PUT_BYTE_AT_5B9EE0 â€” was SWAT_FN_FN_5B9EE0 - put 1 byte at offset via STREAM_PUT_AT
- `0x5b9f00` SWAT_FN_STREAM_PUT_WORD_AT_5B9F00 â€” was SWAT_FN_FN_5B9F00 - put 2 bytes at offset via STREAM_PUT_AT
- `0x5b9f20` SWAT_FN_STREAM_DETACH_5B9F20 â€” was SWAT_FN_FN_5B9F20 - backpatch cursor at buf[0] (typed), wrap (buf,len) via CTOR_66680C into *param1
- `0x5cea90` SWAT_FN_PACKET_BEGIN_5CEA90 â€” was SWAT_FN_FN_5CEA90 - reset stream, append header bytes 3, 7+flag, arg (tentative)
- `0x5cead0` SWAT_FN_CTOR_666550 â€” was SWAT_FN_FN_5CEAD0 - stream-derived ctor (vptr 0x666550), finalizes via STREAM_DETACH (tentative)

Family layout recovered once, then every sibling readable from its head: stream object (vptr 0x66684c, ctor 0x5b9bf0 / dtor 0x5b9c40 already named) has type byte +0x4 (1/2/4 element codes), backpatch flag byte +0x5, capacity +0x8, cursor +0xc, buffer +0x10. Reserve doubles from 0x20 (5b9c60->5b9c90 grow); appends copy at buf+cursor (5b9d20 core; byte/word/dword wrappers named in 3A-2); typed writers emit a LENGTH prefix via 5b9db0 dispatch then raw bytes (5b9df0 bytes, 5b9e30 wide x2, 5b9e70 string obj); absolute-offset putters (5b9eb0/ee0/f00); detach backpatches the cursor at buf[0] and wraps (buf,len) into a shared holder via 3A-3 CTOR_66680C (5b9f20, with 5b9be0 detach-reset used by packet ctor 5cead0). Adjacent in the same sweep: timer/event ctor+dtor pair (CreateEventA/CloseHandle, vptr 0x6667dc) and the conversion-string pair (5b97a0 uses MB_TO_WIDE 0x5b98d0, 5b9900 uses WIDE_TO_MB 0x5b9a50, both already named). COST COMPARISON: 25 distinct functions decompiled (29 REA reads incl. 4 tail pages) -> 25 names (6 tentative) = 1.00 names/function, 0.86 names/REA-read. 3A measured ranks 1-280: 280 decompiles -> 84 names = 0.30 names/function. Cluster method yielded ~3.3x per decompile here, but this family was pre-selected dense (append anchors already named) and many members are one-line wrappers; opaque families (spatial grid) will yield less. Recommendation recorded in notes/process/pass3-naming.md: pivot to 3B as primary, ordered by deferred-hub score; do not run global 3A to >=15 or >=10.

## Batch 3B-2 â€” CRT string parsers and exit registration

- `0x62a37c` SWAT_FN_CRT_ATOF_62A37C â€” skips CRT whitespace then converts through the CRT strtod helper
- `0x62a3d3` SWAT_FN_CRT_STRTOK_62A3D3 â€” delimiter bitmap tokenizer with per-thread saved cursor; strtok behavior
- `0x62a627` SWAT_FN_CRT_ATOI_62A627 â€” skips CRT whitespace and parses optional sign plus decimal digits
- `0x62a6f8` SWAT_FN_CRT_ONEXIT_62A6F8 â€” appends callback to dynamic exit table under CRT lock; returns callback or null
- `0x62a776` SWAT_FN_CRT_ATEXIT_62A776 â€” adapts exit registration result to atexit 0/-1 convention

This cluster was anchored on the deferred 0x629f61 hub and the static-initializer registration path. REA/Ghidra 12.2 decompiles confirmed 0x62a37c skips whitespace then calls the CRT strtod-family helper and returns its double result (atof); 0x62a3d3 builds a delimiter bitmap and uses thread-local saved state at TLS+0x18 (strtok); 0x62a627 parses whitespace, sign and decimal digits (atoi); 0x62a6f8 grows/appends to the process exit-callback table under the CRT lock and returns the registered callback; 0x62a776 maps that result to 0 on success and -1 on failure (atexit). Rizin 0.8.1 disassembly corroborated the wrapper at 0x62a776 and its call to 0x62a6f8. Twelve cluster members plus supporting callee 0x62e3f5 were decompiled: 13 distinct reads, 5 names, 0.38 names/read (0.42 per cluster member). This is below the 0.4 threshold; apply the fallback by deferring the opaque exception-frame members 0x629f61, 0x629f97, 0x62a010, 0x62a0c6, 0x62a13b and adjacent wrapper 0x62a7b7 to 3C rather than forcing names. The rz-ghidra plugin was not used; this batch used the documented Cutter/Rizin project copy, Rizin disassembly and REA/Ghidra pseudocode.

## Batch 3C-1 â€” CRT EH handler and integer/string scan wrappers

- `0x629f61` SWAT_FN_CRT_CXX_FRAME_HANDLER_629F61 â€” MSVC C++ EH frame-handler adapter; core 0x62e3f5 validates EH magic 0x19930520; 2,208 incoming unconditional refs are thunk/landing-pad code, not data refs
- `0x62a6b2` SWAT_FN_CRT_ATOL_62A6B2 â€” one-argument wrapper to CRT atoi parser at 0x62a627; callers consume its signed 32-bit EAX result; inferred atol alias (tentative)
- `0x62a7b7` SWAT_FN_CRT_SSCANF_62A7B7 â€” string-input scanf wrapper over 0x62f831; callers consume the assignment count returned in EAX; mode marker 0x49

3C deep-read follow-up to 3B-2. REA MCP could not run because its Cutter session reported an unresolved command receipt; used local Ghidra 12.2 headless pseudocode/reference queries on swat_original.exe and read-only Rizin 0.8.1 against a disposable copy of swat-named126.rzdb. Fully read 0x629f61: it forwards four EH arguments plus saved EAX and zeroed slots to 0x62e3f5, which validates EH magic 0x19930520 and dispatches MSVC C++ exception handling. Ghidra found 2,208 incoming references, all UNCONDITIONAL_CALL edges from locations with no containing function; none were data refs. These thunk/landing-pad edges occur in the excluded >=0x639c60 Unwind region, so the old high centrality score was not data usage. 0x62a6b2 calls 0x62a627 and returns its EAX unchanged (pop ecx; ret); 399 call sites across 105 callers consume the result as an integer, consistent with atol, though the identical parser makes that alias inferred. 0x62a7b7 packages a string source and mode 'I' for the vsscanf-like core 0x62f831; 115 call sites across 74 callers include format-driven parses and consume the assignment count, while the wrapper preserves the core's EAX return. Three names from thirteen distinct target/helper/caller decompiles: 0.23 names/read; the atol alias remains tentative.

## Batch 3C-2 â€” actor, Char, and event-state initialization cluster

- `0x5dca00` SWAT_FN_CTOR_CHAR_5DCA00 â€” Char initializer/constructor; calls actor ctor, vptr 0x667f08; registers 91 Char fields
- `0x5e2d50` SWAT_FN_ACTOR_SET_EVENT_STATE_5E2D50 â€” resolves and dispatches event, updates state byte +0xdc4, schedules timer +0xf08
- `0x5ece40` SWAT_FN_CTOR_ACTOR_5ECE40 â€” actor initializer/constructor; vptr 0x6680a0; registers 36 actor fields over GameEntity

Deep-read all three target pseudocode bodies in Ghidra 12.2 and checked references/disassembly with Rizin 0.8.1. Char 0x5dca00 calls actor 0x5ece40 with the same this pointer; the reverse call is absent. actor and Char each register reflected member tables and class-info caches; the full offset/kind/flag maps, globals, and event-state field relationship are recorded in notes/re/runtime/actor-char-init.md. Char init chooses the difficulty-keyed SuspectFireDelay and stores it at global 0x740318; event-state helper 0x5e2d50 uses it to compute the timer at this+0xf08. Names: 3 / 3 deep reads.

## Batch 3C-3 â€” spatial hubs and coordinate-node list

- `0x4e0bf0` SWAT_FN_PROCESS_OFFICER_TARGET_POSITIONS_4E0BF0 â€” filters and scores officer target coordinates; updates target state
- `0x4efdc0` SWAT_FN_TRACE_SPATIAL_SEGMENT_4EFDC0 â€” world-space segment trace via engine query helpers; nontrivial return convention
- `0x4f2090` SWAT_FN_SCORE_SPATIAL_ROUTE_CANDIDATES_4F2090 â€” scores route candidates from validated coordinate triples
- `0x503d20` SWAT_FN_APPEND_SPATIAL_NODE_503D20 â€” appends 0x20-byte XYZ node to doubly-linked list

Static Ghidra 12.2 pseudocode and reference sweep centered on the 9999999 invalid-coordinate sentinel and the 0x503d20 node layout. 0x4e0bf0 scans 0x688/0x5e8 officer records and uses 0x4e1200/0x4eabe0; 0x4efdc0 converts/interpolates endpoint triples then calls engine spatial queries, with a non-plain-bool result; 0x4f2090 scores/reorders route candidates and calls 0x4f2580; 0x503d20 allocates 0x20-byte doubly-linked XYZ nodes. Full call relationships, globals, limitations, and field offsets are in notes/re/runtime/spatial-hubs.md.

## Batch 3C-4 â€” locked scan wrappers and UI widget base

- `0x534ae0` SWAT_FN_CTOR_UI_WIDGET_BASE_534AE0 â€” common UI widget base ctor; x/y and 1x1 initial rect; resource slot setup
- `0x62bd5e` SWAT_FN_CRT_FSCANF_LK_62BD5E â€” locked variadic file-scan wrapper; preserves scan assignment count
- `0x62f831` SWAT_FN_CRT_SCAN_FORMAT_CORE_62F831 â€” format conversion engine shared by file and string scan wrappers

Caller-led Ghidra 12.2 pseudocode/reference read plus Rizin disassembly. 0x62bd5e locks a FILE-like stream, takes the address of the first variadic argument, calls 0x62f831, unlocks, and returns the saved count; 0x5d0dc0 uses %d %[^_] / %s %[^_] formats and tests for two assignments. 0x62f831 is the common scanf conversion core, called by file wrapper 0x62bd5e and string wrapper 0x62a7b7; returns assignment count or -1 on pre-assignment input failure. 0x534ae0 is selected for sprite/vfsprite by UI loader 0x526a50 and is called by derived widget constructors. Its base cleanup family includes existing dtor 0x54bd10; full field offsets, vptr transitions, helper symmetry, and caller relationships are recorded in notes/re/ui/locked-ui-scan.md.

## Batch 3C-5 â€” UI widget constructor and destructor family

- `0x534c10` SWAT_FN_DTOR_UI_WIDGET_BASE_534C10 â€” shared UI widget base destructor
- `0x537c10` SWAT_FN_CTOR_BUTTON_WIDGET_537C10 â€” button widget ctor initializer
- `0x538950` SWAT_FN_CTOR_PROGRESS_WIDGET_538950 â€” progress widget constructor
- `0x5389a0` SWAT_FN_DTOR_PROGRESS_WIDGET_DELETE_5389A0 â€” scalar deleting destructor; delete flag controls heap free
- `0x5389c0` SWAT_FN_DTOR_PROGRESS_WIDGET_5389C0 â€” progress widget destructor; chains to UI widget base
- `0x538ce0` SWAT_FN_CTOR_TEXT_WIDGET_BASE_538CE0 â€” text widget base constructor
- `0x539860` SWAT_FN_CTOR_EDITTEXT_WIDGET_539860 â€” edit-text widget constructor
- `0x53a9b0` SWAT_FN_CTOR_TEXTBUTTON_WIDGET_53A9B0 â€” text-button widget constructor
- `0x53b320` SWAT_FN_CTOR_CONTAINER_WIDGET_53B320 â€” container widget constructor initializer
- `0x53be10` SWAT_FN_CTOR_PULLDOWN_MENU_WIDGET_53BE10 â€” pulldown-menu widget constructor
- `0x53ee30` SWAT_FN_CTOR_TOGGLE_BUTTON_WIDGET_53EE30 â€” toggle-button widget constructor

Factory `0x526a50` dispatches class labels `button`, `progress`, `text`, `edittext`, `textbutton`, `container`, `pulldownmenu`, and `togglebutton` to these constructors/initializers. `0x537c10` and `0x53b320` initialize derived objects from UI widget base `0x534ae0`; `0x538ce0` initializes the shared text-widget base for edittext/textbutton. `0x534c10` is the shared destructor reached by progress dtor `0x5389c0`; its prior `CTOR` label was incorrect. Progress deleting dtor `0x5389a0` calls `0x5389c0` and invokes heap free only when its delete flag is set. Constructor labels derive from factory tags and inheritance/call relationships. Full field and vptr evidence is recorded in `notes/re/ui/ui-widget-constructor-family.md`.

## Batch 3C-6 â€” control menu and loadout command family

- `0x4b4360` SWAT_FN_CMD_MENU_HANDLE_SHOW_OPTIONS_4B4360 â€” handles Show and Options control names
- `0x4b4510` SWAT_FN_CMD_REFRESH_PRIMARY_LOADOUT_ITEM_4B4510 â€” refreshes menu item after IncPrimary/DecPrimary
- `0x4b4630` SWAT_FN_CMD_REFRESH_TACTICAL_LOADOUT_ITEM_4B4630 â€” refreshes menu item after IncTactical/DecTactical
- `0x4b4750` SWAT_FN_REFRESH_SHOES_MENU_ITEM_4B4750 â€” rebuilds a menu item using the Shoes resource
- `0x4b4890` SWAT_FN_CTOR_CONTROL_MENU_4B4890 â€” constructs ControlDataTable-backed menu controller
- `0x4b4a70` SWAT_FN_DTOR_CONTROL_MENU_4B4A70 â€” control menu controller destructor
- `0x4b4e90` SWAT_FN_CONTROL_MENU_SELECT_ENTRY_4B4E90 â€” selects entry index and invokes its selection callback
- `0x4b4ed0` SWAT_FN_CONTROL_MENU_ENSURE_ENTRY_4B4ED0 â€” lazily creates the indexed entry object when absent
- `0x4b5000` SWAT_FN_CONTROL_MENU_ACTIVATE_ENTRY_4B5000 â€” dispatches activation to the selected entry
- `0x4b50d0` SWAT_FN_CONTROL_MENU_TICK_4B50D0 â€” updates menu dialog timer and selected entry
- `0x4b5220` SWAT_FN_CONTROL_MENU_FIND_MATCHED_ENTRY_4B5220 â€” matches three input strings to an entry and updates selection timing
- `0x4b53a0` SWAT_FN_CTOR_MENU_SPRITE_4B53A0 â€” MenuSprite constructor; validates sprite width
- `0x4b54e0` SWAT_FN_DTOR_MENU_SPRITE_DELETE_4B54E0 â€” scalar deleting destructor for MenuSprite
- `0x4b5500` SWAT_FN_DTOR_MENU_SPRITE_4B5500 â€” MenuSprite destructor
- `0x4b5650` SWAT_FN_MENU_ADVANCE_ANIMATION_FRAME_4B5650 â€” advances a bounded frame index at 200 ms intervals
- `0x4b6980` SWAT_FN_CONTROL_MENU_BUILD_SCROLL_CONTROLS_4B6980 â€” builds up/down scroll arrows and associated control entries
- `0x4b77d0` SWAT_FN_CONTROL_MENU_LAYOUT_SCROLL_CONTROLS_4B77D0 â€” positions scroll arrows and associated control entries
- `0x4ba210` SWAT_FN_EQUIPMENT_ACTION_STATE_DISPATCH_4BA210 â€” dispatches equipment/tool states by item id

This slice is mixed: the ControlDataTable menu controller and control widgets occupy the first part, while 0x4ba210 is an equipment-action state switch. Ghidra 12.2 pseudocode, incoming references and vtable data were read alongside Rizin disassembly. See notes/re/ui/control-menu-command-family.md for the call chains, direct strings, field anchors and unresolved class identities.

## Batch 3C-7 â€” element and AI command state

- `0x4c0d50` SWAT_FN_AI_UPDATE_COMMAND_MODE_4C0D50 â€” dispatches actor-mode-specific command work from the command update path
- `0x4c1150` SWAT_FN_AI_SELECT_WEIGHTED_STATE_4C1150 â€” computes eight state weights, randomly selects a state, and dispatches its handler
- `0x4c2260` SWAT_FN_AI_UPDATE_FLEE_STATE_4C2260 â€” selects/updates flee destination; status string Fleeing
- `0x4c2af0` SWAT_FN_AI_UPDATE_WAITING_STATE_4C2AF0 â€” sets Waiting status and state 3; may issue DO_NOTHING
- `0x4c2ec0` SWAT_FN_AI_UPDATE_COVER_STATE_4C2EC0 â€” checks or searches cover destination and sets In_Cover status

See notes/re/ai/element-ai-command-state.md for the field map, sentinel rules, callers, and remaining uncertainties.

## Batch 3C-8 â€” text input, grid, coordinates, and pathing

- `0x4c8c20` SWAT_FN_BUILD_CELL_GRID_4C8C20 â€” builds 0x68-stride cell records, parses transitions, assigns points, validates cover
- `0x4c9100` SWAT_FN_ASSIGN_POINTS_TO_CELLS_4C9100 â€” assigns waypoint and point-list entries to cell indices
- `0x4c9930` SWAT_FN_CALC_CELL_GRID_DIMS_4C9930 â€” derives cell-grid bounds, dimensions, and volume from child entities
- `0x4cbc70` SWAT_FN_CELL_COORDS_TO_LINEAR_INDEX_4CBC70 â€” row-major linear index from signed 16-bit cell coordinate triple
- `0x4cbcb0` SWAT_FN_WORLD_TO_CELL_INDEX_4CBCB0 â€” converts world position to cell triple and linear index
- `0x4cbe80` SWAT_FN_WORLD_TO_CELL_COORDS_4CBE80 â€” quantizes and clamps world position into cell coordinate triple
- `0x4d08d0` SWAT_FN_LOAD_CUBE_CELL_MAP_4D08D0 â€” loads Cube_Cell_Map entities and constructs map records

## Batch 3C-10 — officer AI and cover choice

- `0x4d7540` SWAT_FN_INIT_OFFICER_AI_SPATIAL_DATA_4D7540 — builds waypoint/threat tables and loads the cube-cell map; releases map state on failure
- `0x4d76b0` SWAT_FN_BUILD_WAYPOINT_NODE_TABLE_4D76B0 — builds 0x48-stride WaypointNode records and neighbor references
- `0x4d7d20` SWAT_FN_BUILD_THREAT_NODE_TABLE_4D7D20 — builds records from ThreatNode entities
- `0x4dc5e0` SWAT_FN_INIT_OFFICER_SELECTION_SCRATCH_4DC5E0 — allocates per-entry scratch arrays for three actor collections
- `0x4dc9b0` SWAT_FN_PROCESS_PRIMARY_OFFICERS_BUDGETED_4DC9B0 — time-sliced refresh over 0x688-stride primary officer collection
- `0x4dce00` SWAT_FN_PROCESS_SECONDARY_OFFICERS_BUDGETED_4DCE00 — time-sliced refresh over 0x5e8 and 0x54c collections
- `0x4dcff0` SWAT_FN_TICK_PRIMARY_OFFICER_AI_4DCFF0 — time-bounded primary officer pass dispatching 0x4f39d0
- `0x4dd190` SWAT_FN_TICK_SECONDARY_AUX_AI_4DD190 — time-bounded secondary/auxiliary command update pass
- `0x4dda30` SWAT_FN_FIND_OFFICER_ENTRY_BY_ACTOR_4DDA30 — searches three actor collections and validates the matched actor
- `0x4e66e0` SWAT_FN_INSERT_SORTED_CANDIDATE_30_4E66E0 — inserts a 0x30-byte candidate record according to the array ordering mode
- `0x4e6b50` SWAT_FN_FIND_VISIBLE_CANDIDATE_WITHIN_RADIUS_4E6B50 — distance-filters candidates and requires 0x4e72c0 acceptance
- `0x4e6d10` SWAT_FN_MARK_UNUSED_CANDIDATES_WITHIN_RADIUS_4E6D10 — marks unused candidate records whose weighted distance is below radius
- `0x4e6e60` SWAT_FN_COMPARE_CANDIDATE_ARRAYS_BY_POSITION_4E6E60 — compares entry positions with Y tolerance 0x12
- `0x4e8510` SWAT_FN_ALLOC_OFFICER_SELECTION_SCORE_ARRAYS_4E8510 — allocates zeroed pointer/score arrays sized to three actor collections
- `0x4e8600` SWAT_FN_REFRESH_OFFICER_CANDIDATE_CACHES_4E8600 — refreshes candidate pointer/score arrays for three collection modes
- `0x4f39d0` SWAT_FN_UPDATE_OFFICER_AI_STATE_4F39D0 — updates officer state/labels and hands off to tactical order dispatch
- `0x4f45b0` SWAT_FN_OFC_COVER_CHOICE_THINK_4F45B0 — selects and dispatches order handlers; records selected case at +0x598
- `0x4f51d0` SWAT_FN_OFC_COVER_CHOICE_ACT1_FALL_IN_4F51D0 — builds/schedules an Element FALL_IN action
- `0x4f54d0` SWAT_FN_OFC_COVER_CHOICE_ACT2_SEARCH_4F54D0 — builds SEARCH or SEARCH_CONT Element action
- `0x4f5810` SWAT_FN_OFC_COVER_CHOICE_ACT3_DISABLE_4F5810 — builds DISABLE Element action and resets pending order state
- `0x4f5a60` SWAT_FN_OFC_COVER_CHOICE_ACT4_CLEAR_STACK_4F5A60 — handles clear/breach-clear variants and delegates stack actions
- `0x4f6b60` SWAT_FN_BUILD_STACK_ORDER_VARIANT_4F6B60 — builds STK_INT/EXT clear, door, and pick-lock action variants

## Batch 3C-11 — officer command state and HUD panel

- `0x502ff0` SWAT_FN_GET_COMMAND_VIEW_MODE_HEAD_POSITION_502FF0 — modes 1-3 return the head node XYZ and report success
- `0x503050` SWAT_FN_GET_COMMAND_VIEW_MODE_TARGET_XYZ_503050 — mode-specific linked-list target lookup with sentinel fallback
- `0x5037a0` SWAT_FN_ADVANCE_COMMAND_VIEW_MODE_LIST_5037A0 — selects the mode list and advances its cursor
- `0x503ca0` SWAT_FN_RELEASE_COMMAND_VIEW_LIST_HEAD_503CA0 — releases the linked head and clears list cursors
- `0x503ce0` SWAT_FN_RESET_COMMAND_VIEW_NODE_503CE0 — clears node links and fields, optionally releases storage
- `0x503fb0` SWAT_FN_READ_COMMAND_VIEW_HEAD_XYZ_503FB0 — copies head node XYZ or the 9999999 sentinel triple
- `0x503ff0` SWAT_FN_READ_COMMAND_VIEW_NEXT_XYZ_503FF0 — copies successor node XYZ or the sentinel triple
- `0x504030` SWAT_FN_ADVANCE_COMMAND_VIEW_LIST_AND_READ_XYZ_504030 — advances the list cursor then copies node XYZ
- `0x504080` SWAT_FN_ADVANCE_COMMAND_VIEW_LIST_CURSOR_504080 — moves the current cursor to its next node
- `0x504090` SWAT_FN_GET_COMMAND_VIEW_NODE_U16_504090 — reads the node's 16-bit field at +0x10
- `0x5040c0` SWAT_FN_ADVANCE_COMMAND_VIEW_SUBLIST_CURSOR_5040C0 — follows the node's +0x18 link when present
- `0x504250` SWAT_FN_RESET_COMMAND_VIEW_ARRAY_CURSOR_504250 — sets indexed-array cursor +0x12e to -1
- `0x504270` SWAT_FN_NEXT_ACTIVE_COMMAND_VIEW_ARRAY_INDEX_504270 — advances to the next non-null 0x0c-stride row
- `0x5042e0` SWAT_FN_CLEAR_COMMAND_VIEW_ARRAY_SLOT_5042E0 — releases one indexed row and trims trailing empty slots
- `0x504360` SWAT_FN_CLEAR_COMMAND_VIEW_ARRAY_504360 — releases all populated indexed rows
- `0x512ed0` SWAT_FN_SET_OFFICER_COMMAND_STATE_512ED0 — stores state +0x14 and command id +0x24, refreshes linked officers and status text
- `0x513fd0` SWAT_FN_INIT_OFFICER_COMMAND_ROW_SENTINEL_513FD0 — initializes one 0x10-byte command row with the 9999999 sentinel
- `0x513ff0` SWAT_FN_COPY_OFFICER_COMMAND_ROW_513FF0 — copies row tag, two dwords and a trailing byte across 0x10 bytes
- `0x5161e0` SWAT_FN_REPORT_OFFICER_COMMAND_STATE_TEXT_5161E0 — maps state +0x14 to status text and logs the team action
- `0x516410` SWAT_FN_GUARDED_OFFICER_COMMAND_UPDATE_516410 — validates officer index 0-5 then calls 0x513010
- `0x516450` SWAT_FN_GUARDED_OFFICER_STATE_UPDATE_516450 — validates officer index 0-5 then calls 0x513570
- `0x516800` SWAT_FN_FIND_OFFICER_COMMAND_ROW_516800 — finds a row by officer id within one of six records
- `0x516b60` SWAT_FN_GET_OFFICER_RECORD_U16_58_516B60 — returns record +0x58 or 0xffff for invalid officer index
- `0x516b90` SWAT_FN_GET_OFFICER_RECORD_U16_6C_516B90 — returns record +0x6c or 0xffff for invalid officer index
- `0x516bc0` SWAT_FN_GET_OFFICER_RECORD_DWORD_80_516BC0 — returns record +0x80 or 0 for invalid officer index
- `0x516bf0` SWAT_FN_GET_OFFICER_COMMAND_STATE_516BF0 — returns record +0x34 or 0 for invalid officer index
- `0x516c20` SWAT_FN_UPDATE_OFFICER_COMMAND_ROW_XYZ_516C20 — matches an officer id in the selected record and copies its XYZ into that member row

## Batch 3C-12 — class and method family 0x517000â€“0x527000

- `0x517290` SWAT_FN_DELETE_DTOR_VPTR_663130_517290 — deleting destructor; calls 0x5172b0 and frees when delete flag is set
- `0x5172b0` SWAT_FN_DTOR_VPTR_663130_5172B0 — installs derived vptr 0x663130, chains to 0x473250, restores base vptr 0x663120
- `0x517660` SWAT_FN_DELETE_DTOR_VPTR_663140_517660 — deleting destructor for the 0x663140 object family
- `0x517680` SWAT_FN_DTOR_VPTR_663140_517680 — vptr 0x663140 destructor; destroys embedded base at +0xe and chains to base cleanup
- `0x517c90` SWAT_FN_DELETE_DTOR_VPTR_663154_517C90 — deleting destructor for the 0x663154 object family
- `0x517cb0` SWAT_FN_DTOR_VPTR_663154_517CB0 — vptr 0x663154 destructor; tears down embedded 0x65d56c member and base
- `0x517ec0` SWAT_FN_CTOR_VPTR_663164_517EC0 — in-place ctor; extends the 0x663154 base layout to 0x11c bytes and final vptr 0x663164
- `0x518000` SWAT_FN_DTOR_VPTR_663164_518000 — destructor for 0x663164 derived layout; releases repeated embedded 0x65d56c members
- `0x518080` SWAT_FN_LOAD_FLASH_ENVELOPE_SETTINGS_518080 — reads flash/hold colors, ranges, attack/decay/sustain/release and base color/range settings
- `0x518350` SWAT_FN_ADVANCE_FLASH_COLOR_ENVELOPE_518350 — advances attack, hold, decay, sustain and release phases and updates color/intensity
- `0x518890` SWAT_FN_CTOR_VPTR_663174_518890 — derived in-place ctor; calls 0x517ec0 and installs final vptr 0x663174
- `0x518970` SWAT_FN_DTOR_VPTR_663174_518970 — destructor for the 0x663174 derived object family
- `0x51aab0` SWAT_FN_GENERATE_RANDOM_EFFECT_POINT_51AAB0 — samples candidate points around a center, tests them, and fills the effect point record; called by 0x51ace0
- `0x51ace0` SWAT_FN_UPDATE_EFFECT_POINT_AND_DRAW_TRAIL_51ACE0 — interpolates the effect point over its lifetime, requests a replacement point, and emits a projected trail when expired
- `0x51caa0` SWAT_FN_UPDATE_BOUNCING_EFFECT_PARTICLE_51CAA0 — advances lifetime and motion, ray-tests collision, reflects/scales velocity, and expires the particle
- `0x51e9d0` SWAT_FN_READ_BOUNCE_EFFECT_SETTINGS_51E9D0 — loads elasticity, bound radius, lifetime, bounce/throw sounds, angle and angular velocity from config
- `0x522550` SWAT_FN_DTOR_VPTR_66363C_522550 — vptr 0x66363c destructor; chains to base destructor 0x536440
- `0x522a00` SWAT_FN_DTOR_VPTR_6636F4_522A00 — vptr 0x6636f4 destructor; chains to base destructor 0x536440
- `0x525970` SWAT_FN_DTOR_VPTR_663844_525970 — vptr 0x663844 destructor; chains to base destructor 0x54bd10

## Batch 3C-12 — class and method family 0x517000â€“0x527000

- `0x5172b0` SWAT_FN_DTOR_VPTR_663130_5172B0 — installs derived vptr 0x663130, chains to 0x473250, restores base vptr 0x663120
- `0x517660` SWAT_FN_DELETE_DTOR_VPTR_663140_517660 — deleting destructor for the 0x663140 object family
- `0x517680` SWAT_FN_DTOR_VPTR_663140_517680 — vptr 0x663140 destructor; destroys embedded base at +0xe and chains to base cleanup
- `0x517c90` SWAT_FN_DELETE_DTOR_VPTR_663154_517C90 — deleting destructor for the 0x663154 object family
- `0x517cb0` SWAT_FN_DTOR_VPTR_663154_517CB0 — vptr 0x663154 destructor; tears down embedded 0x65d56c member and base
- `0x517ec0` SWAT_FN_CTOR_VPTR_663164_517EC0 — in-place ctor; extends the 0x663154 base layout to 0x11c bytes and final vptr 0x663164
- `0x518000` SWAT_FN_DTOR_VPTR_663164_518000 — destructor for 0x663164 derived layout; releases repeated embedded 0x65d56c members
- `0x518080` SWAT_FN_LOAD_FLASH_ENVELOPE_SETTINGS_518080 — reads flash/hold colors, ranges, attack/decay/sustain/release and base color/range settings
- `0x518350` SWAT_FN_ADVANCE_FLASH_COLOR_ENVELOPE_518350 — advances attack, hold, decay, sustain and release phases and updates color/intensity
- `0x518890` SWAT_FN_CTOR_VPTR_663174_518890 — derived in-place ctor; calls 0x517ec0 and installs final vptr 0x663174
- `0x518970` SWAT_FN_DTOR_VPTR_663174_518970 — destructor for the 0x663174 derived object family
- `0x51aab0` SWAT_FN_GENERATE_RANDOM_EFFECT_POINT_51AAB0 — samples candidate points around a center, tests them, and fills the effect point record; called by 0x51ace0
- `0x51ace0` SWAT_FN_UPDATE_EFFECT_POINT_AND_DRAW_TRAIL_51ACE0 — interpolates the effect point over its lifetime, requests a replacement point, and emits a projected trail when expired
- `0x51caa0` SWAT_FN_UPDATE_BOUNCING_EFFECT_PARTICLE_51CAA0 — advances lifetime and motion, ray-tests collision, reflects/scales velocity, and expires the particle
- `0x51e9d0` SWAT_FN_READ_BOUNCE_EFFECT_SETTINGS_51E9D0 — loads elasticity, bound radius, lifetime, bounce/throw sounds, angle and angular velocity from config
- `0x522550` SWAT_FN_DTOR_VPTR_66363C_522550 — vptr 0x66363c destructor; chains to base destructor 0x536440
- `0x522a00` SWAT_FN_DTOR_VPTR_6636F4_522A00 — vptr 0x6636f4 destructor; chains to base destructor 0x536440
- `0x525970` SWAT_FN_DTOR_VPTR_663844_525970 — vptr 0x663844 destructor; chains to base destructor 0x54bd10

## Batch 3C-12 — class and method family 0x517000â€“0x527000

- `0x5172b0` SWAT_FN_DTOR_VPTR_663130_5172B0 — installs derived vptr 0x663130, chains to 0x473250, restores base vptr 0x663120
- `0x517680` SWAT_FN_DTOR_VPTR_663140_517680 — vptr 0x663140 destructor; destroys embedded base at +0xe and chains to base cleanup
- `0x517cb0` SWAT_FN_DTOR_VPTR_663154_517CB0 — vptr 0x663154 destructor; tears down embedded 0x65d56c member and base
- `0x517ec0` SWAT_FN_CTOR_VPTR_663164_517EC0 — in-place ctor; extends the 0x663154 base layout to 0x11c bytes and final vptr 0x663164
- `0x518000` SWAT_FN_DTOR_VPTR_663164_518000 — destructor for 0x663164 derived layout; releases repeated embedded 0x65d56c members
- `0x518080` SWAT_FN_LOAD_FLASH_ENVELOPE_SETTINGS_518080 — reads flash/hold colors, ranges, attack/decay/sustain/release and base color/range settings
- `0x518350` SWAT_FN_ADVANCE_FLASH_COLOR_ENVELOPE_518350 — advances attack, hold, decay, sustain and release phases and updates color/intensity
- `0x518890` SWAT_FN_CTOR_VPTR_663174_518890 — derived in-place ctor; calls 0x517ec0 and installs final vptr 0x663174
- `0x518970` SWAT_FN_DTOR_VPTR_663174_518970 — destructor for the 0x663174 derived object family
- `0x51aab0` SWAT_FN_GENERATE_RANDOM_EFFECT_POINT_51AAB0 — samples candidate points around a center, tests them, and fills the effect point record; called by 0x51ace0
- `0x51ace0` SWAT_FN_UPDATE_EFFECT_POINT_AND_DRAW_TRAIL_51ACE0 — interpolates the effect point over its lifetime, requests a replacement point, and emits a projected trail when expired
- `0x51caa0` SWAT_FN_UPDATE_BOUNCING_EFFECT_PARTICLE_51CAA0 — advances lifetime and motion, ray-tests collision, reflects/scales velocity, and expires the particle
- `0x51e9d0` SWAT_FN_READ_BOUNCE_EFFECT_SETTINGS_51E9D0 — loads elasticity, bound radius, lifetime, bounce/throw sounds, angle and angular velocity from config
- `0x522550` SWAT_FN_DTOR_VPTR_66363C_522550 — vptr 0x66363c destructor; chains to base destructor 0x536440
- `0x522a00` SWAT_FN_DTOR_VPTR_6636F4_522A00 — vptr 0x6636f4 destructor; chains to base destructor 0x536440
- `0x525970` SWAT_FN_DTOR_VPTR_663844_525970 — vptr 0x663844 destructor; chains to base destructor 0x54bd10

## Batch 3C-13 — widget base and property records

- `0x527010` SWAT_FN_DELETE_DTOR_VPTR_6639A0_527010 — deleting destructor; calls 0x527030 and frees when delete flag is set
- `0x527030` SWAT_FN_DTOR_VPTR_6639A0_527030 — destructor installs vptr 0x6639a0, releases members, and calls 0x537c90 cleanup
- `0x5270c0` SWAT_FN_DELETE_DTOR_VPTR_663900_5270C0 — deleting destructor; calls 0x5270e0 and frees when delete flag is set
- `0x5270e0` SWAT_FN_DTOR_VPTR_663900_5270E0 — destructor installs vptr 0x663900 and chains to shared widget-base destructor 0x534c10
- `0x5342f0` SWAT_FN_GET_UI_PROPERTY_RECORD_5342F0 — returns a clamped record address from a 13-entry table with 0x24-byte stride
- `0x534310` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_04_534310 — reads record field +0x04; index clamps to 0â€“12
- `0x534330` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_08_534330 — reads record field +0x08; index clamps to 0â€“12
- `0x534350` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_0C_534350 — reads record field +0x0c; index clamps to 0â€“12
- `0x534370` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_10_534370 — reads record field +0x10; index clamps to 0â€“12
- `0x534390` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_14_534390 — reads record field +0x14; index clamps to 0â€“12
- `0x5343b0` SWAT_FN_GET_UI_PROPERTY_RECORD_DWORD_1C_5343B0 — reads record field +0x1c; index clamps to 0â€“12
- `0x5343d0` SWAT_FN_GET_UI_PROPERTY_RECORD_BYTE_20_5343D0 — reads byte field +0x20 from the selected 0x24-byte record
- `0x5343f0` SWAT_FN_UI_PROPERTY_RECORD_STRING_IS_EMPTY_5343F0 — checks whether record field +0 is null or an empty string; index clamps to 0â€“12
- `0x534430` SWAT_FN_GET_UI_PROPERTY_LIST_ENTRY_534430 — bounds-checks index against count +0x30 and reads pointer array +0x2c
- `0x534450` SWAT_FN_GET_UI_PROPERTY_SLOT_534450 — reads one of ten dword slots or returns 0xfffffffe for an invalid index
- `0x534510` SWAT_FN_CLEAR_UI_PROPERTY_TEMP_FIELDS_534510 — zeros the temporary fields at +0x08, +0x10, +0x14, and +0x18
- `0x534610` SWAT_FN_INIT_UI_PROPERTY_DEFAULTS_534610 — initializes the 16-dword property record, string defaults, and numeric defaults
- `0x534d60` SWAT_FN_LOAD_WIDGET_BITMAP_AND_SIZE_534D60 — resolves the resource name at +0x84 and stores the bitmap dimensions in the widget rect
- `0x534e10` SWAT_FN_WIDGET_BEGIN_POINTER_CAPTURE_534E10 — hit-tests, sets interaction bit 0, records pointer offset, and claims the capture global
- `0x534e80` SWAT_FN_WIDGET_BEGIN_POINTER_DRAG_534E80 — hit-tests, sets interaction bit 1, and snapshots the starting rect when not already pressed
- `0x534f00` SWAT_FN_WIDGET_SET_POINTER_HELD_534F00 — hit-tests and sets interaction bit 2 when capture conditions allow
- `0x535010` SWAT_FN_WIDGET_END_POINTER_CAPTURE_535010 — clears interaction bit 0 and commits the active-widget global on release
- `0x535070` SWAT_FN_WIDGET_END_POINTER_DRAG_535070 — clears interaction bit 1 when the pointer leaves or the drag ends
- `0x5350b0` SWAT_FN_WIDGET_END_POINTER_HELD_5350B0 — clears interaction bit 2 and may set the active-widget global
- `0x5350f0` SWAT_FN_HANDLE_WIDGET_EDITOR_KEY_5350F0 — handles editor key commands for moving/resizing the widget and opening its props file
- `0x535710` SWAT_FN_DRAW_WIDGET_SURFACE_AND_SELECTION_BORDER_535710 — draws the widget bitmap or fill and, for the active widget, the animated selection border
- `0x535a90` SWAT_FN_WIDGET_POINT_HIT_TEST_535A90 — tests active-widget state and the widget's inclusive pointer rectangle
- `0x535ae0` SWAT_FN_ADJUST_WIDGET_RECT_FROM_POINTER_535AE0 — moves/resizes rectangle edges from pointer delta while preserving a nonzero rect
- `0x535cc0` SWAT_FN_PARSE_WIDGET_PROPERTY_RECORD_535CC0 — parses a widget property line into geometry, flags, color, and resource-related fields

## Batch 3C-14 — widget callbacks and cleanup paths

- `0x537240` SWAT_FN_HANDLE_WIDGET_EDITOR_CONFIG_TAGS_537240 — dispatches controls, console and xedit tags through virtual callbacks; handles edit-mode exit
- `0x5377e0` SWAT_FN_REGISTER_UI_PROMPT_MUSIC_SOURCE_5377E0 — adds or reuses a 0x0c list node keyed by prompt id, then refreshes prompt music
- `0x537840` SWAT_FN_UNREGISTER_UI_PROMPT_MUSIC_SOURCE_537840 — unlinks a prompt id from the global list and refreshes prompt music
- `0x5378a0` SWAT_FN_UPDATE_UI_PROMPT_MUSIC_5378A0 — selects/starts music for the current prompt from the registered source list
- `0x537a90` SWAT_FN_DTOR_VPTR_663AE4_537A90 — releases the 0x663ae4 manager/member allocation
- `0x537af0` SWAT_FN_DELETE_DTOR_VPTR_663AE4_537AF0 — deleting destructor; delegates to 0x537a90 and conditionally frees
- `0x537b10` SWAT_FN_DELETE_DTOR_VPTR_663AF4_537B10 — deleting destructor; delegates to 0x537b30 and conditionally frees
- `0x537b30` SWAT_FN_DTOR_VPTR_663AF4_537B30 — releases members and resets the subobject vptr to 0x663afc
- `0x537b80` SWAT_FN_DELETE_DTOR_VPTR_663AEC_537B80 — deleting destructor; delegates to 0x537ba0 and conditionally frees
- `0x537ba0` SWAT_FN_DTOR_VPTR_663AEC_537BA0 — releases members and resets the subobject vptr to 0x663afc
- `0x537c70` SWAT_FN_DELETE_DTOR_BUTTON_WIDGET_537C70 — deleting destructor for the 0x663b9c button-widget base
- `0x537c90` SWAT_FN_DTOR_BUTTON_WIDGET_537C90 — clears the active button global, releases members, then chains to 0x534c10
- `0x538500` SWAT_FN_PARSE_WIDGET_BUTTON_STYLE_CONFIG_538500 — parses button style, rollover/chirp sound, and selection fields from widget config
- `0x538d90` SWAT_FN_DELETE_DTOR_TEXT_WIDGET_538D90 — deleting destructor for the 0x663ce0 text-widget base
- `0x538db0` SWAT_FN_DTOR_TEXT_WIDGET_538DB0 — releases text members and chains to shared widget-base destructor 0x534c10
- `0x539940` SWAT_FN_DELETE_DTOR_EDITTEXT_WIDGET_539940 — deleting destructor for the 0x663d90 edit-text widget
- `0x539960` SWAT_FN_DTOR_EDITTEXT_WIDGET_539960 — releases edit-text state, then text and shared widget bases
- `0x53aa90` SWAT_FN_DELETE_DTOR_TEXTBUTTON_WIDGET_53AA90 — deleting destructor for the 0x663e38 textbutton
- `0x53aab0` SWAT_FN_DTOR_TEXTBUTTON_WIDGET_53AAB0 — tears down text and button bases, chaining twice to 0x534c10
- `0x53b360` SWAT_FN_DELETE_DTOR_CONTAINER_WIDGET_53B360 — deleting destructor for the 0x663edc container
- `0x53b380` SWAT_FN_DTOR_CONTAINER_WIDGET_53B380 — releases the container manager member and chains to 0x534c10
- `0x53b9d0` SWAT_FN_CREATE_LOBBY_WIDGET_FROM_TAG_53B9D0 — maps lobby tags such as langamelist, status, chatentry and careerlist to child controls
- `0x53bf10` SWAT_FN_DELETE_DTOR_PULLDOWN_WIDGET_53BF10 — deleting destructor for the 0x663f7c pulldown widget
- `0x53bf30` SWAT_FN_DTOR_PULLDOWN_WIDGET_53BF30 — releases manager/member state and chains to 0x534c10
- `0x53c0f0` SWAT_FN_DELETE_DTOR_VPTR_663E38_53C0F0 — deleting destructor; delegates to the duplicate 0x663e38 cleanup at 0x53c110
- `0x53c110` SWAT_FN_DTOR_VPTR_663E38_53C110 — second cleanup body for vptr 0x663e38; tears down text/button bases
- `0x53c270` SWAT_FN_SCROLL_CONTAINER_VISIBLE_CHILD_WINDOW_53C270 — steps the first visible child index with 100 ms repeat timing, then relayouts
- `0x53c340` SWAT_FN_LAYOUT_CONTAINER_CHILDREN_AND_SCROLLBARS_53C340 — positions visible children and creates, positions, or hides the up/down scroll buttons
- `0x53c6f0` SWAT_FN_DELETE_DTOR_VPTR_663B9C_53C6F0 — deleting destructor for a second 0x663b9c button-derived object
- `0x53c710` SWAT_FN_DTOR_VPTR_663B9C_53C710 — clears the active button global, releases members, then chains to 0x534c10
- `0x53ee70` SWAT_FN_DELETE_DTOR_TOGGLEBUTTON_WIDGET_53EE70 — deleting destructor for the 0x664174 togglebutton
- `0x53ee90` SWAT_FN_DTOR_TOGGLEBUTTON_WIDGET_53EE90 — cleans togglebutton members, then button and shared widget bases
- `0x53f6b0` SWAT_FN_DTOR_VPTR_66401C_53F6B0 — releases the 0x66401c manager allocation
- `0x53f730` SWAT_FN_DELETE_DTOR_VPTR_66401C_53F730 — deleting destructor for the pulldown manager subobject
- `0x53f750` SWAT_FN_DELETE_DTOR_VPTR_663D88_53F750 — deleting destructor; delegates to 0x53f770 and conditionally frees
- `0x53f770` SWAT_FN_DTOR_VPTR_663D88_53F770 — releases member state and resets its subobject vptr to 0x663afc
- `0x53f7c0` SWAT_FN_DELETE_DTOR_VPTR_66416C_53F7C0 — deleting destructor; delegates to 0x53f7e0 and conditionally frees
- `0x53f7e0` SWAT_FN_DTOR_VPTR_66416C_53F7E0 — releases member state and resets its subobject vptr to 0x663afc
- `0x53f8a0` SWAT_FN_DELETE_DTOR_VPTR_664218_53F8A0 — deleting destructor; delegates to 0x53f8c0 and conditionally frees
- `0x53f8c0` SWAT_FN_DTOR_VPTR_664218_53F8C0 — installs vptr 0x664218 and chains to base destructor 0x536440
- `0x53fa40` SWAT_FN_BUILD_GAME_INFO_PROMPT_CONTENT_53FA40 — formats game type, mission, CRC/download status, difficulty and player roster lines
- `0x5401d0` SWAT_FN_DELETE_DTOR_VPTR_6642D0_5401D0 — deleting destructor; delegates to 0x5401f0 and conditionally frees
- `0x5401f0` SWAT_FN_DTOR_VPTR_6642D0_5401F0 — installs vptr 0x6642d0 and chains to base destructor 0x536440
- `0x541540` SWAT_FN_DTOR_VPTR_664418_541540 — installs vptr 0x664418; called by scalar-deleting wrapper 0x541550
- `0x541550` SWAT_FN_DELETE_DTOR_VPTR_664418_541550 — deleting destructor; delegates to 0x541540 and conditionally frees
- `0x543000` SWAT_FN_UPDATE_NETWORK_PLAYER_TIMEOUTS_543000 — checks player timers, emits timeout/drop UI messages, and removes expired clients
- `0x543940` SWAT_FN_DELETE_DTOR_VPTR_664420_543940 — deleting destructor; delegates to 0x543960 and conditionally frees
- `0x543960` SWAT_FN_DTOR_VPTR_664420_543960 — installs vptr 0x664420 and chains to base destructor 0x536440
- `0x544200` SWAT_FN_DELETE_DTOR_VPTR_6644D8_544200 — deleting destructor; delegates to 0x544220 and conditionally frees
- `0x544220` SWAT_FN_DTOR_VPTR_6644D8_544220 — releases three members and chains to base destructor 0x536440
- `0x545e10` SWAT_FN_DELETE_DTOR_VPTR_664570_545E10 — deleting destructor; delegates to 0x545e30 and conditionally frees
- `0x545e30` SWAT_FN_DTOR_JOIN_PROMPT_VPTR_664570_545E30 — installs join-prompt vptr 0x664570 and chains to base cleanup 0x54d980
- `0x545e40` SWAT_FN_START_JOIN_CONNECTION_PROMPT_545E40 — displays the target address, attempts join, and updates CouldntConnect/SendingJoin/Waiting text

## Batch 3C-15 — 0x555xxx heap/list manager pull-forward

- `0x555310` SWAT_FN_CTOR_665580 — calls base ctor 0x536350, sets vptr 0x665580, zeroes +0x88/+0x7c; pair of DTOR_665580
- `0x555360` SWAT_FN_DELETE_DTOR_VPTR_665580_555360 — scalar deleting dtor: DTOR 0x555380 then EM_FREE if flag&1
- `0x5556c0` SWAT_FN_CTOR_665618 — YesNoPrompt ctor: base call with YesNoPrompt string, sets vptr 0x665618; pair of DTOR_665618
- `0x555750` SWAT_FN_DELETE_DTOR_VPTR_665618_555750 — scalar deleting dtor: DTOR 0x555770 then EM_FREE if flag&1
- `0x555770` SWAT_FN_DTOR_665618 — corrected from CTOR_555770: sets vptr 0x665618, releases string, chains to base dtor 0x54bd10
- `0x555bc0` SWAT_FN_HEAP_GET_ALLOC_BYTES_555BC0 — returns DAT_006ca808 total allocated bytes tracked by EM_ALLOC/EM_FREE size headers
- `0x555c00` SWAT_FN_DELETE_DTOR_HEAP_555C00 — scalar deleting dtor for heap container vptr 0x665690 (HEAP_DTOR body inline + EM_FREE if flag&1)
- `0x555c80` SWAT_FN_HEAP_CLEAR_555C80 — per-element virtual cleanup (**this+4), count=0; optional buffer free; 522 calls / 370 distinct callers
- `0x555dc0` SWAT_FN_HEAP_APPENDN_555DC0 — grow capacity by param2, copy old, append param2 dwords from param1, count+=param2
- `0x555e50` SWAT_FN_HEAP_INSERTAT_555E50 — insert param1 at index param2: chunk growth (+0x10, x4 over 0x80), memmove shift right, store (tentative)
- `0x555f90` SWAT_FN_HEAP_REMOVEAT_555F90 — remove element at index: memmove next over it, count--
- `0x555fd0` SWAT_FN_HEAP_RESIZE_555FD0 — resize to param1 elements: shrink count, zero-fill within capacity, or realloc+copy+free beyond

## Batch 3C-16 — 0x557000-0x567000 wrapper/math families (first section)

- `0x557010` SWAT_FN_LOAD_STRING_557010 — LoadStringA wrapper: instance at this+0xc, zeroes buffer on failure
- `0x557780` SWAT_FN_DELETE_DTOR_VPTR_66572C_557780 — deleting dtor body: vptr 0x66572c, EM_FREE member [1], conditional self free; pair of DTOR_66572C
- `0x5577b0` SWAT_FN_DELETE_DTOR_5577B0 — scalar deleting dtor: delegates to 0x5576c0 then conditionally EM_FREE
- `0x5577d0` SWAT_FN_DELETE_DTOR_5577D0 — scalar deleting dtor: delegates to 0x557720 then conditionally EM_FREE
- `0x557ec0` SWAT_FN_SCREEN_TO_CLIENT_SCALED_557EC0 — ScreenToClient with 1.25x scaling when screen narrower than global threshold, clamped >=0 (tentative)
- `0x559020` SWAT_FN_DELETE_DTOR_559020 — scalar deleting dtor: delegates to 0x559040 then conditionally EM_FREE
- `0x559720` SWAT_FN_SET_PRIORITY_559720 — SetPriorityClass HIGH (0x100) and SetThreadPriority 15 on current process/thread (tentative)
- `0x559820` SWAT_FN_DELETE_DTOR_559820 — scalar deleting dtor: delegates to 0x559840 then conditionally EM_FREE
- `0x55a4e0` SWAT_FN_CLEANUP_CALLBACK_55A4E0 — registered cleanup callback: EM_FREE [0]/[1], deleting-call [9] (tentative)
- `0x55ac00` SWAT_FN_CENTER_POINT_55AC00 — rect center point: x+w/2, y+h/2 from fields +0x220..+0x22c (tentative)
- `0x55ae10` SWAT_FN_DELETE_DTOR_55AE10 — scalar deleting dtor: delegates to 0x55ae30 then conditionally EM_FREE
- `0x55b2f0` SWAT_FN_FIRST_MATCH_VCALL4_55B2F0 — first-match dispatch: iterate ptr array, vcall slot+4(param), return first nonzero (tentative)
- `0x55b330` SWAT_FN_FIRST_MATCH_VCALL8_55B330 — first-match dispatch via vcall slot+8 with 4 params (tentative)
- `0x55b380` SWAT_FN_FIRST_MATCH_VCALLC_55B380 — first-match dispatch via vcall slot+0xc, returns 1 on hit (tentative)
- `0x55b3e0` SWAT_FN_VPTR_SET_6657A8_55B3E0 — sets vptr 0x6657a8 subobject only (tentative)
- `0x55b430` SWAT_FN_DELETE_DTOR_55B430 — scalar deleting dtor: delegates to 0x55b450 then conditionally EM_FREE
- `0x55db40` SWAT_FN_IDLE_TICK_120_55DB40 — table at this+0x120: if elem[10]<1 call slot+8 (tentative offset label)
- `0x55dfe0` SWAT_FN_SUM_VCALL1C_90_55DFE0 — sum template over array at this+0x90 (vcall+0x1c accumulators) (tentative offset label)
- `0x55e040` SWAT_FN_SET_FIELD74_55E040 — *(table at this+0x90 [id&0xffff] + 0x74) = value (tentative offset label)
- `0x55e2b0` SWAT_FN_SUM_VCALL1C_C0_55E2B0 — sum template over array at this+0xc0 (tentative offset label)
- `0x55e5f0` SWAT_FN_IDLE_TICK_F0_55E5F0 — table at this+0xf0: if elem[10]<1 call slot+8 (tentative offset label)
- `0x55e690` SWAT_FN_WRAP_57E410_55E690 — wrapper: drops first arg, forwards rest to 0x57e410
- `0x55e890` SWAT_FN_WRAP_562770_55E890 — guarded wrapper: returns if param2==0 else forwards to 0x562770 (tentative)
- `0x55e8c0` SWAT_FN_WRAP_57E6C0_55E8C0 — wrapper: drops first arg, forwards rest to 0x57e6c0
- `0x55e910` SWAT_FN_HANDLE_GET_55E910 — two-level generational handle lookup: table1[id&0xffff]->+0x78 array[id&0xffff], tag short+6 check (tentative)
- `0x55e950` SWAT_FN_HANDLE_SET_55E950 — handle set: same two-level lookup, stores 0x55fc00(param3) on tag match (tentative)
- `0x55e9d0` SWAT_FN_SUM_VCALL1C_F0_55E9D0 — sum template over array at this+0xf0 (tentative offset label)
- `0x55ec80` SWAT_FN_SUM_VCALL1C_1B0_55EC80 — sum template over array at this+0x1b0 (tentative offset label)
- `0x55f010` SWAT_FN_SUM_VCALL1C_180_55F010 — sum template over array at this+0x180 (tentative offset label)
- `0x55f410` SWAT_FN_WRAP_5684E0_55F410 — indexed dispatch wrapper to 0x5684e0 via table at this+0x30 (tentative)
- `0x55f440` SWAT_FN_WRAP_568540_55F440 — indexed dispatch wrapper to 0x568540 via table at this+0x30 (tentative)
- `0x55f500` SWAT_FN_IDLE_TICK_30_55F500 — table at this+0x30: if elem[10]<1 call slot+8 (tentative offset label)
- `0x55f700` SWAT_FN_SUM_VCALL1C_30_55F700 — sum template over array at this+0x30 (tentative offset label)
- `0x55fce0` SWAT_FN_WRAP_566580_55FCE0 — indexed dispatch wrapper to 0x566580 via table at this+0x60 (tentative)
- `0x55fd10` SWAT_FN_WRAP_566690_55FD10 — indexed dispatch wrapper to 0x566690 via table at this+0x60 (tentative)
- `0x55fd40` SWAT_FN_CLEAR_TABLE_55FD40 — zeroes 0x40 dwords at DAT_006cc308, stores arg at DAT_006cc408 (tentative)
- `0x55fd60` SWAT_FN_SUM_VCALL1C_60_55FD60 — sum template over array at this+0x60 (tentative offset label)
- `0x55fdb0` SWAT_FN_INSERT_FIRST_FREE_55FDB0 — finds first null slot in ptr array; full -> VEC_PUSH_BACK else 0x5560a0 store (tentative)
- `0x55ffb0` SWAT_FN_STREAM_CLOSE_55FFB0 — fclose field+0x10 (CRT_FCLOSE), bit-flush via 0x560000 for modes 2/3, zero fields (tentative)
- `0x560000` SWAT_FN_BITPUT_560000 — bit buffer put-bits: appends param2 bits to [1] with bitcount [2] of 32 (tentative)
- `0x560240` SWAT_FN_CLOSE_RESET_560240 — stream close/reset: conditional buffer free, bit flush for modes 2/3, zero fields (tentative)
- `0x560820` SWAT_FN_BSP_LOOKUP_OBJ_560820 — BSP_LOOKUP_57F5D0 index (0xffff -> 0) then table at this+0x110 object
- `0x562890` SWAT_FN_PLANE_SIDE_MASK_562890 — per-plane dot+d<0.01 side bits accumulated into mask (tentative)
- `0x562a40` SWAT_FN_INIT_MATRIX12_562A40 — copies default 12-dword template DAT_006b165c to this (tentative)
- `0x562a60` SWAT_FN_IS_DEFAULT12_562A60 — returns 1 iff this 12 dwords equal DAT_006b165c template (tentative)
- `0x5639b0` SWAT_FN_SET_FPU_CW_5639B0 — refcounted FPU control word set: (cw & param1) | param2 below count 2 (tentative)
- `0x565360` SWAT_FN_PROGRESS_UPDATE_565360 — percent-complete window text update gated on param3%100 (tentative)
- `0x566f00` SWAT_FN_DTOR_665888 — dtor: vptr 0x665888, SetEvent, HEAP_CLEAR x3, CloseHandle

## Batch 3C-17 — 0x567000-0x577000 wrapper/math families (second section)

- `0x567020` SWAT_FN_STOP_ALL_567020 — broadcast stop: STOP_CORE(0) on each nonzero slot in array +0x38 (tentative)
- `0x5670b0` SWAT_FN_TICK_ALL_5670B0 — broadcast tick: 0x567d10(timeGetTime()) on each nonzero slot (tentative)
- `0x5670f0` SWAT_FN_ATTACH_5670F0 — vcall param+0x10 then insert param into first free slot via 0x5560a0 (tentative)
- `0x567140` SWAT_FN_DETACH_567140 — find slot via 0x556070, clear it, vcall param+0x14 (tentative)
- `0x567270` SWAT_FN_HAS_MOVED_567270 — two vec3 at this+0x50 vs params differ by >=0.001 epsilon (tentative)
- `0x567330` SWAT_FN_SET_AND_STOP_567330 — sets field +0x4c; on change to 0 stops all slots (tentative)
- `0x567370` SWAT_FN_GET_SLOTVAL_567370 — returns dword at this+0x6c + idx*4 (tentative)
- `0x567380` SWAT_FN_SET_SLOTVAL_567380 — sets dword at +0x6c+idx*4; notifies slots with +0x74==idx via 0x567730 (tentative)
- `0x567490` SWAT_FN_DELETE_DTOR_567490 — scalar deleting dtor: delegates to 0x5673d0 then conditionally EM_FREE
- `0x5674b0` SWAT_FN_DELETE_DTOR_5674B0 — scalar deleting dtor: delegates to 0x567430 then conditionally EM_FREE
- `0x5674d0` SWAT_FN_CTOR_66589C — ctor: base 0x56b5d0, zero fields, vptr 0x66589c; pair of DTOR_66589C
- `0x567540` SWAT_FN_DELETE_DTOR_VPTR_66589C_567540 — scalar deleting dtor: delegates to DTOR_66589C 0x567560 then conditionally EM_FREE
- `0x567560` SWAT_FN_DTOR_66589C — dtor: vptr 0x66589c, drains counter [10], STOP_CORE on release path
- `0x5675e0` SWAT_FN_STOP_5675E0 — if vcall+0xc nonzero: STOP_CORE(0), vcall current+0x14, 0x56b650 cleanup (tentative)
- `0x567610` SWAT_FN_SET_CURRENT_567610 — switch current [0xc]: stop/release old (vcall+0x14), start new (vcall+0x10) (tentative)
- `0x567660` SWAT_FN_STOP_CORE_567660 — core stop: clears flag bit 0x10 at +0x54, detach, releases +0x34 via 0x567240 (tentative)
- `0x5676f0` SWAT_FN_SET_FLAG0_5676F0 — set/clear bit0 of flags at +0x54 from param!=0 (tentative)
- `0x567710` SWAT_FN_SET_VEC3_567710 — copies 3 dwords param -> this+0x38 (tentative)
- `0x5677d0` SWAT_FN_SET_PAIR_5677D0 — stores param1/param2 at +0x48/+0x4c (tentative)
- `0x5677f0` SWAT_FN_GET_PAIR_5677F0 — loads +0x48/+0x4c pair to out params (tentative)
- `0x567840` SWAT_FN_SET_KEY_RESTART_567840 — if 8-byte key at +0x60 differs: store and STOP_CORE(0) (tentative)
- `0x567c20` SWAT_FN_START_567C20 — sets timing/play flag bits 8|4 at +0x54, start time at +0x6c (tentative)
- `0x567c70` SWAT_FN_STOP_TIMER_567C70 — clears bit8, accumulates elapsed timeGetTime delta into +0x68 (tentative)
- `0x567d10` SWAT_FN_TICK_567D10 — flag-bit state tick vs deadline +0x70; STOP_CORE(1) when due (tentative)
- `0x5681b0` SWAT_FN_DELETE_DTOR_5681B0 — scalar deleting dtor: delegates to 0x5681d0 then conditionally EM_FREE
- `0x5681d0` SWAT_FN_DTOR_6658D0 — dtor: vptr 0x6658d0, drains counter [10]
- `0x5686b0` SWAT_FN_GET_SURFACE_5686B0 — ensure-surface prologue (vcall+0xc/+4, global+0x4c stamp), returns this[0xc] object (tentative)
- `0x5686e0` SWAT_FN_GET_WIDTH_5686E0 — ensure-prologue then *(u16*)(surface+0x10) (tentative)
- `0x568710` SWAT_FN_GET_HEIGHT_568710 — ensure-prologue then *(u16*)(surface+0x12) (tentative)
- `0x568740` SWAT_FN_GET_PITCH_568740 — ensure-prologue then *(u16*)(surface+0x14) (tentative)
- `0x568770` SWAT_FN_WRAP_56B160_568770 — vcall this+0x10 then SURFACE_LOCK 0x56b160 (tentative)
- `0x568790` SWAT_FN_WRAP_56B1C0_568790 — SURFACE_UNLOCK 0x56b1c0 then vcall this+0x14 (tentative)
- `0x568990` SWAT_FN_DELETE_DTOR_568990 — scalar deleting dtor: delegates to 0x568a30 then conditionally EM_FREE
- `0x5689b0` SWAT_FN_DTOR_665900 — multi-vptr dtor: +0x18 vptr 0x665900, HEAP_CLEAR, HEAP_DTOR, +4 vptr 0x665908 (tentative)
- `0x569930` SWAT_FN_DELETE_DTOR_VPTR_665908_569930 — deleting dtor body: vptr 0x665908, EM_FREE [1], conditional self free
- `0x569960` SWAT_FN_DELETE_DTOR_569960 — scalar deleting dtor: delegates to 0x569980 then conditionally EM_FREE
- `0x569c80` SWAT_FN_DELETE_DTOR_569C80 — scalar deleting dtor: delegates to 0x569d20 then conditionally EM_FREE
- `0x569ca0` SWAT_FN_DTOR_665924 — multi-vptr dtor: +0x18 vptr 0x665924, HEAP_CLEAR, HEAP_DTOR, +4 vptr 0x66592c (tentative)
- `0x56a8f0` SWAT_FN_DELETE_DTOR_56A8F0 — scalar deleting dtor: delegates to 0x56a890 then conditionally EM_FREE
- `0x56acd0` SWAT_FN_DELETE_DTOR_VPTR_66592C_56ACD0 — deleting dtor body: vptr 0x66592c, EM_FREE [1], conditional self free
- `0x56ad00` SWAT_FN_DELETE_DTOR_56AD00 — scalar deleting dtor: delegates to 0x56ad20 then conditionally EM_FREE
- `0x56b070` SWAT_FN_REFRESH_DIMS_56B070 — queries surface desc via vcall+0x58 (size 0x7c), stores u16 fields +0x10/+0x12/+0x14 (tentative)
- `0x56b120` SWAT_FN_GET_DIMS_56B120 — writes u16 fields +0x10/+0x12/+0x14 to nonnull out params (tentative)
- `0x56b160` SWAT_FN_SURFACE_LOCK_56B160 — refcounted lock: count++ at +0xc, on 0->1 vcall obj+100 with 0x7c desc (tentative)
- `0x56b1c0` SWAT_FN_SURFACE_UNLOCK_56B1C0 — refcounted unlock: count--, on 1->0 vcall obj+0x80, clear +8 (tentative)
- `0x56b440` SWAT_FN_SET_FLAG_56B440 — sets/clears bit0 at +0x16; on set vcall+0x14(0xf800f8) (tentative)
- `0x56bb10` SWAT_FN_HEAP_REPLACEALL_56BB10 — HEAP_RESET(0) then HEAP_APPENDN(param1,param2) replace-all (tentative)
- `0x56d150` SWAT_FN_SET_CLAMPED_VEC3_56D150 — copies 3 floats to +0x34, clamps each >1.0 to 1.0 (tentative)
- `0x56d290` SWAT_FN_SCALE_COLORS_56D290 — per 8-byte vertex entry scales RGB bytes by floats +0x34/+0x38 (tentative)
- `0x56dae0` SWAT_FN_SET_VEC3_56DAE0 — copies 3 dwords param1 -> this, stores param2 at [3] (tentative)
- `0x56db00` SWAT_FN_RING_CONSUME_56DB00 — ring consume: if avail +0x1024 < n return 0 else avail-=n, return consumed offset (tentative)
- `0x56e3a0` SWAT_FN_SET_BUFFER_56E3A0 — free old buffer +0x90, alloc param2, copy param2 bytes, size at +0x94 (tentative)
- `0x56e580` SWAT_FN_PUSH_FLAG_56E580 — VEC_PUSH_BACK(param) + dirty flag +0x84=1, repeats if byte+0xc&2 (tentative)
- `0x56e5b0` SWAT_FN_REMOVE_FLAG_56E5B0 — REMOVE(param) + dirty flag +0x84=1, repeats if byte+0xc&2 (tentative)
- `0x56e6c0` SWAT_FN_ADJ_COUNTER_56E6C0 — increment/decrement counter +0x3c by param==0, clamped >=0 (tentative)
- `0x56e850` SWAT_FN_DELETE_DTOR_56E850 — scalar deleting dtor: delegates to 0x56e6e0 then conditionally EM_FREE
- `0x56e870` SWAT_FN_DELETE_DTOR_56E870 — scalar deleting dtor: delegates to 0x56e760 then conditionally EM_FREE
- `0x56e890` SWAT_FN_DELETE_DTOR_56E890 — scalar deleting dtor: delegates to 0x56e8b0 then conditionally EM_FREE
- `0x56e910` SWAT_FN_CTOR_6659B0 — ctor: base 0x57ed20, 1e8 sentinel fields, vptr 0x6659b0, INIT_MATRIX12 (tentative)
- `0x56ea00` SWAT_FN_DELETE_DTOR_56EA00 — scalar deleting dtor: delegates to 0x56ea20 then conditionally EM_FREE
- `0x56ed80` SWAT_FN_HAS_CHANGED6_56ED80 — 6-float compare this+0xf4 vs param with 0.001 epsilon (tentative)
- `0x56fd80` SWAT_FN_MIDPOINT_56FD80 — midpoint of two vec3 stored in this[0..5] written to param
- `0x5706c0` SWAT_FN_DELETE_DTOR_5706C0 — scalar deleting dtor: delegates to 0x570ca0 then conditionally EM_FREE
- `0x570fc0` SWAT_FN_CLEAR_ALL_570FC0 — REMOVE_FLAG loop over count +0x88, then HEAP_RESET(0) (tentative)
- `0x571000` SWAT_FN_CLEAR_ALL_571000 — loop 0x583db0 over count +0x70, then HEAP_CLEAR(1) (tentative)
- `0x571030` SWAT_FN_WRAP_VEC_PUSH_BACK_571030 — tail wrapper forwarding param1 to VEC_PUSH_BACK 0x555d10
- `0x571a20` SWAT_FN_DELETE_DTOR_571A20 — scalar deleting dtor: delegates to 0x5719c0 then conditionally EM_FREE
- `0x571a40` SWAT_FN_VEC3_SUB_SCALAR_571A40 — out = this vec3 each component minus scalar param2
- `0x571aa0` SWAT_FN_COPY24_571AA0 — copies 6 dwords param1 -> this (tentative)
- `0x572020` SWAT_FN_DELETE_DTOR_572020 — scalar deleting dtor: delegates to 0x572040 then conditionally EM_FREE
- `0x572600` SWAT_FN_DELETE_DTOR_572600 — scalar deleting dtor: delegates to 0x5725a0 then conditionally EM_FREE
- `0x572660` SWAT_FN_DELETE_DTOR_VPTR_665A2C_572660 — deleting dtor body: vptr 0x665a2c, deleting-call member [8], conditional self free
- `0x572850` SWAT_FN_DELETE_DTOR_572850 — scalar deleting dtor: delegates to 0x572870 then conditionally EM_FREE
- `0x572870` SWAT_FN_DTOR_665A48 — dtor: vptr 0x665a48, free [0x61], vcall [0x59]+0x14, base DTOR_665A80 x2
- `0x572e70` SWAT_FN_DELETE_DTOR_572E70 — scalar deleting dtor: delegates to 0x572e90 then conditionally EM_FREE
- `0x572e90` SWAT_FN_DTOR_665A64 — dtor: vptr 0x665a64 -> 0x665a2c sequence with base DTOR_665A80 x2
- `0x573380` SWAT_FN_DELETE_DTOR_VPTR_665A80_573380 — scalar deleting dtor: delegates to DTOR_665A80 0x5733a0 then conditionally EM_FREE
- `0x573800` SWAT_FN_FIND_INDEX_STRCMP_573800 — index by CRT_STRCMP2 over records stride 0x94 at +0x50, -1 on miss (tentative)
- `0x573e00` SWAT_FN_SET_IF_UNSET_573E00 — if u16 table entry == -2 store param2 (tentative)
- `0x573e70` SWAT_FN_NEGATE_FIELD_573E70 — once-only negate float at (*this+0x50)+0x48 guarded by +0x8c flag (tentative)
- `0x573f40` SWAT_FN_RESET_DEFAULT_573F40 — param==0: *this=1e8 bits; else INIT_MATRIX12 default copy (tentative)
- `0x573fb0` SWAT_FN_CTOR_665AA4 — ctor: base 0x56b930, HEAP_INIT member, vptrs 0x665ad4/0x665aa4 (tentative)
- `0x574070` SWAT_FN_DELETE_DTOR_574070 — scalar deleting dtor: delegates to 0x574090 then conditionally EM_FREE
- `0x574090` SWAT_FN_DTOR_665AA4 — dtor: vptr 0x665aa4, drains counter [10]
- `0x576fa0` SWAT_FN_FIND_STRCMP_576FA0 — find by CRT_STRCMP2 in ptr array +0x94 count +0x98, return elem or 0 (tentative)

## Batch 3C-18 — better names for 0x49b0d0/0x49dcc0/0x4adfc0 and their generic callees 0x476800/0x49e860

- `0x476800` SWAT_FN_CTOR_65F998 — was SWAT_FN_CTOR_476800 - ctor final vptr LAB_65f998, pair of DTOR_65F998; constructed as member in 0x49b0d0
- `0x49b0d0` SWAT_FN_CTOR_660FC4 — was SWAT_FN_49B0D0 - derived ctor chain 49a7b0(mask)+member 476800, vptr 0x660fc4, vest label via 49b310; pair of DTOR_660FC4
- `0x49dcc0` SWAT_FN_CTOR_66099C — was SWAT_FN_49DCC0 - view-object ctor: widget tail 49e860, CENTER_POS, member HEAP_INIT at +0x88, image resource load; pair of DTOR_66099C_A/B/C
- `0x49e860` SWAT_FN_CTOR_WIDGET_BASE_49E860 — was SWAT_FN_CTOR_49E860 - widget base tail twin of CTOR_UI_WIDGET_BASE_534AE0 (vptr 0x65d65c, INSERT_FIRST_FREE + HEAP_INIT member)
- `0x4adfc0` SWAT_FN_ASSIGN_PERSONALITY_4ADFC0 — was SWAT_FN_4ADFC0 - slot 0xc meta byte selects Personality name, interned and assigned onto param1 via STRING_LOOKUP (tentative)

Ctor chain evidence (REA heads + rizin aaa/axlj on named142 copy): 0x49b0d0 calls 49a7b0(mask) then constructs member object via 0x476800, sets vptr 0x660fc4, builds vest label via LABEL_VEST 0x49b310(param3), stops wheel sound when member valid (IS_VALID_30/WHEEL_SOUND_STOP); paired DTOR_660FC4 at 0x49b200 already existed. 49a7b0 (kept BIG_ marker: rizin span is merged) is the Ghidra-visible intermediate ctor (vptr 0x660f30) calling 49dcc0; its other caller is MASK_FROM_ACTOR 0x4966c0. 49dcc0 is the view-object base ctor: widget tail 0x49e860, CENTER_POS, HEAP_INIT(0x14) member at +0x88 (vptr 0x660994), RM_APP_LOAD_IMAGE_RESOURCE(param4), rect/scale fields; paired DTOR_66099C_A/B/C existed. 0x476800 final vptr LAB_65f998 pairs existing DTOR_65F998 0x4768b0. 0x49e860 is the twin of CTOR_UI_WIDGET_BASE_534AE0 (final vptr 0x65d65c, INSERT_FIRST_FREE + member HEAP_INIT). 4adfc0: SLOT_BYTE_GET slot 0xc meta byte indexes PTR_s_Personality0 table, string built via INI_GET_STRING/TEXT_SET appends, then STRING_LOOKUP interns and assigns onto param1 (returns param1) - ASSIGN_PERSONALITY tentative. Callees already semantic (LABEL_VEST, CENTER_POS, HEAP_INIT, TEXT_SET/RMTEXT_RELEASE, SLOT_BYTE_GET) unchanged.

## Batch 3C-19 — generic-name tier 1: own-address CTOR_ -> vptr names + address-only FN_ (bare descriptive names, no SWAT_FN_ prefix per new policy)

- `0x473660` CTOR_65D56C_473660 — was SWAT_FN_CTOR_473660 - vptr LAB_65d56c base, 0xffff/0xfff defaults, 4711e0 member (tentative pattern)
- `0x4738d0` CTOR_65D56C_4738D0 — was SWAT_FN_CTOR_4738D0 - same 65d56c base pattern as 473660 (tentative pattern)
- `0x474a00` CTOR_65D56C_474A00 — was SWAT_FN_CTOR_474A00 - same 65d56c base pattern (tentative pattern)
- `0x477c50` CTOR_65D56C_477C50 — was SWAT_FN_CTOR_477C50 - same 65d56c base pattern (tentative pattern)
- `0x47bd50` CTOR_65FAD8_47BD50 — was SWAT_FN_CTOR_47BD50 - sets vptr 0x65fad8 then tail-calls 0x47f1c0 (tentative pattern)
- `0x483c20` CTOR_65FB6C_483C20 — was SWAT_FN_CTOR_483C20 - vptr DAT_65fb6c, stores param pair, vcall param1+0xc (tentative pattern)
- `0x495e10` CTOR_4493C0_495E10 — was SWAT_FN_CTOR_495E10 - base ctor 0x4493c0 then zero fields, param2 at +0x40 (tentative pattern)
- `0x498a30` CTOR_WIDGET_BASE_498A30 — was SWAT_FN_CTOR_498A30 - widget base tail (vptr 65d6cc->65d65c, INSERT_FIRST_FREE, HEAP_INIT member)
- `0x49a050` CTOR_660A54_49A050 — was SWAT_FN_CTOR_49A050 - secondary vptr 0x660a54 at +8, clamp param>=1 (tentative pattern)
- `0x4a3000` CTOR_661380_4A3000 — was SWAT_FN_CTOR_4A3000 - selection container ctor vptr 0x661380 (pair dtor 4a31e0)
- `0x4a6770` CTOR_661380_4A6770 — was SWAT_FN_CTOR_4A6770 - selection container ctor variant vptr 0x661380 (tentative pattern)
- `0x4a6800` CTOR_661494_4A6800 — was SWAT_FN_CTOR_4A6800 - vptr 0x661494 with EH-state string releases (tentative pattern)
- `0x4a7e50` CTOR_6614A8_4A7E50 — was SWAT_FN_CTOR_4A7E50 - vptr 0x6614a8 with EH-state string releases (tentative pattern)
- `0x4ae150` CTOR_WIDGET_BASE_4AE150 — was SWAT_FN_CTOR_4AE150 - widget base tail (TEXT_SET module string member)
- `0x4b7f20` CTOR_661804_4B7F20 — was SWAT_FN_CTOR_4B7F20 - vptr 0x661804, member string cleanup states (tentative pattern)
- `0x4b8470` CREATE_ITEM_4B8470 — was SWAT_FN_4B8470 - gated (+0x84/+0x88) TEXT_SET then alloc 0x2c node (tentative pattern)
- `0x4b85b0` CREATE_ITEM_4B85B0 — was SWAT_FN_4B85B0 - head-identical twin of CREATE_ITEM_4B8470 (tentative pattern)
- `0x4b86f0` CREATE_PROMPT_NODE_4B86F0 — was SWAT_FN_4B86F0 - alloc 0x1c node vptr 0x65d568 copying fields from this+0x80 object (tentative pattern)
- `0x4b8f30` CTOR_WIDGET_BASE_4B8F30 — was SWAT_FN_4B8F30 - widget base tail with point pair + vec4 params
- `0x4b90d0` CTOR_6618D4_4B90D0 — was SWAT_FN_4B90D0 - widget base tail then final vptr 0x6618d4 (tentative pattern)
- `0x4b9370` CTOR_WIDGET_BASE_4B9370 — was SWAT_FN_4B9370 - widget base tail with string param (tentative pattern)
- `0x4b9a50` LOAD_IMAGE_BY_NAME_4B9A50 — was SWAT_FN_4B9A50 - strcmp vs module string DAT_695c98 bypass, else map lookup 55d830/55da20 (tentative pattern)
- `0x4b9d60` CTOR_WIDGET_BASE_4B9D60 — was SWAT_FN_4B9D60 - widget base tail variant (tentative pattern)
- `0x4b9e60` CTOR_6619B4_4B9E60 — was SWAT_FN_CTOR_4B9E60 - vptr 0x6619b4 then base vptr chain (tentative pattern)
- `0x4d74c0` INIT_FIELDS_4D74C0 — was SWAT_FN_CTOR_4D74C0 - zero fields with 0xffff sentinel u16s, no vptr (tentative pattern)
- `0x4dc2c0` CTOR_65D56C_4DC2C0 — was SWAT_FN_CTOR_4DC2C0 - minimal 65d56c base init, capacity 0xfff (tentative pattern)
- `0x516ab0` FIND_IN_SLOT_516AB0 — was SWAT_FN_516AB0 - walker over slot table stride 0x138/0x688 gated by param1 0..5 (tentative pattern)
- `0x516d80` CTOR_663110_516D80 — was SWAT_FN_CTOR_516D80 - vptr 0x663110 -> final LAB_663120 via 4719c0 (tentative pattern)
- `0x518fc0` CTOR_663120_518FC0 — was SWAT_FN_CTOR_518FC0 - vptr LAB_663120, member ctors 474a00/477370 (tentative pattern)
- `0x5190d0` CTOR_66318C_5190D0 — was SWAT_FN_CTOR_5190D0 - vptr 0x66318c (tentative pattern)
- `0x51a190` CTOR_6631AC_51A190 — was SWAT_FN_CTOR_51A190 - vptr 0x6631ac -> LAB_663120 (tentative pattern)
- `0x51a500` CTOR_6631C8_51A500 — was SWAT_FN_CTOR_51A500 - vptrs 0x6631c8/0x6631d8 subobjects (tentative pattern)
- `0x51a7a0` CTOR_6631D8_51A7A0 — was SWAT_FN_CTOR_51A7A0 - vptr 0x6631d8 release-heavy head (tentative pattern)
- `0x51b2e0` CTOR_663120_51B2E0 — was SWAT_FN_CTOR_51B2E0 - vptr LAB_663120, secondary 0x66321c, alloc 0xa54 (tentative pattern)
- `0x51b4e0` CTOR_66320C_51B4E0 — was SWAT_FN_CTOR_51B4E0 - vptr 0x66320c (tentative pattern)
- `0x51c300` CTOR_663224_51C300 — was SWAT_FN_CTOR_51C300 - vptr 0x663224 -> LAB_663120 via DTOR_65F998 (tentative pattern)
- `0x51c660` CTOR_66323C_51C660 — was SWAT_FN_CTOR_51C660 - vptrs 0x66323c/0x66324c (tentative pattern)
- `0x51d160` CTOR_663120_51D160 — was SWAT_FN_CTOR_51D160 - vptr LAB_663120, secondary 0x66326c (tentative pattern)
- `0x51d2e0` CTOR_66325C_51D2E0 — was SWAT_FN_CTOR_51D2E0 - vptr 0x66325c (tentative pattern)
- `0x51e4c0` CTOR_663278_51E4C0 — was SWAT_FN_CTOR_51E4C0 - vptr 0x663278 template triplet (tentative pattern)
- `0x51e5d0` CTOR_663278_51E5D0 — was SWAT_FN_CTOR_51E5D0 - vptr 0x663278 template triplet (tentative pattern)
- `0x51e7c0` CTOR_663120_51E7C0 — was SWAT_FN_CTOR_51E7C0 - vptr LAB_663120, member ctors 472a70 x3 (tentative pattern)
- `0x51e940` CTOR_6632B4_51E940 — was SWAT_FN_CTOR_51E940 - vptr 0x6632b4 (tentative pattern)
- `0x51f2e0` CTOR_663278_51F2E0 — was SWAT_FN_CTOR_51F2E0 - vptr 0x663278 template triplet (tentative pattern)

First execution of the generic-elimination policy (notes/process/pass3-naming.md): new names are bare descriptive (no SWAT_FN_ prefix; existing names untouched). CTOR own-address heads renamed by first/final vptr assignment (65D56C family shares base vptr, distinguished by addr suffix; 663120 is the shared final vptr of the 0x517000 class family). Widget-base tails renamed CTOR_WIDGET_BASE_*. Skipped as opaque from heads: 0x4907f0, 0x4a6a50, 0x4d9410, 0x4d9b80, 0x4da710. Address-only FN_ functions: widget-tail ctors (4b8f30/4b90d0/4b9370/4b9d60), node creators (4b8470/4b85b0 gated alloc 0x2c behind TEXT_SET, 4b86f0 alloc 0x1c vptr 65d568), image-by-name loader (4b9a50), slot-table walker (516ab0). Tooling updated same batch: rizin_import_symbols treats bare names as function renames; sweep_plan _ours() counts them as named for plan/record.

## Batch 3C-20 — generic-name tier 1b: own-address DTOR_ -> vptr names (bare descriptive names)

- `0x464050` DTOR_65EFC4_464050 — was SWAT_FN_DTOR_464050 - first vptr 0x65efc4, member dtors 44ebe0 x2 + 44ebc0 (tentative pattern)
- `0x474ab0` DTOR_65F91C_474AB0 — was SWAT_FN_DTOR_474AB0 - first vptr LAB_65f91c then base LAB_65d56c (tentative pattern)
- `0x477cd0` DTOR_65D56C_477CD0 — was SWAT_FN_DTOR_477CD0 - RMTEXT_RELEASE then vptr LAB_65d56c (tentative pattern)
- `0x47b150` DTOR_65D6D4_47B150 — was SWAT_FN_DTOR_47B150 - widget base dtor chain vptr 65d6d4->65d6cc, HEAP_CLEAR/DTOR members (tentative pattern)
- `0x47b3e0` DTOR_65FA7C_47B3E0 — was SWAT_FN_DTOR_47B3E0 - first vptr 0x65fa7c (tentative pattern)
- `0x47bd80` DTOR_65FAFC_47BD80 — was SWAT_FN_DTOR_47BD80 - first vptr 0x65fafc, refcounted member release (tentative pattern)
- `0x47e170` RELEASE_FIELDS_47E170 — was SWAT_FN_DTOR_47E170 - release walk over +0x68 collection, no vptr in head (tentative pattern)
- `0x47f1c0` DTOR_65FB30_47F1C0 — was SWAT_FN_DTOR_47F1C0 - first vptr 0x65fb30 (tentative pattern)
- `0x483cf0` DTOR_65FB6C_483CF0 — was SWAT_FN_DTOR_483CF0 - vptr DAT_65fb6c, pair of CTOR_65FB6C_483C20 (tentative pattern)
- `0x48b9d0` RELEASE_CHAIN_48B9D0 — was SWAT_FN_DTOR_48B9D0 - RMTEXT_RELEASE, 48a2d0, base dtor 490ea0 chain (tentative pattern)
- `0x48c460` RELEASE_CHAIN_48C460 — was SWAT_FN_DTOR_48C460 - five RMTEXT_RELEASE EH states then base chain (tentative pattern)
- `0x48e440` DTOR_66010C_48E440 — was SWAT_FN_DTOR_48E440 - first vptr 0x66010c, member release + base 490ea0 (tentative pattern)
- `0x4a31e0` DTOR_661394_4A31E0 — was SWAT_FN_DTOR_4A31E0 - selection container dtor first vptr 0x661394, pair of CTOR_661380_4A3000 (tentative pattern)
- `0x4a6ae0` DTOR_6613B8_4A6AE0 — was SWAT_FN_DTOR_4A6AE0 - first vptr 0x6613b8 then base 0x661380 (tentative pattern)
- `0x4a6c80` DTOR_6613CC_4A6C80 — was SWAT_FN_DTOR_4A6C80 - first vptr 0x6613cc (tentative pattern)
- `0x4a6e00` DTOR_6613E0_4A6E00 — was SWAT_FN_DTOR_4A6E00 - first vptr 0x6613e0 (tentative pattern)
- `0x4a7000` DTOR_6613F4_4A7000 — was SWAT_FN_DTOR_4A7000 - first vptr 0x6613f4 (tentative pattern)
- `0x4a7190` DTOR_661408_4A7190 — was SWAT_FN_DTOR_4A7190 - first vptr 0x661408 (tentative pattern)
- `0x4a7320` DTOR_66141C_4A7320 — was SWAT_FN_DTOR_4A7320 - first vptr 0x66141c (tentative pattern)
- `0x4a7510` DTOR_661430_4A7510 — was SWAT_FN_DTOR_4A7510 - first vptr 0x661430 (tentative pattern)
- `0x4a7750` DTOR_661444_4A7750 — was SWAT_FN_DTOR_4A7750 - first vptr 0x661444 (tentative pattern)
- `0x4a79a0` DTOR_661458_4A79A0 — was SWAT_FN_DTOR_4A79A0 - first vptr 0x661458 (tentative pattern)
- `0x4a7be0` DTOR_66146C_4A7BE0 — was SWAT_FN_DTOR_4A7BE0 - first vptr 0x66146c (tentative pattern)
- `0x4b9470` DTOR_661944_4B9470 — was SWAT_FN_DTOR_4B9470 - first vptr 0x661944 (tentative pattern)
- `0x4d74e0` RELEASE_FIELDS_4D74E0 — was SWAT_FN_DTOR_4D74E0 - frees fields [4]/[2], unregisters+ frees *this; pair of INIT_FIELDS_4D74C0 (tentative pattern)
- `0x4f3040` DELETE_DTOR_4F3040 — was SWAT_FN_DTOR_4F3040 - scalar deleting dtor delegates to 48eba0 then conditional EM_FREE
- `0x534aa0` DELETE_DTOR_534AA0 — was SWAT_FN_DTOR_534AA0 - scalar deleting dtor delegates to 43fb90 then conditional EM_FREE
- `0x57a2b0` RELEASE_FIELDS_57A2B0 — was SWAT_FN_DTOR_57A2B0 - EM_FREE fields +0xc/+0x10 (tentative pattern)
- `0x57aa10` DTOR_665B5C_57AA10 — was SWAT_FN_DTOR_57AA10 - vptr 0x665b5c then unregister callback 62a4c7 (tentative pattern)
- `0x582f00` RELEASE_FIELDS_582F00 — was SWAT_FN_DTOR_582F00 - EM_FREE fields +8/+4 (tentative pattern)
- `0x586140` DTOR_665D88_586140 — was SWAT_FN_DTOR_586140 - vptr 0x665d88 then 56b010 release chain (tentative pattern)

Second tier-1 execution: all 31 remaining own-address DTOR_<ADDR> (except intentional DTOR_406D90) renamed by first vptr assignment in REA head, bare names per policy. Selection-container dtor family 0x4a6xxx-0x4a7xxx shares base vptr reset 0x661380 with distinct first vptrs. 0x483cf0 pairs CTOR_65FB6C_483C20. 0x4d74e0 pairs INIT_FIELDS_4D74C0 (field frees + unregister). Scalar-deleting wrappers 0x4f3040/0x534aa0 named DELETE_DTOR_*. No-vptr heads named by release pattern (RELEASE_FIELDS/RELEASE_CHAIN, tentative).

## Batch 3C-21 — generic-name tier 2: WRAP_<addr> upgrades to WRAP_<target>_<addr> (bare names)

- `0x44ef50` WRAP_HEAP_CLEAR_44EF50 — was SWAT_FN_WRAP_555C80 - wrapper to HEAP_CLEAR_555C80 (3C-15)
- `0x4a86f0` WRAP_STRING_PARSE_4A86F0 — was SWAT_FN_WRAP_46E230 - wrapper returns first arg of BIG_STRING_PARSE 46e230 (batch70)
- `0x556e50` WRAP_FATAL_ERROR_556E50 — was SWAT_FN_WRAP_556E70 - wrapper to FATAL_ERROR 556e70
- `0x55b2d0` WRAP_HEAP_FN_5560A0_55B2D0 — was SWAT_FN_WRAP_5560A0 - wrapper to HEAP_FN_5560A0 (bare prefix drop; target still generic)
- `0x55de00` WRAP_SET_VEC3_55DE00 — was SWAT_FN_WRAP_567710 - wrapper to SET_VEC3_567710 (3C-17)
- `0x55de20` WRAP_SET_PAIR_55DE20 — was SWAT_FN_WRAP_5677D0 - wrapper to SET_PAIR_5677D0 (3C-17)
- `0x55de90` WRAP_SET_SLOTVAL_55DE90 — was SWAT_FN_WRAP_567380 - wrapper to SET_SLOTVAL_567380 (3C-17)
- `0x55deb0` WRAP_STOP_CORE_55DEB0 — was SWAT_FN_WRAP_567660 - wrapper to STOP_CORE_567660 (3C-17)
- `0x55ded0` WRAP_STOP_ALL_55DED0 — was SWAT_FN_WRAP_567020 - wrapper to STOP_ALL_567020 (3C-17)
- `0x55df00` WRAP_HAS_MOVED_55DF00 — was SWAT_FN_WRAP_567270 - wrapper to HAS_MOVED_567270 (3C-17)
- `0x55df20` WRAP_SET_FLAG0_55DF20 — was SWAT_FN_WRAP_5676F0 - wrapper to SET_FLAG0_5676F0 (3C-17)
- `0x55dfc0` WRAP_SET_KEY_RESTART_55DFC0 — was SWAT_FN_WRAP_567840 - wrapper to SET_KEY_RESTART_567840 (3C-17)
- `0x55e290` WRAP_MATH_55E290 — was SWAT_FN_WRAP_57CAB0 - wrapper to MATH_57CAB0
- `0x55e830` WRAP_GET_TABLE_55E830 — was SWAT_FN_WRAP_560800 - wrapper to GET_TABLE_560800
- `0x55e860` WRAP_BSP_LOOKUP_OBJ_55E860 — was SWAT_FN_WRAP_560820 - wrapper to BSP_LOOKUP_OBJ_560820 (3C-16)
- `0x55e9a0` WRAP_GET_TABLE_55E9A0 — was SWAT_FN_WRAP_5607D0 - wrapper to GET_TABLE_5607D0
- `0x55f5c0` WRAP_SURFACE_UNLOCK_55F5C0 — was SWAT_FN_WRAP_568790 - wrapper to WRAP_56B1C0_568790 surface unlock (3C-17)
- `0x566a50` WRAP_ANGLE_NORM_A_566A50 — was SWAT_FN_WRAP_578AD0 - wrapper to ANGLE_NORM_A
- `0x566a70` WRAP_ANGLE_NORM_B_566A70 — was SWAT_FN_WRAP_578B30 - wrapper to ANGLE_NORM_B
- `0x566a90` WRAP_ANGLE_NORM_C_566A90 — was SWAT_FN_WRAP_578B90 - wrapper to ANGLE_NORM_C
- `0x566ab0` WRAP_SET_578A70_566AB0 — was SWAT_FN_WRAP_578A70 - wrapper to SET_578A70
- `0x566ad0` WRAP_MATH_5790A0_566AD0 — was SWAT_FN_WRAP_5790A0 - wrapper to MATH_5790A0
- `0x566af0` WRAP_RPM_566AF0 — was SWAT_FN_WRAP_578AA0 - wrapper to RPM_578AA0
- `0x5d70c0` WRAP_FIND_LAST_BIT_5D70C0 — was SWAT_FN_WRAP_5D48C0 - wrapper to FIND_LAST_BIT_5D48C0 (3A-6)
- `0x5e9ce0` WRAP_ARRAY_GET_ALIAS_5E9CE0 — was SWAT_FN_WRAP_622A30 - wrapper to ARRAY_GET_ALIAS

Wrapper targets verified from pass-1 suffix convention plus rizin outgoing-call scan (0x55xxxx wrappers) and target semantics assigned in 3C-15..3C-17. Renamed to bare WRAP_<target-stem>_<wrapperaddr>. Skipped: 5 self-suffix WRAP_ entries (suffix == own addr, target unknown from name: 4e03d0, 4e9030, 5362e0, 559330, 59c490), blob-target wrapper 552380, and 39 wrappers whose targets are still FN_/generic (upgrade after target naming).

## Batch 3C-22 — generic-name tier 3 first slice: tiny placeholders (size<=32) deleting-dtor wrappers, vcall thunks, field setters

- `0x402000` DELETE_DTOR_402020_402000 — was SWAT_FN_FN_402000 - scalar deleting dtor delegates to 402020 + conditional EM_FREE
- `0x4022f0` DELETE_DTOR_402310_4022F0 — was SWAT_FN_FN_4022F0 - scalar deleting dtor delegates to 402310
- `0x403080` DELETE_DTOR_402FE0_403080 — was SWAT_FN_FN_403080 - scalar deleting dtor delegates to 402fe0
- `0x4030d0` DELETE_DTOR_4030F0_4030D0 — was SWAT_FN_FN_4030D0 - scalar deleting dtor delegates to 4030f0
- `0x403180` DELETE_DTOR_4031A0_403180 — was SWAT_FN_FN_403180 - scalar deleting dtor delegates to 4031a0
- `0x404510` DELETE_DTOR_404630_404510 — was SWAT_FN_FN_404510 - scalar deleting dtor delegates to 404630
- `0x404610` DELETE_DTOR_404530_404610 — was SWAT_FN_FN_404610 - scalar deleting dtor delegates to 404530
- `0x406ca0` SET_FIELDS_406CA0 — was SWAT_FN_FN_406CA0 - *(this+4)=1, *(this+0x18)=param (tentative pattern)
- `0x4098b0` DELETE_DTOR_4098D0_4098B0 — was SWAT_FN_FN_4098B0 - scalar deleting dtor delegates to 4098d0
- `0x409960` DELETE_DTOR_409980_409960 — was SWAT_FN_FN_409960 - scalar deleting dtor delegates to 409980
- `0x409a10` DELETE_DTOR_409A30_409A10 — was SWAT_FN_FN_409A10 - scalar deleting dtor delegates to 409a30
- `0x409d40` THUNK_VCALL3C_409D40 — was SWAT_FN_FN_409D40 - 5-byte vcall thunk slot+0x3c (tentative pattern)
- `0x409d50` THUNK_VCALL1C_409D50 — was SWAT_FN_FN_409D50 - 5-byte vcall thunk slot+0x1c (tentative pattern)
- `0x409d70` THUNK_VCALL24_409D70 — was SWAT_FN_FN_409D70 - 5-byte vcall thunk slot+0x24 (tentative pattern)
- `0x409d80` THUNK_VCALL28_409D80 — was SWAT_FN_FN_409D80 - 5-byte vcall thunk slot+0x28 (tentative pattern)
- `0x409d90` THUNK_VCALL2C_409D90 — was SWAT_FN_FN_409D90 - 5-byte vcall thunk slot+0x2c (tentative pattern)
- `0x409da0` THUNK_VCALLC_409DA0 — was SWAT_FN_FN_409DA0 - 5-byte vcall thunk slot+0xc (tentative pattern)
- `0x409db0` THUNK_VCALL30_409DB0 — was SWAT_FN_FN_409DB0 - 5-byte vcall thunk slot+0x30 (tentative pattern)
- `0x409dc0` THUNK_VCALL10_409DC0 — was SWAT_FN_FN_409DC0 - 5-byte vcall thunk slot+0x10 (tentative pattern)
- `0x409dd0` THUNK_VCALL34_409DD0 — was SWAT_FN_FN_409DD0 - 5-byte vcall thunk slot+0x34 (tentative pattern)
- `0x409de0` THUNK_VCALL14_409DE0 — was SWAT_FN_FN_409DE0 - 5-byte vcall thunk slot+0x14 (tentative pattern)
- `0x409df0` THUNK_VCALL38_409DF0 — was SWAT_FN_FN_409DF0 - 5-byte vcall thunk slot+0x38 (tentative pattern)
- `0x409e00` THUNK_VCALL18_409E00 — was SWAT_FN_FN_409E00 - 5-byte vcall thunk slot+0x18 (tentative pattern)
- `0x40a100` DELETE_DTOR_40A120_40A100 — was SWAT_FN_FN_40A100 - scalar deleting dtor delegates to 40a120
- `0x40a9b0` DELETE_DTOR_40A9D0_40A9B0 — was SWAT_FN_FN_40A9B0 - scalar deleting dtor delegates to 40a9d0
- `0x40aa50` DELETE_DTOR_40AA70_40AA50 — was SWAT_FN_FN_40AA50 - scalar deleting dtor delegates to 40aa70
- `0x40e120` DELETE_DTOR_40E140_40E120 — was SWAT_FN_FN_40E120 - scalar deleting dtor delegates to 40e140
- `0x40e4d0` DELETE_DTOR_40E4F0_40E4D0 — was SWAT_FN_FN_40E4D0 - scalar deleting dtor delegates to 40e4f0
- `0x40e5a0` DELETE_DTOR_40E5C0_40E5A0 — was SWAT_FN_FN_40E5A0 - scalar deleting dtor delegates to 40e5c0
- `0x40e650` DELETE_DTOR_40E670_40E650 — was SWAT_FN_FN_40E650 - scalar deleting dtor delegates to 40e670
- `0x40e710` CLEAR_FIELD24_40E710 — was SWAT_FN_FN_40E710 - *(this+0x24)=0 (tentative pattern)
- `0x40e720` SET_PAIR28_40E720 — was SWAT_FN_FN_40E720 - copies pair param -> this+0x28/+0x2c (tentative pattern)
- `0x40e8c0` DELETE_DTOR_40E960_40E8C0 — was SWAT_FN_FN_40E8C0 - scalar deleting dtor delegates to 40e960
- `0x40f7a0` DELETE_DTOR_40F7C0_40F7A0 — was SWAT_FN_FN_40F7A0 - scalar deleting dtor delegates to 40f7c0
- `0x40f850` DELETE_DTOR_40F870_40F850 — was SWAT_FN_FN_40F850 - scalar deleting dtor delegates to 40f870
- `0x410ab0` DELETE_DTOR_411D00_410AB0 — was SWAT_FN_FN_410AB0 - scalar deleting dtor delegates to 411d00
- `0x410ad0` DELETE_DTOR_410B30_410AD0 — was SWAT_FN_FN_410AD0 - scalar deleting dtor delegates to 410b30
- `0x410af0` DELETE_DTOR_410B80_410AF0 — was SWAT_FN_FN_410AF0 - scalar deleting dtor delegates to 410b80

First 40 placeholders by address among size<=32 (615 total in that size class). 23 scalar-deleting-dtor wrappers named DELETE_DTOR_<target>_<addr> from demonstrated delegation + conditional EM_FREE; 12 five-byte vcall thunks named THUNK_VCALL<slot>_<addr>; 3 field setters. Skipped as ambiguous from heads: 0x406430 (gated vcall+0x54 then 406450), 0x409810 (bitfield OR gated by vcall+0x34).

## Batch 3C-23 — generic-name tier 1c: remaining own-address CTOR_ (98) -> vptr/pattern names (bare)

- `0x4907f0` INIT_FROM_40AD20_4907F0 — was SWAT_FN_CTOR_4907F0 - 40ad20 parse then alloc200 gated init (tentative pattern)
- `0x4a6a50` SET_TEXT_FIELDS_4A6A50 — was SWAT_FN_CTOR_4A6A50 - TEXT_SET x5 params + store fields +0xc..0x14 (tentative pattern)
- `0x4d9410` REGISTER_TABLES_4D9410 — was SWAT_FN_CTOR_4D9410 - registers sized tables via 62a5a5 stride 0x138/0x688 (tentative pattern)
- `0x4d9b80` REGISTER_TABLE_4D9B80 — was SWAT_FN_CTOR_4D9B80 - zero fields + register table stride 0xc count 0x19 (tentative pattern)
- `0x4da710` INIT_CHAIN_4DA710 — was SWAT_FN_CTOR_4DA710 - calls 4e9410 + zero12 5b5940 + 48ea30 then zero fields (tentative pattern)
- `0x51f900` DTOR_65D6D4_51F900 — was SWAT_FN_CTOR_51F900 - widget dtor chain vptr 65d6d4 twin (tentative pattern)
- `0x51fda0` CTOR_663354_51FDA0 — was SWAT_FN_CTOR_51FDA0 - base 51f6d0 then vptr 663354 (tentative pattern)
- `0x51fe20` DTOR_65D6D4_51FE20 — was SWAT_FN_CTOR_51FE20 - widget dtor chain vptr 65d6d4 twin (tentative pattern)
- `0x520080` DTOR_66343C_520080 — was SWAT_FN_CTOR_520080 - first vptr 66343c HEAP_CLEAR+DTOR (tentative pattern)
- `0x5200e0` DTOR_66343C_5200E0 — was SWAT_FN_CTOR_5200E0 - member vptr 66343c then base dtor chain (tentative pattern)
- `0x520310` DTOR_66343C_520310 — was SWAT_FN_CTOR_520310 - twin of DTOR_66343C_520080 (tentative pattern)
- `0x520370` RELEASE_TEXTS_520370 — was SWAT_FN_CTOR_520370 - RMTEXT_RELEASE x3 EH states (tentative pattern)
- `0x520570` DTOR_663464_520570 — was SWAT_FN_CTOR_520570 - first vptr 663464 releases + 536440 (tentative pattern)
- `0x520b50` CREATE_PROMPT_NODE_520B50 — was SWAT_FN_CTOR_520B50 - alloc 0x1c node vptr 65d568 field 19000 (tentative pattern)
- `0x5212b0` DTOR_663464_5212B0 — was SWAT_FN_CTOR_5212B0 - twin of DTOR_663464_520570 (tentative pattern)
- `0x521720` DTOR_6635A0_521720 — was SWAT_FN_CTOR_521720 - first vptr 6635a0 (tentative pattern)
- `0x523120` DTOR_6637AC_523120 — was SWAT_FN_CTOR_523120 - first vptr 6637ac global clear (tentative pattern)
- `0x534ac0` CTOR_663434_534AC0 — was SWAT_FN_CTOR_534AC0 - HEAP_INIT(0x14) member then vptr 663434 (tentative pattern)
- `0x546640` DTOR_664610_546640 — was SWAT_FN_CTOR_546640 - first vptr 664610, base dtor 54bd10 (tentative pattern)
- `0x546be0` DTOR_664688_546BE0 — was SWAT_FN_CTOR_546BE0 - first vptr 664688 (tentative pattern)
- `0x547590` DTOR_664704_547590 — was SWAT_FN_CTOR_547590 - first vptr 664704 (tentative pattern)
- `0x54afb0` DTOR_664898_54AFB0 — was SWAT_FN_CTOR_54AFB0 - first vptr 664898 (tentative pattern)
- `0x54c070` DTOR_664A40_54C070 — was SWAT_FN_CTOR_54C070 - first vptr 664a40 secondary 664aa8 (tentative pattern)
- `0x54c210` DTOR_664AA8_54C210 — was SWAT_FN_CTOR_54C210 - first vptr 664aa8 (tentative pattern)
- `0x54cdf0` CTOR_SAVE_BACKGROUND_54CDF0 — was SWAT_FN_CTOR_54CDF0 - save_background UI ctor + vest text member (tentative pattern)
- `0x54cf10` DTOR_664B48_54CF10 — was SWAT_FN_CTOR_54CF10 - first vptr 664b48 (tentative pattern)
- `0x54e180` DTOR_664C60_54E180 — was SWAT_FN_CTOR_54E180 - first vptr 664c60 (tentative pattern)
- `0x54f700` DTOR_664EC0_54F700 — was SWAT_FN_CTOR_54F700 - first vptr 664ec0 (tentative pattern)
- `0x550370` DTOR_664CF8_550370 — was SWAT_FN_CTOR_550370 - first vptr 664cf8 global clear (tentative pattern)
- `0x5513c0` DTOR_665088_5513C0 — was SWAT_FN_CTOR_5513C0 - first vptr 665088 (tentative pattern)
- `0x551a00` DTOR_665120_551A00 — was SWAT_FN_CTOR_551A00 - first vptr 665120 twin (tentative pattern)
- `0x5525f0` DTOR_665120_5525F0 — was SWAT_FN_CTOR_5525F0 - first vptr 665120 twin (tentative pattern)
- `0x552e60` DTOR_665268_552E60 — was SWAT_FN_CTOR_552E60 - first vptr 665268 (tentative pattern)
- `0x5535f0` DTOR_665308_5535F0 — was SWAT_FN_CTOR_5535F0 - first vptr 665308 (tentative pattern)
- `0x553f10` DTOR_6653A8_553F10 — was SWAT_FN_CTOR_553F10 - first vptr 6653a8 (tentative pattern)
- `0x554c60` DTOR_6654E4_554C60 — was SWAT_FN_CTOR_554C60 - first vptr 6654e4 (tentative pattern)
- `0x557620` CTOR_66572C_557620 — was SWAT_FN_CTOR_557620 - secondary vptr 66572c clamp param HEAP_INIT (tentative pattern)
- `0x5576c0` DTOR_665734_5576C0 — was SWAT_FN_CTOR_5576C0 - first vptr 665734 HEAP_CLEAR+DTOR (tentative pattern)
- `0x557720` DTOR_665724_557720 — was SWAT_FN_CTOR_557720 - first vptr 665724 (tentative pattern)
- `0x5577f0` CTOR_66572C_5577F0 — was SWAT_FN_CTOR_5577F0 - vptr 66572c clamp>=1 zero fields heap-init twin (tentative pattern)
- `0x557960` CREATE_OBJ_557960 — was SWAT_FN_CTOR_557960 - alloc 0x6c then 5595e0 system-info ctor (tentative pattern)
- `0x559040` DTOR_66574C_559040 — was SWAT_FN_CTOR_559040 - first vptr 66574c (tentative pattern)
- `0x5590a0` DTOR_66574C_5590A0 — was SWAT_FN_CTOR_5590A0 - twin of DTOR_66574C_559040 (tentative pattern)
- `0x5597e0` CTOR_665770_5597E0 — was SWAT_FN_CTOR_5597E0 - base 56b5d0 + vptr 665770 zero fields (tentative pattern)
- `0x559840` DTOR_665770_559840 — was SWAT_FN_CTOR_559840 - vptr 665770 drain counter release (tentative pattern)
- `0x55ada0` CTOR_665790_55ADA0 — was SWAT_FN_CTOR_55ADA0 - vptr 665790 + HEAP_INIT member (tentative pattern)
- `0x55ae30` DTOR_665790_55AE30 — was SWAT_FN_CTOR_55AE30 - first vptr 665790 (tentative pattern)
- `0x55b450` DTOR_6657A0_55B450 — was SWAT_FN_CTOR_55B450 - first vptr 6657a0 (tentative pattern)
- `0x560410` CTOR_665820_560410 — was SWAT_FN_CTOR_560410 - base 57ed20 + HEAP_INIT members secondary 665820 (tentative pattern)
- `0x5604f0` DTOR_6657D0_5604F0 — was SWAT_FN_CTOR_5604F0 - first vptr 6657d0 (tentative pattern)
- `0x562790` DTOR_665820_562790 — was SWAT_FN_CTOR_562790 - first vptr 665820 (tentative pattern)
- `0x562830` DTOR_665818_562830 — was SWAT_FN_CTOR_562830 - first vptr 665818 (tentative pattern)
- `0x565cd0` DTOR_665860_565CD0 — was SWAT_FN_CTOR_565CD0 - first vptr 665860 (tentative pattern)
- `0x565db0` CTOR_665868_565DB0 — was SWAT_FN_CTOR_565DB0 - base 56b5d0 + vptr 665868 zero fields (tentative pattern)
- `0x5673d0` DTOR_665894_5673D0 — was SWAT_FN_CTOR_5673D0 - first vptr 665894 (tentative pattern)
- `0x567430` DTOR_66588C_567430 — was SWAT_FN_CTOR_567430 - first vptr 66588c (tentative pattern)
- `0x568180` CTOR_6658D0_568180 — was SWAT_FN_CTOR_568180 - base 56b5d0 + vptr 6658d0, pair DTOR_6658D0 (tentative pattern)
- `0x5688c0` CTOR_6657A8_5688C0 — was SWAT_FN_CTOR_5688C0 - vptr LAB_6657a8 HEAP_INIT member (tentative pattern)
- `0x568a30` DTOR_6658F0_568A30 — was SWAT_FN_CTOR_568A30 - first vptr 6658f0 deleting member (tentative pattern)
- `0x569980` DTOR_665900_569980 — was SWAT_FN_CTOR_569980 - first vptr 665900 (tentative pattern)
- `0x569ba0` CTOR_6657A8_569BA0 — was SWAT_FN_CTOR_569BA0 - vptr LAB_6657a8 secondary 66592c HEAP_INIT (tentative pattern)
- `0x569d20` DTOR_665914_569D20 — was SWAT_FN_CTOR_569D20 - first vptr 665914 (tentative pattern)
- `0x56a890` DTOR_665934_56A890 — was SWAT_FN_CTOR_56A890 - first vptr 665934 then 65d7d8 chain (tentative pattern)
- `0x56ad20` DTOR_665924_56AD20 — was SWAT_FN_CTOR_56AD20 - first vptr 665924 twin (tentative pattern)
- `0x56af70` CTOR_665968_56AF70 — was SWAT_FN_CTOR_56AF70 - vptr 665968 zero u16/dword fields (tentative pattern)
- `0x56b5d0` CTOR_65E924_56B5D0 — was SWAT_FN_CTOR_56B5D0 - common base ctor: vptr LAB_65e924, id counter DAT_6b1884, strncpy name
- `0x56b930` CTOR_65E94C_56B930 — was SWAT_FN_CTOR_56B930 - base 56b5d0 + HEAP_INIT + vptr 65e94c (tentative pattern)
- `0x56e6e0` DTOR_6659A8_56E6E0 — was SWAT_FN_CTOR_56E6E0 - first vptr 6659a8 (tentative pattern)
- `0x56e760` DTOR_6659A0_56E760 — was SWAT_FN_CTOR_56E760 - first vptr 6659a0 (tentative pattern)
- `0x56e8b0` DTOR_665998_56E8B0 — was SWAT_FN_CTOR_56E8B0 - first vptr 665998 (tentative pattern)
- `0x56ea20` DTOR_6659B0_56EA20 — was SWAT_FN_CTOR_56EA20 - first vptr 6659b0 pair CTOR_6659B0_56E910 (tentative pattern)
- `0x570ca0` DTOR_6659FC_570CA0 — was SWAT_FN_CTOR_570CA0 - first vptr 6659fc REMOVE_FLAG loop (tentative pattern)
- `0x5719c0` DTOR_665A00_5719C0 — was SWAT_FN_CTOR_5719C0 - first vptr 665a00 (tentative pattern)
- `0x5725a0` DTOR_665A08_5725A0 — was SWAT_FN_CTOR_5725A0 - first vptr 665a08 (tentative pattern)
- `0x5771d0` DTOR_665AD4_5771D0 — was SWAT_FN_CTOR_5771D0 - first vptr 665ad4 (tentative pattern)
- `0x5775a0` CTOR_665B18_5775A0 — was SWAT_FN_CTOR_5775A0 - base 56b5d0 + vptr 665b18 + member 5777f0 (tentative pattern)
- `0x577610` DTOR_665B18_577610 — was SWAT_FN_CTOR_577610 - vptr 665b18 drain then base LAB_65e924 (tentative pattern)
- `0x57bd00` DTOR_665BC4_57BD00 — was SWAT_FN_CTOR_57BD00 - vptr 665bc4 drain (tentative pattern)
- `0x57c730` CTOR_665BE4_57C730 — was SWAT_FN_CTOR_57C730 - base 56b5d0 + vptr 665be4 zero fields (tentative pattern)
- `0x57c780` DTOR_665BE4_57C780 — was SWAT_FN_CTOR_57C780 - vptr 665be4 drain (tentative pattern)
- `0x57cd60` DTOR_665C08_57CD60 — was SWAT_FN_CTOR_57CD60 - first vptr 665c08 deleting member (tentative pattern)
- `0x57d420` CTOR_665C54_57D420 — was SWAT_FN_CTOR_57D420 - base 56b5d0 + HEAP_INIT members secondary 665c54 (tentative pattern)
- `0x57d540` DTOR_665C28_57D540 — was SWAT_FN_CTOR_57D540 - first vptr 665c28 drain (tentative pattern)
- `0x57ec00` DTOR_665C54_57EC00 — was SWAT_FN_CTOR_57EC00 - first vptr 665c54 (tentative pattern)
- `0x57ec60` DTOR_665C4C_57EC60 — was SWAT_FN_CTOR_57EC60 - first vptr 665c4c (tentative pattern)
- `0x57ee80` DTOR_665C5C_57EE80 — was SWAT_FN_CTOR_57EE80 - first vptr 665c5c field frees (tentative pattern)
- `0x583910` DTOR_665CA4_583910 — was SWAT_FN_CTOR_583910 - first vptr 665ca4 (tentative pattern)
- `0x583f30` CTOR_665CD0_583F30 — was SWAT_FN_CTOR_583F30 - member init 56af70 then vptr 665cd0 (tentative pattern)
- `0x583f70` DTOR_665D0C_583F70 — was SWAT_FN_CTOR_583F70 - first vptr 665d0c (tentative pattern)
- `0x584e70` DTOR_665D0C_584E70 — was SWAT_FN_CTOR_584E70 - twin of DTOR_665D0C_583F70 (tentative pattern)
- `0x584f70` CTOR_665D48_584F70 — was SWAT_FN_CTOR_584F70 - member init 56af70 then vptr 665d48 (tentative pattern)
- `0x584fb0` DTOR_665D0C_584FB0 — was SWAT_FN_CTOR_584FB0 - twin of DTOR_665D0C_583F70 (tentative pattern)
- `0x586100` CTOR_665D88_586100 — was SWAT_FN_CTOR_586100 - member init 56af70 then vptr 665d88 pair DTOR_665D88 (tentative pattern)
- `0x59ae00` DTOR_65E94C_59AE00 — was SWAT_FN_CTOR_59AE00 - first vptr 65e94c (tentative pattern)
- `0x59dd10` DTOR_666484_59DD10 — was SWAT_FN_CTOR_59DD10 - first vptr 666484 release chain x6 (tentative pattern)
- `0x59de80` DTOR_666484_59DE80 — was SWAT_FN_CTOR_59DE80 - twin of DTOR_666484_59DD10 (tentative pattern)
- `0x5a3030` DTOR_6664D8_5A3030 — was SWAT_FN_CTOR_5A3030 - first vptr 6664d8 refcount releases (tentative pattern)
- `0x5a65d0` RELEASE_CHAIN_5A65D0 — was SWAT_FN_CTOR_5A65D0 - no vptr: zero + release chain 5d74d0/5a6650 (tentative pattern)

All remaining own-address SWAT_FN_CTOR_<ADDR> renamed by REA head vptr/release pattern (bare names). Many pass-1 CTOR_ classifications are release-heavy dtors (named DTOR_<firstvptr>_<addr>); shared base vptrs (65d56c, 663120-template, 661380 family) distinguished by addr suffix. Includes 5 previously skipped opaque heads (4907f0, 4a6a50, 4d9410, 4d9b80, 4da710) at Tier-2 pattern names. Key hub: 56b5d0 common base ctor CTOR_65E924_56B5D0 (id counter + strncpy name).

## Batch 3C-24 — tiny-placeholder sweep: disassembly-pattern classified

- `0x406430` GATED_CALL_406450_406430 — was SWAT_FN_FN_406430 - gated single call -> 406450 (tentative pattern)
- `0x409810` VCALL34_409810 — was SWAT_FN_FN_409810 - vcall [reg+0x34] (tentative pattern)
- `0x410b10` DELETE_DTOR_410BD0_410B10 — was SWAT_FN_FN_410B10 - deleting dtor -> 410BD0 + EM_FREE (tentative pattern)
- `0x4110f0` DELETE_DTOR_411090_4110F0 — was SWAT_FN_FN_4110F0 - deleting dtor -> 411090 + EM_FREE (tentative pattern)
- `0x411340` DELETE_DTOR_4112F0_411340 — was SWAT_FN_FN_411340 - deleting dtor -> 4112F0 + EM_FREE (tentative pattern)
- `0x4113c0` GATED_CALL_62B2C8_4113C0 — was SWAT_FN_FN_4113C0 - gated single call -> 62B2C8 (tentative pattern)
- `0x411700` DELETE_DTOR_4116A0_411700 — was SWAT_FN_FN_411700 - deleting dtor -> 4116A0 + EM_FREE (tentative pattern)
- `0x411ca0` DELETE_DTOR_411B20_411CA0 — was SWAT_FN_FN_411CA0 - deleting dtor -> 411B20 + EM_FREE (tentative pattern)
- `0x411cc0` DELETE_DTOR_411BA0_411CC0 — was SWAT_FN_FN_411CC0 - deleting dtor -> 411BA0 + EM_FREE (tentative pattern)
- `0x411ce0` DELETE_DTOR_411C20_411CE0 — was SWAT_FN_FN_411CE0 - deleting dtor -> 411C20 + EM_FREE (tentative pattern)
- `0x412670` DELETE_DTOR_412690_412670 — was SWAT_FN_FN_412670 - deleting dtor -> 412690 + EM_FREE (tentative pattern)
- `0x412720` DELETE_DTOR_412740_412720 — was SWAT_FN_FN_412720 - deleting dtor -> 412740 + EM_FREE (tentative pattern)
- `0x412980` DELETE_DTOR_4129A0_412980 — was SWAT_FN_FN_412980 - deleting dtor -> 4129A0 + EM_FREE (tentative pattern)
- `0x413000` DELETE_DTOR_413020_413000 — was SWAT_FN_FN_413000 - deleting dtor -> 413020 + EM_FREE (tentative pattern)
- `0x413210` DELETE_DTOR_413230_413210 — was SWAT_FN_FN_413210 - deleting dtor -> 413230 + EM_FREE (tentative pattern)
- `0x413330` DELETE_DTOR_413350_413330 — was SWAT_FN_FN_413330 - deleting dtor -> 413350 + EM_FREE (tentative pattern)
- `0x4138f0` DELETE_DTOR_413910_4138F0 — was SWAT_FN_FN_4138F0 - deleting dtor -> 413910 + EM_FREE (tentative pattern)
- `0x4143f0` DELETE_DTOR_414410_4143F0 — was SWAT_FN_FN_4143F0 - deleting dtor -> 414410 + EM_FREE (tentative pattern)
- `0x414cb0` DELETE_DTOR_414CD0_414CB0 — was SWAT_FN_FN_414CB0 - deleting dtor -> 414CD0 + EM_FREE (tentative pattern)
- `0x416080` DELETE_DTOR_4160A0_416080 — was SWAT_FN_FN_416080 - deleting dtor -> 4160A0 + EM_FREE (tentative pattern)
- `0x416de0` DELETE_DTOR_416E00_416DE0 — was SWAT_FN_FN_416DE0 - deleting dtor -> 416E00 + EM_FREE (tentative pattern)
- `0x416e60` DELETE_DTOR_416D60_416E60 — was SWAT_FN_FN_416E60 - deleting dtor -> 416D60 + EM_FREE (tentative pattern)
- `0x4170c0` DELETE_DTOR_4170E0_4170C0 — was SWAT_FN_FN_4170C0 - deleting dtor -> 4170E0 + EM_FREE (tentative pattern)
- `0x41abd0` DELETE_DTOR_619BE0_41ABD0 — was SWAT_FN_FN_41ABD0 - deleting dtor -> 619BE0 + EM_FREE (tentative pattern)
- `0x41b620` DELETE_DTOR_41B640_41B620 — was SWAT_FN_FN_41B620 - deleting dtor -> 41B640 + EM_FREE (tentative pattern)
- `0x41e1b0` DELETE_DTOR_41E0B0_41E1B0 — was SWAT_FN_FN_41E1B0 - deleting dtor -> 41E0B0 + EM_FREE (tentative pattern)
- `0x41e1d0` DELETE_DTOR_41E140_41E1D0 — was SWAT_FN_FN_41E1D0 - deleting dtor -> 41E140 + EM_FREE (tentative pattern)
- `0x41eb70` DELETE_DTOR_41EB90_41EB70 — was SWAT_FN_FN_41EB70 - deleting dtor -> 41EB90 + EM_FREE (tentative pattern)
- `0x41fae0` DELETE_DTOR_41FAB0_41FAE0 — was SWAT_FN_FN_41FAE0 - deleting dtor -> 41FAB0 + EM_FREE (tentative pattern)
- `0x4211a0` DELETE_DTOR_421240_4211A0 — was SWAT_FN_FN_4211A0 - deleting dtor -> 421240 + EM_FREE (tentative pattern)
- `0x421220` DELETE_DTOR_4211C0_421220 — was SWAT_FN_FN_421220 - deleting dtor -> 4211C0 + EM_FREE (tentative pattern)
- `0x424ed0` DELETE_DTOR_405940_424ED0 — was SWAT_FN_FN_424ED0 - deleting dtor -> 405940 + EM_FREE (tentative pattern)
- `0x424ef0` DELETE_DTOR_424E00_424EF0 — was SWAT_FN_FN_424EF0 - deleting dtor -> 424E00 + EM_FREE (tentative pattern)
- `0x425860` DELETE_DTOR_425900_425860 — was SWAT_FN_FN_425860 - deleting dtor -> 425900 + EM_FREE (tentative pattern)
- `0x426df0` DELETE_DTOR_426C20_426DF0 — was SWAT_FN_FN_426DF0 - deleting dtor -> 426C20 + EM_FREE (tentative pattern)
- `0x426e40` DELETE_DTOR_426E60_426E40 — was SWAT_FN_FN_426E40 - deleting dtor -> 426E60 + EM_FREE (tentative pattern)
- `0x426ec0` DELETE_DTOR_426D70_426EC0 — was SWAT_FN_FN_426EC0 - deleting dtor -> 426D70 + EM_FREE (tentative pattern)
- `0x427010` DELETE_DTOR_427030_427010 — was SWAT_FN_FN_427010 - deleting dtor -> 427030 + EM_FREE (tentative pattern)
- `0x427230` DELETE_DTOR_4272D0_427230 — was SWAT_FN_FN_427230 - deleting dtor -> 4272D0 + EM_FREE (tentative pattern)
- `0x42ae30` DELETE_DTOR_42AE50_42AE30 — was SWAT_FN_FN_42AE30 - deleting dtor -> 42AE50 + EM_FREE (tentative pattern)
- `0x42aee0` DELETE_DTOR_42AF00_42AEE0 — was SWAT_FN_FN_42AEE0 - deleting dtor -> 42AF00 + EM_FREE (tentative pattern)
- `0x42af60` DELETE_DTOR_42AF80_42AF60 — was SWAT_FN_FN_42AF60 - deleting dtor -> 42AF80 + EM_FREE (tentative pattern)
- `0x42bdb0` DELETE_DTOR_42BDD0_42BDB0 — was SWAT_FN_FN_42BDB0 - deleting dtor -> 42BDD0 + EM_FREE (tentative pattern)
- `0x42be90` DELETE_DTOR_42BEB0_42BE90 — was SWAT_FN_FN_42BE90 - deleting dtor -> 42BEB0 + EM_FREE (tentative pattern)
- `0x42cf40` DELETE_DTOR_42CE80_42CF40 — was SWAT_FN_FN_42CF40 - deleting dtor -> 42CE80 + EM_FREE (tentative pattern)
- `0x42cf90` DELETE_DTOR_42CFB0_42CF90 — was SWAT_FN_FN_42CF90 - deleting dtor -> 42CFB0 + EM_FREE (tentative pattern)
- `0x42d090` DELETE_DTOR_42D0B0_42D090 — was SWAT_FN_FN_42D090 - deleting dtor -> 42D0B0 + EM_FREE (tentative pattern)
- `0x431140` DELETE_DTOR_4311E0_431140 — was SWAT_FN_FN_431140 - deleting dtor -> 4311E0 + EM_FREE (tentative pattern)
- `0x4311c0` DELETE_DTOR_431160_4311C0 — was SWAT_FN_FN_4311C0 - deleting dtor -> 431160 + EM_FREE (tentative pattern)
- `0x4719a0` DELETE_DTOR_4719C0_4719A0 — was SWAT_FN_FN_4719A0 - deleting dtor -> 4719C0 + EM_FREE (tentative pattern)
- `0x473230` DELETE_DTOR_473250_473230 — was SWAT_FN_FN_473230 - deleting dtor -> 473250 + EM_FREE (tentative pattern)
- `0x474660` DELETE_DTOR_474680_474660 — was SWAT_FN_FN_474660 - deleting dtor -> 474680 + EM_FREE (tentative pattern)
- `0x476110` DELETE_DTOR_5FCE80_476110 — was SWAT_FN_FN_476110 - deleting dtor -> 5FCE80 + EM_FREE (tentative pattern)
- `0x4846d0` DELETE_DTOR_484570_4846D0 — was SWAT_FN_FN_4846D0 - deleting dtor -> 484570 + EM_FREE (tentative pattern)
- `0x4846f0` DELETE_DTOR_4845D0_4846F0 — was SWAT_FN_FN_4846F0 - deleting dtor -> 4845D0 + EM_FREE (tentative pattern)
- `0x484710` DELETE_DTOR_484730_484710 — was SWAT_FN_FN_484710 - deleting dtor -> 484730 + EM_FREE (tentative pattern)
- `0x484790` DELETE_DTOR_484650_484790 — was SWAT_FN_FN_484790 - deleting dtor -> 484650 + EM_FREE (tentative pattern)
- `0x486d30` DELETE_DTOR_486D50_486D30 — was SWAT_FN_FN_486D30 - deleting dtor -> 486D50 + EM_FREE (tentative pattern)
- `0x486e00` DELETE_DTOR_486DE0_486E00 — was SWAT_FN_FN_486E00 - deleting dtor -> 486DE0 + EM_FREE (tentative pattern)
- `0x486e20` DELETE_DTOR_486E40_486E20 — was SWAT_FN_FN_486E20 - deleting dtor -> 486E40 + EM_FREE (tentative pattern)
- `0x4940b0` DELETE_DTOR_4940D0_4940B0 — was SWAT_FN_FN_4940B0 - deleting dtor -> 4940D0 + EM_FREE (tentative pattern)
- `0x4943f0` DELETE_DTOR_494390_4943F0 — was SWAT_FN_FN_4943F0 - deleting dtor -> 494390 + EM_FREE (tentative pattern)
- `0x494d40` DELETE_DTOR_494D60_494D40 — was SWAT_FN_FN_494D40 - deleting dtor -> 494D60 + EM_FREE (tentative pattern)
- `0x495050` DELETE_DTOR_495070_495050 — was SWAT_FN_FN_495050 - deleting dtor -> 495070 + EM_FREE (tentative pattern)
- `0x495f50` DELETE_DTOR_495F70_495F50 — was SWAT_FN_FN_495F50 - deleting dtor -> 495F70 + EM_FREE (tentative pattern)
- `0x496840` DELETE_DTOR_496A40_496840 — was SWAT_FN_FN_496840 - deleting dtor -> 496A40 + EM_FREE (tentative pattern)
- `0x496940` DELETE_DTOR_496960_496940 — was SWAT_FN_FN_496940 - deleting dtor -> 496960 + EM_FREE (tentative pattern)
- `0x497260` DELETE_DTOR_4971E0_497260 — was SWAT_FN_FN_497260 - deleting dtor -> 4971E0 + EM_FREE (tentative pattern)
- `0x498af0` DELETE_DTOR_49A4E0_498AF0 — was SWAT_FN_FN_498AF0 - deleting dtor -> 49A4E0 + EM_FREE (tentative pattern)
- `0x498b40` DELETE_DTOR_498B60_498B40 — was SWAT_FN_FN_498B40 - deleting dtor -> 498B60 + EM_FREE (tentative pattern)
- `0x498c10` DELETE_DTOR_498C30_498C10 — was SWAT_FN_FN_498C10 - deleting dtor -> 498C30 + EM_FREE (tentative pattern)
- `0x498cc0` DELETE_DTOR_498DE0_498CC0 — was SWAT_FN_FN_498CC0 - deleting dtor -> 498DE0 + EM_FREE (tentative pattern)
- `0x49a160` DELETE_DTOR_499FF0_49A160 — was SWAT_FN_FN_49A160 - deleting dtor -> 499FF0 + EM_FREE (tentative pattern)
- `0x49a1b0` DELETE_DTOR_49A0F0_49A1B0 — was SWAT_FN_FN_49A1B0 - deleting dtor -> 49A0F0 + EM_FREE (tentative pattern)
- `0x49a900` DELETE_DTOR_496860_49A900 — was SWAT_FN_FN_49A900 - deleting dtor -> 496860 + EM_FREE (tentative pattern)
- `0x49b1e0` DELETE_DTOR_49B200_49B1E0 — was SWAT_FN_FN_49B1E0 - deleting dtor -> 49B200 + EM_FREE (tentative pattern)
- `0x49c120` DELETE_DTOR_49C140_49C120 — was SWAT_FN_FN_49C120 - deleting dtor -> 49C140 + EM_FREE (tentative pattern)
- `0x49c520` DELETE_DTOR_49C540_49C520 — was SWAT_FN_FN_49C520 - deleting dtor -> 49C540 + EM_FREE (tentative pattern)
- `0x49d3c0` DELETE_DTOR_49D3E0_49D3C0 — was SWAT_FN_FN_49D3C0 - deleting dtor -> 49D3E0 + EM_FREE (tentative pattern)
- `0x49ec70` DELETE_DTOR_4A0300_49EC70 — was SWAT_FN_FN_49EC70 - deleting dtor -> 4A0300 + EM_FREE (tentative pattern)
- `0x4a1570` DELETE_DTOR_4A1680_4A1570 — was SWAT_FN_FN_4A1570 - deleting dtor -> 4A1680 + EM_FREE (tentative pattern)
- `0x4a1f80` DELETE_DTOR_4A1EF0_4A1F80 — was SWAT_FN_FN_4A1F80 - deleting dtor -> 4A1EF0 + EM_FREE (tentative pattern)
- `0x4a20a0` DELETE_DTOR_4A20C0_4A20A0 — was SWAT_FN_FN_4A20A0 - deleting dtor -> 4A20C0 + EM_FREE (tentative pattern)
- `0x4a3140` DELETE_DTOR_4A31E0_4A3140 — was SWAT_FN_FN_4A3140 - deleting dtor -> 4A31E0 + EM_FREE (tentative pattern)
- `0x4a67e0` DELETE_DTOR_4A6800_4A67E0 — was SWAT_FN_FN_4A67E0 - deleting dtor -> 4A6800 + EM_FREE (tentative pattern)
- `0x4a6ac0` DELETE_DTOR_4A6AE0_4A6AC0 — was SWAT_FN_FN_4A6AC0 - deleting dtor -> 4A6AE0 + EM_FREE (tentative pattern)
- `0x4a6c60` DELETE_DTOR_4A6C80_4A6C60 — was SWAT_FN_FN_4A6C60 - deleting dtor -> 4A6C80 + EM_FREE (tentative pattern)
- `0x4a6de0` DELETE_DTOR_4A6E00_4A6DE0 — was SWAT_FN_FN_4A6DE0 - deleting dtor -> 4A6E00 + EM_FREE (tentative pattern)
- `0x4a6fe0` DELETE_DTOR_4A7000_4A6FE0 — was SWAT_FN_FN_4A6FE0 - deleting dtor -> 4A7000 + EM_FREE (tentative pattern)
- `0x4a7170` DELETE_DTOR_4A7190_4A7170 — was SWAT_FN_FN_4A7170 - deleting dtor -> 4A7190 + EM_FREE (tentative pattern)
- `0x4a7300` DELETE_DTOR_4A7320_4A7300 — was SWAT_FN_FN_4A7300 - deleting dtor -> 4A7320 + EM_FREE (tentative pattern)
- `0x4a74f0` DELETE_DTOR_4A7510_4A74F0 — was SWAT_FN_FN_4A74F0 - deleting dtor -> 4A7510 + EM_FREE (tentative pattern)
- `0x4a7730` DELETE_DTOR_4A7750_4A7730 — was SWAT_FN_FN_4A7730 - deleting dtor -> 4A7750 + EM_FREE (tentative pattern)
- `0x4a7980` DELETE_DTOR_4A79A0_4A7980 — was SWAT_FN_FN_4A7980 - deleting dtor -> 4A79A0 + EM_FREE (tentative pattern)
- `0x4a7bc0` DELETE_DTOR_4A7BE0_4A7BC0 — was SWAT_FN_FN_4A7BC0 - deleting dtor -> 4A7BE0 + EM_FREE (tentative pattern)
- `0x4a7e30` DELETE_DTOR_4A7E50_4A7E30 — was SWAT_FN_FN_4A7E30 - deleting dtor -> 4A7E50 + EM_FREE (tentative pattern)
- `0x4a8230` DELETE_DTOR_4A2FF0_4A8230 — was SWAT_FN_FN_4A8230 - deleting dtor -> 4A2FF0 + EM_FREE (tentative pattern)
- `0x4a8420` DELETE_DTOR_4A8440_4A8420 — was SWAT_FN_FN_4A8420 - deleting dtor -> 4A8440 + EM_FREE (tentative pattern)
- `0x4a84d0` DELETE_DTOR_4A84F0_4A84D0 — was SWAT_FN_FN_4A84D0 - deleting dtor -> 4A84F0 + EM_FREE (tentative pattern)
- `0x4ae1d0` DELETE_DTOR_4AE1F0_4AE1D0 — was SWAT_FN_FN_4AE1D0 - deleting dtor -> 4AE1F0 + EM_FREE (tentative pattern)
- `0x4b4a50` DELETE_DTOR_4B4A70_4B4A50 — was SWAT_FN_FN_4B4A50 - deleting dtor -> 4B4A70 + EM_FREE (tentative pattern)
- `0x4b4ba0` GATED_CALL_4059B0_4B4BA0 — was SWAT_FN_FN_4B4BA0 - gated single call -> 4059B0 (tentative pattern)
- `0x4b4bc0` GATED_CALL_405950_4B4BC0 — was SWAT_FN_FN_4B4BC0 - gated single call -> 405950 (tentative pattern)
- `0x4b5770` DELETE_DTOR_4B5790_4B5770 — was SWAT_FN_FN_4B5770 - deleting dtor -> 4B5790 + EM_FREE (tentative pattern)
- `0x4b5b80` DELETE_DTOR_4B5BA0_4B5B80 — was SWAT_FN_FN_4B5B80 - deleting dtor -> 4B5BA0 + EM_FREE (tentative pattern)
- `0x4b5ea0` DELETE_DTOR_4B5EC0_4B5EA0 — was SWAT_FN_FN_4B5EA0 - deleting dtor -> 4B5EC0 + EM_FREE (tentative pattern)
- `0x4b6110` DELETE_DTOR_4B6130_4B6110 — was SWAT_FN_FN_4B6110 - deleting dtor -> 4B6130 + EM_FREE (tentative pattern)
- `0x4b64e0` DELETE_DTOR_4B6500_4B64E0 — was SWAT_FN_FN_4B64E0 - deleting dtor -> 4B6500 + EM_FREE (tentative pattern)
- `0x4b7130` DELETE_DTOR_4B7150_4B7130 — was SWAT_FN_FN_4B7130 - deleting dtor -> 4B7150 + EM_FREE (tentative pattern)
- `0x4b7f00` DELETE_DTOR_4B7F20_4B7F00 — was SWAT_FN_FN_4B7F00 - deleting dtor -> 4B7F20 + EM_FREE (tentative pattern)
- `0x4b8ff0` DELETE_DTOR_4B9010_4B8FF0 — was SWAT_FN_FN_4B8FF0 - deleting dtor -> 4B9010 + EM_FREE (tentative pattern)
- `0x4b91a0` DELETE_DTOR_4B91C0_4B91A0 — was SWAT_FN_FN_4B91A0 - deleting dtor -> 4B91C0 + EM_FREE (tentative pattern)
- `0x4b9280` WRAP_55DAB0_4B9280 — was SWAT_FN_FN_4B9280 - single call -> 55DAB0 (tentative pattern)
- `0x4b9450` DELETE_DTOR_4B9470_4B9450 — was SWAT_FN_FN_4B9450 - deleting dtor -> 4B9470 + EM_FREE (tentative pattern)
- `0x4b9e40` DELETE_DTOR_4B9E60_4B9E40 — was SWAT_FN_FN_4B9E40 - deleting dtor -> 4B9E60 + EM_FREE (tentative pattern)
- `0x4da0f0` WRAP_4BB220_4DA0F0 — was SWAT_FN_FN_4DA0F0 - single call -> 4BB220 (tentative pattern)
- `0x4dace0` DELETE_DTOR_4DB230_4DACE0 — was SWAT_FN_FN_4DACE0 - deleting dtor -> 4DB230 + EM_FREE (tentative pattern)
- `0x4f0670` DELETE_DTOR_4F0690_4F0670 — was SWAT_FN_FN_4F0670 - deleting dtor -> 4F0690 + EM_FREE (tentative pattern)
- `0x4f0aa0` DELETE_DTOR_4F0AC0_4F0AA0 — was SWAT_FN_FN_4F0AA0 - deleting dtor -> 4F0AC0 + EM_FREE (tentative pattern)
- `0x506380` DELETE_DTOR_5063A0_506380 — was SWAT_FN_FN_506380 - deleting dtor -> 5063A0 + EM_FREE (tentative pattern)
- `0x51a170` DELETE_DTOR_51A190_51A170 — was SWAT_FN_FN_51A170 - deleting dtor -> 51A190 + EM_FREE (tentative pattern)
- `0x51a4e0` DELETE_DTOR_51A500_51A4E0 — was SWAT_FN_FN_51A4E0 - deleting dtor -> 51A500 + EM_FREE (tentative pattern)
- `0x51a780` DELETE_DTOR_51A7A0_51A780 — was SWAT_FN_FN_51A780 - deleting dtor -> 51A7A0 + EM_FREE (tentative pattern)
- `0x51b4c0` DELETE_DTOR_51B4E0_51B4C0 — was SWAT_FN_FN_51B4C0 - deleting dtor -> 51B4E0 + EM_FREE (tentative pattern)
- `0x51c2e0` DELETE_DTOR_51C300_51C2E0 — was SWAT_FN_FN_51C2E0 - deleting dtor -> 51C300 + EM_FREE (tentative pattern)
- `0x51c640` DELETE_DTOR_51C660_51C640 — was SWAT_FN_FN_51C640 - deleting dtor -> 51C660 + EM_FREE (tentative pattern)
- `0x51d2c0` DELETE_DTOR_51D2E0_51D2C0 — was SWAT_FN_FN_51D2C0 - deleting dtor -> 51D2E0 + EM_FREE (tentative pattern)
- `0x51e4a0` DELETE_DTOR_51E4C0_51E4A0 — was SWAT_FN_FN_51E4A0 - deleting dtor -> 51E4C0 + EM_FREE (tentative pattern)
- `0x51e5b0` DELETE_DTOR_51E5D0_51E5B0 — was SWAT_FN_FN_51E5B0 - deleting dtor -> 51E5D0 + EM_FREE (tentative pattern)
- `0x51e920` DELETE_DTOR_51E940_51E920 — was SWAT_FN_FN_51E920 - deleting dtor -> 51E940 + EM_FREE (tentative pattern)
- `0x51f2c0` DELETE_DTOR_51F2E0_51F2C0 — was SWAT_FN_FN_51F2C0 - deleting dtor -> 51F2E0 + EM_FREE (tentative pattern)
- `0x51f8e0` DELETE_DTOR_51F900_51F8E0 — was SWAT_FN_FN_51F8E0 - deleting dtor -> 51F900 + EM_FREE (tentative pattern)
- `0x51fe00` DELETE_DTOR_51FE20_51FE00 — was SWAT_FN_FN_51FE00 - deleting dtor -> 51FE20 + EM_FREE (tentative pattern)
- `0x520060` DELETE_DTOR_5200E0_520060 — was SWAT_FN_FN_520060 - deleting dtor -> 5200E0 + EM_FREE (tentative pattern)
- `0x5201b0` DELETE_DTOR_520080_5201B0 — was SWAT_FN_FN_5201B0 - deleting dtor -> 520080 + EM_FREE (tentative pattern)
- `0x5202f0` DELETE_DTOR_520310_5202F0 — was SWAT_FN_FN_5202F0 - deleting dtor -> 520310 + EM_FREE (tentative pattern)
- `0x520550` DELETE_DTOR_520570_520550 — was SWAT_FN_FN_520550 - deleting dtor -> 520570 + EM_FREE (tentative pattern)
- `0x521290` DELETE_DTOR_5212B0_521290 — was SWAT_FN_FN_521290 - deleting dtor -> 5212B0 + EM_FREE (tentative pattern)
- `0x521700` DELETE_DTOR_521720_521700 — was SWAT_FN_FN_521700 - deleting dtor -> 521720 + EM_FREE (tentative pattern)
- `0x522530` DELETE_DTOR_522550_522530 — was SWAT_FN_FN_522530 - deleting dtor -> 522550 + EM_FREE (tentative pattern)
- `0x5229e0` DELETE_DTOR_522A00_5229E0 — was SWAT_FN_FN_5229E0 - deleting dtor -> 522A00 + EM_FREE (tentative pattern)
- `0x523100` DELETE_DTOR_523120_523100 — was SWAT_FN_FN_523100 - deleting dtor -> 523120 + EM_FREE (tentative pattern)
- `0x525950` DELETE_DTOR_525970_525950 — was SWAT_FN_FN_525950 - deleting dtor -> 525970 + EM_FREE (tentative pattern)
- `0x534bf0` DELETE_DTOR_534C10_534BF0 — was SWAT_FN_FN_534BF0 - deleting dtor -> 534C10 + EM_FREE (tentative pattern)
- `0x536420` DELETE_DTOR_536440_536420 — was SWAT_FN_FN_536420 - deleting dtor -> 536440 + EM_FREE (tentative pattern)
- `0x539920` VCALL80_539920 — was SWAT_FN_FN_539920 - vcall [reg+0x80] (tentative pattern)
- `0x53b7a0` GATED_CALL_5356B0_53B7A0 — was SWAT_FN_FN_53B7A0 - gated single call -> 5356B0 (tentative pattern)
- `0x53b7c0` GATED_CALL_5356C0_53B7C0 — was SWAT_FN_FN_53B7C0 - gated single call -> 5356C0 (tentative pattern)
- `0x53b7e0` GATED_CALL_535710_53B7E0 — was SWAT_FN_FN_53B7E0 - gated single call -> 535710 (tentative pattern)
- `0x5409e0` DELETE_DTOR_540A00_5409E0 — was SWAT_FN_FN_5409E0 - deleting dtor -> 540A00 + EM_FREE (tentative pattern)
- `0x5463a0` GATED_CALL_44E7F0_5463A0 — was SWAT_FN_FN_5463A0 - gated single call -> 44E7F0 (tentative pattern)
- `0x546620` DELETE_DTOR_546640_546620 — was SWAT_FN_FN_546620 - deleting dtor -> 546640 + EM_FREE (tentative pattern)
- `0x546b00` DELETE_DTOR_546BE0_546B00 — was SWAT_FN_FN_546B00 - deleting dtor -> 546BE0 + EM_FREE (tentative pattern)
- `0x547570` DELETE_DTOR_547590_547570 — was SWAT_FN_FN_547570 - deleting dtor -> 547590 + EM_FREE (tentative pattern)

Size<=32 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation to EM_FREE, single-call wrappers, gated calls, vcall slots); bare names, tentative pattern comments.

## Batch 3C-25 — tiny-placeholder sweep: disassembly-pattern classified

- `0x547c60` DELETE_DTOR_547CD0_547C60 — was SWAT_FN_FN_547C60 - deleting dtor -> 547CD0 + EM_FREE (tentative pattern)
- `0x549bf0` WRAP_549FD0_549BF0 — was SWAT_FN_FN_549BF0 - single call -> 549FD0 (tentative pattern)
- `0x54af90` DELETE_DTOR_54AFB0_54AF90 — was SWAT_FN_FN_54AF90 - deleting dtor -> 54AFB0 + EM_FREE (tentative pattern)
- `0x54b6e0` DELETE_DTOR_54B700_54B6E0 — was SWAT_FN_FN_54B6E0 - deleting dtor -> 54B700 + EM_FREE (tentative pattern)
- `0x54bcf0` DELETE_DTOR_54BD10_54BCF0 — was SWAT_FN_FN_54BCF0 - deleting dtor -> 54BD10 + EM_FREE (tentative pattern)
- `0x54c050` DELETE_DTOR_54C070_54C050 — was SWAT_FN_FN_54C050 - deleting dtor -> 54C070 + EM_FREE (tentative pattern)
- `0x54c1f0` DELETE_DTOR_54C210_54C1F0 — was SWAT_FN_FN_54C1F0 - deleting dtor -> 54C210 + EM_FREE (tentative pattern)
- `0x54c820` DELETE_DTOR_54C840_54C820 — was SWAT_FN_FN_54C820 - deleting dtor -> 54C840 + EM_FREE (tentative pattern)
- `0x54cef0` DELETE_DTOR_54CF10_54CEF0 — was SWAT_FN_FN_54CEF0 - deleting dtor -> 54CF10 + EM_FREE (tentative pattern)
- `0x54d960` DELETE_DTOR_54D980_54D960 — was SWAT_FN_FN_54D960 - deleting dtor -> 54D980 + EM_FREE (tentative pattern)
- `0x54db70` GATED_CALL_414540_54DB70 — was SWAT_FN_FN_54DB70 - gated single call -> 414540 (tentative pattern)
- `0x54e160` DELETE_DTOR_54E180_54E160 — was SWAT_FN_FN_54E160 - deleting dtor -> 54E180 + EM_FREE (tentative pattern)
- `0x54edb0` DELETE_DTOR_54EDD0_54EDB0 — was SWAT_FN_FN_54EDB0 - deleting dtor -> 54EDD0 + EM_FREE (tentative pattern)
- `0x54f280` DELETE_DTOR_54F2A0_54F280 — was SWAT_FN_FN_54F280 - deleting dtor -> 54F2A0 + EM_FREE (tentative pattern)
- `0x54f6e0` DELETE_DTOR_54F700_54F6E0 — was SWAT_FN_FN_54F6E0 - deleting dtor -> 54F700 + EM_FREE (tentative pattern)
- `0x550350` DELETE_DTOR_550370_550350 — was SWAT_FN_FN_550350 - deleting dtor -> 550370 + EM_FREE (tentative pattern)
- `0x551000` DELETE_DTOR_551020_551000 — was SWAT_FN_FN_551000 - deleting dtor -> 551020 + EM_FREE (tentative pattern)
- `0x5513a0` DELETE_DTOR_5513C0_5513A0 — was SWAT_FN_FN_5513A0 - deleting dtor -> 5513C0 + EM_FREE (tentative pattern)
- `0x5519e0` DELETE_DTOR_551A00_5519E0 — was SWAT_FN_FN_5519E0 - deleting dtor -> 551A00 + EM_FREE (tentative pattern)
- `0x5525d0` DELETE_DTOR_5525F0_5525D0 — was SWAT_FN_FN_5525D0 - deleting dtor -> 5525F0 + EM_FREE (tentative pattern)
- `0x552e40` DELETE_DTOR_552E60_552E40 — was SWAT_FN_FN_552E40 - deleting dtor -> 552E60 + EM_FREE (tentative pattern)
- `0x5535d0` DELETE_DTOR_5535F0_5535D0 — was SWAT_FN_FN_5535D0 - deleting dtor -> 5535F0 + EM_FREE (tentative pattern)
- `0x553ef0` DELETE_DTOR_553F10_553EF0 — was SWAT_FN_FN_553EF0 - deleting dtor -> 553F10 + EM_FREE (tentative pattern)
- `0x5549a0` DELETE_DTOR_5549C0_5549A0 — was SWAT_FN_FN_5549A0 - deleting dtor -> 5549C0 + EM_FREE (tentative pattern)
- `0x554c40` DELETE_DTOR_554C60_554C40 — was SWAT_FN_FN_554C40 - deleting dtor -> 554C60 + EM_FREE (tentative pattern)
- `0x554e10` WRAP_44E7F0_554E10 — was SWAT_FN_FN_554E10 - single call -> 44E7F0 (tentative pattern)
- `0x5564b0` DELETE_DTOR_556550_5564B0 — was SWAT_FN_FN_5564B0 - deleting dtor -> 556550 + EM_FREE (tentative pattern)
- `0x562770` GATED_CALL_556070_562770 — was SWAT_FN_FN_562770 - gated single call -> 556070 (tentative pattern)
- `0x577250` DELETE_DTOR_5771D0_577250 — was SWAT_FN_FN_577250 - deleting dtor -> 5771D0 + EM_FREE (tentative pattern)
- `0x5775f0` DELETE_DTOR_577610_5775F0 — was SWAT_FN_FN_5775F0 - deleting dtor -> 577610 + EM_FREE (tentative pattern)
- `0x57a9f0` DELETE_DTOR_57AA10_57A9F0 — was SWAT_FN_FN_57A9F0 - deleting dtor -> 57AA10 + EM_FREE (tentative pattern)
- `0x57bce0` DELETE_DTOR_57BD00_57BCE0 — was SWAT_FN_FN_57BCE0 - deleting dtor -> 57BD00 + EM_FREE (tentative pattern)
- `0x57c760` DELETE_DTOR_57C780_57C760 — was SWAT_FN_FN_57C760 - deleting dtor -> 57C780 + EM_FREE (tentative pattern)
- `0x57cd40` DELETE_DTOR_57CD60_57CD40 — was SWAT_FN_FN_57CD40 - deleting dtor -> 57CD60 + EM_FREE (tentative pattern)
- `0x57d520` DELETE_DTOR_57D540_57D520 — was SWAT_FN_FN_57D520 - deleting dtor -> 57D540 + EM_FREE (tentative pattern)
- `0x57ece0` DELETE_DTOR_57EC00_57ECE0 — was SWAT_FN_FN_57ECE0 - deleting dtor -> 57EC00 + EM_FREE (tentative pattern)
- `0x57ed00` DELETE_DTOR_57EC60_57ED00 — was SWAT_FN_FN_57ED00 - deleting dtor -> 57EC60 + EM_FREE (tentative pattern)
- `0x57ee60` DELETE_DTOR_57EE80_57EE60 — was SWAT_FN_FN_57EE60 - deleting dtor -> 57EE80 + EM_FREE (tentative pattern)
- `0x583970` DELETE_DTOR_583910_583970 — was SWAT_FN_FN_583970 - deleting dtor -> 583910 + EM_FREE (tentative pattern)
- `0x583d90` WRAP_555D10_583D90 — was SWAT_FN_FN_583D90 - single call -> 555D10 (tentative pattern)
- `0x583db0` WRAP_555F30_583DB0 — was SWAT_FN_FN_583DB0 - single call -> 555F30 (tentative pattern)
- `0x583f50` DELETE_DTOR_583F70_583F50 — was SWAT_FN_FN_583F50 - deleting dtor -> 583F70 + EM_FREE (tentative pattern)
- `0x584e50` DELETE_DTOR_584E70_584E50 — was SWAT_FN_FN_584E50 - deleting dtor -> 584E70 + EM_FREE (tentative pattern)
- `0x584ee0` GATED_CALL_56B0C0_584EE0 — was SWAT_FN_FN_584EE0 - gated single call -> 56B0C0 (tentative pattern)
- `0x584f90` DELETE_DTOR_584FB0_584F90 — was SWAT_FN_FN_584F90 - deleting dtor -> 584FB0 + EM_FREE (tentative pattern)
- `0x585980` DELETE_DTOR_5859A0_585980 — was SWAT_FN_FN_585980 - deleting dtor -> 5859A0 + EM_FREE (tentative pattern)
- `0x586120` DELETE_DTOR_586140_586120 — was SWAT_FN_FN_586120 - deleting dtor -> 586140 + EM_FREE (tentative pattern)
- `0x59ade0` DELETE_DTOR_59AE00_59ADE0 — was SWAT_FN_FN_59ADE0 - deleting dtor -> 59AE00 + EM_FREE (tentative pattern)
- `0x59c600` WRAP_62D0A3_59C600 — was SWAT_FN_FN_59C600 - single call -> 62D0A3 (tentative pattern)
- `0x59db20` DELETE_DTOR_59DB40_59DB20 — was SWAT_FN_FN_59DB20 - deleting dtor -> 59DB40 + EM_FREE (tentative pattern)
- `0x59de60` DELETE_DTOR_59DE80_59DE60 — was SWAT_FN_FN_59DE60 - deleting dtor -> 59DE80 + EM_FREE (tentative pattern)
- `0x59e2f0` DELETE_DTOR_59E110_59E2F0 — was SWAT_FN_FN_59E2F0 - deleting dtor -> 59E110 + EM_FREE (tentative pattern)
- `0x59ed00` DELETE_DTOR_59F130_59ED00 — was SWAT_FN_FN_59ED00 - deleting dtor -> 59F130 + EM_FREE (tentative pattern)
- `0x59fed0` GATED_CALL_62A776_59FED0 — was SWAT_FN_FN_59FED0 - gated single call -> 62A776 (tentative pattern)
- `0x5a2390` DELETE_DTOR_59DD10_5A2390 — was SWAT_FN_FN_5A2390 - deleting dtor -> 59DD10 + EM_FREE (tentative pattern)
- `0x5a2480` DELETE_DTOR_5A2900_5A2480 — was SWAT_FN_FN_5A2480 - deleting dtor -> 5A2900 + EM_FREE (tentative pattern)
- `0x5a24a0` DELETE_DTOR_5A2720_5A24A0 — was SWAT_FN_FN_5A24A0 - deleting dtor -> 5A2720 + EM_FREE (tentative pattern)
- `0x5a3010` DELETE_DTOR_5A3030_5A3010 — was SWAT_FN_FN_5A3010 - deleting dtor -> 5A3030 + EM_FREE (tentative pattern)
- `0x5a4780` DELETE_DTOR_5A45B0_5A4780 — was SWAT_FN_FN_5A4780 - deleting dtor -> 5A45B0 + EM_FREE (tentative pattern)
- `0x5a4ab0` DELETE_DTOR_5A4AD0_5A4AB0 — was SWAT_FN_FN_5A4AB0 - deleting dtor -> 5A4AD0 + EM_FREE (tentative pattern)
- `0x5a7500` DELETE_DTOR_5A7660_5A7500 — was SWAT_FN_FN_5A7500 - deleting dtor -> 5A7660 + EM_FREE (tentative pattern)
- `0x5a7b10` GATED_CALL_5B6840_5A7B10 — was SWAT_FN_FN_5A7B10 - gated single call -> 5B6840 (tentative pattern)
- `0x5a7d00` DELETE_DTOR_5A7D20_5A7D00 — was SWAT_FN_FN_5A7D00 - deleting dtor -> 5A7D20 + EM_FREE (tentative pattern)
- `0x5a7db0` DELETE_DTOR_5A7DD0_5A7DB0 — was SWAT_FN_FN_5A7DB0 - deleting dtor -> 5A7DD0 + EM_FREE (tentative pattern)
- `0x5a7f10` DELETE_DTOR_5A7F30_5A7F10 — was SWAT_FN_FN_5A7F10 - deleting dtor -> 5A7F30 + EM_FREE (tentative pattern)
- `0x5a8270` DELETE_DTOR_5A8290_5A8270 — was SWAT_FN_FN_5A8270 - deleting dtor -> 5A8290 + EM_FREE (tentative pattern)
- `0x5a83e0` DELETE_DTOR_5A8400_5A83E0 — was SWAT_FN_FN_5A83E0 - deleting dtor -> 5A8400 + EM_FREE (tentative pattern)
- `0x5a8bb0` DELETE_DTOR_5A8BD0_5A8BB0 — was SWAT_FN_FN_5A8BB0 - deleting dtor -> 5A8BD0 + EM_FREE (tentative pattern)
- `0x5a9f10` DELETE_DTOR_5A9F30_5A9F10 — was SWAT_FN_FN_5A9F10 - deleting dtor -> 5A9F30 + EM_FREE (tentative pattern)
- `0x5ad7b0` WRAP_555A50_5AD7B0 — was SWAT_FN_FN_5AD7B0 - single call -> 555A50 (tentative pattern)
- `0x5adae0` WRAP_555A50_5ADAE0 — was SWAT_FN_FN_5ADAE0 - single call -> 555A50 (tentative pattern)
- `0x5aed30` DELETE_DTOR_5AED70_5AED30 — was SWAT_FN_FN_5AED30 - deleting dtor -> 5AED70 + EM_FREE (tentative pattern)
- `0x5aed50` DELETE_DTOR_5B41F0_5AED50 — was SWAT_FN_FN_5AED50 - deleting dtor -> 5B41F0 + EM_FREE (tentative pattern)
- `0x5af300` GATED_CALL_5AF100_5AF300 — was SWAT_FN_FN_5AF300 - gated single call -> 5AF100 (tentative pattern)
- `0x5af340` WRAP_62CF5A_5AF340 — was SWAT_FN_FN_5AF340 - single call -> 62CF5A (tentative pattern)
- `0x5af530` DELETE_DTOR_5AF550_5AF530 — was SWAT_FN_FN_5AF530 - deleting dtor -> 5AF550 + EM_FREE (tentative pattern)
- `0x5b0850` WRAP_5B20C0_5B0850 — was SWAT_FN_FN_5B0850 - single call -> 5B20C0 (tentative pattern)
- `0x5b08e0` DELETE_DTOR_5B0900_5B08E0 — was SWAT_FN_FN_5B08E0 - deleting dtor -> 5B0900 + EM_FREE (tentative pattern)
- `0x5b1330` DELETE_DTOR_5B1350_5B1330 — was SWAT_FN_FN_5B1330 - deleting dtor -> 5B1350 + EM_FREE (tentative pattern)
- `0x5b2090` GATED_CALL_62A776_5B2090 — was SWAT_FN_FN_5B2090 - gated single call -> 62A776 (tentative pattern)
- `0x5b21d0` DELETE_DTOR_5B21F0_5B21D0 — was SWAT_FN_FN_5B21D0 - deleting dtor -> 5B21F0 + EM_FREE (tentative pattern)
- `0x5b27c0` DELETE_DTOR_5B27E0_5B27C0 — was SWAT_FN_FN_5B27C0 - deleting dtor -> 5B27E0 + EM_FREE (tentative pattern)
- `0x5b30d0` DELETE_DTOR_5A8050_5B30D0 — was SWAT_FN_FN_5B30D0 - deleting dtor -> 5A8050 + EM_FREE (tentative pattern)
- `0x5b3470` DELETE_DTOR_5B3490_5B3470 — was SWAT_FN_FN_5B3470 - deleting dtor -> 5B3490 + EM_FREE (tentative pattern)
- `0x5b3770` DELETE_DTOR_5B3790_5B3770 — was SWAT_FN_FN_5B3770 - deleting dtor -> 5B3790 + EM_FREE (tentative pattern)
- `0x5b3e70` WRAP_5B9120_5B3E70 — was SWAT_FN_FN_5B3E70 - single call -> 5B9120 (tentative pattern)
- `0x5b4120` DELETE_DTOR_5B4170_5B4120 — was SWAT_FN_FN_5B4120 - deleting dtor -> 5B4170 + EM_FREE (tentative pattern)
- `0x5b4140` DELETE_DTOR_5B4160_5B4140 — was SWAT_FN_FN_5B4140 - deleting dtor -> 5B4160 + EM_FREE (tentative pattern)
- `0x5b4170` WRAP_5B9B00_5B4170 — was SWAT_FN_FN_5B4170 - single call -> 5B9B00 (tentative pattern)
- `0x5b4190` VCALL20_5B4190 — was SWAT_FN_FN_5B4190 - vcall [reg+0x20] (tentative pattern)
- `0x5b4830` VCALL20_5B4830 — was SWAT_FN_FN_5B4830 - vcall [reg+0x20] (tentative pattern)
- `0x5b4ba0` DELETE_DTOR_5B4CB0_5B4BA0 — was SWAT_FN_FN_5B4BA0 - deleting dtor -> 5B4CB0 + EM_FREE (tentative pattern)
- `0x5b65f0` DELETE_DTOR_5B6610_5B65F0 — was SWAT_FN_FN_5B65F0 - deleting dtor -> 5B6610 + EM_FREE (tentative pattern)
- `0x5b6800` GATED_CALL_5B6840_5B6800 — was SWAT_FN_FN_5B6800 - gated single call -> 5B6840 (tentative pattern)
- `0x5b6d30` DELETE_DTOR_5B6D50_5B6D30 — was SWAT_FN_FN_5B6D30 - deleting dtor -> 5B6D50 + EM_FREE (tentative pattern)
- `0x5b7710` DELETE_DTOR_5B7730_5B7710 — was SWAT_FN_FN_5B7710 - deleting dtor -> 5B7730 + EM_FREE (tentative pattern)
- `0x5b78c0` DELETE_DTOR_5B79B0_5B78C0 — was SWAT_FN_FN_5B78C0 - deleting dtor -> 5B79B0 + EM_FREE (tentative pattern)
- `0x5b7ec0` DELETE_DTOR_5B8030_5B7EC0 — was SWAT_FN_FN_5B7EC0 - deleting dtor -> 5B8030 + EM_FREE (tentative pattern)
- `0x5b8af0` WRAP_5B8B10_5B8AF0 — was SWAT_FN_FN_5B8AF0 - single call -> 5B8B10 (tentative pattern)
- `0x5b8b10` WRAP_5B9120_5B8B10 — was SWAT_FN_FN_5B8B10 - single call -> 5B9120 (tentative pattern)
- `0x5b8dd0` WRAP_5B8B30_5B8DD0 — was SWAT_FN_FN_5B8DD0 - single call -> 5B8B30 (tentative pattern)
- `0x5b91a0` DELETE_DTOR_5B9240_5B91A0 — was SWAT_FN_FN_5B91A0 - deleting dtor -> 5B9240 + EM_FREE (tentative pattern)
- `0x5b9ae0` DELETE_DTOR_5B9B00_5B9AE0 — was SWAT_FN_FN_5B9AE0 - deleting dtor -> 5B9B00 + EM_FREE (tentative pattern)
- `0x5ba600` WRAP_5ADB60_5BA600 — was SWAT_FN_FN_5BA600 - single call -> 5ADB60 (tentative pattern)
- `0x5ba640` WRAP_5ADF70_5BA640 — was SWAT_FN_FN_5BA640 - single call -> 5ADF70 (tentative pattern)
- `0x5bbf90` DELETE_DTOR_5BC080_5BBF90 — was SWAT_FN_FN_5BBF90 - deleting dtor -> 5BC080 + EM_FREE (tentative pattern)
- `0x5bc3d0` DELETE_DTOR_5BC3F0_5BC3D0 — was SWAT_FN_FN_5BC3D0 - deleting dtor -> 5BC3F0 + EM_FREE (tentative pattern)
- `0x5bd690` DELETE_DTOR_5BD6B0_5BD690 — was SWAT_FN_FN_5BD690 - deleting dtor -> 5BD6B0 + EM_FREE (tentative pattern)
- `0x5bdd00` DELETE_DTOR_5BDD20_5BDD00 — was SWAT_FN_FN_5BDD00 - deleting dtor -> 5BDD20 + EM_FREE (tentative pattern)
- `0x5bf260` DELETE_DTOR_5A47A0_5BF260 — was SWAT_FN_FN_5BF260 - deleting dtor -> 5A47A0 + EM_FREE (tentative pattern)
- `0x5c1dc0` WRAP_555A50_5C1DC0 — was SWAT_FN_FN_5C1DC0 - single call -> 555A50 (tentative pattern)
- `0x5c2050` WRAP_555A50_5C2050 — was SWAT_FN_FN_5C2050 - single call -> 555A50 (tentative pattern)
- `0x5c2ad0` DELETE_DTOR_5A48F0_5C2AD0 — was SWAT_FN_FN_5C2AD0 - deleting dtor -> 5A48F0 + EM_FREE (tentative pattern)
- `0x5c2d80` GATED_CALL_62A776_5C2D80 — was SWAT_FN_FN_5C2D80 - gated single call -> 62A776 (tentative pattern)
- `0x5c2ee0` GATED_CALL_62A776_5C2EE0 — was SWAT_FN_FN_5C2EE0 - gated single call -> 62A776 (tentative pattern)
- `0x5c3040` GATED_CALL_62A776_5C3040 — was SWAT_FN_FN_5C3040 - gated single call -> 62A776 (tentative pattern)
- `0x5c31a0` GATED_CALL_62A776_5C31A0 — was SWAT_FN_FN_5C31A0 - gated single call -> 62A776 (tentative pattern)
- `0x5c35b0` DELETE_DTOR_5C35D0_5C35B0 — was SWAT_FN_FN_5C35B0 - deleting dtor -> 5C35D0 + EM_FREE (tentative pattern)
- `0x5c3940` GATED_CALL_5B6840_5C3940 — was SWAT_FN_FN_5C3940 - gated single call -> 5B6840 (tentative pattern)
- `0x5c61c0` DELETE_DTOR_5C61E0_5C61C0 — was SWAT_FN_FN_5C61C0 - deleting dtor -> 5C61E0 + EM_FREE (tentative pattern)
- `0x5c6c20` DELETE_DTOR_5C6AF0_5C6C20 — was SWAT_FN_FN_5C6C20 - deleting dtor -> 5C6AF0 + EM_FREE (tentative pattern)
- `0x5c6e80` WRAP_5C6450_5C6E80 — was SWAT_FN_FN_5C6E80 - single call -> 5C6450 (tentative pattern)
- `0x5c7030` DELETE_DTOR_5C7050_5C7030 — was SWAT_FN_FN_5C7030 - deleting dtor -> 5C7050 + EM_FREE (tentative pattern)
- `0x5c7470` DELETE_DTOR_5C7490_5C7470 — was SWAT_FN_FN_5C7470 - deleting dtor -> 5C7490 + EM_FREE (tentative pattern)
- `0x5c8580` DELETE_DTOR_5C85A0_5C8580 — was SWAT_FN_FN_5C8580 - deleting dtor -> 5C85A0 + EM_FREE (tentative pattern)
- `0x5c8640` DELETE_DTOR_5C8660_5C8640 — was SWAT_FN_FN_5C8640 - deleting dtor -> 5C8660 + EM_FREE (tentative pattern)
- `0x5c8790` DELETE_DTOR_5C87B0_5C8790 — was SWAT_FN_FN_5C8790 - deleting dtor -> 5C87B0 + EM_FREE (tentative pattern)
- `0x5c8860` DELETE_DTOR_5C8880_5C8860 — was SWAT_FN_FN_5C8860 - deleting dtor -> 5C8880 + EM_FREE (tentative pattern)
- `0x5c9450` DELETE_DTOR_5C9470_5C9450 — was SWAT_FN_FN_5C9450 - deleting dtor -> 5C9470 + EM_FREE (tentative pattern)
- `0x5c94f0` DELETE_DTOR_5C9510_5C94F0 — was SWAT_FN_FN_5C94F0 - deleting dtor -> 5C9510 + EM_FREE (tentative pattern)
- `0x5c95d0` DELETE_DTOR_5C95F0_5C95D0 — was SWAT_FN_FN_5C95D0 - deleting dtor -> 5C95F0 + EM_FREE (tentative pattern)
- `0x5c96b0` DELETE_DTOR_5C96D0_5C96B0 — was SWAT_FN_FN_5C96B0 - deleting dtor -> 5C96D0 + EM_FREE (tentative pattern)
- `0x5c9760` DELETE_DTOR_5C9780_5C9760 — was SWAT_FN_FN_5C9760 - deleting dtor -> 5C9780 + EM_FREE (tentative pattern)
- `0x5c9810` DELETE_DTOR_5C9830_5C9810 — was SWAT_FN_FN_5C9810 - deleting dtor -> 5C9830 + EM_FREE (tentative pattern)
- `0x5c9940` DELETE_DTOR_5C9960_5C9940 — was SWAT_FN_FN_5C9940 - deleting dtor -> 5C9960 + EM_FREE (tentative pattern)
- `0x5c9a40` DELETE_DTOR_5C9A60_5C9A40 — was SWAT_FN_FN_5C9A40 - deleting dtor -> 5C9A60 + EM_FREE (tentative pattern)
- `0x5c9b70` DELETE_DTOR_5C9B90_5C9B70 — was SWAT_FN_FN_5C9B70 - deleting dtor -> 5C9B90 + EM_FREE (tentative pattern)
- `0x5c9c20` DELETE_DTOR_5C9C40_5C9C20 — was SWAT_FN_FN_5C9C20 - deleting dtor -> 5C9C40 + EM_FREE (tentative pattern)
- `0x5c9d00` DELETE_DTOR_5C9D20_5C9D00 — was SWAT_FN_FN_5C9D00 - deleting dtor -> 5C9D20 + EM_FREE (tentative pattern)
- `0x5c9db0` DELETE_DTOR_5C9DD0_5C9DB0 — was SWAT_FN_FN_5C9DB0 - deleting dtor -> 5C9DD0 + EM_FREE (tentative pattern)
- `0x5c9e60` DELETE_DTOR_5C9E80_5C9E60 — was SWAT_FN_FN_5C9E60 - deleting dtor -> 5C9E80 + EM_FREE (tentative pattern)
- `0x5c9f40` DELETE_DTOR_5C9F60_5C9F40 — was SWAT_FN_FN_5C9F40 - deleting dtor -> 5C9F60 + EM_FREE (tentative pattern)
- `0x5ca020` DELETE_DTOR_5CA040_5CA020 — was SWAT_FN_FN_5CA020 - deleting dtor -> 5CA040 + EM_FREE (tentative pattern)
- `0x5ca0d0` DELETE_DTOR_5CA0F0_5CA0D0 — was SWAT_FN_FN_5CA0D0 - deleting dtor -> 5CA0F0 + EM_FREE (tentative pattern)
- `0x5ca180` DELETE_DTOR_5CA1A0_5CA180 — was SWAT_FN_FN_5CA180 - deleting dtor -> 5CA1A0 + EM_FREE (tentative pattern)
- `0x5ca260` DELETE_DTOR_5CA280_5CA260 — was SWAT_FN_FN_5CA260 - deleting dtor -> 5CA280 + EM_FREE (tentative pattern)
- `0x5ca310` DELETE_DTOR_5CA330_5CA310 — was SWAT_FN_FN_5CA310 - deleting dtor -> 5CA330 + EM_FREE (tentative pattern)
- `0x5ca3c0` DELETE_DTOR_5CA3E0_5CA3C0 — was SWAT_FN_FN_5CA3C0 - deleting dtor -> 5CA3E0 + EM_FREE (tentative pattern)
- `0x5ca4e0` DELETE_DTOR_5CA500_5CA4E0 — was SWAT_FN_FN_5CA4E0 - deleting dtor -> 5CA500 + EM_FREE (tentative pattern)
- `0x5ca5b0` DELETE_DTOR_5CA5D0_5CA5B0 — was SWAT_FN_FN_5CA5B0 - deleting dtor -> 5CA5D0 + EM_FREE (tentative pattern)
- `0x5ca690` DELETE_DTOR_5CA6B0_5CA690 — was SWAT_FN_FN_5CA690 - deleting dtor -> 5CA6B0 + EM_FREE (tentative pattern)
- `0x5ca770` DELETE_DTOR_5CA790_5CA770 — was SWAT_FN_FN_5CA770 - deleting dtor -> 5CA790 + EM_FREE (tentative pattern)
- `0x5ca850` DELETE_DTOR_5CA870_5CA850 — was SWAT_FN_FN_5CA850 - deleting dtor -> 5CA870 + EM_FREE (tentative pattern)
- `0x5ca930` DELETE_DTOR_5CA950_5CA930 — was SWAT_FN_FN_5CA930 - deleting dtor -> 5CA950 + EM_FREE (tentative pattern)

Size<=32 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation to EM_FREE, single-call wrappers, gated calls, vcall slots); bare names, tentative pattern comments.

## Batch 3C-26 — tiny-placeholder sweep: disassembly-pattern classified

- `0x5caad0` DELETE_DTOR_5CAAF0_5CAAD0 — was SWAT_FN_FN_5CAAD0 - deleting dtor -> 5CAAF0 + EM_FREE (tentative pattern)
- `0x5cb110` DELETE_DTOR_5CB130_5CB110 — was SWAT_FN_FN_5CB110 - deleting dtor -> 5CB130 + EM_FREE (tentative pattern)
- `0x5cb1c0` DELETE_DTOR_5CB1E0_5CB1C0 — was SWAT_FN_FN_5CB1C0 - deleting dtor -> 5CB1E0 + EM_FREE (tentative pattern)
- `0x5cb420` DELETE_DTOR_5CB440_5CB420 — was SWAT_FN_FN_5CB420 - deleting dtor -> 5CB440 + EM_FREE (tentative pattern)
- `0x5cb8d0` DELETE_DTOR_5CB8F0_5CB8D0 — was SWAT_FN_FN_5CB8D0 - deleting dtor -> 5CB8F0 + EM_FREE (tentative pattern)
- `0x5cba80` DELETE_DTOR_5CBAA0_5CBA80 — was SWAT_FN_FN_5CBA80 - deleting dtor -> 5CBAA0 + EM_FREE (tentative pattern)
- `0x5cbe90` DELETE_DTOR_5CBEB0_5CBE90 — was SWAT_FN_FN_5CBE90 - deleting dtor -> 5CBEB0 + EM_FREE (tentative pattern)
- `0x5cc1f0` DELETE_DTOR_5CC210_5CC1F0 — was SWAT_FN_FN_5CC1F0 - deleting dtor -> 5CC210 + EM_FREE (tentative pattern)
- `0x5cc980` DELETE_DTOR_5CC9A0_5CC980 — was SWAT_FN_FN_5CC980 - deleting dtor -> 5CC9A0 + EM_FREE (tentative pattern)
- `0x5ccb70` DELETE_DTOR_5CCB90_5CCB70 — was SWAT_FN_FN_5CCB70 - deleting dtor -> 5CCB90 + EM_FREE (tentative pattern)
- `0x5cd020` DELETE_DTOR_5CD040_5CD020 — was SWAT_FN_FN_5CD020 - deleting dtor -> 5CD040 + EM_FREE (tentative pattern)
- `0x5cd260` DELETE_DTOR_5CD280_5CD260 — was SWAT_FN_FN_5CD260 - deleting dtor -> 5CD280 + EM_FREE (tentative pattern)
- `0x5cd7b0` VCALL1C_5CD7B0 — was SWAT_FN_FN_5CD7B0 - vcall [reg+0x1c] (tentative pattern)
- `0x5cd910` VCALL20_5CD910 — was SWAT_FN_FN_5CD910 - vcall [reg+0x20] (tentative pattern)
- `0x5cda10` VCALL24_5CDA10 — was SWAT_FN_FN_5CDA10 - vcall [reg+0x24] (tentative pattern)
- `0x5ce500` DELETE_DTOR_5CE520_5CE500 — was SWAT_FN_FN_5CE500 - deleting dtor -> 5CE520 + EM_FREE (tentative pattern)
- `0x5ce9f0` DELETE_DTOR_47E0D0_5CE9F0 — was SWAT_FN_FN_5CE9F0 - deleting dtor -> 47E0D0 + EM_FREE (tentative pattern)
- `0x5cebe0` GATED_CALL_5C8A00_5CEBE0 — was SWAT_FN_FN_5CEBE0 - gated single call -> 5C8A00 (tentative pattern)
- `0x5cee30` DELETE_DTOR_5CEE50_5CEE30 — was SWAT_FN_FN_5CEE30 - deleting dtor -> 5CEE50 + EM_FREE (tentative pattern)
- `0x5cf2a0` DELETE_DTOR_5CF2C0_5CF2A0 — was SWAT_FN_FN_5CF2A0 - deleting dtor -> 5CF2C0 + EM_FREE (tentative pattern)
- `0x5cf410` DELETE_DTOR_5CF430_5CF410 — was SWAT_FN_FN_5CF410 - deleting dtor -> 5CF430 + EM_FREE (tentative pattern)
- `0x5cfb60` DELETE_DTOR_5CFB80_5CFB60 — was SWAT_FN_FN_5CFB60 - deleting dtor -> 5CFB80 + EM_FREE (tentative pattern)
- `0x5d0b10` WRAP_5D2260_5D0B10 — was SWAT_FN_FN_5D0B10 - single call -> 5D2260 (tentative pattern)
- `0x5d0b30` GATED_CALL_62A776_5D0B30 — was SWAT_FN_FN_5D0B30 - gated single call -> 62A776 (tentative pattern)
- `0x5d0c40` WRAP_5D2260_5D0C40 — was SWAT_FN_FN_5D0C40 - single call -> 5D2260 (tentative pattern)
- `0x5d0c60` GATED_CALL_62A776_5D0C60 — was SWAT_FN_FN_5D0C60 - gated single call -> 62A776 (tentative pattern)
- `0x5d0ca0` WRAP_5D22D0_5D0CA0 — was SWAT_FN_FN_5D0CA0 - single call -> 5D22D0 (tentative pattern)
- `0x5d0cc0` GATED_CALL_62A776_5D0CC0 — was SWAT_FN_FN_5D0CC0 - gated single call -> 62A776 (tentative pattern)
- `0x5d18d0` DELETE_DTOR_5D1A80_5D18D0 — was SWAT_FN_FN_5D18D0 - deleting dtor -> 5D1A80 + EM_FREE (tentative pattern)
- `0x5d1e60` DELETE_DTOR_5D1E80_5D1E60 — was SWAT_FN_FN_5D1E60 - deleting dtor -> 5D1E80 + EM_FREE (tentative pattern)
- `0x5d43c0` WRAP_555A50_5D43C0 — was SWAT_FN_FN_5D43C0 - single call -> 555A50 (tentative pattern)
- `0x5d4440` WRAP_555A50_5D4440 — was SWAT_FN_FN_5D4440 - single call -> 555A50 (tentative pattern)
- `0x5d48a0` WRAP_5D48C0_5D48A0 — was SWAT_FN_FN_5D48A0 - single call -> 5D48C0 (tentative pattern)
- `0x5d4b60` WRAP_5D4AE0_5D4B60 — was SWAT_FN_FN_5D4B60 - single call -> 5D4AE0 (tentative pattern)
- `0x5d4ba0` DELETE_DTOR_5D4B80_5D4BA0 — was SWAT_FN_FN_5D4BA0 - deleting dtor -> 5D4B80 + EM_FREE (tentative pattern)
- `0x5d6e50` GATED_CALL_62A776_5D6E50 — was SWAT_FN_FN_5D6E50 - gated single call -> 62A776 (tentative pattern)
- `0x5dac00` GATED_CALL_5DAC20_5DAC00 — was SWAT_FN_FN_5DAC00 - gated single call -> 5DAC20 (tentative pattern)
- `0x5dc9e0` DELETE_DTOR_5DE4D0_5DC9E0 — was SWAT_FN_FN_5DC9E0 - deleting dtor -> 5DE4D0 + EM_FREE (tentative pattern)
- `0x5e0480` GATED_CALL_471250_5E0480 — was SWAT_FN_FN_5E0480 - gated single call -> 471250 (tentative pattern)
- `0x5e1310` GATED_CALL_471250_5E1310 — was SWAT_FN_FN_5E1310 - gated single call -> 471250 (tentative pattern)
- `0x5e4eb0` GATED_CALL_471250_5E4EB0 — was SWAT_FN_FN_5E4EB0 - gated single call -> 471250 (tentative pattern)
- `0x5eb2e0` GATED_CALL_46CD70_5EB2E0 — was SWAT_FN_FN_5EB2E0 - gated single call -> 46CD70 (tentative pattern)
- `0x5eb8c0` DELETE_DTOR_5EB8E0_5EB8C0 — was SWAT_FN_FN_5EB8C0 - deleting dtor -> 5EB8E0 + EM_FREE (tentative pattern)
- `0x5ec310` WRAP_42D650_5EC310 — was SWAT_FN_FN_5EC310 - single call -> 42D650 (tentative pattern)
- `0x5ec330` GATED_CALL_471250_5EC330 — was SWAT_FN_FN_5EC330 - gated single call -> 471250 (tentative pattern)
- `0x5ec670` DELETE_DTOR_5EC690_5EC670 — was SWAT_FN_FN_5EC670 - deleting dtor -> 5EC690 + EM_FREE (tentative pattern)
- `0x5ed8a0` DELETE_DTOR_5ED8C0_5ED8A0 — was SWAT_FN_FN_5ED8A0 - deleting dtor -> 5ED8C0 + EM_FREE (tentative pattern)
- `0x5f0aa0` DELETE_DTOR_5F0AC0_5F0AA0 — was SWAT_FN_FN_5F0AA0 - deleting dtor -> 5F0AC0 + EM_FREE (tentative pattern)
- `0x5f11e0` DELETE_DTOR_5F1200_5F11E0 — was SWAT_FN_FN_5F11E0 - deleting dtor -> 5F1200 + EM_FREE (tentative pattern)
- `0x5f1680` DELETE_DTOR_5F16A0_5F1680 — was SWAT_FN_FN_5F1680 - deleting dtor -> 5F16A0 + EM_FREE (tentative pattern)
- `0x5f3070` DELETE_DTOR_5F3090_5F3070 — was SWAT_FN_FN_5F3070 - deleting dtor -> 5F3090 + EM_FREE (tentative pattern)
- `0x5f3670` VCALL30_5F3670 — was SWAT_FN_FN_5F3670 - vcall [reg+0x30] (tentative pattern)
- `0x5f3a30` DELETE_DTOR_5F3A50_5F3A30 — was SWAT_FN_FN_5F3A30 - deleting dtor -> 5F3A50 + EM_FREE (tentative pattern)
- `0x5f4210` DELETE_DTOR_5F4230_5F4210 — was SWAT_FN_FN_5F4210 - deleting dtor -> 5F4230 + EM_FREE (tentative pattern)
- `0x5f54e0` DELETE_DTOR_5F5500_5F54E0 — was SWAT_FN_FN_5F54E0 - deleting dtor -> 5F5500 + EM_FREE (tentative pattern)
- `0x5f5aa0` DELETE_DTOR_5F5AC0_5F5AA0 — was SWAT_FN_FN_5F5AA0 - deleting dtor -> 5F5AC0 + EM_FREE (tentative pattern)
- `0x5f61e0` GATED_CALL_471250_5F61E0 — was SWAT_FN_FN_5F61E0 - gated single call -> 471250 (tentative pattern)
- `0x5f66b0` DELETE_DTOR_5F66D0_5F66B0 — was SWAT_FN_FN_5F66B0 - deleting dtor -> 5F66D0 + EM_FREE (tentative pattern)
- `0x5f6cd0` DELETE_DTOR_5F6CF0_5F6CD0 — was SWAT_FN_FN_5F6CD0 - deleting dtor -> 5F6CF0 + EM_FREE (tentative pattern)
- `0x5f7260` VCALL38_5F7260 — was SWAT_FN_FN_5F7260 - vcall [reg+0x38] (tentative pattern)
- `0x5f7820` DELETE_DTOR_5F7840_5F7820 — was SWAT_FN_FN_5F7820 - deleting dtor -> 5F7840 + EM_FREE (tentative pattern)
- `0x5f8560` DELETE_DTOR_5F8580_5F8560 — was SWAT_FN_FN_5F8560 - deleting dtor -> 5F8580 + EM_FREE (tentative pattern)
- `0x5f9b50` DELETE_DTOR_5F9B70_5F9B50 — was SWAT_FN_FN_5F9B50 - deleting dtor -> 5F9B70 + EM_FREE (tentative pattern)
- `0x5fa340` DELETE_DTOR_5FA360_5FA340 — was SWAT_FN_FN_5FA340 - deleting dtor -> 5FA360 + EM_FREE (tentative pattern)
- `0x5fb590` DELETE_DTOR_5FB5B0_5FB590 — was SWAT_FN_FN_5FB590 - deleting dtor -> 5FB5B0 + EM_FREE (tentative pattern)
- `0x5fd1c0` VCALLB4_5FD1C0 — was SWAT_FN_FN_5FD1C0 - vcall [reg+0xb4] (tentative pattern)
- `0x5fedb0` DELETE_DTOR_5FEDD0_5FEDB0 — was SWAT_FN_FN_5FEDB0 - deleting dtor -> 5FEDD0 + EM_FREE (tentative pattern)
- `0x5ff040` GATED_CALL_471250_5FF040 — was SWAT_FN_FN_5FF040 - gated single call -> 471250 (tentative pattern)
- `0x600390` DELETE_DTOR_6003B0_600390 — was SWAT_FN_FN_600390 - deleting dtor -> 6003B0 + EM_FREE (tentative pattern)
- `0x6016b0` DELETE_DTOR_6016D0_6016B0 — was SWAT_FN_FN_6016B0 - deleting dtor -> 6016D0 + EM_FREE (tentative pattern)
- `0x601870` DELETE_DTOR_601890_601870 — was SWAT_FN_FN_601870 - deleting dtor -> 601890 + EM_FREE (tentative pattern)
- `0x601d30` DELETE_DTOR_601D50_601D30 — was SWAT_FN_FN_601D30 - deleting dtor -> 601D50 + EM_FREE (tentative pattern)
- `0x6023e0` DELETE_DTOR_602400_6023E0 — was SWAT_FN_FN_6023E0 - deleting dtor -> 602400 + EM_FREE (tentative pattern)
- `0x603000` DELETE_DTOR_603020_603000 — was SWAT_FN_FN_603000 - deleting dtor -> 603020 + EM_FREE (tentative pattern)
- `0x603a80` DELETE_DTOR_6039C0_603A80 — was SWAT_FN_FN_603A80 - deleting dtor -> 6039C0 + EM_FREE (tentative pattern)
- `0x603aa0` DELETE_DTOR_603A20_603AA0 — was SWAT_FN_FN_603AA0 - deleting dtor -> 603A20 + EM_FREE (tentative pattern)
- `0x603c00` DELETE_DTOR_603C20_603C00 — was SWAT_FN_FN_603C00 - deleting dtor -> 603C20 + EM_FREE (tentative pattern)
- `0x604290` DELETE_DTOR_6042B0_604290 — was SWAT_FN_FN_604290 - deleting dtor -> 6042B0 + EM_FREE (tentative pattern)
- `0x604f80` DELETE_DTOR_604FA0_604F80 — was SWAT_FN_FN_604F80 - deleting dtor -> 604FA0 + EM_FREE (tentative pattern)
- `0x605c70` DELETE_DTOR_605C90_605C70 — was SWAT_FN_FN_605C70 - deleting dtor -> 605C90 + EM_FREE (tentative pattern)
- `0x606460` DELETE_DTOR_606480_606460 — was SWAT_FN_FN_606460 - deleting dtor -> 606480 + EM_FREE (tentative pattern)
- `0x606b00` DELETE_DTOR_606B20_606B00 — was SWAT_FN_FN_606B00 - deleting dtor -> 606B20 + EM_FREE (tentative pattern)
- `0x608330` DELETE_DTOR_608350_608330 — was SWAT_FN_FN_608330 - deleting dtor -> 608350 + EM_FREE (tentative pattern)
- `0x6088d0` DELETE_DTOR_6088F0_6088D0 — was SWAT_FN_FN_6088D0 - deleting dtor -> 6088F0 + EM_FREE (tentative pattern)
- `0x609210` DELETE_DTOR_609230_609210 — was SWAT_FN_FN_609210 - deleting dtor -> 609230 + EM_FREE (tentative pattern)
- `0x60a5f0` DELETE_DTOR_60A610_60A5F0 — was SWAT_FN_FN_60A5F0 - deleting dtor -> 60A610 + EM_FREE (tentative pattern)
- `0x60b030` DELETE_DTOR_60B050_60B030 — was SWAT_FN_FN_60B030 - deleting dtor -> 60B050 + EM_FREE (tentative pattern)
- `0x60bcc0` DELETE_DTOR_60BCE0_60BCC0 — was SWAT_FN_FN_60BCC0 - deleting dtor -> 60BCE0 + EM_FREE (tentative pattern)
- `0x60c8e0` DELETE_DTOR_60C900_60C8E0 — was SWAT_FN_FN_60C8E0 - deleting dtor -> 60C900 + EM_FREE (tentative pattern)
- `0x60db60` DELETE_DTOR_60DB80_60DB60 — was SWAT_FN_FN_60DB60 - deleting dtor -> 60DB80 + EM_FREE (tentative pattern)
- `0x60e240` DELETE_DTOR_60E260_60E240 — was SWAT_FN_FN_60E240 - deleting dtor -> 60E260 + EM_FREE (tentative pattern)
- `0x60e630` DELETE_DTOR_60E650_60E630 — was SWAT_FN_FN_60E630 - deleting dtor -> 60E650 + EM_FREE (tentative pattern)
- `0x60eb70` DELETE_DTOR_60EB90_60EB70 — was SWAT_FN_FN_60EB70 - deleting dtor -> 60EB90 + EM_FREE (tentative pattern)
- `0x60f6a0` DELETE_DTOR_60F6C0_60F6A0 — was SWAT_FN_FN_60F6A0 - deleting dtor -> 60F6C0 + EM_FREE (tentative pattern)
- `0x6127d0` DELETE_DTOR_6127F0_6127D0 — was SWAT_FN_FN_6127D0 - deleting dtor -> 6127F0 + EM_FREE (tentative pattern)
- `0x612ef0` DELETE_DTOR_612F10_612EF0 — was SWAT_FN_FN_612EF0 - deleting dtor -> 612F10 + EM_FREE (tentative pattern)
- `0x615350` WRAP_434140_615350 — was SWAT_FN_FN_615350 - single call -> 434140 (tentative pattern)
- `0x6153a0` DELETE_DTOR_6153C0_6153A0 — was SWAT_FN_FN_6153A0 - deleting dtor -> 6153C0 + EM_FREE (tentative pattern)
- `0x6157a0` DELETE_DTOR_6157C0_6157A0 — was SWAT_FN_FN_6157A0 - deleting dtor -> 6157C0 + EM_FREE (tentative pattern)
- `0x6161b0` VCALL38_6161B0 — was SWAT_FN_FN_6161B0 - vcall [reg+0x38] (tentative pattern)
- `0x616900` DELETE_DTOR_616920_616900 — was SWAT_FN_FN_616900 - deleting dtor -> 616920 + EM_FREE (tentative pattern)
- `0x617e70` DELETE_DTOR_6176D0_617E70 — was SWAT_FN_FN_617E70 - deleting dtor -> 6176D0 + EM_FREE (tentative pattern)
- `0x617f10` DELETE_DTOR_41AAB0_617F10 — was SWAT_FN_FN_617F10 - deleting dtor -> 41AAB0 + EM_FREE (tentative pattern)
- `0x6183d0` DELETE_DTOR_6183F0_6183D0 — was SWAT_FN_FN_6183D0 - deleting dtor -> 6183F0 + EM_FREE (tentative pattern)
- `0x618bf0` GATED_CALL_471250_618BF0 — was SWAT_FN_FN_618BF0 - gated single call -> 471250 (tentative pattern)
- `0x618c10` GATED_CALL_471250_618C10 — was SWAT_FN_FN_618C10 - gated single call -> 471250 (tentative pattern)
- `0x618c70` GATED_CALL_471250_618C70 — was SWAT_FN_FN_618C70 - gated single call -> 471250 (tentative pattern)
- `0x618c90` GATED_CALL_471250_618C90 — was SWAT_FN_FN_618C90 - gated single call -> 471250 (tentative pattern)
- `0x619320` DELETE_DTOR_619340_619320 — was SWAT_FN_FN_619320 - deleting dtor -> 619340 + EM_FREE (tentative pattern)
- `0x619aa0` WRAP_618940_619AA0 — was SWAT_FN_FN_619AA0 - single call -> 618940 (tentative pattern)
- `0x619bb0` WRAP_618940_619BB0 — was SWAT_FN_FN_619BB0 - single call -> 618940 (tentative pattern)
- `0x61a0e0` VCALL14_61A0E0 — was SWAT_FN_FN_61A0E0 - vcall [reg+0x14] (tentative pattern)
- `0x61a100` VCALL14_61A100 — was SWAT_FN_FN_61A100 - vcall [reg+0x14] (tentative pattern)
- `0x61a120` VCALL14_61A120 — was SWAT_FN_FN_61A120 - vcall [reg+0x14] (tentative pattern)
- `0x61a140` VCALL14_61A140 — was SWAT_FN_FN_61A140 - vcall [reg+0x14] (tentative pattern)
- `0x61d900` DELETE_DTOR_61D920_61D900 — was SWAT_FN_FN_61D900 - deleting dtor -> 61D920 + EM_FREE (tentative pattern)
- `0x6207e0` DELETE_DTOR_620800_6207E0 — was SWAT_FN_FN_6207E0 - deleting dtor -> 620800 + EM_FREE (tentative pattern)
- `0x6210c0` WRAP_61F300_6210C0 — was SWAT_FN_FN_6210C0 - single call -> 61F300 (tentative pattern)
- `0x6214f0` DELETE_DTOR_621510_6214F0 — was SWAT_FN_FN_6214F0 - deleting dtor -> 621510 + EM_FREE (tentative pattern)
- `0x622080` DELETE_DTOR_6220A0_622080 — was SWAT_FN_FN_622080 - deleting dtor -> 6220A0 + EM_FREE (tentative pattern)
- `0x622430` DELETE_DTOR_6223D0_622430 — was SWAT_FN_FN_622430 - deleting dtor -> 6223D0 + EM_FREE (tentative pattern)
- `0x624b10` DELETE_DTOR_624B00_624B10 — was SWAT_FN_FN_624B10 - deleting dtor -> 624B00 + EM_FREE (tentative pattern)
- `0x624b40` DELETE_DTOR_624B60_624B40 — was SWAT_FN_FN_624B40 - deleting dtor -> 624B60 + EM_FREE (tentative pattern)
- `0x625760` GATED_CALL_443CA0_625760 — was SWAT_FN_FN_625760 - gated single call -> 443CA0 (tentative pattern)
- `0x625a30` DELETE_DTOR_625A50_625A30 — was SWAT_FN_FN_625A30 - deleting dtor -> 625A50 + EM_FREE (tentative pattern)
- `0x6266d0` DELETE_DTOR_6266F0_6266D0 — was SWAT_FN_FN_6266D0 - deleting dtor -> 6266F0 + EM_FREE (tentative pattern)
- `0x6270c0` DELETE_DTOR_6270E0_6270C0 — was SWAT_FN_FN_6270C0 - deleting dtor -> 6270E0 + EM_FREE (tentative pattern)
- `0x627a70` DELETE_DTOR_627A90_627A70 — was SWAT_FN_FN_627A70 - deleting dtor -> 627A90 + EM_FREE (tentative pattern)
- `0x628080` DELETE_DTOR_6280A0_628080 — was SWAT_FN_FN_628080 - deleting dtor -> 6280A0 + EM_FREE (tentative pattern)
- `0x6290d0` WRAP_629100_6290D0 — was SWAT_FN_FN_6290D0 - single call -> 629100 (tentative pattern)
- `0x6290e0` WRAP_629100_6290E0 — was SWAT_FN_FN_6290E0 - single call -> 629100 (tentative pattern)
- `0x6290f0` WRAP_629100_6290F0 — was SWAT_FN_FN_6290F0 - single call -> 629100 (tentative pattern)
- `0x629c95` DELETE_DTOR_629C58_629C95 — was SWAT_FN_FN_629C95 - deleting dtor -> 629C58 + EM_FREE (tentative pattern)
- `0x62a8d5` WRAP_631752_62A8D5 — was SWAT_FN_FN_62A8D5 - single call -> 631752 (tentative pattern)
- `0x62a9a1` GATED_CALL_631752_62A9A1 — was SWAT_FN_FN_62A9A1 - gated single call -> 631752 (tentative pattern)
- `0x62aa00` GATED_CALL_631752_62AA00 — was SWAT_FN_FN_62AA00 - gated single call -> 631752 (tentative pattern)
- `0x62aafd` WRAP_62A1FA_62AAFD — was SWAT_FN_FN_62AAFD - single call -> 62A1FA (tentative pattern)
- `0x62adc9` GATED_CALL_631752_62ADC9 — was SWAT_FN_FN_62ADC9 - gated single call -> 631752 (tentative pattern)
- `0x62adfa` GATED_CALL_63307C_62ADFA — was SWAT_FN_FN_62ADFA - gated single call -> 63307C (tentative pattern)
- `0x62aff4` GATED_CALL_632213_62AFF4 — was SWAT_FN_FN_62AFF4 - gated single call -> 632213 (tentative pattern)
- `0x62bc9b` WRAP_62BC6A_62BC9B — was SWAT_FN_FN_62BC9B - single call -> 62BC6A (tentative pattern)
- `0x62c361` GATED_CALL_62C337_62C361 — was SWAT_FN_FN_62C361 - gated single call -> 62C337 (tentative pattern)
- `0x62d1c5` WRAP_631752_62D1C5 — was SWAT_FN_FN_62D1C5 - single call -> 631752 (tentative pattern)
- `0x62d4b7` WRAP_62D892_62D4B7 — was SWAT_FN_FN_62D4B7 - single call -> 62D892 (tentative pattern)
- `0x62dbd6` WRAP_62DBE4_62DBD6 — was SWAT_FN_FN_62DBD6 - single call -> 62DBE4 (tentative pattern)
- `0x62ef75` WRAP_6369E9_62EF75 — was SWAT_FN_FN_62EF75 - single call -> 6369E9 (tentative pattern)
- `0x62f59f` GATED_CALL_631752_62F59F — was SWAT_FN_FN_62F59F - gated single call -> 631752 (tentative pattern)
- `0x62f6ed` GATED_CALL_631752_62F6ED — was SWAT_FN_FN_62F6ED - gated single call -> 631752 (tentative pattern)
- `0x62f828` WRAP_631752_62F828 — was SWAT_FN_FN_62F828 - single call -> 631752 (tentative pattern)
- `0x6302a7` GATED_CALL_636DFF_6302A7 — was SWAT_FN_FN_6302A7 - gated single call -> 636DFF (tentative pattern)
- `0x63558c` GATED_CALL_6351B4_63558C — was SWAT_FN_FN_63558C - gated single call -> 6351B4 (tentative pattern)
- `0x63632a` WRAP_6361A8_63632A — was SWAT_FN_FN_63632A - single call -> 6361A8 (tentative pattern)
- `0x6369e9` WRAP_6369B4_6369E9 — was SWAT_FN_FN_6369E9 - single call -> 6369B4 (tentative pattern)
- `0x637a7c` GATED_CALL_637A8D_637A7C — was SWAT_FN_FN_637A7C - gated single call -> 637A8D (tentative pattern)

Size<=32 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation to EM_FREE, single-call wrappers, gated calls, vcall slots); bare names, tentative pattern comments.

## Batch 3C-27 — tiny-placeholder sweep: REA-head ambiguous residue

- `0x426f40` THUNK_ADJ4_460F90_426F40 — was SWAT_FN_FN_426F40 - add ecx,4; jmp RMTEXT_RELEASE 460f90 (REA-refused thunk, rizin pd)
- `0x466fb0` THUNK_460F90_466FB0 — was SWAT_FN_FN_466FB0 - jmp RMTEXT_RELEASE 460f90 (REA-refused thunk, rizin pd)
- `0x46d030` THUNK_ADJC_460F90_46D030 — was SWAT_FN_FN_46D030 - add ecx,0xc; jmp 460f90 (REA-refused thunk, rizin pd)
- `0x4da340` SET_VPTR_65D56C_4DA340 — was SWAT_FN_FN_4DA340 - sets secondary vptr LAB_65d56c at this+0x20
- `0x53dce0` CALL_THEN_CHECK110_5356C0_53DCE0 — was SWAT_FN_FN_53DCE0 - call 5356c0 then if [this+0x110] call 53c340 (tentative pattern)
- `0x53e8a0` CALL_THEN_CHECK114_53C800_53E8A0 — was SWAT_FN_FN_53E8A0 - call 53c800 then if [this+0x114] call 53e260 (tentative pattern)
- `0x54be10` GATED_CALL_424F30_54BE10 — was SWAT_FN_FN_54BE10 - if [this+0x24]==0 return else call 424f30 (tentative pattern)
- `0x54e370` GATED_CALLS_54E370 — was SWAT_FN_FN_54E370 - if [this+0x24]!=0: 54be20 + 424f60 (tentative pattern)
- `0x556dd0` IS_READY_556DD0 — was SWAT_FN_FN_556DD0 - return [this+0x41c]!=0 && [this+0x10]!=0 (tentative pattern)
- `0x56b650` CLEAR_U16_26_56B650 — was SWAT_FN_FN_56B650 - if [this+0x28]==0 && u16[this+0x26]!=0 clear it (tentative pattern)
- `0x57a310` VCALL_GLOBAL8_57A310 — was SWAT_FN_FN_57A310 - vcall slot+8 on global engine object DAT_6b0448+0xc (tentative pattern)
- `0x57b750` RELEASE_FPU_CW_57B750 — was SWAT_FN_FN_57B750 - dec FPU refcount DAT_6cc25c, zero cw at 0 (tentative pattern)
- `0x57d400` RELEASE_IF_SET_57D400 — was SWAT_FN_FN_57D400 - if *this byte and member ptr: deleting call (tentative pattern)
- `0x584e40` WRAP_SURFACE_UNLOCK_584E40 — was SWAT_FN_FN_584E40 - mov ecx,[ecx]; jmp SURFACE_UNLOCK 56b1c0
- `0x5860e0` RELEASE_CRITSEC_5860E0 — was SWAT_FN_FN_5860E0 - conditional LeaveCriticalSection on member critsec (tentative pattern)
- `0x5a3600` INIT_FROM_THIS_BYTE_5A3600 — was SWAT_FN_FN_5A3600 - stores this high byte at [this], zeroes following fields (tentative pattern)
- `0x5a8c40` SET_VPTR_6665E0_5A8C40 — was SWAT_FN_FN_5A8C40 - sets vptr LAB_6665e0 only (tentative pattern)
- `0x5a8ea0` INIT_BYTE_5A8EA0 — was SWAT_FN_FN_5A8EA0 - copies byte param to [this], zeroes following dwords (tentative pattern)
- `0x5ab670` SET_PAIR_5AB670 — was SWAT_FN_FN_5AB670 - stores *param1 dword + *param2 byte into this (tentative pattern)
- `0x5ad1e0` GET_DEREF_5AD1E0 — was SWAT_FN_FN_5AD1E0 - *out = **(this+4) double-deref getter (tentative pattern)
- `0x5ae6f0` COPY_PAIR_5AE6F0 — was SWAT_FN_FN_5AE6F0 - copy pair param2->param1 if nonnull (tentative pattern)
- `0x5af100` GET_GLOBAL_BYTE9C_5AF100 — was SWAT_FN_FN_5AF100 - returns byte at DAT_73f768+0x9c or 0 (tentative pattern)
- `0x5af260` GATED_CALL_5B6EC0_5AF260 — was SWAT_FN_FN_5AF260 - if GET_GLOBAL_BYTE9C: call 5b6ec0(param) (tentative pattern)
- `0x5af2b0` GATED_CALL_5B7C50_5AF2B0 — was SWAT_FN_FN_5AF2B0 - if GET_GLOBAL_BYTE9C: call 5b7c50(param) (tentative pattern)
- `0x5af390` IS_OWNER_THREAD_5AF390 — was SWAT_FN_FN_5AF390 - GetCurrentThreadId == [this+0x14]
- `0x5af690` SET_BYTE50_5AF690 — was SWAT_FN_FN_5AF690 - *(byte)(this+0x50)=param
- `0x5af6a0` GET_BYTE50_5AF6A0 — was SWAT_FN_FN_5AF6A0 - return *(byte)(this+0x50)
- `0x5af8f0` GET_BYTE51_5AF8F0 — was SWAT_FN_FN_5AF8F0 - return *(byte)(this+0x51)
- `0x5af900` GET_ADDR28_5AF900 — was SWAT_FN_FN_5AF900 - return this+0x28 (lea)
- `0x5af9a0` RELEASE_WSA_5AF9A0 — was SWAT_FN_FN_5AF9A0 - dec DAT_73f794 refcount, WSACleanup at zero (tentative pattern)
- `0x5b2000` GET_BYTE24_5B2000 — was SWAT_FN_FN_5B2000 - return *(byte)(this+0x24)
- `0x5b2050` COMPARE3_U16_5B2050 — was SWAT_FN_FN_5B2050 - compare 3 u16 at this+0x16 vs param (tentative pattern)
- `0x5b3660` CALL_SEQ_5B3660 — was SWAT_FN_FN_5B3660 - call 5b40e0 then 5b3500([this+0x34]) (tentative pattern)
- `0x5b40e0` GATED_CALL_5AF300_5B40E0 — was SWAT_FN_FN_5B40E0 - if byte[this+0x44]: call 5af300 (tentative pattern)
- `0x5b5940` ZERO12_5B5940 — was SWAT_FN_FN_5B5940 - zeroes 3 dwords at this (tentative pattern)
- `0x5b67c0` SET30_GUARDED_5B67C0 — was SWAT_FN_FN_5B67C0 - if [this+0x34]!=100000 store param at +0x30 (tentative pattern)
- `0x5b67e0` SET2C_GUARDED_5B67E0 — was SWAT_FN_FN_5B67E0 - if [this+0x34]!=100000 store param at +0x2c (tentative pattern)
- `0x5b6820` DISPATCH_5B6820 — was SWAT_FN_FN_5B6820 - branch on [this+0x24]: 5af260 vs 5b6ec0 (tentative pattern)
- `0x5b7790` WRAP_5B7480_5B7790 — was SWAT_FN_FN_5B7790 - tail call 5b7480
- `0x5b8030` DTOR_66680C_5B8030 — was SWAT_FN_FN_5B8030 - vptr 66680c, EM_FREE [2], reset LAB_66647c (tentative pattern)
- `0x5b8050` SET_U16TRIPLE_5B8050 — was SWAT_FN_FN_5B8050 - stores u16 p2 at [1]/[2] and p1 at [0] (tentative pattern)
- `0x5b8da0` IS_SET_5B8DA0 — was SWAT_FN_FN_5B8DA0 - return GET_BYTE_5B8DB0()!=0 (tentative pattern)
- `0x5b8db0` GET_BYTE_5B8DB0 — was SWAT_FN_FN_5B8DB0 - return *byte FUN_5b8b30(1) (tentative pattern)
- `0x5b8dc0` GET_U16_5B8DC0 — was SWAT_FN_FN_5B8DC0 - return *u16 FUN_5b8b30(2) (tentative pattern)
- `0x5b8f50` FORWARD_5B8F50 — was SWAT_FN_FN_5B8F50 - u=5b8de0(param2); 5b8f70(param1,u) (tentative pattern)
- `0x5b9050` FORWARD_5B9050 — was SWAT_FN_FN_5B9050 - u=5b8de0(param2); 5b8f70(param1,u) twin (tentative pattern)
- `0x5b9120` CLEAR_SELF_5B9120 — was SWAT_FN_FN_5B9120 - *this=0 (tentative pattern)
- `0x5b92a0` CLOSE_REGKEY_5B92A0 — was SWAT_FN_FN_5B92A0 - if flag byte+8 RegCloseKey(*(this+4)), clear flag
- `0x5ba620` SET_PAIR_FROM_PARAMS_5BA620 — was SWAT_FN_FN_5BA620 - *this=*param1, [1]=*param2 (tentative pattern)
- `0x5c2030` FIND_LEAF_5C2030 — was SWAT_FN_FN_5C2030 - walk first-child links while byte+0x15==0 (tentative pattern)
- `0x5c3020` INIT_GLOBAL_5C3020 — was SWAT_FN_FN_5C3020 - stores this>>24 byte to DAT_73fc08, zeroes neighbours (tentative pattern)
- `0x5cd500` SEND_PACKET20_5CD500 — was SWAT_FN_FN_5CD500 - PACKET_BEGIN(0x14) then CTOR_666550 finalize (tentative pattern)
- `0x5d43a0` CREATE_NODE_5D43A0 — was SWAT_FN_FN_5D43A0 - alloc 0x2c node fields param1/param2 (tentative pattern)
- `0x5d4f40` BITSET_SET1_5D4F40 — was SWAT_FN_FN_5D4F40 - **vec=1, flag byte=0, count u16=1 (tentative pattern)
- `0x5d5520` FIND_NONZERO_BACK_5D5520 — was SWAT_FN_FN_5D5520 - scan array backwards for nonzero (tentative pattern)
- `0x5d6f20` DTOR_667ED8_5D6F20 — was SWAT_FN_FN_5D6F20 - first vptr 667ed8 (tentative pattern)
- `0x5dc020` RELEASE_MEMBER_5DC020 — was SWAT_FN_FN_5DC020 - if flag byte+member: deleting vcall+8(1) (tentative pattern)
- `0x5e2cd0` CALL_PAIR_A_5E2CD0 — was SWAT_FN_FN_5E2CD0 - calls 61a0e0(1) + 6290d0 (tentative pattern)
- `0x5e2cf0` CALL_PAIR_B_5E2CF0 — was SWAT_FN_FN_5E2CF0 - calls 61a100(1) + 6290e0 (tentative pattern)
- `0x5e87a0` GATED_CALL_623510_5E87A0 — was SWAT_FN_FN_5E87A0 - if 42e340(): call 623510 (tentative pattern)
- `0x5e9c50` GET_PAIR_704_734_5E9C50 — was SWAT_FN_FN_5E9C50 - *p1=[this+0x704], *p2=[this+0x734] (tentative pattern)
- `0x5e9cc0` GET_BYTE_SEL_5E9CC0 — was SWAT_FN_FN_5E9CC0 - mode byte+0x9a8==2 ? byte+0x928 : byte+0x914 (tentative pattern)
- `0x5e9d00` VCALL_8F8_14_5E9D00 — was SWAT_FN_FN_5E9D00 - vcall slot+0x14 on member at this+0x8f8 (tentative pattern)
- `0x5ece10` VCALL50_5ECE10 — was SWAT_FN_FN_5ECE10 - vcall slot+0x50 on this (tentative pattern)
- `0x5f2d80` CALL_SEQ_5F2D80 — was SWAT_FN_FN_5F2D80 - 5ef500() then 476780(0) (tentative pattern)
- `0x5f2da0` NEG_VEC3_5F2DA0 — was SWAT_FN_FN_5F2DA0 - out = -this vec3 componentwise
- `0x5f7b20` WRAP_5F7B80_5F7B20 — was SWAT_FN_FN_5F7B20 - tail call 5f7b80
- `0x5fe130` CALL_SEQ_5FE130 — was SWAT_FN_FN_5FE130 - 5ef500() then 476f60(this+0x1c) (tentative pattern)
- `0x6013f0` IS_READY_6013F0 — was SWAT_FN_FN_6013F0 - flag bit 0x10 at +0x43c and byte +0x428 predicate (tentative pattern)
- `0x608350` SET_VPTRS_65E6CC_608350 — was SWAT_FN_FN_608350 - resets 5 subobject vptrs to LAB_65d56c, primary LAB_65e6cc (tentative pattern)
- `0x60eb90` SET_VPTRS_65E6CC_60EB90 — was SWAT_FN_FN_60EB90 - resets subobject vptrs to LAB_65d56c, primary LAB_65e6cc (tentative pattern)
- `0x610fe0` SET_VPTR_65D56C_610FE0 — was SWAT_FN_FN_610FE0 - sets [6] and *this to LAB_65d56c (tentative pattern)
- `0x612ac0` START_TUBE_612AC0 — was SWAT_FN_FN_612AC0 - 5ef500() then 4754e0(s_tube_start,0) (tentative pattern)
- `0x6168a0` SET_VPTR_65D56C_6168A0 — was SWAT_FN_FN_6168A0 - sets three vptrs to LAB_65d56c (tentative pattern)
- `0x6186e0` CALL_SEQ_6186E0 — was SWAT_FN_FN_6186E0 - 618c10() then 5ee590(1,0) (tentative pattern)
- `0x618ac0` GET_STR_618AC0 — was SWAT_FN_FN_618AC0 - returns string at *(this+0x5c)+4 fallback empty (tentative pattern)
- `0x618b00` GET_STR_IDX_618B00 — was SWAT_FN_FN_618B00 - indexed string at *(this+0x5c)+0x14+idx*4 fallback empty (tentative pattern)
- `0x618f60` HAS_ITEMS_618F60 — was SWAT_FN_FN_618F60 - *out=0; return short[this+0x14]>0 (tentative pattern)
- `0x619340` SET_VPTRS_65DCDC_619340 — was SWAT_FN_FN_619340 - primary vptr 65dcdc + LAB_65d56c secondaries (tentative pattern)
- `0x61a550` IS_DONE_61A550 — was SWAT_FN_FN_61A550 - return byte at (*(this+4)+0x40)==-1 (tentative pattern)
- `0x61a560` GET_STATE_BYTE_61A560 — was SWAT_FN_FN_61A560 - return byte at (*(this+4)+0x40) (tentative pattern)
- `0x622900` VCALL_IDX8_622900 — was SWAT_FN_FN_622900 - indexed member byte+0x1c slot+8(param) (tentative pattern)
- `0x623e10` VCALL44_623E10 — was SWAT_FN_FN_623E10 - indexed member slot+0x44 (tentative pattern)
- `0x623e20` VCALL50_623E20 — was SWAT_FN_FN_623E20 - indexed member slot+0x50 (tentative pattern)
- `0x623e30` VCALL5C_623E30 — was SWAT_FN_FN_623E30 - indexed member slot+0x5c (tentative pattern)
- `0x623e40` VCALL60_623E40 — was SWAT_FN_FN_623E40 - indexed member slot+0x60 (tentative pattern)
- `0x623e50` VCALL6C_623E50 — was SWAT_FN_FN_623E50 - indexed member slot+0x6c (tentative pattern)
- `0x623e60` VCALL70_623E60 — was SWAT_FN_FN_623E60 - indexed member slot+0x70 (tentative pattern)
- `0x623e70` VCALL7C_623E70 — was SWAT_FN_FN_623E70 - indexed member slot+0x7c (tentative pattern)
- `0x623e80` VCALL90_623E80 — was SWAT_FN_FN_623E80 - indexed member slot+0x90 (tentative pattern)
- `0x623f40` VCALL9C_623F40 — was SWAT_FN_FN_623F40 - indexed member slot+0x9c (tentative pattern)
- `0x629c3b` CRT_THROW_629C3B — was SWAT_FN_FN_629C3B - EH throw helper __CxxThrowException (tentative pattern)
- `0x629d84` CRT_EH_CTOR_AFCC_629D84 — was SWAT_FN_FN_629D84 - EH ctor tail vptr LAB_66afcc (tentative pattern)
- `0x629e6c` CRT_EH_CTOR_AFFC_629E6C — was SWAT_FN_FN_629E6C - EH ctor tail vptr LAB_66affc (tentative pattern)
- `0x629eae` REGISTER_403300_629EAE — was SWAT_FN_FN_629EAE - registers 403300 via 62a776 (tentative pattern)
- `0x629f04` EH_DISPATCH_A_629F04 — was SWAT_FN_FN_629F04 - EH jumptable dispatch fragment (tentative pattern)
- `0x629f0b` EH_DISPATCH_B_629F0B — was SWAT_FN_FN_629F0B - EH jumptable dispatch fragment (tentative pattern)
- `0x62a28e` SAVE_REGS_62A28E — was SWAT_FN_FN_62A28E - stores regs to DAT_6bd5f4/f8/fc (tentative pattern)
- `0x62a477` CRT_INIT_SEQ_62A477 — was SWAT_FN_FN_62A477 - CRT init sequence calls + DAT_741da0 store (tentative pattern)
- `0x62a87d` LEAVE_CRIT9_62A87D — was SWAT_FN_FN_62A87D - calls CRT_LEAVE_CRITICAL_SECTION(9)
- `0x62acf9` WRAP_62AD1B_62ACF9 — was SWAT_FN_FN_62ACF9 - wrapper to 62ad1b(param,0,0)
- `0x62adc0` ENTER_CRIT13_62ADC0 — was SWAT_FN_FN_62ADC0 - calls CRT_ENTER_CRITICAL_SECTION(0xd)
- `0x62add2` CALL_ALL_62ADD2 — was SWAT_FN_FN_62ADD2 - calls each nonnull fn ptr in array range
- `0x62c6c0` CRT_X87_SEQ_62C6C0 — was SWAT_FN_FN_62C6C0 - x87 double seq via 634488 + 62c6dd (tentative pattern)
- `0x62c900` CRT_X87_62C900 — was SWAT_FN_FN_62C900 - x87 pair via 62c922(ST1,ST0) (tentative pattern)
- `0x62d13c` LEAVE_CRIT9_62D13C — was SWAT_FN_FN_62D13C - calls CRT_LEAVE_CRITICAL_SECTION(9)
- `0x62d4ec` ADJUST_PTR_62D4EC — was SWAT_FN_FN_62D4EC - pointer adjust via header fields at -4 (tentative pattern)
- `0x62df50` CRT_X87_SEQ_62DF50 — was SWAT_FN_FN_62DF50 - x87 double seq via 634488 + 62df6d (tentative pattern)
- `0x62ecb0` CRT_INIT_OBJ_62ECB0 — was SWAT_FN_FN_62ECB0 - sets obj+0x50 table ptr and +0x14=1 (tentative pattern)
- `0x62f7ad` LEAVE_CRIT9_62F7AD — was SWAT_FN_FN_62F7AD - calls CRT_LEAVE_CRITICAL_SECTION(9)
- `0x632213` CRT_ERRNO_PTR_632213 — was SWAT_FN_FN_632213 - returns CRT_TLS_BLOCK+8 (errno ptr)
- `0x6322f3` CRT_FPU_HELPER_6322F3 — was SWAT_FN_FN_6322F3 - CRT FPU status-word helper fragment (tentative pattern)
- `0x632659` CRT_FRAG_632659 — was SWAT_FN_FN_632659 - CRT float fragment DAT_6bff00 (tentative pattern)
- `0x6343a0` CRT_F64_CONV_6343A0 — was SWAT_FN_FN_6343A0 - calls 6371b8 then converts ST0 to double (tentative pattern)
- `0x636314` WRAP_6361A8_636314 — was SWAT_FN_FN_636314 - wrapper to 6361a8(param1,param2,&DAT_6c04b8)

Ambiguous residue from pdj classification, named from REA heads (incl. 3 REA-refused this-adjust thunks named from rizin pd). CRT fragments at 0x62xxxx-0x63xxxx named by pattern.

## Batch 3C-28 — 33-64 placeholder sweep: pdj pattern classified

- `0x401fd0` DTOR_65D3AC_401FD0 — was SWAT_FN_FN_401FD0 - sets vptr 65D3AC + calls base/release (tentative pattern)
- `0x4022a0` WRAP_62A5A5_4022A0 — was SWAT_FN_FN_4022A0 - single call -> 62A5A5 (tentative pattern)
- `0x4030a0` DTOR_65D3F4_4030A0 — was SWAT_FN_FN_4030A0 - sets vptr 65D3F4 + calls base/release (tentative pattern)
- `0x409930` DTOR_65D4EC_409930 — was SWAT_FN_FN_409930 - sets vptr 65D4EC + calls base/release (tentative pattern)
- `0x4099e0` DTOR_65D4DC_4099E0 — was SWAT_FN_FN_4099E0 - sets vptr 65D4DC + calls base/release (tentative pattern)
- `0x40a980` DTOR_65D5C4_40A980 — was SWAT_FN_FN_40A980 - sets vptr 65D5C4 + calls base/release (tentative pattern)
- `0x40f770` DTOR_65D70C_40F770 — was SWAT_FN_FN_40F770 - sets vptr 65D70C + calls base/release (tentative pattern)
- `0x40f820` DTOR_65D6FC_40F820 — was SWAT_FN_FN_40F820 - sets vptr 65D6FC + calls base/release (tentative pattern)
- `0x411360` GATED_CALL_62B078_411360 — was SWAT_FN_FN_411360 - gated single call -> 62B078 (tentative pattern)
- `0x411390` GATED_CALL_62B18F_411390 — was SWAT_FN_FN_411390 - gated single call -> 62B18F (tentative pattern)
- `0x4113e0` GATED_CALL_62B44B_4113E0 — was SWAT_FN_FN_4113E0 - gated single call -> 62B44B (tentative pattern)
- `0x412640` DTOR_65D820_412640 — was SWAT_FN_FN_412640 - sets vptr 65D820 + calls base/release (tentative pattern)
- `0x4132d0` VCALL68_4132D0 — was SWAT_FN_FN_4132D0 - vcall [reg+0x68] (tentative pattern)
- `0x4251b0` VCALL50_4251B0 — was SWAT_FN_FN_4251B0 - vcall [reg+0x50] (tentative pattern)
- `0x426e10` DTOR_65E478_426E10 — was SWAT_FN_FN_426E10 - sets vptr 65E478 + calls base/release (tentative pattern)
- `0x4289b0` WRAP_460FA0_4289B0 — was SWAT_FN_FN_4289B0 - single call -> 460FA0 (tentative pattern)
- `0x42ae00` DTOR_65E4B0_42AE00 — was SWAT_FN_FN_42AE00 - sets vptr 65E4B0 + calls base/release (tentative pattern)
- `0x42aeb0` DTOR_65E4A0_42AEB0 — was SWAT_FN_FN_42AEB0 - sets vptr 65E4A0 + calls base/release (tentative pattern)
- `0x42bd80` DTOR_65E4D8_42BD80 — was SWAT_FN_FN_42BD80 - sets vptr 65E4D8 + calls base/release (tentative pattern)
- `0x42cf60` DTOR_65E500_42CF60 — was SWAT_FN_FN_42CF60 - sets vptr 65E500 + calls base/release (tentative pattern)
- `0x44e840` GATED_CALL_555D10_44E840 — was SWAT_FN_FN_44E840 - gated single call -> 555D10 (tentative pattern)
- `0x4713a0` WRAP_4711D0_4713A0 — was SWAT_FN_FN_4713A0 - single call -> 4711D0 (tentative pattern)
- `0x4713e0` WRAP_4711D0_4713E0 — was SWAT_FN_FN_4713E0 - single call -> 4711D0 (tentative pattern)
- `0x4717d0` WRAP_4711D0_4717D0 — was SWAT_FN_FN_4717D0 - single call -> 4711D0 (tentative pattern)
- `0x471810` WRAP_4711D0_471810 — was SWAT_FN_FN_471810 - single call -> 4711D0 (tentative pattern)
- `0x472d30` WRAP_4711D0_472D30 — was SWAT_FN_FN_472D30 - single call -> 4711D0 (tentative pattern)
- `0x472d70` WRAP_4711D0_472D70 — was SWAT_FN_FN_472D70 - single call -> 4711D0 (tentative pattern)
- `0x474460` WRAP_4711D0_474460 — was SWAT_FN_FN_474460 - single call -> 4711D0 (tentative pattern)
- `0x4744a0` WRAP_4711D0_4744A0 — was SWAT_FN_FN_4744A0 - single call -> 4711D0 (tentative pattern)
- `0x494d10` DTOR_660780_494D10 — was SWAT_FN_FN_494D10 - sets vptr 660780 + calls base/release (tentative pattern)
- `0x499990` VCALL68_499990 — was SWAT_FN_FN_499990 - vcall [reg+0x68] (tentative pattern)
- `0x49a180` DTOR_660A54_49A180 — was SWAT_FN_FN_49A180 - sets vptr 660A54 + calls base/release (tentative pattern)
- `0x49b5d0` GATED_CALL_5E9C50_49B5D0 — was SWAT_FN_FN_49B5D0 - gated single call -> 5E9C50 (tentative pattern)
- `0x4a83f0` DTOR_6613B0_4A83F0 — was SWAT_FN_FN_4A83F0 - sets vptr 6613B0 + calls base/release (tentative pattern)
- `0x4a84a0` DTOR_661378_4A84A0 — was SWAT_FN_FN_4A84A0 - sets vptr 661378 + calls base/release (tentative pattern)
- `0x4b5d30` GATED_CALL_4AAC90_4B5D30 — was SWAT_FN_FN_4B5D30 - gated single call -> 4AAC90 (tentative pattern)
- `0x4b6660` GATED_CALL_4251E0_4B6660 — was SWAT_FN_FN_4B6660 - gated single call -> 4251E0 (tentative pattern)
- `0x4b89b0` GATED_CALL_4B85B0_4B89B0 — was SWAT_FN_FN_4B89B0 - gated single call -> 4B85B0 (tentative pattern)
- `0x4b9330` GATED_CALL_55DA20_4B9330 — was SWAT_FN_FN_4B9330 - gated single call -> 55DA20 (tentative pattern)
- `0x4b9770` GATED_CALL_55DAB0_4B9770 — was SWAT_FN_FN_4B9770 - gated single call -> 55DAB0 (tentative pattern)
- `0x4d0820` DELETE_DTOR_62A4C7_4D0820 — was SWAT_FN_FN_4D0820 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x4da900` WRAP_4EA670_4DA900 — was SWAT_FN_FN_4DA900 - single call -> 4EA670 (tentative pattern)
- `0x517160` GATED_CALL_41D400_517160 — was SWAT_FN_FN_517160 - gated single call -> 41D400 (tentative pattern)
- `0x51c160` DELETE_DTOR_62A4C7_51C160 — was SWAT_FN_FN_51C160 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51ce80` DELETE_DTOR_62A4C7_51CE80 — was SWAT_FN_FN_51CE80 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51e180` DELETE_DTOR_62A4C7_51E180 — was SWAT_FN_FN_51E180 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51f5e0` VCALL2C_51F5E0 — was SWAT_FN_FN_51F5E0 - vcall [reg+0x2c] (tentative pattern)
- `0x521240` WRAP_5204B0_521240 — was SWAT_FN_FN_521240 - single call -> 5204B0 (tentative pattern)
- `0x534200` GATED_CALL_460FA0_534200 — was SWAT_FN_FN_534200 - gated single call -> 460FA0 (tentative pattern)
- `0x534730` GATED_CALL_42D860_534730 — was SWAT_FN_FN_534730 - gated single call -> 42D860 (tentative pattern)
- `0x537600` GATED_CALL_425070_537600 — was SWAT_FN_FN_537600 - gated single call -> 425070 (tentative pattern)
- `0x53ad00` WRAP_5381E0_53AD00 — was SWAT_FN_FN_53AD00 - single call -> 5381E0 (tentative pattern)
- `0x53b720` GATED_CALL_535440_53B720 — was SWAT_FN_FN_53B720 - gated single call -> 535440 (tentative pattern)
- `0x53f850` WRAP_536350_53F850 — was SWAT_FN_FN_53F850 - single call -> 536350 (tentative pattern)
- `0x542ca0` GATED_CALL_439340_542CA0 — was SWAT_FN_FN_542CA0 - gated single call -> 439340 (tentative pattern)
- `0x54b690` WRAP_536350_54B690 — was SWAT_FN_FN_54B690 - single call -> 536350 (tentative pattern)
- `0x54be20` GATED_CALL_55F410_54BE20 — was SWAT_FN_FN_54BE20 - gated single call -> 55F410 (tentative pattern)
- `0x54d920` WRAP_536350_54D920 — was SWAT_FN_FN_54D920 - single call -> 536350 (tentative pattern)
- `0x54e2b0` GATED_CALL_424FD0_54E2B0 — was SWAT_FN_FN_54E2B0 - gated single call -> 424FD0 (tentative pattern)
- `0x54e2f0` GATED_CALL_425020_54E2F0 — was SWAT_FN_FN_54E2F0 - gated single call -> 425020 (tentative pattern)
- `0x54e330` GATED_CALL_424F80_54E330 — was SWAT_FN_FN_54E330 - gated single call -> 424F80 (tentative pattern)
- `0x54ed60` WRAP_536350_54ED60 — was SWAT_FN_FN_54ED60 - single call -> 536350 (tentative pattern)
- `0x550fb0` WRAP_536350_550FB0 — was SWAT_FN_FN_550FB0 - single call -> 536350 (tentative pattern)
- `0x552580` WRAP_551930_552580 — was SWAT_FN_FN_552580 - single call -> 551930 (tentative pattern)
- `0x554220` GATED_CALL_44E7F0_554220 — was SWAT_FN_FN_554220 - gated single call -> 44E7F0 (tentative pattern)
- `0x554950` WRAP_536350_554950 — was SWAT_FN_FN_554950 - single call -> 536350 (tentative pattern)
- `0x556ec0` VCALL54_556EC0 — was SWAT_FN_FN_556EC0 - vcall [reg+0x54] (tentative pattern)
- `0x556fe0` GATED_CALL_559200_556FE0 — was SWAT_FN_FN_556FE0 - gated single call -> 559200 (tentative pattern)
- `0x55f590` WRAP_5686B0_55F590 — was SWAT_FN_FN_55F590 - single call -> 5686B0 (tentative pattern)
- `0x55f6d0` WRAP_5687F0_55F6D0 — was SWAT_FN_FN_55F6D0 - single call -> 5687F0 (tentative pattern)
- `0x55fc20` WRAP_559200_55FC20 — was SWAT_FN_FN_55FC20 - single call -> 559200 (tentative pattern)
- `0x568250` GATED_CALL_56B650_568250 — was SWAT_FN_FN_568250 - gated single call -> 56B650 (tentative pattern)
- `0x5687b0` VCALLC_5687B0 — was SWAT_FN_FN_5687B0 - vcall [reg+0xc] (tentative pattern)
- `0x5687f0` VCALLC_5687F0 — was SWAT_FN_FN_5687F0 - vcall [reg+0xc] (tentative pattern)
- `0x57a610` GATED_CALL_587A80_57A610 — was SWAT_FN_FN_57A610 - gated single call -> 587A80 (tentative pattern)
- `0x57bbd0` VCALLA0_57BBD0 — was SWAT_FN_FN_57BBD0 - vcall [reg+0xa0] (tentative pattern)
- `0x57bc10` VCALLA0_57BC10 — was SWAT_FN_FN_57BC10 - vcall [reg+0xa0] (tentative pattern)
- `0x57c4b0` VCALLC_57C4B0 — was SWAT_FN_FN_57C4B0 - vcall [reg+0xc] (tentative pattern)
- `0x57e800` GATED_CALL_5560A0_57E800 — was SWAT_FN_FN_57E800 - gated single call -> 5560A0 (tentative pattern)
- `0x583990` VCALLC_583990 — was SWAT_FN_FN_583990 - vcall [reg+0xc] (tentative pattern)
- `0x583a60` WRAP_555BD0_583A60 — was SWAT_FN_FN_583A60 - single call -> 555BD0 (tentative pattern)
- `0x59a570` VCALL10_59A570 — was SWAT_FN_FN_59A570 - vcall [reg+0x10] (tentative pattern)
- `0x59c630` VCALL20_59C630 — was SWAT_FN_FN_59C630 - vcall [reg+0x20] (tentative pattern)
- `0x59dcb0` GATED_CALL_62D225_59DCB0 — was SWAT_FN_FN_59DCB0 - gated single call -> 62D225 (tentative pattern)
- `0x5a2890` GATED_CALL_5D8E00_5A2890 — was SWAT_FN_FN_5A2890 - gated single call -> 5D8E00 (tentative pattern)
- `0x5a3cc0` GATED_CALL_62B94E_5A3CC0 — was SWAT_FN_FN_5A3CC0 - gated single call -> 62B94E (tentative pattern)
- `0x5a9110` WRAP_555A50_5A9110 — was SWAT_FN_FN_5A9110 - single call -> 555A50 (tentative pattern)
- `0x5a95f0` DELETE_DTOR_5B6760_5A95F0 — was SWAT_FN_FN_5A95F0 - deleting dtor -> 5B6760 + EM_FREE (tentative pattern)
- `0x5ab4c0` GATED_CALL_555A50_5AB4C0 — was SWAT_FN_FN_5AB4C0 - gated single call -> 555A50 (tentative pattern)
- `0x5ab810` DELETE_DTOR_5AB810_5AB810 — was SWAT_FN_FN_5AB810 - deleting dtor -> 5AB810 + EM_FREE (tentative pattern)

Size 33-64 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation, vptr-set dtors, single-call wrappers, gated calls, loop calls, vcall slots, getters/setters); bare names, tentative pattern comments.

## Batch 3C-29 — 33-64 placeholder sweep: pdj pattern classified

- `0x5abcc0` DELETE_DTOR_59FF00_5ABCC0 — was SWAT_FN_FN_5ABCC0 - deleting dtor -> 59FF00 + EM_FREE (tentative pattern)
- `0x5adf30` DELETE_DTOR_5ADF30_5ADF30 — was SWAT_FN_FN_5ADF30 - deleting dtor -> 5ADF30 + EM_FREE (tentative pattern)
- `0x5af2d0` VCALL18_5AF2D0 — was SWAT_FN_FN_5AF2D0 - vcall [reg+0x18] (tentative pattern)
- `0x5b3a00` GATED_CALL_5B9BB0_5B3A00 — was SWAT_FN_FN_5B3A00 - gated single call -> 5B9BB0 (tentative pattern)
- `0x5b41b0` GATED_CALL_5B6840_5B41B0 — was SWAT_FN_FN_5B41B0 - gated single call -> 5B6840 (tentative pattern)
- `0x5b6790` GATED_CALL_486050_5B6790 — was SWAT_FN_FN_5B6790 - gated single call -> 486050 (tentative pattern)
- `0x5b6ab0` GATED_CALL_5AF280_5B6AB0 — was SWAT_FN_FN_5B6AB0 - gated single call -> 5AF280 (tentative pattern)
- `0x5b6d00` DTOR_6667DC_5B6D00 — was SWAT_FN_FN_5B6D00 - sets vptr 6667DC + calls base/release (tentative pattern)
- `0x5b75d0` GATED_CALL_5B7310_5B75D0 — was SWAT_FN_FN_5B75D0 - gated single call -> 5B7310 (tentative pattern)
- `0x5b7e80` GATED_CALL_5B7E30_5B7E80 — was SWAT_FN_FN_5B7E80 - gated single call -> 5B7E30 (tentative pattern)
- `0x5b9b40` GATED_CALL_5B9B90_5B9B40 — was SWAT_FN_FN_5B9B40 - gated single call -> 5B9B90 (tentative pattern)
- `0x5bcd30` WRAP_5B6C20_5BCD30 — was SWAT_FN_FN_5BCD30 - single call -> 5B6C20 (tentative pattern)
- `0x5bdcc0` WRAP_5B0850_5BDCC0 — was SWAT_FN_FN_5BDCC0 - single call -> 5B0850 (tentative pattern)
- `0x5bf340` WRAP_5BF280_5BF340 — was SWAT_FN_FN_5BF340 - single call -> 5BF280 (tentative pattern)
- `0x5c0960` DELETE_DTOR_5D1710_5C0960 — was SWAT_FN_FN_5C0960 - deleting dtor -> 5D1710 + EM_FREE (tentative pattern)
- `0x5c0a30` GATED_CALL_555A50_5C0A30 — was SWAT_FN_FN_5C0A30 - gated single call -> 555A50 (tentative pattern)
- `0x5c15a0` GATED_CALL_5D1710_5C15A0 — was SWAT_FN_FN_5C15A0 - gated single call -> 5D1710 (tentative pattern)
- `0x5c15d0` GATED_CALL_5C2100_5C15D0 — was SWAT_FN_FN_5C15D0 - gated single call -> 5C2100 (tentative pattern)
- `0x5c2070` GATED_CALL_5C2100_5C2070 — was SWAT_FN_FN_5C2070 - gated single call -> 5C2100 (tentative pattern)
- `0x5c33b0` GATED_CALL_62A776_5C33B0 — was SWAT_FN_FN_5C33B0 - gated single call -> 62A776 (tentative pattern)
- `0x5c7630` GATED_CALL_5C6DA0_5C7630 — was SWAT_FN_FN_5C7630 - gated single call -> 5C6DA0 (tentative pattern)
- `0x5c7c20` WRAP_555A50_5C7C20 — was SWAT_FN_FN_5C7C20 - single call -> 555A50 (tentative pattern)
- `0x5c7e40` DELETE_DTOR_5C2C00_5C7E40 — was SWAT_FN_FN_5C7E40 - deleting dtor -> 5C2C00 + EM_FREE (tentative pattern)
- `0x5cd220` DTOR_666DB4_5CD220 — was SWAT_FN_FN_5CD220 - sets vptr 666DB4 + calls base/release (tentative pattern)
- `0x5cd320` GATED_CALL_5B0750_5CD320 — was SWAT_FN_FN_5CD320 - gated single call -> 5B0750 (tentative pattern)
- `0x5cfb10` WRAP_5CEA10_5CFB10 — was SWAT_FN_FN_5CFB10 - single call -> 5CEA10 (tentative pattern)
- `0x5d3200` DELETE_DTOR_5D3200_5D3200 — was SWAT_FN_FN_5D3200 - deleting dtor -> 5D3200 + EM_FREE (tentative pattern)
- `0x5d4bc0` GATED_CALL_5D4AE0_5D4BC0 — was SWAT_FN_FN_5D4BC0 - gated single call -> 5D4AE0 (tentative pattern)
- `0x5d56e0` WRAP_5D5230_5D56E0 — was SWAT_FN_FN_5D56E0 - single call -> 5D5230 (tentative pattern)
- `0x5dc9b0` GATED_CALL_4347C0_5DC9B0 — was SWAT_FN_FN_5DC9B0 - gated single call -> 4347C0 (tentative pattern)
- `0x5e2d10` GATED_CALL_6389E0_5E2D10 — was SWAT_FN_FN_5E2D10 - gated single call -> 6389E0 (tentative pattern)
- `0x5e37f0` GATED_CALL_61A1F0_5E37F0 — was SWAT_FN_FN_5E37F0 - gated single call -> 61A1F0 (tentative pattern)
- `0x5e9d80` GATED_CALL_471250_5E9D80 — was SWAT_FN_FN_5E9D80 - gated single call -> 471250 (tentative pattern)
- `0x5e9db0` GATED_CALL_471250_5E9DB0 — was SWAT_FN_FN_5E9DB0 - gated single call -> 471250 (tentative pattern)
- `0x5eaa00` GATED_CALL_471250_5EAA00 — was SWAT_FN_FN_5EAA00 - gated single call -> 471250 (tentative pattern)
- `0x5eb280` WRAP_46C770_5EB280 — was SWAT_FN_FN_5EB280 - single call -> 46C770 (tentative pattern)
- `0x5eb2b0` WRAP_46C260_5EB2B0 — was SWAT_FN_FN_5EB2B0 - single call -> 46C260 (tentative pattern)
- `0x5f06f0` VCALL2C_5F06F0 — was SWAT_FN_FN_5F06F0 - vcall [reg+0x2c] (tentative pattern)
- `0x5f3450` VCALL2C_5F3450 — was SWAT_FN_FN_5F3450 - vcall [reg+0x2c] (tentative pattern)
- `0x5f34a0` VCALL2C_5F34A0 — was SWAT_FN_FN_5F34A0 - vcall [reg+0x2c] (tentative pattern)
- `0x5f34f0` VCALL2C_5F34F0 — was SWAT_FN_FN_5F34F0 - vcall [reg+0x2c] (tentative pattern)
- `0x5f35b0` DTOR_65D56C_5F35B0 — was SWAT_FN_FN_5F35B0 - sets vptr 65D56C + calls base/release (tentative pattern)
- `0x5f4fd0` DELETE_DTOR_62A4C7_5F4FD0 — was SWAT_FN_FN_5F4FD0 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x5f9600` VCALL2C_5F9600 — was SWAT_FN_FN_5F9600 - vcall [reg+0x2c] (tentative pattern)
- `0x5f9e40` VCALL2C_5F9E40 — was SWAT_FN_FN_5F9E40 - vcall [reg+0x2c] (tentative pattern)
- `0x5fa9e0` VCALL2C_5FA9E0 — was SWAT_FN_FN_5FA9E0 - vcall [reg+0x2c] (tentative pattern)
- `0x5fb530` GATED_CALL_471250_5FB530 — was SWAT_FN_FN_5FB530 - gated single call -> 471250 (tentative pattern)
- `0x5fcd50` VCALLB8_5FCD50 — was SWAT_FN_FN_5FCD50 - vcall [reg+0xb8] (tentative pattern)
- `0x5ffa50` GATED_CALL_471250_5FFA50 — was SWAT_FN_FN_5FFA50 - gated single call -> 471250 (tentative pattern)
- `0x600de0` GATED_CALL_403300_600DE0 — was SWAT_FN_FN_600DE0 - gated single call -> 403300 (tentative pattern)
- `0x600e10` GATED_CALL_403300_600E10 — was SWAT_FN_FN_600E10 - gated single call -> 403300 (tentative pattern)
- `0x601370` GATED_CALL_403300_601370 — was SWAT_FN_FN_601370 - gated single call -> 403300 (tentative pattern)
- `0x601ac0` VCALL38_601AC0 — was SWAT_FN_FN_601AC0 - vcall [reg+0x38] (tentative pattern)
- `0x601b00` VCALL38_601B00 — was SWAT_FN_FN_601B00 - vcall [reg+0x38] (tentative pattern)
- `0x6047b0` GATED_CALL_471250_6047B0 — was SWAT_FN_FN_6047B0 - gated single call -> 471250 (tentative pattern)
- `0x6067c0` VCALL2C_6067C0 — was SWAT_FN_FN_6067C0 - vcall [reg+0x2c] (tentative pattern)
- `0x611f70` GATED_CALL_471250_611F70 — was SWAT_FN_FN_611F70 - gated single call -> 471250 (tentative pattern)
- `0x617500` DELETE_DTOR_62A4C7_617500 — was SWAT_FN_FN_617500 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x6183f0` SET_VPTR65DCDC_6183F0 — was SWAT_FN_FN_6183F0 - sets vptr 65DCDC (tentative pattern)
- `0x618660` GATED_CALL_434780_618660 — was SWAT_FN_FN_618660 - gated single call -> 434780 (tentative pattern)
- `0x6186a0` VCALLC_6186A0 — was SWAT_FN_FN_6186A0 - vcall [reg+0xc] (tentative pattern)
- `0x618a80` GATED_CALL_471250_618A80 — was SWAT_FN_FN_618A80 - gated single call -> 471250 (tentative pattern)
- `0x6193d0` VCALLC_6193D0 — was SWAT_FN_FN_6193D0 - vcall [reg+0xc] (tentative pattern)
- `0x619400` VCALLC_619400 — was SWAT_FN_FN_619400 - vcall [reg+0xc] (tentative pattern)
- `0x619ad0` VCALL1C_619AD0 — was SWAT_FN_FN_619AD0 - vcall [reg+0x1c] (tentative pattern)
- `0x619c80` GATED_CALL_434780_619C80 — was SWAT_FN_FN_619C80 - gated single call -> 434780 (tentative pattern)
- `0x61a1f0` WRAP_4024D0_61A1F0 — was SWAT_FN_FN_61A1F0 - single call -> 4024D0 (tentative pattern)
- `0x61dbb0` GATED_CALL_471250_61DBB0 — was SWAT_FN_FN_61DBB0 - gated single call -> 471250 (tentative pattern)
- `0x621de0` VCALL108_621DE0 — was SWAT_FN_FN_621DE0 - vcall [reg+0x108] (tentative pattern)
- `0x6228d0` VCALL20_6228D0 — was SWAT_FN_FN_6228D0 - vcall [reg+0x20] (tentative pattern)
- `0x626910` DTOR_66AED4_626910 — was SWAT_FN_FN_626910 - sets vptr 66AED4 + calls base/release (tentative pattern)
- `0x6270e0` SET_VPTR66AED4_6270E0 — was SWAT_FN_FN_6270E0 - sets vptr 66AED4 (tentative pattern)
- `0x6271a0` GATED_CALL_471250_6271A0 — was SWAT_FN_FN_6271A0 - gated single call -> 471250 (tentative pattern)
- `0x6274c0` GATED_CALL_471250_6274C0 — was SWAT_FN_FN_6274C0 - gated single call -> 471250 (tentative pattern)
- `0x627a90` SET_VPTR66AED4_627A90 — was SWAT_FN_FN_627A90 - sets vptr 66AED4 (tentative pattern)
- `0x628990` VCALL2C_628990 — was SWAT_FN_FN_628990 - vcall [reg+0x2c] (tentative pattern)
- `0x629b40` GATED_CALL_471250_629B40 — was SWAT_FN_FN_629B40 - gated single call -> 471250 (tentative pattern)
- `0x629feb` WRAP_62E3F5_629FEB — was SWAT_FN_FN_629FEB - single call -> 62E3F5 (tentative pattern)
- `0x62b976` GATED_CALL_62EF00_62B976 — was SWAT_FN_FN_62B976 - gated single call -> 62EF00 (tentative pattern)
- `0x62b99e` GATED_CALL_62EF00_62B99E — was SWAT_FN_FN_62B99E - gated single call -> 62EF00 (tentative pattern)
- `0x62d332` DTOR_66B108_62D332 — was SWAT_FN_FN_62D332 - sets vptr 66B108 + calls base/release (tentative pattern)
- `0x630256` GATED_CALL_62EF00_630256 — was SWAT_FN_FN_630256 - gated single call -> 62EF00 (tentative pattern)
- `0x631fdb` WRAP_631782_631FDB — was SWAT_FN_FN_631FDB - single call -> 631782 (tentative pattern)
- `0x632010` GATED_CALL_631FDB_632010 — was SWAT_FN_FN_632010 - gated single call -> 631FDB (tentative pattern)
- `0x632041` GATED_CALL_631FDB_632041 — was SWAT_FN_FN_632041 - gated single call -> 631FDB (tentative pattern)
- `0x633df3` GATED_CALL_62C7E8_633DF3 — was SWAT_FN_FN_633DF3 - gated single call -> 62C7E8 (tentative pattern)
- `0x636340` WRAP_63639A_636340 — was SWAT_FN_FN_636340 - single call -> 63639A (tentative pattern)
- `0x63636d` WRAP_63639A_63636D — was SWAT_FN_FN_63636D - single call -> 63639A (tentative pattern)
- `0x6369b4` WRAP_6369FF_6369B4 — was SWAT_FN_FN_6369B4 - single call -> 6369FF (tentative pattern)

Size 33-64 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation, vptr-set dtors, single-call wrappers, gated calls, loop calls, vcall slots, getters/setters); bare names, tentative pattern comments.

## Batch 3C-30 — 33-64 placeholder sweep: REA-head ambiguous residue

- `0x409640` DTOR_65D568_409640 — was SWAT_FN_FN_409640 - vptr 65d568 conditional EM_FREE member + self free if flag (tentative pattern)
- `0x40e360` TICK_FIELDS_40E360 — was SWAT_FN_FN_40E360 - IDLE_TICK on fields +0x30/+0x34 (tentative pattern)
- `0x411410` GET_FILE_SIZE_411410 — was SWAT_FN_FN_411410 - ftell save, fseek end, ftell, seek back (tentative pattern)
- `0x44ec50` INIT_65E38C_44EC50 — was SWAT_FN_FN_44EC50 - zero fields, [4]=0x800, vptr 65e38c (tentative pattern)
- `0x473ed0` PARSE3_FLOATS_473ED0 — was SWAT_FN_FN_473ED0 - release old +4, sscanf %f%f%f into +0x10/+0x14/+0x18, return ==3 (tentative pattern)
- `0x477b80` SET_TEXT_477B80 — was SWAT_FN_FN_477B80 - release old string +4, TEXT_SET param, return 1 (tentative pattern)
- `0x4842f0` RELEASE_STRING_4842F0 — was SWAT_FN_FN_4842F0 - refcount release string at +4, zero fields (tentative pattern)
- `0x496f70` DRAW_IF_SET_496F70 — was SWAT_FN_FN_496F70 - if [this+0x24]: draw 49ac70 + dispatch 55f410 (tentative pattern)
- `0x4b5850` TICK_COUNTER_4B5850 — was SWAT_FN_FN_4B5850 - timeGetTime gated counter inc/reset at +0x44/+0x48 (tentative pattern)
- `0x4c5590` SET_VPTRS_65D56C_4C5590 — was SWAT_FN_FN_4C5590 - resets 8 subobject vptrs to LAB_65d56c (tentative pattern)
- `0x515dd0` IS_ACTIVE_515DD0 — was SWAT_FN_FN_515DD0 - resolve via 4e6ef0/42ebd0, check byte +0x16c (tentative pattern)
- `0x516160` GET_TRIGGER_A_516160 — was SWAT_FN_FN_516160 - trigger lookup DAT_69723c via 4727b0/434780 (tentative pattern)
- `0x5161a0` GET_TRIGGER_B_5161A0 — was SWAT_FN_FN_5161A0 - trigger lookup s_trigger via 4727b0/434780 (tentative pattern)
- `0x51f610` DELETE_DTOR_VPTR_6632C8_51F610 — was SWAT_FN_FN_51F610 - vptr 6632c8 deleting-call member(3) + conditional self free
- `0x523aa0` GET_VALUE_523AA0 — was SWAT_FN_FN_523AA0 - resolve via 40fe80 x2 then vcall+4 (tentative pattern)
- `0x5344a0` SAME_ID_5344A0 — was SWAT_FN_FN_5344A0 - compare 43b400(param1)==43b400(param2) (tentative pattern)
- `0x536bc0` ATTACH_PARENT_536BC0 — was SWAT_FN_FN_536BC0 - remove old via 555f30, set +0x34=this, +0x38=so+0x70, push (tentative pattern)
- `0x537640` FIND_ORDER_537640 — was SWAT_FN_FN_537640 - search array for param1 before param2 ordering (tentative pattern)
- `0x5383d0` SET_STATE3_5383D0 — was SWAT_FN_FN_5383D0 - if +0xbc!=3: clear global if self, set +0xbc=3 (tentative pattern)
- `0x542940` CLEAR_RECORDS_542940 — was SWAT_FN_FN_542940 - loop 10 zeroing record fields stride (tentative pattern)
- `0x545520` RELEASE_TRIPLE_545520 — was SWAT_FN_FN_545520 - conditional 44ebe0 on fields +0x10/+0x14/+0x18 (tentative pattern)
- `0x546780` GATED_CALLS_546780 — was SWAT_FN_FN_546780 - if [this+0x24]: 54bf70 + 55dab0([this+0x74],0) (tentative pattern)
- `0x555390` SET_PASSWORD_FIELD_555390 — was SWAT_FN_FN_555390 - attach via 536bc0, strcmp txtPassword gate stores param (tentative pattern)
- `0x55a060` GET_RECORD_55A060 — was SWAT_FN_FN_55A060 - grid record get 3 dwords stride 0x2c/0xc (tentative pattern)
- `0x55d330` COPY_IF_FMT_55D330 — was SWAT_FN_FN_55D330 - copy-if-match 8 dwords guards on [1]/[3]/[7] (tentative pattern)
- `0x55f4b0` GET_DIMS_PAIR_55F4B0 — was SWAT_FN_FN_55F4B0 - out = GET_WIDTH_5686E0 + GET_HEIGHT_568710 (tentative pattern)
- `0x55f560` GET_PITCH_OUT_55F560 — was SWAT_FN_FN_55F560 - *out=GET_PITCH_568740 if out, then WRAP_56B160_568770 (tentative pattern)
- `0x55f5e0` CALL_PAIR_55F5E0 — was SWAT_FN_FN_55F5E0 - GET_SURFACE_5686B0 + 56b470 forwarded args (tentative pattern)
- `0x567240` SEQ_PUSH_REMOVE_567240 — was SWAT_FN_FN_567240 - 85cb0(); PUSH_BACK(param); REMOVE(param) (tentative pattern)
- `0x56e0d0` MAP_IDS_56E0D0 — was SWAT_FN_FN_56E0D0 - map ids via param1+4 table or 0 over +0x24 array (tentative pattern)
- `0x56fd40` SUM_PAIR_56FD40 — was SWAT_FN_FN_56FD40 - 582da0+83cf0 accumulate into *param1 (tentative pattern)
- `0x5736c0` GET_U16_IDX_5736C0 — was SWAT_FN_FN_5736C0 - return u16 at table+0x80+idx*0x82 or 0 (tentative pattern)
- `0x573f00` COMPOSE_MATRIX_573F00 — was SWAT_FN_FN_573F00 - INIT_MATRIX12 + 5873c0 compose copy fields (tentative pattern)
- `0x579060` GET_TRIPLE_90_94_8C_579060 — was SWAT_FN_FN_579060 - writes fields +0x90/+0x94/+0x8c to nonnull outs (tentative pattern)
- `0x57a2d0` SET_STATE3_57A2D0 — was SWAT_FN_FN_57A2D0 - state transition [0x240]=3 gated fields + vcall (tentative pattern)
- `0x583d50` SET_FIELDS6_583D50 — was SWAT_FN_FN_583D50 - stores 4 dwords + 2 u16 params into this (tentative pattern)
- `0x59d550` GET_GLOBALS_59D550 — was SWAT_FN_FN_59D550 - outs = DAT_6b20c0/c4/c8/30c8 globals (tentative pattern)
- `0x59dce0` LOAD_DIMS_59DCE0 — was SWAT_FN_FN_59DCE0 - u16 from 5b8dc0 + dword 5b8dd0 x2 into fields (tentative pattern)
- `0x5a13e0` RELEASE_STRING_5A13E0 — was SWAT_FN_FN_5A13E0 - refcount release string +4, zero fields (tentative pattern)
- `0x5a28c0` TIME_DIFF_5A28C0 — was SWAT_FN_FN_5A28C0 - gated time diff via CRT_TIME_62D225 (tentative pattern)
- `0x5a7ad0` GET_ADDREF_A4_5A7AD0 — was SWAT_FN_FN_5A7AD0 - out=[this+0xa4] addref or 0 (tentative pattern)
- `0x5abc30` CLEAR_TREE_5A9AC0_5ABC30 — was SWAT_FN_FN_5ABC30 - recursive tree clear cleanup 5a9ac0 (tentative pattern)
- `0x5abc70` CLEAR_TREE_5B6760_5ABC70 — was SWAT_FN_FN_5ABC70 - recursive tree clear cleanup RELEASE_REFCOUNT 5b6760 (tentative pattern)
- `0x5ac0e0` CLEAR_TREE_5CC2F0_5AC0E0 — was SWAT_FN_FN_5AC0E0 - recursive tree clear cleanup RELEASE_REF 5cc2f0 (tentative pattern)
- `0x5ac180` CLEAR_TREE_5A9B90_5AC180 — was SWAT_FN_FN_5AC180 - recursive tree clear cleanup 5a9b90 (tentative pattern)
- `0x5ac5a0` CLEAR_TREE_5A07D0_5AC5A0 — was SWAT_FN_FN_5AC5A0 - recursive tree clear cleanup 5a07d0 (tentative pattern)
- `0x5acc70` CLEAR_TREE_5A9C30_5ACC70 — was SWAT_FN_FN_5ACC70 - recursive tree clear cleanup 5a9c30 (tentative pattern)
- `0x5ad0f0` CLEAR_TREE_5A9CF0_5AD0F0 — was SWAT_FN_FN_5AD0F0 - recursive tree clear cleanup 5a9cf0 (tentative pattern)
- `0x5ae350` CLEAR_TREE_5CC2F0_5AE350 — was SWAT_FN_FN_5AE350 - recursive tree clear cleanup RELEASE_REF (tentative pattern)
- `0x5af280` DISPATCH_5AF280 — was SWAT_FN_FN_5AF280 - byte9c gate: 5b6800(1) else 5b7bc0(params) (tentative pattern)
- `0x5b1420` INIT_FROM_THIS_5B1420 — was SWAT_FN_FN_5B1420 - this>>24 byte at +4, zero fields (tentative pattern)
- `0x5b3e40` DISPATCH_5B3E40 — was SWAT_FN_FN_5B3E40 - if 5b31f0()==0: branch 5b3be0/5b3d40 (tentative pattern)
- `0x5b58a0` COPY_ADDREF_PAIR_5B58A0 — was SWAT_FN_FN_5B58A0 - copy pair, addref second (tentative pattern)
- `0x5b61c0` CLEAR_TREE_5CC2F0_5B61C0 — was SWAT_FN_FN_5B61C0 - recursive tree clear cleanup RELEASE_REF (tentative pattern)
- `0x5b6450` CLEAR_TREE_5B6760_5B6450 — was SWAT_FN_FN_5B6450 - recursive tree clear cleanup RELEASE_REFCOUNT (tentative pattern)
- `0x5b6490` FIND_LOWER_5B6490 — was SWAT_FN_FN_5B6490 - BST lower-bound walk on key [3] (tentative pattern)
- `0x5b8de0` GET_TYPED_5B8DE0 — was SWAT_FN_FN_5B8DE0 - dispatch byte/u16/dword getters by param 1/2/4 (tentative pattern)
- `0x5b9370` FORWARD_5B9370 — was SWAT_FN_FN_5B9370 - u=5b9130(p1); 5b93a0(u,p2,p3,p4) (tentative pattern)
- `0x5ba660` FIND_GE_5BA660 — was SWAT_FN_FN_5BA660 - BST find >= key walk (tentative pattern)
- `0x5ba6a0` COPY_ADDREF_B_5BA6A0 — was SWAT_FN_FN_5BA6A0 - first addrefd, second plain (tentative pattern)
- `0x5ba770` CLEAR_TREE_5B6760_5BA770 — was SWAT_FN_FN_5BA770 - recursive tree clear cleanup RELEASE_REFCOUNT (tentative pattern)
- `0x5ba9e0` FIND_LE_5BA9E0 — was SWAT_FN_FN_5BA9E0 - BST find <= key walk twin (tentative pattern)
- `0x5bad20` COPY_ADDREF1_5BAD20 — was SWAT_FN_FN_5BAD20 - second field addrefd (tentative pattern)
- `0x5bad60` COPY_ADDREF0_5BAD60 — was SWAT_FN_FN_5BAD60 - first field addrefd (tentative pattern)
- `0x5bf150` COMPARE_U16N_5BF150 — was SWAT_FN_FN_5BF150 - u16 memcmp-style compare (tentative pattern)
- `0x5bf280` SET_TRIPLE_98_5BF280 — was SWAT_FN_FN_5BF280 - stores fields +0x98/+0x9c/+0xa0 (tentative pattern)
- `0x5bf2b0` TIMER_MIN98_5BF2B0 — was SWAT_FN_FN_5BF2B0 - min(field+0x98, TIMER_REMAINING_5B6C20) (tentative pattern)
- `0x5bf2e0` TIMER_MIN9C_5BF2E0 — was SWAT_FN_FN_5BF2E0 - min(field+0x9c, TIMER_REMAINING) (tentative pattern)
- `0x5bf310` TIMER_MINA0_5BF310 — was SWAT_FN_FN_5BF310 - min(field+0xa0, TIMER_REMAINING) (tentative pattern)
- `0x5bf850` SET_CURRENT_5BF850 — was SWAT_FN_FN_5BF850 - current-id setter sentinel 0x186a4 flag byte+0xec (tentative pattern)
- `0x5bfbe0` CREATE_REGISTER_5BFBE0 — was SWAT_FN_FN_5BFBE0 - u=5b7600(p1,1); register 5b2a90(u,p2) (tentative pattern)
- `0x5c1360` COUNT_CAP_5C1360 — was SWAT_FN_FN_5C1360 - (capEnd-begin)/0x28 count (tentative pattern)
- `0x5c1390` COUNT_USED_5C1390 — was SWAT_FN_FN_5C1390 - (end-begin)/0x28 count (tentative pattern)
- `0x5c1af0` CLEAR_TREE_5C09A0_5C1AF0 — was SWAT_FN_FN_5C1AF0 - recursive tree clear cleanup 5c09a0 (tentative pattern)
- `0x5c1b30` CLEAR_TREE_5B6760_5C1B30 — was SWAT_FN_FN_5C1B30 - recursive tree clear cleanup RELEASE_REFCOUNT (tentative pattern)
- `0x5c7320` CHECK_TIMER_5C7320 — was SWAT_FN_FN_5C7320 - timer field check via 5c6e80 == 0x186dd (tentative pattern)
- `0x5c7e80` LIST_ERASE_5C7E80 — was SWAT_FN_FN_5C7E80 - unlink node, free, count--, return next (tentative pattern)
- `0x5c8360` CLEAR_TREE_5C6C40_5C8360 — was SWAT_FN_FN_5C8360 - recursive tree clear cleanup 5c6c40 (tentative pattern)
- `0x5ce900` SEND_PACKET2B_5CE900 — was SWAT_FN_FN_5CE900 - PACKET_BEGIN(0x2b)+APPEND_WORD field+finalize (tentative pattern)
- `0x5cfd10` SET_ADDREF_PAIR_5CFD10 — was SWAT_FN_FN_5CFD10 - u16 pair + addref second (tentative pattern)
- `0x5d06d0` CLEAR_TREE_5B6760_5D06D0 — was SWAT_FN_FN_5D06D0 - recursive tree clear cleanup RELEASE_REFCOUNT (tentative pattern)
- `0x5d07a0` CLEAR_TREE_5B6760_5D07A0 — was SWAT_FN_FN_5D07A0 - recursive tree clear twin (tentative pattern)
- `0x5d0a90` COPY_ADDREF_PAIR_5D0A90 — was SWAT_FN_FN_5D0A90 - u16 pair copy addref second (tentative pattern)
- `0x5d1710` RELEASE_STRING_5D1710 — was SWAT_FN_FN_5D1710 - refcount release string +8 zero fields (tentative pattern)
- `0x5d2df0` CLEAR_TREE_5D2340_5D2DF0 — was SWAT_FN_FN_5D2DF0 - recursive tree clear cleanup 5d2340 (tentative pattern)
- `0x5d3850` CLEAR_TREE_5D1710_5D3850 — was SWAT_FN_FN_5D3850 - recursive tree clear cleanup 5d1710 (tentative pattern)
- `0x5d4110` CLEAR_TREE_5D1750_5D4110 — was SWAT_FN_FN_5D4110 - recursive tree clear cleanup 5d1750 (tentative pattern)
- `0x5d4a70` BITSET_SET_5D4A70 — was SWAT_FN_FN_5D4A70 - set bit param2 in word array (tentative pattern)
- `0x5d4ab0` COPY_OR_MEMMOVE_5D4AB0 — was SWAT_FN_FN_5D4AB0 - copy n dwords, memmove when same base (tentative pattern)
- `0x5d4bf0` CLEAR_RANGE_5D4BF0 — was SWAT_FN_FN_5D4BF0 - bitset range clear via 5d4ae0 when count<param (tentative pattern)

Ambiguous residue from pdj classification, named from REA heads (field setters/getters, recursive tree-clear templates distinguished by cleanup target, CRT helpers in 0x62xxxx-0x63xxxx).

## Batch 3C-31 — 33-64 placeholder sweep: REA-head ambiguous residue

- `0x5d6760` ORDERED_CALL_5D6760 — was SWAT_FN_FN_5D6760 - compare 5d5690 then ordered 5d6620 (tentative pattern)
- `0x5dc100` MEMSET_5DC100 — was SWAT_FN_FN_5DC100 - fill param2 bytes with *param3, return dest
- `0x5e25b0` IS_RECENT_STATE3_5E25B0 — was SWAT_FN_FN_5E25B0 - state3 and global float delta <6.0 (tentative pattern)
- `0x5e3560` CMP_FLOAT_GLOBAL_5E3560 — was SWAT_FN_FN_5E3560 - compare field +0x9f4 vs global return 0/1/2 (tentative pattern)
- `0x5e8640` INIT_623700_5E8640 — was SWAT_FN_FN_5E8640 - 623700(byte+0x87c,this+0x880), zero fields (tentative pattern)
- `0x5e8760` DISPATCH_5E8760 — was SWAT_FN_FN_5E8760 - 42e340 gate: 622b80(0) vs 623350 (tentative pattern)
- `0x5e9d10` VCALL_8F8_8_5E9D10 — was SWAT_FN_FN_5E9D10 - vcall member+0x8f8 slot+8 with 4 params (tentative pattern)
- `0x5e9d40` VCALL_8F8_8B_5E9D40 — was SWAT_FN_FN_5E9D40 - vcall member+0x8f8 slot+8 with fields 704/734 (tentative pattern)
- `0x5ef9c0` VEC3_MUL_5EF9C0 — was SWAT_FN_FN_5EF9C0 - componentwise this vec3 * param2 vec3
- `0x5f0740` DELETE_DTOR_VPTR_668158_5F0740 — was SWAT_FN_FN_5F0740 - vptr 668158 deleting-call member(3) + self free if flag
- `0x5f07e0` DELETE_DTOR_VPTR_668150_5F07E0 — was SWAT_FN_FN_5F07E0 - vptr 668150 deleting-call member(3) + self free if flag
- `0x5f1050` RELEASE_RESET_5F1050 — was SWAT_FN_FN_5F1050 - error 403300, release [0x34], clear byte+0x40, 477e00 (tentative pattern)
- `0x5f3520` DELETE_DTOR_VPTR_668324_5F3520 — was SWAT_FN_FN_5F3520 - vptr 668324 deleting-call member(3) + self free if flag
- `0x5f36e0` DELETE_DTOR_VPTR_66831C_5F36E0 — was SWAT_FN_FN_5F36E0 - vptr 66831c deleting-call member(3)
- `0x5f3720` DELETE_DTOR_VPTR_668314_5F3720 — was SWAT_FN_FN_5F3720 - vptr 668314 deleting-call member(3)
- `0x5f37c0` LOOP_CALL_4711E0_5F37C0 — was SWAT_FN_FN_5F37C0 - loop count+8 calling 4711e0(params) (tentative pattern)
- `0x5f3dd0` RESET_5F3DD0 — was SWAT_FN_FN_5F3DD0 - 476e10, release [0x10], clear byte+0x1c (tentative pattern)
- `0x5f3f70` SYNC_FIELDS_5F3F70 — was SWAT_FN_FN_5F3F70 - 476f60 sync + copy +0x44 triple to +0x6c (tentative pattern)
- `0x5f44f0` SET_STATE2_5F44F0 — was SWAT_FN_FN_5F44F0 - release [0x14], zero [0x20], 5f4850(2) (tentative pattern)
- `0x5f64a0` DELETE_DTOR_VPTR_668510_5F64A0 — was SWAT_FN_FN_5F64A0 - vptr 668510 deleting-call member(3)
- `0x5f9670` DELETE_DTOR_VPTR_668794_5F9670 — was SWAT_FN_FN_5F9670 - vptr 668794 deleting-call member(3)
- `0x5f9710` DELETE_DTOR_VPTR_66878C_5F9710 — was SWAT_FN_FN_5F9710 - vptr 66878c deleting-call member(3)
- `0x5f97b0` DELETE_DTOR_VPTR_668784_5F97B0 — was SWAT_FN_FN_5F97B0 - vptr 668784 deleting-call member(3)
- `0x5f9850` LOOP_CALL_4711E0_5F9850 — was SWAT_FN_FN_5F9850 - loop count+8 calling 4711e0 (tentative pattern)
- `0x5f9e90` DELETE_DTOR_VPTR_6687F8_5F9E90 — was SWAT_FN_FN_5F9E90 - vptr 6687f8 deleting-call member(3)
- `0x5fa020` DELETE_DTOR_VPTR_6687F0_5FA020 — was SWAT_FN_FN_5FA020 - vptr 6687f0 deleting-call member(3)
- `0x5fa0c0` LOOP_CALL_4711E0_5FA0C0 — was SWAT_FN_FN_5FA0C0 - loop count+8 calling 4711e0 (tentative pattern)
- `0x5faa10` DELETE_DTOR_VPTR_66888C_5FAA10 — was SWAT_FN_FN_5FAA10 - vptr 66888c deleting-call member(3)
- `0x5ffee0` SET_TEXT_5FFEE0 — was SWAT_FN_FN_5FFEE0 - release [4] via 471250, TEXT_SET param (tentative pattern)
- `0x6011a0` RESET_STATE_6011A0 — was SWAT_FN_FN_6011A0 - state2 reset: error, release [0x41c], byte+0x428=0 (tentative pattern)
- `0x6011e0` RESET_STATE3_6011E0 — was SWAT_FN_FN_6011E0 - state3 reset twin (tentative pattern)
- `0x601220` SET_STATE3_601220 — was SWAT_FN_FN_601220 - state3 set twin (tentative pattern)
- `0x602610` SET_VIA_472640_602610 — was SWAT_FN_FN_602610 - release [4] then 472640(param) (tentative pattern)
- `0x602c30` STOP_AND_CLEAR_602C30 — was SWAT_FN_FN_602C30 - valid-gated wheel sound stop then HEAP_CLEAR(1) (tentative pattern)
- `0x603980` REMOVE_BY_ID_603980 — was SWAT_FN_FN_603980 - remove+free elems with [i+0x10]==param (tentative pattern)
- `0x603e20` RESET_IF_42E290_603E20 — was SWAT_FN_FN_603E20 - if 42e290: release [0x26c], clear byte+0x278 (tentative pattern)
- `0x6067f0` DELETE_DTOR_VPTR_669208_6067F0 — was SWAT_FN_FN_6067F0 - vptr 669208 deleting-call member(3) + self free if flag
- `0x609e40` SYNC_FIELDS_609E40 — was SWAT_FN_FN_609E40 - 5ef500 reset, release [0x4a4], copy vec3 +0x1c->+0x4b0 (tentative pattern)
- `0x60e2d0` SET_TEXT_TARGET_60E2D0 — was SWAT_FN_FN_60E2D0 - lookup s_Target, release [0x10], TEXT_SET (tentative pattern)
- `0x6153f0` CALL_42F330_6153F0 — was SWAT_FN_FN_6153F0 - 42f330(global,0,0,this+0xc) + 4347f0 (tentative pattern)
- `0x61a570` BROADCAST_VCALL8_61A570 — was SWAT_FN_FN_61A570 - vcall+8(param) on 5 member objects (tentative pattern)
- `0x61dd80` HEAP_REPLACEALL_61DD80 — was SWAT_FN_FN_61DD80 - HEAP_RESET(0) + HEAP_APPENDN twin of 56bb10 (tentative pattern)
- `0x61f200` RELEASE_AND_COPY_61F200 — was SWAT_FN_FN_61F200 - release [100], byte+0x70=[+0x84], 405940 (tentative pattern)
- `0x621e10` SET_FLAGS_621E10 — was SWAT_FN_FN_621E10 - releases + set bytes 1c/21 + vcall+0x108 (tentative pattern)
- `0x6247d0` LOOP_CALL_4711E0_6247D0 — was SWAT_FN_FN_6247D0 - loop count+8 calling 4711e0 (tentative pattern)
- `0x624890` DECAY_FIELD_624890 — was SWAT_FN_FN_624890 - [0x70] -= global*param2*param3 gated release (tentative pattern)
- `0x627110` SET_BIPED_SPINE_627110 — was SWAT_FN_FN_627110 - lookup s_Biped_spine, release [0x4c], store [0x58] (tentative pattern)
- `0x6289c0` DELETE_DTOR_VPTR_66AECC_6289C0 — was SWAT_FN_FN_6289C0 - vptr 66aecc deleting-call member(3) + self free if flag
- `0x629c58` CRT_EH_UNWIND_629C58 — was SWAT_FN_FN_629C58 - EH unwind body exception vptr 66afec (tentative pattern)
- `0x629d0e` CRT_EH_UNWIND_B_629D0E — was SWAT_FN_FN_629D0E - EH unwind twin (tentative pattern)
- `0x629d4b` CRT_THROW_629D4B — was SWAT_FN_FN_629D4B - init 629d84 + __CxxThrowException DAT_6923b8 (tentative pattern)
- `0x629df6` CRT_EH_UNWIND_C_629DF6 — was SWAT_FN_FN_629DF6 - EH unwind twin (tentative pattern)
- `0x629e33` CRT_THROW_629E33 — was SWAT_FN_FN_629E33 - init 629e6c + __CxxThrowException DAT_6924e0 (tentative pattern)
- `0x629ed0` EH_DISPATCH_C_629ED0 — was SWAT_FN_FN_629ED0 - pop ExceptionList + jumptable dispatch (tentative pattern)
- `0x62a48f` CRT_INIT_TABLE_62A48F — was SWAT_FN_FN_62A48F - fills float-conv table PTR_FUN_6bdc70 __cfltcvt/__fassign (tentative pattern)
- `0x62ab6a` LOCKED_CALL_62AB91_62AB6A — was SWAT_FN_FN_62AB6A - critsec 12 wrap call 62ab91 (tentative pattern)
- `0x62ac66` CRT_IS_DRIVE_VALID_62AC66 — was SWAT_FN_FN_62AC66 - GetDriveTypeA letter check (tentative pattern)
- `0x62accc` CRT_RUN_CTORS_62ACCC — was SWAT_FN_FN_62ACCC - calls init ptr + CALL_ALL ranges (tentative pattern)
- `0x62ae30` CRT_CHKSTK_62AE30 — was SWAT_FN_FN_62AE30 - stack probe loop by 0x1000 pages
- `0x62bc2e` CRT_SCAN_CORE_62BC2E — was SWAT_FN_FN_62BC2E - locked scan core via 633d66/63189a/633df3 (tentative pattern)
- `0x62bc6a` CRT_ASYNC_CALL_62BC6A — was SWAT_FN_FN_62BC6A - async state via 633f8d/633e1d (tentative pattern)
- `0x62bec0` CRT_STRCPY2_62BEC0 — was SWAT_FN_FN_62BEC0 - CRT string copy with locale table (tentative pattern)
- `0x62c30b` SWAP_BYTES_62C30B — was SWAT_FN_FN_62C30B - swap param3 bytes between buffers
- `0x62c470` CRT_STRCMP_LOCALE_62C470 — was SWAT_FN_FN_62C470 - locale-table byte compare (tentative pattern)
- `0x62c54e` CRT_WCSCMP_62C54E — was SWAT_FN_FN_62C54E - wide char compare loop -1/0/1 (tentative pattern)
- `0x62c78b` CRT_LOCKED_CALL_62C78B — was SWAT_FN_FN_62C78B - locked wrapper to 62c7ba (tentative pattern)
- `0x62c7ba` CRT_FERROR_LIKE_62C7BA — was SWAT_FN_FN_62C7BA - flush/error check via 62c7e8 + 63458c (tentative pattern)
- `0x62caf5` CRT_ROUND_CHECK_62CAF5 — was SWAT_FN_FN_62CAF5 - ROUND(ST0)==ST0 early return (tentative pattern)
- `0x62cc4a` CRT_ABORT_EXIT_62CC4A — was SWAT_FN_FN_62CC4A - 634ffd(param) then ExitProcess(0xff) (tentative pattern)
- `0x62d064` CRT_EXIT_CLEANUP_62D064 — was SWAT_FN_FN_62D064 - exit cleanup: shutdown ptr, TLS check, CloseHandle (tentative pattern)
- `0x62d1e0` CRT_TYPEINFO_DTOR_62D1E0 — was SWAT_FN_FN_62D1E0 - type_info vptr dtor critsec 0x1b locked free
- `0x62d301` CRT_LOCKED_FGETC_62D301 — was SWAT_FN_FN_62D301 - locked getc refill via 6334bd (tentative pattern)
- `0x62d791` CRT_PTR_ADJ_62D791 — was SWAT_FN_FN_62D791 - pointer adjust via param2 table (tentative pattern)
- `0x62d892` CRT_EXCEPTION_STR_CTOR_62D892 — was SWAT_FN_FN_62D892 - exception vptr 66b14c alloc+STRCPY message copy (tentative pattern)
- `0x62ebe9` CRT_PTR_ADJ_B_62EBE9 — was SWAT_FN_FN_62EBE9 - pointer adjust variant (tentative pattern)
- `0x62ef87` CRT_RET0_62EF87 — was SWAT_FN_FN_62EF87 - return 0 stub (IsProcessorFeaturePresent fallback)
- `0x62efc5` CRT_QUERY_CPU_FEAT_62EFC5 — was SWAT_FN_FN_62EFC5 - GetProcAddress IsProcessorFeaturePresent else fallback (tentative pattern)
- `0x62f3ef` CRT_STRMOVE_62F3EF — was SWAT_FN_FN_62F3EF - memmove string right by param2 offset (tentative pattern)
- `0x6302be` CRT_STRTOK_LOOP_6302BE — was SWAT_FN_FN_6302BE - token loop via 63028d + 62b976 (tentative pattern)
- `0x6302e2` CRT_GET_OS_BYTES_6302E2 — was SWAT_FN_FN_6302E2 - PE MZ header byte reads into param (tentative pattern)
- `0x6304fc` CRT_FIND_IN_TABLE_6304FC — was SWAT_FN_FN_6304FC - scan table stride 0x14 range match (tentative pattern)
- `0x6316c8` CRT_INIT_CRITSECS_6316C8 — was SWAT_FN_FN_6316C8 - InitializeCriticalSection x4 globals
- `0x634fc4` CRT_EXIT_SEQ_634FC4 — was SWAT_FN_FN_634FC4 - exit sequence 634ffd(0xfc)/ptr/634ffd(0xff) (tentative pattern)
- `0x635985` CRT_ONCE_INIT_B_635985 — was SWAT_FN_FN_635985 - critsec 0xb once-init DAT_7420b0 (tentative pattern)
- `0x635c3a` LOCKED_CALL_635C5B_635C3A — was SWAT_FN_FN_635C3A - critsec 0xb wrap call 635c5b (tentative pattern)
- `0x637570` CRT_STRCMP_LOCALE_B_637570 — was SWAT_FN_FN_637570 - locale-table byte compare twin (tentative pattern)
- `0x63891d` CRT_SET_ERRNO_RANGE_63891D — was SWAT_FN_FN_63891D - errno 0x21/0x22 by param range (tentative pattern)
- `0x63923d` CRT_STRDUP_63923D — was SWAT_FN_FN_63923D - strlen+malloc+CRT_STRCPY_6320B0
- `0x6392e3` CRT_OPEN_6392E3 — was SWAT_FN_FN_6392E3 - open via 6375ae(param,0x8002) read 63931a close (tentative pattern)

Ambiguous residue from pdj classification, named from REA heads (field setters/getters, recursive tree-clear templates distinguished by cleanup target, CRT helpers in 0x62xxxx-0x63xxxx).

## Batch 3C-32 — 65-128 placeholder sweep: pdj pattern classified

- `0x404450` DELETE_DTOR_555C80_404450 — was SWAT_FN_FN_404450 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x404590` DELETE_DTOR_555C80_404590 — was SWAT_FN_FN_404590 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x40a200` DELETE_DTOR_555C80_40A200 — was SWAT_FN_FN_40A200 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x40e8e0` DELETE_DTOR_555C80_40E8E0 — was SWAT_FN_FN_40E8E0 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x4112a0` GATED_CALL_560000_4112A0 — was SWAT_FN_FN_4112A0 - gated single call -> 560000 (tentative pattern)
- `0x4174d0` EH_CTOR_FFFFFFFFFFFFFFFF_4174D0 — was SWAT_FN_FN_4174D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4175b0` EH_CTOR_FFFFFFFFFFFFFFFF_4175B0 — was SWAT_FN_FN_4175B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417690` EH_CTOR_FFFFFFFFFFFFFFFF_417690 — was SWAT_FN_FN_417690 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417770` EH_CTOR_FFFFFFFFFFFFFFFF_417770 — was SWAT_FN_FN_417770 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417930` EH_CTOR_FFFFFFFFFFFFFFFF_417930 — was SWAT_FN_FN_417930 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417a10` EH_CTOR_FFFFFFFFFFFFFFFF_417A10 — was SWAT_FN_FN_417A10 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417af0` EH_CTOR_FFFFFFFFFFFFFFFF_417AF0 — was SWAT_FN_FN_417AF0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417bd0` EH_CTOR_FFFFFFFFFFFFFFFF_417BD0 — was SWAT_FN_FN_417BD0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417cb0` EH_CTOR_FFFFFFFFFFFFFFFF_417CB0 — was SWAT_FN_FN_417CB0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417e70` EH_CTOR_FFFFFFFFFFFFFFFF_417E70 — was SWAT_FN_FN_417E70 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x417f50` EH_CTOR_FFFFFFFFFFFFFFFF_417F50 — was SWAT_FN_FN_417F50 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418030` EH_CTOR_FFFFFFFFFFFFFFFF_418030 — was SWAT_FN_FN_418030 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418110` EH_CTOR_FFFFFFFFFFFFFFFF_418110 — was SWAT_FN_FN_418110 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4181f0` EH_CTOR_FFFFFFFFFFFFFFFF_4181F0 — was SWAT_FN_FN_4181F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4183b0` EH_CTOR_FFFFFFFFFFFFFFFF_4183B0 — was SWAT_FN_FN_4183B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418490` EH_CTOR_FFFFFFFFFFFFFFFF_418490 — was SWAT_FN_FN_418490 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418570` EH_CTOR_FFFFFFFFFFFFFFFF_418570 — was SWAT_FN_FN_418570 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418650` EH_CTOR_FFFFFFFFFFFFFFFF_418650 — was SWAT_FN_FN_418650 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418730` EH_CTOR_FFFFFFFFFFFFFFFF_418730 — was SWAT_FN_FN_418730 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4188f0` EH_CTOR_FFFFFFFFFFFFFFFF_4188F0 — was SWAT_FN_FN_4188F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4189d0` EH_CTOR_FFFFFFFFFFFFFFFF_4189D0 — was SWAT_FN_FN_4189D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418ab0` EH_CTOR_FFFFFFFFFFFFFFFF_418AB0 — was SWAT_FN_FN_418AB0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418b90` EH_CTOR_FFFFFFFFFFFFFFFF_418B90 — was SWAT_FN_FN_418B90 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418c70` EH_CTOR_FFFFFFFFFFFFFFFF_418C70 — was SWAT_FN_FN_418C70 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418e30` EH_CTOR_FFFFFFFFFFFFFFFF_418E30 — was SWAT_FN_FN_418E30 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418f10` EH_CTOR_FFFFFFFFFFFFFFFF_418F10 — was SWAT_FN_FN_418F10 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x418ff0` EH_CTOR_FFFFFFFFFFFFFFFF_418FF0 — was SWAT_FN_FN_418FF0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4190d0` EH_CTOR_FFFFFFFFFFFFFFFF_4190D0 — was SWAT_FN_FN_4190D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4191b0` EH_CTOR_FFFFFFFFFFFFFFFF_4191B0 — was SWAT_FN_FN_4191B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419370` EH_CTOR_FFFFFFFFFFFFFFFF_419370 — was SWAT_FN_FN_419370 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419450` EH_CTOR_FFFFFFFFFFFFFFFF_419450 — was SWAT_FN_FN_419450 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419530` EH_CTOR_FFFFFFFFFFFFFFFF_419530 — was SWAT_FN_FN_419530 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419610` EH_CTOR_FFFFFFFFFFFFFFFF_419610 — was SWAT_FN_FN_419610 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4196f0` EH_CTOR_FFFFFFFFFFFFFFFF_4196F0 — was SWAT_FN_FN_4196F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4198b0` EH_CTOR_FFFFFFFFFFFFFFFF_4198B0 — was SWAT_FN_FN_4198B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419990` EH_CTOR_FFFFFFFFFFFFFFFF_419990 — was SWAT_FN_FN_419990 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419a70` EH_CTOR_FFFFFFFFFFFFFFFF_419A70 — was SWAT_FN_FN_419A70 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419b50` EH_CTOR_FFFFFFFFFFFFFFFF_419B50 — was SWAT_FN_FN_419B50 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419c30` EH_CTOR_FFFFFFFFFFFFFFFF_419C30 — was SWAT_FN_FN_419C30 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419df0` EH_CTOR_FFFFFFFFFFFFFFFF_419DF0 — was SWAT_FN_FN_419DF0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419ed0` EH_CTOR_FFFFFFFFFFFFFFFF_419ED0 — was SWAT_FN_FN_419ED0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x419fb0` EH_CTOR_FFFFFFFFFFFFFFFF_419FB0 — was SWAT_FN_FN_419FB0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a090` EH_CTOR_FFFFFFFFFFFFFFFF_41A090 — was SWAT_FN_FN_41A090 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a170` EH_CTOR_FFFFFFFFFFFFFFFF_41A170 — was SWAT_FN_FN_41A170 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a330` EH_CTOR_FFFFFFFFFFFFFFFF_41A330 — was SWAT_FN_FN_41A330 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a410` EH_CTOR_FFFFFFFFFFFFFFFF_41A410 — was SWAT_FN_FN_41A410 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a5d0` EH_CTOR_FFFFFFFFFFFFFFFF_41A5D0 — was SWAT_FN_FN_41A5D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a6b0` EH_CTOR_FFFFFFFFFFFFFFFF_41A6B0 — was SWAT_FN_FN_41A6B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a870` EH_CTOR_FFFFFFFFFFFFFFFF_41A870 — was SWAT_FN_FN_41A870 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x41a9b0` DTOR_65DC00_41A9B0 — was SWAT_FN_FN_41A9B0 - sets vptr 65DC00 + calls base/release (tentative pattern)
- `0x41ab70` DTOR_65DDB4_41AB70 — was SWAT_FN_FN_41AB70 - sets vptr 65DDB4 + calls base/release (tentative pattern)
- `0x41ac70` DTOR_65DE8C_41AC70 — was SWAT_FN_FN_41AC70 - sets vptr 65DE8C + calls base/release (tentative pattern)
- `0x41ad50` DTOR_65DF68_41AD50 — was SWAT_FN_FN_41AD50 - sets vptr 65DF68 + calls base/release (tentative pattern)
- `0x41ae30` DTOR_65E044_41AE30 — was SWAT_FN_FN_41AE30 - sets vptr 65E044 + calls base/release (tentative pattern)
- `0x41f650` VCALL40_41F650 — was SWAT_FN_FN_41F650 - vcall [reg+0x40] (tentative pattern)
- `0x425880` DELETE_DTOR_555C80_425880 — was SWAT_FN_FN_425880 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x427250` DELETE_DTOR_555C80_427250 — was SWAT_FN_FN_427250 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x427e00` DELETE_DTOR_555C80_427E00 — was SWAT_FN_FN_427E00 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x42bf80` DELETE_DTOR_4312C0_42BF80 — was SWAT_FN_FN_42BF80 - deleting dtor -> 4312C0 + EM_FREE (tentative pattern)
- `0x42d010` EH_CTOR_FFFFFFFFFFFFFFFF_42D010 — was SWAT_FN_FN_42D010 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x44e5d0` EH_CTOR_FFFFFFFFFFFFFFFF_44E5D0 — was SWAT_FN_FN_44E5D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x44e680` DTOR_65ECC8_44E680 — was SWAT_FN_FN_44E680 - sets vptr 65ECC8 + calls base/release (tentative pattern)
- `0x44eef0` DTOR_65ED24_44EEF0 — was SWAT_FN_FN_44EEF0 - sets vptr 65ED24 + calls base/release (tentative pattern)
- `0x44ef60` DELETE_DTOR_44F330_44EF60 — was SWAT_FN_FN_44EF60 - deleting dtor -> 44F330 + EM_FREE (tentative pattern)
- `0x474b00` WRAP_4711D0_474B00 — was SWAT_FN_FN_474B00 - single call -> 4711D0 (tentative pattern)
- `0x474b80` WRAP_4711D0_474B80 — was SWAT_FN_FN_474B80 - single call -> 4711D0 (tentative pattern)
- `0x4761c0` VCALL18_4761C0 — was SWAT_FN_FN_4761C0 - vcall [reg+0x18] (tentative pattern)
- `0x477d20` VCALL14_477D20 — was SWAT_FN_FN_477D20 - vcall [reg+0x14] (tentative pattern)
- `0x477d70` VCALL18_477D70 — was SWAT_FN_FN_477D70 - vcall [reg+0x18] (tentative pattern)
- `0x484570` DTOR_65FB5C_484570 — was SWAT_FN_FN_484570 - sets vptr 65FB5C + calls base/release (tentative pattern)
- `0x4845d0` DTOR_65FB54_4845D0 — was SWAT_FN_FN_4845D0 - sets vptr 65FB54 + calls base/release (tentative pattern)
- `0x484650` DTOR_65FAA0_484650 — was SWAT_FN_FN_484650 - sets vptr 65FAA0 + calls base/release (tentative pattern)
- `0x484730` DTOR_65FAD0_484730 — was SWAT_FN_FN_484730 - sets vptr 65FAD0 + calls base/release (tentative pattern)
- `0x484840` DELETE_DTOR_460F90_484840 — was SWAT_FN_FN_484840 - deleting dtor -> 460F90 + EM_FREE (tentative pattern)
- `0x494c70` DELETE_DTOR_555C80_494C70 — was SWAT_FN_FN_494C70 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x498ce0` DELETE_DTOR_555C80_498CE0 — was SWAT_FN_FN_498CE0 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x498d60` DELETE_DTOR_555C80_498D60 — was SWAT_FN_FN_498D60 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x4999c0` VCALL60_4999C0 — was SWAT_FN_FN_4999C0 - vcall [reg+0x60] (tentative pattern)
- `0x4a1b70` GATED_CALL_4A1D40_4A1B70 — was SWAT_FN_FN_4A1B70 - gated single call -> 4A1D40 (tentative pattern)
- `0x4a2180` DELETE_DTOR_555C80_4A2180 — was SWAT_FN_FN_4A2180 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x4a3160` DELETE_DTOR_555C80_4A3160 — was SWAT_FN_FN_4A3160 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x4b62f0` EH_CTOR_FFFFFFFFFFFFFFFF_4B62F0 — was SWAT_FN_FN_4B62F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4b7670` EH_CTOR_FFFFFFFFFFFFFFFF_4B7670 — was SWAT_FN_FN_4B7670 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4d93b0` EH_CTOR_FFFFFFFFFFFFFFFF_4D93B0 — was SWAT_FN_FN_4D93B0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4dabc0` CALL_THEN_CHECK514_4EA670_4DABC0 — was SWAT_FN_FN_4DABC0 - call 4EA670 then check field +0x514 (tentative pattern)
- `0x4e94a0` GATED_CALL_42E340_4E94A0 — was SWAT_FN_FN_4E94A0 - gated single call -> 42E340 (tentative pattern)
- `0x4eae60` GATED_CALL_5E56B0_4EAE60 — was SWAT_FN_FN_4EAE60 - gated single call -> 5E56B0 (tentative pattern)
- `0x4f04e0` EH_CTOR_FFFFFFFFFFFFFFFF_4F04E0 — was SWAT_FN_FN_4F04E0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4f0780` EH_CTOR_FFFFFFFFFFFFFFFF_4F0780 — was SWAT_FN_FN_4F0780 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x4f2f60` GATED_CALL_503D20_4F2F60 — was SWAT_FN_FN_4F2F60 - gated single call -> 503D20 (tentative pattern)
- `0x4f2fd0` EH_CTOR_FFFFFFFFFFFFFFFF_4F2FD0 — was SWAT_FN_FN_4F2FD0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5055c0` EH_CTOR_FFFFFFFFFFFFFFFF_5055C0 — was SWAT_FN_FN_5055C0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x512660` GATED_CALL_42E340_512660 — was SWAT_FN_FN_512660 - gated single call -> 42E340 (tentative pattern)
- `0x51a090` DTOR_663120_51A090 — was SWAT_FN_FN_51A090 - sets vptr 663120 + calls base/release (tentative pattern)
- `0x51b200` EH_CTOR_FFFFFFFFFFFFFFFF_51B200 — was SWAT_FN_FN_51B200 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x51b440` EH_CTOR_FFFFFFFFFFFFFFFF_51B440 — was SWAT_FN_FN_51B440 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x51c1d0` DELETE_DTOR_62A4C7_51C1D0 — was SWAT_FN_FN_51C1D0 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51c830` GATED_CALL_4777F0_51C830 — was SWAT_FN_FN_51C830 - gated single call -> 4777F0 (tentative pattern)
- `0x51cf30` DELETE_DTOR_62A4C7_51CF30 — was SWAT_FN_FN_51CF30 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51d080` EH_CTOR_FFFFFFFFFFFFFFFF_51D080 — was SWAT_FN_FN_51D080 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x51dd10` GATED_CALL_4777F0_51DD10 — was SWAT_FN_FN_51DD10 - gated single call -> 4777F0 (tentative pattern)
- `0x51e240` DELETE_DTOR_62A4C7_51E240 — was SWAT_FN_FN_51E240 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x51e3a0` DTOR_663278_51E3A0 — was SWAT_FN_FN_51E3A0 - sets vptr 663278 + calls base/release (tentative pattern)
- `0x51e420` DTOR_66328C_51E420 — was SWAT_FN_FN_51E420 - sets vptr 66328C + calls base/release (tentative pattern)
- `0x51e530` DTOR_6632A0_51E530 — was SWAT_FN_FN_51E530 - sets vptr 6632A0 + calls base/release (tentative pattern)
- `0x51fd00` VCALL20_51FD00 — was SWAT_FN_FN_51FD00 - vcall [reg+0x20] (tentative pattern)
- `0x5224d0` DTOR_66363C_5224D0 — was SWAT_FN_FN_5224D0 - sets vptr 66363C + calls base/release (tentative pattern)
- `0x523070` DTOR_6637AC_523070 — was SWAT_FN_FN_523070 - sets vptr 6637AC + calls base/release (tentative pattern)
- `0x526a00` GATED_CALL_62AB18_526A00 — was SWAT_FN_FN_526A00 - gated single call -> 62AB18 (tentative pattern)
- `0x536520` GATED_CALL_54BE10_536520 — was SWAT_FN_FN_536520 - gated single call -> 54BE10 (tentative pattern)
- `0x536590` VCALL60_536590 — was SWAT_FN_FN_536590 - vcall [reg+0x60] (tentative pattern)
- `0x536660` VCALL40_536660 — was SWAT_FN_FN_536660 - vcall [reg+0x40] (tentative pattern)
- `0x536910` GATED_CALL_54BE60_536910 — was SWAT_FN_FN_536910 - gated single call -> 54BE60 (tentative pattern)
- `0x537590` GATED_CALL_556070_537590 — was SWAT_FN_FN_537590 - gated single call -> 556070 (tentative pattern)
- `0x538190` GATED_CALL_535440_538190 — was SWAT_FN_FN_538190 - gated single call -> 535440 (tentative pattern)
- `0x53aca0` GATED_CALL_535440_53ACA0 — was SWAT_FN_FN_53ACA0 - gated single call -> 535440 (tentative pattern)
- `0x53b400` GATED_CALL_534E10_53B400 — was SWAT_FN_FN_53B400 - gated single call -> 534E10 (tentative pattern)
- `0x53b450` GATED_CALL_534E80_53B450 — was SWAT_FN_FN_53B450 - gated single call -> 534E80 (tentative pattern)
- `0x53b4a0` GATED_CALL_534F00_53B4A0 — was SWAT_FN_FN_53B4A0 - gated single call -> 534F00 (tentative pattern)
- `0x53b4f0` GATED_CALL_534F50_53B4F0 — was SWAT_FN_FN_53B4F0 - gated single call -> 534F50 (tentative pattern)
- `0x53b540` GATED_CALL_535010_53B540 — was SWAT_FN_FN_53B540 - gated single call -> 535010 (tentative pattern)
- `0x53b590` GATED_CALL_535070_53B590 — was SWAT_FN_FN_53B590 - gated single call -> 535070 (tentative pattern)
- `0x53b5e0` GATED_CALL_5350B0_53B5E0 — was SWAT_FN_FN_53B5E0 - gated single call -> 5350B0 (tentative pattern)
- `0x53b630` GATED_CALL_406300_53B630 — was SWAT_FN_FN_53B630 - gated single call -> 406300 (tentative pattern)
- `0x53b680` GATED_CALL_406300_53B680 — was SWAT_FN_FN_53B680 - gated single call -> 406300 (tentative pattern)
- `0x53b6d0` GATED_CALL_5350F0_53B6D0 — was SWAT_FN_FN_53B6D0 - gated single call -> 5350F0 (tentative pattern)
- `0x53b750` GATED_CALL_5354F0_53B750 — was SWAT_FN_FN_53B750 - gated single call -> 5354F0 (tentative pattern)
- `0x53c0a0` GATED_CALL_535A90_53C0A0 — was SWAT_FN_FN_53C0A0 - gated single call -> 535A90 (tentative pattern)
- `0x53dd00` VCALL8C_53DD00 — was SWAT_FN_FN_53DD00 - vcall [reg+0x8c] (tentative pattern)
- `0x545d60` LOOP_CALL_42D830_545D60 — was SWAT_FN_FN_545D60 - loop with call -> 42D830 (tentative pattern)
- `0x545db0` DTOR_664570_545DB0 — was SWAT_FN_FN_545DB0 - sets vptr 664570 + calls base/release (tentative pattern)
- `0x547c80` EH_CTOR_FFFFFFFFFFFFFFFF_547C80 — was SWAT_FN_FN_547C80 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x54b740` DTOR_65D568_54B740 — was SWAT_FN_FN_54B740 - sets vptr 65D568 + calls base/release (tentative pattern)
- `0x54c190` GATED_CALL_555F30_54C190 — was SWAT_FN_FN_54C190 - gated single call -> 555F30 (tentative pattern)
- `0x54e630` DTOR_664CF8_54E630 — was SWAT_FN_FN_54E630 - sets vptr 664CF8 + calls base/release (tentative pattern)
- `0x54f1d0` VCALL18_54F1D0 — was SWAT_FN_FN_54F1D0 - vcall [reg+0x18] (tentative pattern)
- `0x54f220` DTOR_664E28_54F220 — was SWAT_FN_FN_54F220 - sets vptr 664E28 + calls base/release (tentative pattern)
- `0x54f350` DTOR_65D568_54F350 — was SWAT_FN_FN_54F350 - sets vptr 65D568 + calls base/release (tentative pattern)
- `0x54f670` DTOR_664EC0_54F670 — was SWAT_FN_FN_54F670 - sets vptr 664EC0 + calls base/release (tentative pattern)
- `0x5502d0` DTOR_664F58_5502D0 — was SWAT_FN_FN_5502D0 - sets vptr 664F58 + calls base/release (tentative pattern)
- `0x550dd0` GATED_CALL_54ECA0_550DD0 — was SWAT_FN_FN_550DD0 - gated single call -> 54ECA0 (tentative pattern)
- `0x550e50` LOOP_CALL_42D830_550E50 — was SWAT_FN_FN_550E50 - loop with call -> 42D830 (tentative pattern)
- `0x551030` DTOR_65D568_551030 — was SWAT_FN_FN_551030 - sets vptr 65D568 + calls base/release (tentative pattern)
- `0x551320` DTOR_665088_551320 — was SWAT_FN_FN_551320 - sets vptr 665088 + calls base/release (tentative pattern)
- `0x551ae0` LOOP_CALL_460FA0_551AE0 — was SWAT_FN_FN_551AE0 - loop with call -> 460FA0 (tentative pattern)
- `0x552de0` DTOR_665268_552DE0 — was SWAT_FN_FN_552DE0 - sets vptr 665268 + calls base/release (tentative pattern)
- `0x553560` DTOR_665308_553560 — was SWAT_FN_FN_553560 - sets vptr 665308 + calls base/release (tentative pattern)
- `0x553e80` DTOR_6653A8_553E80 — was SWAT_FN_FN_553E80 - sets vptr 6653A8 + calls base/release (tentative pattern)
- `0x554bd0` DTOR_6654E4_554BD0 — was SWAT_FN_FN_554BD0 - sets vptr 6654E4 + calls base/release (tentative pattern)
- `0x5553d0` DTOR_65D568_5553D0 — was SWAT_FN_FN_5553D0 - sets vptr 65D568 + calls base/release (tentative pattern)
- `0x556b80` DELETE_DTOR_555A50_556B80 — was SWAT_FN_FN_556B80 - deleting dtor -> 555A50 + EM_FREE (tentative pattern)
- `0x556bd0` DELETE_DTOR_555A50_556BD0 — was SWAT_FN_FN_556BD0 - deleting dtor -> 555A50 + EM_FREE (tentative pattern)
- `0x556c40` DELETE_DTOR_555A50_556C40 — was SWAT_FN_FN_556C40 - deleting dtor -> 555A50 + EM_FREE (tentative pattern)
- `0x556df0` GATED_CALL_556E70_556DF0 — was SWAT_FN_FN_556DF0 - gated single call -> 556E70 (tentative pattern)
- `0x5574f0` DELETE_DTOR_62AB18_5574F0 — was SWAT_FN_FN_5574F0 - deleting dtor -> 62AB18 + EM_FREE (tentative pattern)
- `0x559910` DELETE_DTOR_62A4C7_559910 — was SWAT_FN_FN_559910 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x55a1c0` VCALLC_55A1C0 — was SWAT_FN_FN_55A1C0 - vcall [reg+0xc] (tentative pattern)
- `0x55a780` VCALL1C_55A780 — was SWAT_FN_FN_55A780 - vcall [reg+0x1c] (tentative pattern)
- `0x55aaf0` VCALL1C_55AAF0 — was SWAT_FN_FN_55AAF0 - vcall [reg+0x1c] (tentative pattern)
- `0x55aba0` GATED_CALL_579060_55ABA0 — was SWAT_FN_FN_55ABA0 - gated single call -> 579060 (tentative pattern)
- `0x560190` GATED_CALL_555A50_560190 — was SWAT_FN_FN_560190 - gated single call -> 555A50 (tentative pattern)
- `0x5601f0` GATED_CALL_555A50_5601F0 — was SWAT_FN_FN_5601F0 - gated single call -> 555A50 (tentative pattern)
- `0x560700` VCALL14_560700 — was SWAT_FN_FN_560700 - vcall [reg+0x14] (tentative pattern)
- `0x566520` VCALLC_566520 — was SWAT_FN_FN_566520 - vcall [reg+0xc] (tentative pattern)
- `0x568280` GATED_CALL_56B440_568280 — was SWAT_FN_FN_568280 - gated single call -> 56B440 (tentative pattern)
- `0x5684e0` GATED_CALL_56B1F0_5684E0 — was SWAT_FN_FN_5684E0 - gated single call -> 56B1F0 (tentative pattern)
- `0x568540` GATED_CALL_56B3C0_568540 — was SWAT_FN_FN_568540 - gated single call -> 56B3C0 (tentative pattern)
- `0x568830` VCALLC_568830 — was SWAT_FN_FN_568830 - vcall [reg+0xc] (tentative pattern)
- `0x56ad80` DELETE_DTOR_555A50_56AD80 — was SWAT_FN_FN_56AD80 - deleting dtor -> 555A50 + EM_FREE (tentative pattern)
- `0x56afa0` GATED_CALL_559100_56AFA0 — was SWAT_FN_FN_56AFA0 - gated single call -> 559100 (tentative pattern)
- `0x56b010` DTOR_665968_56B010 — was SWAT_FN_FN_56B010 - sets vptr 665968 + calls base/release (tentative pattern)
- `0x56b0c0` GATED_CALL_559100_56B0C0 — was SWAT_FN_FN_56B0C0 - gated single call -> 559100 (tentative pattern)
- `0x56b3c0` VCALL14_56B3C0 — was SWAT_FN_FN_56B3C0 - vcall [reg+0x14] (tentative pattern)
- `0x56b550` VCALL14_56B550 — was SWAT_FN_FN_56B550 - vcall [reg+0x14] (tentative pattern)
- `0x56cd10` VCALLC_56CD10 — was SWAT_FN_FN_56CD10 - vcall [reg+0xc] (tentative pattern)
- `0x56e3f0` VCALL14_56E3F0 — was SWAT_FN_FN_56E3F0 - vcall [reg+0x14] (tentative pattern)
- `0x56e510` GATED_CALL_583CF0_56E510 — was SWAT_FN_FN_56E510 - gated single call -> 583CF0 (tentative pattern)
- `0x56e7e0` DELETE_DTOR_555C80_56E7E0 — was SWAT_FN_FN_56E7E0 - deleting dtor -> 555C80 + EM_FREE (tentative pattern)
- `0x5717f0` GATED_CALL_583F10_5717F0 — was SWAT_FN_FN_5717F0 - gated single call -> 583F10 (tentative pattern)
- `0x572040` SET_VPTR665A10_572040 — was SWAT_FN_FN_572040 - sets vptr 665A10 (tentative pattern)
- `0x5783e0` GATED_CALL_6389E0_5783E0 — was SWAT_FN_FN_5783E0 - gated single call -> 6389E0 (tentative pattern)
- `0x578440` GATED_CALL_6389E0_578440 — was SWAT_FN_FN_578440 - gated single call -> 6389E0 (tentative pattern)
- `0x5784a0` GATED_CALL_6389E0_5784A0 — was SWAT_FN_FN_5784A0 - gated single call -> 6389E0 (tentative pattern)
- `0x57bd60` VCALLC_57BD60 — was SWAT_FN_FN_57BD60 - vcall [reg+0xc] (tentative pattern)
- `0x57cdf0` GATED_CALL_560000_57CDF0 — was SWAT_FN_FN_57CDF0 - gated single call -> 560000 (tentative pattern)
- `0x580a70` WRAP_580AC0_580A70 — was SWAT_FN_FN_580A70 - single call -> 580AC0 (tentative pattern)
- `0x582f20` GATED_CALL_56D370_582F20 — was SWAT_FN_FN_582F20 - gated single call -> 56D370 (tentative pattern)
- `0x5839c0` VCALLC_5839C0 — was SWAT_FN_FN_5839C0 - vcall [reg+0xc] (tentative pattern)

Size 65-128 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation, vptr-set dtors, SEH EH-ctor family, gated/single calls, loop calls, vcall slots); bare names, tentative pattern comments.

## Batch 3C-33 — 65-128 placeholder sweep: pdj pattern classified

- `0x583b30` GATED_CALL_56E1F0_583B30 — was SWAT_FN_FN_583B30 - gated single call -> 56E1F0 (tentative pattern)
- `0x583cf0` GATED_CALL_583CF0_583CF0 — was SWAT_FN_FN_583CF0 - gated single call -> 583CF0 (tentative pattern)
- `0x584f00` GATED_CALL_559100_584F00 — was SWAT_FN_FN_584F00 - gated single call -> 559100 (tentative pattern)
- `0x585d60` VCALL3C_585D60 — was SWAT_FN_FN_585D60 - vcall [reg+0x3c] (tentative pattern)
- `0x585dd0` VCALL40_585DD0 — was SWAT_FN_FN_585DD0 - vcall [reg+0x40] (tentative pattern)
- `0x5861e0` WRAP_56B070_5861E0 — was SWAT_FN_FN_5861E0 - single call -> 56B070 (tentative pattern)
- `0x59af50` GATED_CALL_59B670_59AF50 — was SWAT_FN_FN_59AF50 - gated single call -> 59B670 (tentative pattern)
- `0x59afa0` GATED_CALL_59C490_59AFA0 — was SWAT_FN_FN_59AFA0 - gated single call -> 59C490 (tentative pattern)
- `0x59b670` GATED_CALL_59CE20_59B670 — was SWAT_FN_FN_59B670 - gated single call -> 59CE20 (tentative pattern)
- `0x59dc40` GATED_CALL_5D9B00_59DC40 — was SWAT_FN_FN_59DC40 - gated single call -> 5D9B00 (tentative pattern)
- `0x5a2c50` GATED_CALL_59DC40_5A2C50 — was SWAT_FN_FN_5A2C50 - gated single call -> 59DC40 (tentative pattern)
- `0x5a61b0` DTOR_666484_5A61B0 — was SWAT_FN_FN_5A61B0 - sets vptr 666484 + calls base/release (tentative pattern)
- `0x5a7e90` DTOR_666534_5A7E90 — was SWAT_FN_FN_5A7E90 - sets vptr 666534 + calls base/release (tentative pattern)
- `0x5a8400` GATED_CALL_5B6610_5A8400 — was SWAT_FN_FN_5A8400 - gated single call -> 5B6610 (tentative pattern)
- `0x5a8ae0` GATED_CALL_555A50_5A8AE0 — was SWAT_FN_FN_5A8AE0 - gated single call -> 555A50 (tentative pattern)
- `0x5a8bd0` SET_VPTR6665D0_5A8BD0 — was SWAT_FN_FN_5A8BD0 - sets vptr 6665D0 (tentative pattern)
- `0x5a90b0` DELETE_DTOR_5D1710_5A90B0 — was SWAT_FN_FN_5A90B0 - deleting dtor -> 5D1710 + EM_FREE (tentative pattern)
- `0x5a9140` DELETE_DTOR_59FF00_5A9140 — was SWAT_FN_FN_5A9140 - deleting dtor -> 59FF00 + EM_FREE (tentative pattern)
- `0x5a9590` DELETE_DTOR_5B6760_5A9590 — was SWAT_FN_FN_5A9590 - deleting dtor -> 5B6760 + EM_FREE (tentative pattern)
- `0x5a9950` SET_VPTR6665FC_5A9950 — was SWAT_FN_FN_5A9950 - sets vptr 6665FC (tentative pattern)
- `0x5a9a60` DELETE_DTOR_484A40_5A9A60 — was SWAT_FN_FN_5A9A60 - deleting dtor -> 484A40 + EM_FREE (tentative pattern)
- `0x5a9b30` DELETE_DTOR_5CC2F0_5A9B30 — was SWAT_FN_FN_5A9B30 - deleting dtor -> 5CC2F0 + EM_FREE (tentative pattern)
- `0x5a9f30` SET_VPTR66647C_5A9F30 — was SWAT_FN_FN_5A9F30 - sets vptr 66647C (tentative pattern)
- `0x5aa270` GATED_CALL_629B70_5AA270 — was SWAT_FN_FN_5AA270 - gated single call -> 629B70 (tentative pattern)
- `0x5aa960` DELETE_DTOR_5D1710_5AA960 — was SWAT_FN_FN_5AA960 - deleting dtor -> 5D1710 + EM_FREE (tentative pattern)
- `0x5ab460` DELETE_DTOR_5B6760_5AB460 — was SWAT_FN_FN_5AB460 - deleting dtor -> 5B6760 + EM_FREE (tentative pattern)
- `0x5af080` VCALL24_5AF080 — was SWAT_FN_FN_5AF080 - vcall [reg+0x24] (tentative pattern)
- `0x5af120` VCALL20_5AF120 — was SWAT_FN_FN_5AF120 - vcall [reg+0x20] (tentative pattern)
- `0x5af4d0` EH_CTOR_FFFFFFFFFFFFFFFF_5AF4D0 — was SWAT_FN_FN_5AF4D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5af910` GATED_CALL_5AF8E0_5AF910 — was SWAT_FN_FN_5AF910 - gated single call -> 5AF8E0 (tentative pattern)
- `0x5b0750` GATED_CALL_5B0690_5B0750 — was SWAT_FN_FN_5B0750 - gated single call -> 5B0690 (tentative pattern)
- `0x5b07d0` GATED_CALL_5B0690_5B07D0 — was SWAT_FN_FN_5B07D0 - gated single call -> 5B0690 (tentative pattern)
- `0x5b0870` EH_CTOR_FFFFFFFFFFFFFFFF_5B0870 — was SWAT_FN_FN_5B0870 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5b1450` WRAP_5B1AA0_5B1450 — was SWAT_FN_FN_5B1450 - single call -> 5B1AA0 (tentative pattern)
- `0x5b14b0` WRAP_5B1650_5B14B0 — was SWAT_FN_FN_5B14B0 - single call -> 5B1650 (tentative pattern)
- `0x5b15f0` WRAP_5B1BA0_5B15F0 — was SWAT_FN_FN_5B15F0 - single call -> 5B1BA0 (tentative pattern)
- `0x5b2160` EH_CTOR_FFFFFFFFFFFFFFFF_5B2160 — was SWAT_FN_FN_5B2160 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5b27e0` GATED_CALL_5B6610_5B27E0 — was SWAT_FN_FN_5B27E0 - gated single call -> 5B6610 (tentative pattern)
- `0x5b3060` EH_CTOR_FFFFFFFFFFFFFFFF_5B3060 — was SWAT_FN_FN_5B3060 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5b3490` GATED_CALL_5B6610_5B3490 — was SWAT_FN_FN_5B3490 - gated single call -> 5B6610 (tentative pattern)
- `0x5b3700` EH_CTOR_FFFFFFFFFFFFFFFF_5B3700 — was SWAT_FN_FN_5B3700 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5b3fc0` GATED_CALL_5AF810_5B3FC0 — was SWAT_FN_FN_5B3FC0 - gated single call -> 5AF810 (tentative pattern)
- `0x5b4090` VCALLC_5B4090 — was SWAT_FN_FN_5B4090 - vcall [reg+0xc] (tentative pattern)
- `0x5b58f0` DELETE_DTOR_555A50_5B58F0 — was SWAT_FN_FN_5B58F0 - deleting dtor -> 555A50 + EM_FREE (tentative pattern)
- `0x5b65a0` DTOR_66647C_5B65A0 — was SWAT_FN_FN_5B65A0 - sets vptr 66647C + calls base/release (tentative pattern)
- `0x5b6610` EH_CTOR_FFFFFFFFFFFFFFFF_5B6610 — was SWAT_FN_FN_5B6610 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5b7730` SET_VPTR66647C_5B7730 — was SWAT_FN_FN_5B7730 - sets vptr 66647C (tentative pattern)
- `0x5b7c50` GATED_CALL_5B6790_5B7C50 — was SWAT_FN_FN_5B7C50 - gated single call -> 5B6790 (tentative pattern)
- `0x5bea50` GATED_CALL_5B2ED0_5BEA50 — was SWAT_FN_FN_5BEA50 - gated single call -> 5B2ED0 (tentative pattern)
- `0x5bf370` EH_CTOR_FFFFFFFFFFFFFFFF_5BF370 — was SWAT_FN_FN_5BF370 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c0d00` DELETE_DTOR_5CC2F0_5C0D00 — was SWAT_FN_FN_5C0D00 - deleting dtor -> 5CC2F0 + EM_FREE (tentative pattern)
- `0x5c6fd0` DTOR_666900_5C6FD0 — was SWAT_FN_FN_5C6FD0 - sets vptr 666900 + calls base/release (tentative pattern)
- `0x5c7bc0` DELETE_DTOR_5C2C00_5C7BC0 — was SWAT_FN_FN_5C7BC0 - deleting dtor -> 5C2C00 + EM_FREE (tentative pattern)
- `0x5c7c50` DELETE_DTOR_4037C0_5C7C50 — was SWAT_FN_FN_5C7C50 - deleting dtor -> 4037C0 + EM_FREE (tentative pattern)
- `0x5c83a0` GATED_CALL_4659B0_5C83A0 — was SWAT_FN_FN_5C83A0 - gated single call -> 4659B0 (tentative pattern)
- `0x5c85a0` DTOR_66647C_5C85A0 — was SWAT_FN_FN_5C85A0 - sets vptr 66647C + calls base/release (tentative pattern)
- `0x5c8660` SET_VPTR66647C_5C8660 — was SWAT_FN_FN_5C8660 - sets vptr 66647C (tentative pattern)
- `0x5c9470` EH_CTOR_FFFFFFFFFFFFFFFF_5C9470 — was SWAT_FN_FN_5C9470 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c96d0` EH_CTOR_FFFFFFFFFFFFFFFF_5C96D0 — was SWAT_FN_FN_5C96D0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c9780` EH_CTOR_FFFFFFFFFFFFFFFF_5C9780 — was SWAT_FN_FN_5C9780 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c9b90` EH_CTOR_FFFFFFFFFFFFFFFF_5C9B90 — was SWAT_FN_FN_5C9B90 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c9d20` EH_CTOR_FFFFFFFFFFFFFFFF_5C9D20 — was SWAT_FN_FN_5C9D20 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5c9dd0` EH_CTOR_FFFFFFFFFFFFFFFF_5C9DD0 — was SWAT_FN_FN_5C9DD0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ca040` EH_CTOR_FFFFFFFFFFFFFFFF_5CA040 — was SWAT_FN_FN_5CA040 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ca0f0` EH_CTOR_FFFFFFFFFFFFFFFF_5CA0F0 — was SWAT_FN_FN_5CA0F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ca280` EH_CTOR_FFFFFFFFFFFFFFFF_5CA280 — was SWAT_FN_FN_5CA280 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ca330` EH_CTOR_FFFFFFFFFFFFFFFF_5CA330 — was SWAT_FN_FN_5CA330 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cb130` EH_CTOR_FFFFFFFFFFFFFFFF_5CB130 — was SWAT_FN_FN_5CB130 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cb8f0` EH_CTOR_FFFFFFFFFFFFFFFF_5CB8F0 — was SWAT_FN_FN_5CB8F0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cbaa0` EH_CTOR_FFFFFFFFFFFFFFFF_5CBAA0 — was SWAT_FN_FN_5CBAA0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cc920` DTOR_666D60_5CC920 — was SWAT_FN_FN_5CC920 - sets vptr 666D60 + calls base/release (tentative pattern)
- `0x5ccb00` DTOR_666D7C_5CCB00 — was SWAT_FN_FN_5CCB00 - sets vptr 666D7C + calls base/release (tentative pattern)
- `0x5ccfc0` DTOR_666D98_5CCFC0 — was SWAT_FN_FN_5CCFC0 - sets vptr 666D98 + calls base/release (tentative pattern)
- `0x5cd8a0` DTOR_66697C_5CD8A0 — was SWAT_FN_FN_5CD8A0 - sets vptr 66697C + calls base/release (tentative pattern)
- `0x5cddb0` EH_CTOR_FFFFFFFFFFFFFFFF_5CDDB0 — was SWAT_FN_FN_5CDDB0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ce990` DTOR_666DEC_5CE990 — was SWAT_FN_FN_5CE990 - sets vptr 666DEC + calls base/release (tentative pattern)
- `0x5cea10` EH_CTOR_FFFFFFFFFFFFFFFF_5CEA10 — was SWAT_FN_FN_5CEA10 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cf380` EH_CTOR_FFFFFFFFFFFFFFFF_5CF380 — was SWAT_FN_FN_5CF380 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5cfd50` DELETE_DTOR_5CC2F0_5CFD50 — was SWAT_FN_FN_5CFD50 - deleting dtor -> 5CC2F0 + EM_FREE (tentative pattern)
- `0x5d4ae0` GATED_CALL_555A50_5D4AE0 — was SWAT_FN_FN_5D4AE0 - gated single call -> 555A50 (tentative pattern)
- `0x5d51d0` GATED_CALL_62DEE0_5D51D0 — was SWAT_FN_FN_5D51D0 - gated single call -> 62DEE0 (tentative pattern)
- `0x5d5910` GATED_CALL_5D4BF0_5D5910 — was SWAT_FN_FN_5D5910 - gated single call -> 5D4BF0 (tentative pattern)
- `0x5d5be0` DELETE_DTOR_62D919_5D5BE0 — was SWAT_FN_FN_5D5BE0 - deleting dtor -> 62D919 + EM_FREE (tentative pattern)
- `0x5d7040` EH_CTOR_FFFFFFFFFFFFFFFF_5D7040 — was SWAT_FN_FN_5D7040 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5d7160` EH_CTOR_FFFFFFFFFFFFFFFF_5D7160 — was SWAT_FN_FN_5D7160 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5d71e0` EH_CTOR_FFFFFFFFFFFFFFFF_5D71E0 — was SWAT_FN_FN_5D71E0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5d7260` EH_CTOR_FFFFFFFFFFFFFFFF_5D7260 — was SWAT_FN_FN_5D7260 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5d72e0` EH_CTOR_FFFFFFFFFFFFFFFF_5D72E0 — was SWAT_FN_FN_5D72E0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5d73c0` EH_CTOR_FFFFFFFFFFFFFFFF_5D73C0 — was SWAT_FN_FN_5D73C0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5da770` WRAP_5DA7C0_5DA770 — was SWAT_FN_FN_5DA770 - single call -> 5DA7C0 (tentative pattern)
- `0x5e1330` WRAP_460FA0_5E1330 — was SWAT_FN_FN_5E1330 - single call -> 460FA0 (tentative pattern)
- `0x5e1dd0` EH_CTOR_FFFFFFFFFFFFFFFF_5E1DD0 — was SWAT_FN_FN_5E1DD0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5e2e50` VCALL10_5E2E50 — was SWAT_FN_FN_5E2E50 - vcall [reg+0x10] (tentative pattern)
- `0x5e3430` GATED_CALL_471250_5E3430 — was SWAT_FN_FN_5E3430 - gated single call -> 471250 (tentative pattern)
- `0x5e3500` GATED_CALL_471250_5E3500 — was SWAT_FN_FN_5E3500 - gated single call -> 471250 (tentative pattern)
- `0x5ea130` VCALL24_5EA130 — was SWAT_FN_FN_5EA130 - vcall [reg+0x24] (tentative pattern)
- `0x5ea190` EH_CTOR_FFFFFFFFFFFFFFFF_5EA190 — was SWAT_FN_FN_5EA190 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5eb200` EH_CTOR_FFFFFFFFFFFFFFFF_5EB200 — was SWAT_FN_FN_5EB200 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5ec690` DTOR_668034_5EC690 — was SWAT_FN_FN_5EC690 - sets vptr 668034 + calls base/release (tentative pattern)
- `0x5f1200` DTOR_6681B8_5F1200 — was SWAT_FN_FN_5F1200 - sets vptr 6681B8 + calls base/release (tentative pattern)
- `0x5f3fb0` GATED_CALL_471250_5F3FB0 — was SWAT_FN_FN_5F3FB0 - gated single call -> 471250 (tentative pattern)
- `0x5f5040` DELETE_DTOR_62A4C7_5F5040 — was SWAT_FN_FN_5F5040 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x5f5090` EH_CTOR_FFFFFFFFFFFFFFFF_5F5090 — was SWAT_FN_FN_5F5090 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5f5ac0` DTOR_668510_5F5AC0 — was SWAT_FN_FN_5F5AC0 - sets vptr 668510 + calls base/release (tentative pattern)
- `0x5f66d0` DTOR_668518_5F66D0 — was SWAT_FN_FN_5F66D0 - sets vptr 668518 + calls base/release (tentative pattern)
- `0x5fa360` SET_VPTR66883C_5FA360 — was SWAT_FN_FN_5FA360 - sets vptr 66883C (tentative pattern)
- `0x5faaa0` EH_CTOR_FFFFFFFFFFFFFFFF_5FAAA0 — was SWAT_FN_FN_5FAAA0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x5feaa0` EH_CTOR_FFFFFFFFFFFFFFFF_5FEAA0 — was SWAT_FN_FN_5FEAA0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x600e40` VCALLB8_600E40 — was SWAT_FN_FN_600E40 - vcall [reg+0xb8] (tentative pattern)
- `0x601f40` VCALLC8_601F40 — was SWAT_FN_FN_601F40 - vcall [reg+0xc8] (tentative pattern)
- `0x602400` DTOR_668DF4_602400 — was SWAT_FN_FN_602400 - sets vptr 668DF4 + calls base/release (tentative pattern)
- `0x6024d0` VCALLB8_6024D0 — was SWAT_FN_FN_6024D0 - vcall [reg+0xb8] (tentative pattern)
- `0x602730` DTOR_668EBC_602730 — was SWAT_FN_FN_602730 - sets vptr 668EBC + calls base/release (tentative pattern)
- `0x6039c0` DTOR_668EBC_6039C0 — was SWAT_FN_FN_6039C0 - sets vptr 668EBC + calls base/release (tentative pattern)
- `0x603a20` DTOR_668F14_603A20 — was SWAT_FN_FN_603A20 - sets vptr 668F14 + calls base/release (tentative pattern)
- `0x603c20` DTOR_668F1C_603C20 — was SWAT_FN_FN_603C20 - sets vptr 668F1C + calls base/release (tentative pattern)
- `0x605c90` DTOR_669168_605C90 — was SWAT_FN_FN_605C90 - sets vptr 669168 + calls base/release (tentative pattern)
- `0x606480` SET_VPTR6691B8_606480 — was SWAT_FN_FN_606480 - sets vptr 6691B8 (tentative pattern)
- `0x606c80` EH_CTOR_FFFFFFFFFFFFFFFF_606C80 — was SWAT_FN_FN_606C80 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x606cf0` EH_CTOR_FFFFFFFFFFFFFFFF_606CF0 — was SWAT_FN_FN_606CF0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x60a8f0` VCALLC4_60A8F0 — was SWAT_FN_FN_60A8F0 - vcall [reg+0xc4] (tentative pattern)
- `0x60d670` VCALLC4_60D670 — was SWAT_FN_FN_60D670 - vcall [reg+0xc4] (tentative pattern)
- `0x60db80` DTOR_669744_60DB80 — was SWAT_FN_FN_60DB80 - sets vptr 669744 + calls base/release (tentative pattern)
- `0x60e260` DTOR_669808_60E260 — was SWAT_FN_FN_60E260 - sets vptr 669808 + calls base/release (tentative pattern)
- `0x612a70` VCALL38_612A70 — was SWAT_FN_FN_612A70 - vcall [reg+0x38] (tentative pattern)
- `0x616840` EH_CTOR_FFFFFFFFFFFFFFFF_616840 — was SWAT_FN_FN_616840 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x616a70` VCALL50_616A70 — was SWAT_FN_FN_616A70 - vcall [reg+0x50] (tentative pattern)
- `0x616ac0` VCALL54_616AC0 — was SWAT_FN_FN_616AC0 - vcall [reg+0x54] (tentative pattern)
- `0x617010` VCALL5C_617010 — was SWAT_FN_FN_617010 - vcall [reg+0x5c] (tentative pattern)
- `0x617570` DELETE_DTOR_62A4C7_617570 — was SWAT_FN_FN_617570 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x6175c0` DELETE_DTOR_62A4C7_6175C0 — was SWAT_FN_FN_6175C0 - deleting dtor -> 62A4C7 + EM_FREE (tentative pattern)
- `0x617620` DTOR_669D04_617620 — was SWAT_FN_FN_617620 - sets vptr 669D04 + calls base/release (tentative pattern)
- `0x6176e0` DTOR_669DB4_6176E0 — was SWAT_FN_FN_6176E0 - sets vptr 669DB4 + calls base/release (tentative pattern)
- `0x617790` DTOR_669E64_617790 — was SWAT_FN_FN_617790 - sets vptr 669E64 + calls base/release (tentative pattern)
- `0x617840` DTOR_669F14_617840 — was SWAT_FN_FN_617840 - sets vptr 669F14 + calls base/release (tentative pattern)
- `0x6178f0` DTOR_669FC4_6178F0 — was SWAT_FN_FN_6178F0 - sets vptr 669FC4 + calls base/release (tentative pattern)
- `0x6179a0` DTOR_66A074_6179A0 — was SWAT_FN_FN_6179A0 - sets vptr 66A074 + calls base/release (tentative pattern)
- `0x617a50` DTOR_66A124_617A50 — was SWAT_FN_FN_617A50 - sets vptr 66A124 + calls base/release (tentative pattern)
- `0x617b00` DTOR_66A1D4_617B00 — was SWAT_FN_FN_617B00 - sets vptr 66A1D4 + calls base/release (tentative pattern)
- `0x617bb0` DTOR_66A284_617BB0 — was SWAT_FN_FN_617BB0 - sets vptr 66A284 + calls base/release (tentative pattern)
- `0x617c60` DTOR_66A334_617C60 — was SWAT_FN_FN_617C60 - sets vptr 66A334 + calls base/release (tentative pattern)
- `0x617d10` DTOR_66A3E4_617D10 — was SWAT_FN_FN_617D10 - sets vptr 66A3E4 + calls base/release (tentative pattern)
- `0x617dc0` DTOR_66A494_617DC0 — was SWAT_FN_FN_617DC0 - sets vptr 66A494 + calls base/release (tentative pattern)
- `0x617e90` DTOR_66A544_617E90 — was SWAT_FN_FN_617E90 - sets vptr 66A544 + calls base/release (tentative pattern)
- `0x618b80` VCALL30_618B80 — was SWAT_FN_FN_618B80 - vcall [reg+0x30] (tentative pattern)
- `0x619160` VCALL20_619160 — was SWAT_FN_FN_619160 - vcall [reg+0x20] (tentative pattern)
- `0x619270` VCALLBC_619270 — was SWAT_FN_FN_619270 - vcall [reg+0xbc] (tentative pattern)
- `0x6192d0` DELETE_DTOR_618940_6192D0 — was SWAT_FN_FN_6192D0 - deleting dtor -> 618940 + EM_FREE (tentative pattern)
- `0x619360` VCALL1C_619360 — was SWAT_FN_FN_619360 - vcall [reg+0x1c] (tentative pattern)
- `0x61f230` VCALLC_61F230 — was SWAT_FN_FN_61F230 - vcall [reg+0xc] (tentative pattern)
- `0x61f2b0` VCALLC_61F2B0 — was SWAT_FN_FN_61F2B0 - vcall [reg+0xc] (tentative pattern)
- `0x620590` GATED_CALL_475A20_620590 — was SWAT_FN_FN_620590 - gated single call -> 475A20 (tentative pattern)
- `0x620f50` GATED_CALL_42E170_620F50 — was SWAT_FN_FN_620F50 - gated single call -> 42E170 (tentative pattern)
- `0x6217e0` VCALL120_6217E0 — was SWAT_FN_FN_6217E0 - vcall [reg+0x120] (tentative pattern)
- `0x621ef0` EH_CTOR_FFFFFFFFFFFFFFFF_621EF0 — was SWAT_FN_FN_621EF0 - SEH frame EH ctor handler 0xffffffffffffffff (tentative pattern)
- `0x622010` VCALLC_622010 — was SWAT_FN_FN_622010 - vcall [reg+0xc] (tentative pattern)
- `0x622210` GATED_CALL_620C30_622210 — was SWAT_FN_FN_622210 - gated single call -> 620C30 (tentative pattern)
- `0x6223d0` DTOR_66AAD4_6223D0 — was SWAT_FN_FN_6223D0 - sets vptr 66AAD4 + calls base/release (tentative pattern)
- `0x6229c0` VCALL2C_6229C0 — was SWAT_FN_FN_6229C0 - vcall [reg+0x2c] (tentative pattern)
- `0x622a40` GATED_CALL_6389E0_622A40 — was SWAT_FN_FN_622A40 - gated single call -> 6389E0 (tentative pattern)
- `0x623510` VCALL3C_623510 — was SWAT_FN_FN_623510 - vcall [reg+0x3c] (tentative pattern)
- `0x623ea0` VCALL94_623EA0 — was SWAT_FN_FN_623EA0 - vcall [reg+0x94] (tentative pattern)
- `0x623ef0` VCALL98_623EF0 — was SWAT_FN_FN_623EF0 - vcall [reg+0x98] (tentative pattern)
- `0x623fe0` VCALLA4_623FE0 — was SWAT_FN_FN_623FE0 - vcall [reg+0xa4] (tentative pattern)
- `0x6248c0` GATED_CALL_471250_6248C0 — was SWAT_FN_FN_6248C0 - gated single call -> 471250 (tentative pattern)
- `0x624b60` DTOR_66AECC_624B60 — was SWAT_FN_FN_624B60 - sets vptr 66AECC + calls base/release (tentative pattern)
- `0x626640` DTOR_66AF1C_626640 — was SWAT_FN_FN_626640 - sets vptr 66AF1C + calls base/release (tentative pattern)
- `0x629bca` EH_CTOR_0_629BCA — was SWAT_FN_FN_629BCA - SEH frame EH ctor handler 0 (tentative pattern)
- `0x629cb1` DTOR_66AFEC_629CB1 — was SWAT_FN_FN_629CB1 - sets vptr 66AFEC + calls base/release (tentative pattern)
- `0x629f12` WRAP_639270_629F12 — was SWAT_FN_FN_629F12 - single call -> 639270 (tentative pattern)
- `0x629f97` WRAP_62EC10_629F97 — was SWAT_FN_FN_629F97 - single call -> 62EC10 (tentative pattern)
- `0x62a0c6` GATED_CALL_62E3F5_62A0C6 — was SWAT_FN_FN_62A0C6 - gated single call -> 62E3F5 (tentative pattern)
- `0x62a13b` GATED_CALL_62EE2B_62A13B — was SWAT_FN_FN_62A13B - gated single call -> 62EE2B (tentative pattern)
- `0x62a547` WRAP_62E7E8_62A547 — was SWAT_FN_FN_62A547 - single call -> 62E7E8 (tentative pattern)
- `0x62c2bd` GATED_CALL_62C30B_62C2BD — was SWAT_FN_FN_62C2BD - gated single call -> 62C30B (tentative pattern)
- `0x62c7e8` GATED_CALL_6337D7_62C7E8 — was SWAT_FN_FN_62C7E8 - gated single call -> 6337D7 (tentative pattern)
- `0x62d506` GATED_CALL_635720_62D506 — was SWAT_FN_FN_62D506 - gated single call -> 635720 (tentative pattern)
- `0x62d8cf` DTOR_66B14C_62D8CF — was SWAT_FN_FN_62D8CF - sets vptr 66B14C + calls base/release (tentative pattern)
- `0x62e6ed` GATED_CALL_635720_62E6ED — was SWAT_FN_FN_62E6ED - gated single call -> 635720 (tentative pattern)
- `0x62eb82` GATED_CALL_629F04_62EB82 — was SWAT_FN_FN_62EB82 - gated single call -> 629F04 (tentative pattern)
- `0x62ee2b` LOOP_CALL_62EE7C_62EE2B — was SWAT_FN_FN_62EE2B - loop with call -> 62EE7C (tentative pattern)
- `0x6312ae` GATED_CALL_631195_6312AE — was SWAT_FN_FN_6312AE - gated single call -> 631195 (tentative pattern)
- `0x635642` GATED_CALL_634055_635642 — was SWAT_FN_FN_635642 - gated single call -> 634055 (tentative pattern)
- `0x636dff` GATED_CALL_637089_636DFF — was SWAT_FN_FN_636DFF - gated single call -> 637089 (tentative pattern)
- `0x637089` GATED_CALL_62A8FC_637089 — was SWAT_FN_FN_637089 - gated single call -> 62A8FC (tentative pattern)
- `0x63714f` GATED_CALL_632213_63714F — was SWAT_FN_FN_63714F - gated single call -> 632213 (tentative pattern)
- `0x638c14` GATED_CALL_62A8FC_638C14 — was SWAT_FN_FN_638C14 - gated single call -> 62A8FC (tentative pattern)
- `0x638c82` GATED_CALL_632213_638C82 — was SWAT_FN_FN_638C82 - gated single call -> 632213 (tentative pattern)
- `0x6390e7` GATED_CALL_638BD5_6390E7 — was SWAT_FN_FN_6390E7 - gated single call -> 638BD5 (tentative pattern)
- `0x6397c4` GATED_CALL_62E020_6397C4 — was SWAT_FN_FN_6397C4 - gated single call -> 62E020 (tentative pattern)
- `0x639b0d` GATED_CALL_62C02E_639B0D — was SWAT_FN_FN_639B0D - gated single call -> 62C02E (tentative pattern)
- `0x639b50` GATED_CALL_634055_639B50 — was SWAT_FN_FN_639B50 - gated single call -> 634055 (tentative pattern)

Size 65-128 placeholders classified from rizin pdj opcode patterns (deleting-dtor delegation, vptr-set dtors, SEH EH-ctor family, gated/single calls, loop calls, vcall slots); bare names, tentative pattern comments.

## Batch 3C-34 — 65-128 placeholder sweep: REA-head ambiguous residue

- `0x4058a0` HAS_EXT_4058A0 — was SWAT_FN_FN_4058A0 - scan to dot, strcmp ext vs DAT_6961c0 (tentative pattern)
- `0x406240` DISPATCH_KEY_A_406240 — was SWAT_FN_FN_406240 - key 0x60-0x69 remap -0x30, 4250c0 gated fallback 421890 mode1 (tentative pattern)
- `0x406290` DISPATCH_KEY_B_406290 — was SWAT_FN_FN_406290 - key remap twin 425110 fallback mode0 (tentative pattern)
- `0x40e2f0` RELEASE_IF_SELF_40E2F0 — was SWAT_FN_FN_40E2F0 - if 405c70()==this release [0x38] via push, clear (tentative pattern)
- `0x415560` FILL_TEXT_415560 — was SWAT_FN_FN_415560 - TEXT_SET DAT_697048 loop append while size<field (tentative pattern)
- `0x41f5d0` INIT_STATE_41F5D0 — was SWAT_FN_FN_41F5D0 - [0x9c]=1,[0xdc]=6 lookup 439380 (tentative pattern)
- `0x4220e0` MATCH_TWO_STRS_4220E0 — was SWAT_FN_FN_4220E0 - strcmp param vs DAT_698c40/3c actions (tentative pattern)
- `0x44e510` COLLECT_ITEMS_44E510 — was SWAT_FN_FN_44E510 - collect up to 100 items from [this+0x28] array (tentative pattern)
- `0x44e7f0` BROADCAST_VCALL8_44E7F0 — was SWAT_FN_FN_44E7F0 - iterate array call vcall+8 with entry fields (tentative pattern)
- `0x44e8d0` DTOR_65ECD8_44E8D0 — was SWAT_FN_FN_44E8D0 - first vptr 65ecd8 walk list release +0x10 (tentative pattern)
- `0x44ea50` LOCKED_GET_44EA50 — was SWAT_FN_FN_44EA50 - critsec at this+4 Enter get [0x1c] Leave return (tentative pattern)
- `0x471710` PARSE_BYTE_471710 — was SWAT_FN_FN_471710 - sscanf DAT_696fc4 1 byte item to +0x10 release old (tentative pattern)
- `0x471870` PARSE_BYTE_B_471870 — was SWAT_FN_FN_471870 - sscanf byte twin (tentative pattern)
- `0x472b70` PARSE_INT_472B70 — was SWAT_FN_FN_472B70 - sscanf DAT_69ea24 dword to +0x10 (tentative pattern)
- `0x472dd0` PARSE_BYTE_C_472DD0 — was SWAT_FN_FN_472DD0 - sscanf byte twin C (tentative pattern)
- `0x474530` PARSE_U16_474530 — was SWAT_FN_FN_474530 - sscanf u16 variant to +0x10 (tentative pattern)
- `0x477b20` PARSE_TWO_477B20 — was SWAT_FN_FN_477B20 - mask 0x3000 gate two strings +0x14/+0x10 (tentative pattern)
- `0x49a360` CLAMP_INDEX_49A360 — was SWAT_FN_FN_49A360 - 4918d0 then idx=5e9d00()/[0x80] clamped (tentative pattern)
- `0x49b610` STOP_AND_SYNC_49B610 — was SWAT_FN_FN_49B610 - valid wheel stop, clear backptr +0xa4, sync fields (tentative pattern)
- `0x4a1130` RELEASE_AND_CLEAR_4A1130 — was SWAT_FN_FN_4A1130 - release [0x30] chain + 424f60 (tentative pattern)
- `0x4b6210` CHECK_NAME_4B6210 — was SWAT_FN_FN_4B6210 - strcmp [0x4c] vs DAT_695c98 module name (tentative pattern)
- `0x4b92e0` LOAD_IF_UNLOADED_4B92E0 — was SWAT_FN_FN_4B92E0 - 55da20 check gated 55da50 load (tentative pattern)
- `0x4b9900` IS_LOADED_4B9900 — was SWAT_FN_FN_4B9900 - bool via 55da20/55df40 on fields +0x38/+0x3c (tentative pattern)
- `0x4d9d40` RELEASE_FIELDS_4D9D40 — was SWAT_FN_FN_4D9D40 - free fields [0][1][2] zero
- `0x4e8f80` GET_GRID_CELL_4E8F80 — was SWAT_FN_FN_4E8F80 - type byte selects base, idx byte+9 stride8 (tentative pattern)
- `0x4e93b0` SET_GRID_CELL_4E93B0 — was SWAT_FN_FN_4E93B0 - grid cell setter twin (tentative pattern)
- `0x4eaa80` UPDATE_MAXIMA_4EAA80 — was SWAT_FN_FN_4EAA80 - float maxima compare DAT_6a76d0 (tentative pattern)
- `0x4ef070` TRY_GRID_A_4EF070 — was SWAT_FN_FN_4EF070 - 4e90b0 fallback pair +0x428/+0x424 (tentative pattern)
- `0x4ef9d0` INIT_SENTINEL_4EF9D0 — was SWAT_FN_FN_4EF9D0 - 9999999 sentinel locals init (tentative pattern)
- `0x4f2cf0` FIND_NODE_4F2CF0 — was SWAT_FN_FN_4F2CF0 - 503fb0 lookup +0x14 chain (tentative pattern)
- `0x4f2d70` FIND_NODE_B_4F2D70 — was SWAT_FN_FN_4F2D70 - find node twin (tentative pattern)
- `0x4f82b0` DISTANCE_4F82B0 — was SWAT_FN_FN_4F82B0 - mode 2/7 by byte+0xb1c>4 via 42e5a0 (tentative pattern)
- `0x5044f0` COPY_RESULT_5044F0 — was SWAT_FN_FN_5044F0 - 4d6680/4d71e0 copy 2 bytes gated (tentative pattern)
- `0x506d90` RESET_SIX_506D90 — was SWAT_FN_FN_506D90 - calls 506630 0..5 swap global 5064e0 (tentative pattern)
- `0x514010` GET_SLOT_514010 — was SWAT_FN_FN_514010 - slot param*0x10 fields at +0xb8/+0xc4 (tentative pattern)
- `0x51ffe0` GET_STR_BOUNDS_51FFE0 — was SWAT_FN_FN_51FFE0 - bounds check vs count+100 fallback empty (tentative pattern)
- `0x522780` MAP_STATE_A_522780 — was SWAT_FN_FN_522780 - param pair to code 4/5/6 table (tentative pattern)
- `0x522800` MAP_STATE_B_522800 — was SWAT_FN_FN_522800 - inverse state map twin (tentative pattern)
- `0x525ac0` INIT_RECT_525AC0 — was SWAT_FN_FN_525AC0 - 54be90 zero rect fields float bounds (tentative pattern)
- `0x5269b0` FIND_BY_NAME_5269B0 — was SWAT_FN_FN_5269B0 - strcmp table DAT_6a9db0 stride8 return value (tentative pattern)
- `0x535440` GET_CHILD_535440 — was SWAT_FN_FN_535440 - walk +0x30/+0x34 child chain (tentative pattern)
- `0x5365f0` DRAW_IF_PARENT_5365F0 — was SWAT_FN_FN_5365F0 - draw via 55f6d0/55f410 when parent unset (tentative pattern)
- `0x537070` CLOSE_ON_EMPTY_537070 — was SWAT_FN_FN_537070 - strcmp vs empty string gate then 4218d0 (tentative pattern)
- `0x537d40` PARSE_ARROW_537D40 — was SWAT_FN_FN_537D40 - strstr s_arrow in [this+0x84] (tentative pattern)
- `0x53db10` SELECT_STR_53DB10 — was SWAT_FN_FN_53DB10 - index by [0x104] in +0xc0 array pick str e4/e8 (tentative pattern)
- `0x53e260` RECENTER_LIST_53E260 — was SWAT_FN_FN_53E260 - MOVE_ITEM mode2 + clamp index math (tentative pattern)
- `0x5444f0` RELEASE_TRIPLE_5444F0 — was SWAT_FN_FN_5444F0 - 44ebe0 x3 fields 80/88/84 zero (tentative pattern)
- `0x546c60` REPORT_TRIGGER_546C60 — was SWAT_FN_FN_546C60 - SUCCESS/FAILURE strings by [0x6c] via 42db30 (tentative pattern)
- `0x549000` SET_FLAG3D_549000 — was SWAT_FN_FN_549000 - 439340 lookup byte+0x3d toggle (tentative pattern)
- `0x54db90` SET_CTRSTATUS_54DB90 — was SWAT_FN_FN_54DB90 - attach + ctrStatus strcmp gate (tentative pattern)
- `0x54ede0` SET_CTRWON_54EDE0 — was SWAT_FN_FN_54EDE0 - attach + ctrWonComRmLst strcmp gate store [0x80] (tentative pattern)
- `0x556cb0` UPDATE_CLIENT_RECT_556CB0 — was SWAT_FN_FN_556CB0 - GetClientRect+ClientToScreen x2 store (tentative pattern)
- `0x55d2d0` COPY_IF_DIFF_55D2D0 — was SWAT_FN_FN_55D2D0 - copy-if guards differ variant (tentative pattern)
- `0x55d620` FIND_ENTRY_55D620 — was SWAT_FN_FN_55D620 - search list +0x3d0 fields p1/p2/p4 (tentative pattern)
- `0x55da50` DISPATCH_LOAD_55DA50 — was SWAT_FN_FN_55DA50 - default [500]; mode ? 55fc00 : 55f520; 57c150 (tentative pattern)
- `0x570580` INIT_NODE_570580 — was SWAT_FN_FN_570580 - field pack + id counter DAT_6b1888++ switch (tentative pattern)
- `0x571850` CLEAR_AND_ATTACH_571850 — was SWAT_FN_FN_571850 - REMOVE_FLAG loop, HEAP_RESET0, lookup+attach (tentative pattern)
- `0x571960` SET_FLAG4_ALL_571960 — was SWAT_FN_FN_571960 - OR 4 into u16 at elem+0x1c for all (tentative pattern)
- `0x573ea0` COMPOSE_MATRIX_B_573EA0 — was SWAT_FN_FN_573EA0 - copy param 4 + INIT12 + 5873c0 (tentative pattern)
- `0x57e640` INSERT_SORTED_57E640 — was SWAT_FN_FN_57E640 - insert short (param-[100])/0x34 under 5000 (tentative pattern)
- `0x59e060` LOAD_DIMS2_59E060 — was SWAT_FN_FN_59E060 - 59dce0 gate + 5b8dd0 fields (tentative pattern)
- `0x5a2ca0` GET_COUNT_MINUS_5A2CA0 — was SWAT_FN_FN_5A2CA0 - gated count-minus-u16 compute (tentative pattern)
- `0x5a2f90` RELEASE_STRING_5A2F90 — was SWAT_FN_FN_5A2F90 - refcount release at +0x105c (tentative pattern)
- `0x5a3bd0` BITSET_SET_BITS_5A3BD0 — was SWAT_FN_FN_5A3BD0 - set bits param3<<shift in word array (tentative pattern)
- `0x5a3c30` MAP_LETTER_5A3C30 — was SWAT_FN_FN_5A3C30 - toupper switch A/E/U/Y to 0/1/2/3 then bitset (tentative pattern)
- `0x5a9ac0` RELEASE_STRING_5A9AC0 — was SWAT_FN_FN_5A9AC0 - refcount release string +0x14 (tentative pattern)
- `0x5aa580` CREATE_NODE30_5AA580 — was SWAT_FN_FN_5AA580 - alloc 0x30 sentinel flags (tentative pattern)
- `0x5aab60` CREATE_NODE48_5AAB60 — was SWAT_FN_FN_5AAB60 - alloc 0x48 sentinel flags (tentative pattern)
- `0x5ab170` ITER_NEXT45_5AB170 — was SWAT_FN_FN_5AB170 - tree iterator advance flag byte+0x45 (tentative pattern)
- `0x5ab410` ITER_NEXT55_5AB410 — was SWAT_FN_FN_5AB410 - tree iterator advance flag byte+0x55 (tentative pattern)
- `0x5ab4f0` ITER_NEXT35_5AB4F0 — was SWAT_FN_FN_5AB4F0 - tree iterator advance flag byte+0x35 (tentative pattern)
- `0x5ab540` CREATE_NODE24_5AB540 — was SWAT_FN_FN_5AB540 - alloc 0x24 sentinel flags (tentative pattern)
- `0x5ac120` CREATE_NODE14_5AC120 — was SWAT_FN_FN_5AC120 - alloc 0x14 sentinel flags (tentative pattern)
- `0x5ac5e0` CREATE_NODE58_5AC5E0 — was SWAT_FN_FN_5AC5E0 - alloc 0x58 sentinel flags (tentative pattern)
- `0x5accb0` CREATE_NODE38_5ACCB0 — was SWAT_FN_FN_5ACCB0 - alloc 0x38 sentinel flags (tentative pattern)
- `0x5ad2a0` LIST_ERASE_B_5AD2A0 — was SWAT_FN_FN_5AD2A0 - unlink + refcount release [3] (tentative pattern)
- `0x5ad7d0` ITER_NEXT10_5AD7D0 — was SWAT_FN_FN_5AD7D0 - tree iterator advance variant (tentative pattern)
- `0x5ada80` LIST_ERASE_C_5ADA80 — was SWAT_FN_FN_5ADA80 - unlink advance variant (tentative pattern)
- `0x5adb00` ITER_NEXT55_5ADB00 — was SWAT_FN_FN_5ADB00 - tree iterator advance flag+0x55 (tentative pattern)
- `0x5ae390` ITER_NEXT45_5AE390 — was SWAT_FN_FN_5AE390 - tree iterator advance flag+0x45 (tentative pattern)
- `0x5b30f0` SET_REF98_5B30F0 — was SWAT_FN_FN_5B30F0 - if [0x98]==param store [0x9c] else release+set (tentative pattern)
- `0x5b3500` GET_OR_CLOSE_5B3500 — was SWAT_FN_FN_5B3500 - if [0x7c]==0 return param; fclose gated (tentative pattern)
- `0x5b3680` CTOR_666588_5B3680 — was SWAT_FN_FN_5B3680 - twin ctor vptr 666588 (from 3A-6 deferred) (tentative pattern)
- `0x5b3860` INIT_IF_NULL_5B3860 — was SWAT_FN_FN_5B3860 - alloc u16-sized buffer if [0x5c]==0 (tentative pattern)
- `0x5b3b90` GET_STATE_5B3B90 — was SWAT_FN_FN_5B3B90 - GET_BYTE50 gate 1/2/4 else 0x186b5 (tentative pattern)
- `0x5b5830` INIT_SENTINEL18_5B5830 — was SWAT_FN_FN_5B5830 - byte pair + alloc 0x18 sentinel (tentative pattern)
- `0x5b5cf0` ITER_NEXT11_5B5CF0 — was SWAT_FN_FN_5B5CF0 - tree iterator advance flag byte+0x11 (tentative pattern)
- `0x5b6150` FIND_GE_B_5B6150 — was SWAT_FN_FN_5B6150 - BST walk variant (tentative pattern)
- `0x5b6510` ITER_COUNT_5B6510 — was SWAT_FN_FN_5B6510 - iterator count walk flag+0x11 (tentative pattern)
- `0x5b7e30` LOCKED_TICK_5B7E30 — was SWAT_FN_FN_5B7E30 - critsec+0x18 tick math (tentative pattern)
- `0x5b8070` CRC16_UPDATE_5B8070 — was SWAT_FN_FN_5B8070 - CRC16 table DAT_6b3da0 update loop
- `0x5b9130` SLOT_TO_ID_5B9130 — was SWAT_FN_FN_5B9130 - switch 0..6 -> 0x80000000+idx (tentative pattern)
- `0x5ba310` ITER_NEXT15_5BA310 — was SWAT_FN_FN_5BA310 - tree iterator advance flag byte+0x15 (tentative pattern)
- `0x5bac70` LIST_ERASE_D_5BAC70 — was SWAT_FN_FN_5BAC70 - unlink param node relink (tentative pattern)
- `0x5bacc0` ITER_NEXT_5BACC0 — was SWAT_FN_FN_5BACC0 - tree iterator advance generic (tentative pattern)
- `0x5bc810` RELEASE_IF_CURRENT_5BC810 — was SWAT_FN_FN_5BC810 - if [0x34]==100000 && param==[0x80] release (tentative pattern)
- `0x5bf520` SET_REF_F4_5BF520 — was SWAT_FN_FN_5BF520 - if [0xf4]!=param release old set (tentative pattern)
- `0x5bf7e0` SET_REF_B4_5BF7E0 — was SWAT_FN_FN_5BF7E0 - 5b6840 + [0x90]==1 special + release [0xb4] (tentative pattern)
- `0x5c0c80` FIND_CMP_5C0C80 — was SWAT_FN_FN_5C0C80 - walk [1] chain compare via COMPARE_6B_5B2020 (tentative pattern)
- `0x5c11f0` ITER_NEXT39_5C11F0 — was SWAT_FN_FN_5C11F0 - tree iterator advance flag+0x39 (tentative pattern)
- `0x5c1240` INIT_SENTINEL18_B_5C1240 — was SWAT_FN_FN_5C1240 - alloc 0x18 sentinel variant (tentative pattern)
- `0x5c1610` INIT_SENTINEL18_C_5C1610 — was SWAT_FN_FN_5C1610 - alloc 0x18 sentinel variant [c]=1 (tentative pattern)
- `0x5c20a0` ITER_NEXT39_B_5C20A0 — was SWAT_FN_FN_5C20A0 - tree iterator advance [0xe] flag+0x39 (tentative pattern)
- `0x5c2820` RAND_WALK_5C2820 — was SWAT_FN_FN_5C2820 - stride 0x28 walk with _rand bound (tentative pattern)
- `0x5c38d0` SET_REF11C_5C38D0 — was SWAT_FN_FN_5C38D0 - same ref-set pattern [0x11c]/[0x120] (tentative pattern)
- `0x5c3960` PARSE_PAIR_5C3960 — was SWAT_FN_FN_5C3960 - sscanf DAT_69e548 pair range 200..0x12e (tentative pattern)
- `0x5c5b60` INIT_SENTINEL20_5C5B60 — was SWAT_FN_FN_5C5B60 - alloc 0x20 sentinel (tentative pattern)
- `0x5c6070` RELEASE_STRING_5C6070 — was SWAT_FN_FN_5C6070 - refcount release +4 zero fields (tentative pattern)

Ambiguous residue from pdj classification, named from REA heads (field setters/getters, recursive tree-clear templates distinguished by cleanup target, packet builders by opcode byte, CRT helpers in 0x62xxxx-0x63xxxx).

## Batch 3C-35 — 65-128 placeholder sweep: REA-head ambiguous residue

- `0x5c7cb0` INIT_SENTINEL2C_5C7CB0 — was SWAT_FN_FN_5C7CB0 - alloc 0x2c sentinel (tentative pattern)
- `0x5c7d20` INIT_SENTINEL2C_B_5C7D20 — was SWAT_FN_FN_5C7D20 - alloc 0x2c sentinel param byte (tentative pattern)
- `0x5c7ec0` LIST_ERASE_E_5C7EC0 — was SWAT_FN_FN_5C7EC0 - unlink + release [2] refcount (tentative pattern)
- `0x5c7f20` INIT_SENTINEL20_B_5C7F20 — was SWAT_FN_FN_5C7F20 - alloc 0x20 sentinel no params (tentative pattern)
- `0x5ccaa0` SEND_PACKET_B_5CCAA0 — was SWAT_FN_FN_5CCAA0 - PACKET_BEGIN(0xb) appends + finalize (tentative pattern)
- `0x5ccc60` SEND_PACKET_D_5CCC60 — was SWAT_FN_FN_5CCC60 - PACKET_BEGIN(0xd) appends (tentative pattern)
- `0x5cd110` SEND_PACKET_11_5CD110 — was SWAT_FN_FN_5CD110 - PACKET_BEGIN(0x11) appends (tentative pattern)
- `0x5cd4a0` HANDLE_MSG_5CD4A0 — was SWAT_FN_FN_5CD4A0 - char dispatch B/0x13 via GET_U16_5B8DC0 (tentative pattern)
- `0x5ce640` SEND_PACKET_2A_5CE640 — was SWAT_FN_FN_5CE640 - PACKET_BEGIN(0x2a) appends (tentative pattern)
- `0x5cf950` SEND_PACKET_36_5CF950 — was SWAT_FN_FN_5CF950 - PACKET_BEGIN(0x36) appends + loop (tentative pattern)
- `0x5cf9c0` SEND_PACKET_37_5CF9C0 — was SWAT_FN_FN_5CF9C0 - PACKET_BEGIN(0x37) appends (tentative pattern)
- `0x5cfac0` SEND_PACKET_3C_5CFAC0 — was SWAT_FN_FN_5CFAC0 - PACKET_BEGIN(0x3c) APPEND_DWORD x4 (tentative pattern)
- `0x5cfc20` SEND_PACKET_44_5CFC20 — was SWAT_FN_FN_5CFC20 - PACKET_BEGIN(0x44) appends (tentative pattern)
- `0x5cfea0` CLEAR_LIST_5CFEA0 — was SWAT_FN_FN_5CFEA0 - unlink loop free all count-- (tentative pattern)
- `0x5d0160` INSERT_NODE_5D0160 — was SWAT_FN_FN_5D0160 - alloc 0xc insert at param2 (tentative pattern)
- `0x5d07e0` INIT_SENTINEL18_5D07E0 — was SWAT_FN_FN_5D07E0 - alloc 0x18 sentinel (tentative pattern)
- `0x5d1750` RELEASE_STRING_5D1750 — was SWAT_FN_FN_5D1750 - refcount release string +0x14 (tentative pattern)
- `0x5d2260` INIT_SENTINEL24_5D2260 — was SWAT_FN_FN_5D2260 - alloc 0x24 sentinel (tentative pattern)
- `0x5d22d0` INIT_SENTINEL30_5D22D0 — was SWAT_FN_FN_5D22D0 - alloc 0x30 sentinel (tentative pattern)
- `0x5d2340` RELEASE_STRING_5D2340 — was SWAT_FN_FN_5D2340 - refcount release string +0xc (tentative pattern)
- `0x5d2450` ITER_NEXT29_5D2450 — was SWAT_FN_FN_5D2450 - tree iterator advance flag+0x29 (tentative pattern)
- `0x5d43e0` ITER_NEXT21_5D43E0 — was SWAT_FN_FN_5D43E0 - tree iterator advance flag+0x21 (tentative pattern)
- `0x5d4460` ITER_NEXT2D_5D4460 — was SWAT_FN_FN_5D4460 - tree iterator advance flag+0x2d (tentative pattern)
- `0x5d44c0` ITER_NEXT21_B_5D44C0 — was SWAT_FN_FN_5D44C0 - tree iterator advance flag+0x21 twin (tentative pattern)
- `0x5d4510` ITER_NEXT2D_B_5D4510 — was SWAT_FN_FN_5D4510 - tree iterator advance flag+0x2d twin (tentative pattern)
- `0x5d4a20` IS_BIT_SET_5D4A20 — was SWAT_FN_FN_5D4A20 - bit test param2 returns 1/0 (tentative pattern)
- `0x5d5230` COMPARE_ARRAYS_5D5230 — was SWAT_FN_FN_5D5230 - lex compare int arrays (tentative pattern)
- `0x5d5690` COMPARE_BITSETS_5D5690 — was SWAT_FN_FN_5D5690 - bitset count/flag compare via 5d56e0 (tentative pattern)
- `0x5d74d0` INIT_FIELDS_BIG_5D74D0 — was SWAT_FN_FN_5D74D0 - this>>24 byte stores + zero big fields (tentative pattern)
- `0x5da4d0` READ_CHAR_5DA4D0 — was SWAT_FN_FN_5DA4D0 - next-char reader via 5da370 (tentative pattern)
- `0x5db810` UNPACK_BYTES_5DB810 — was SWAT_FN_FN_5DB810 - expand bytes to uints loop (tentative pattern)
- `0x5e05d0` DISPATCH_NAME_5E05D0 — was SWAT_FN_FN_5E05D0 - vcall+8 DAT_6973a0 strcmp empty gate (tentative pattern)
- `0x5e23f0` SET_VEC3_ON_MOVE_5E23F0 — was SWAT_FN_FN_5E23F0 - epsilon vec3 compare then set (tentative pattern)
- `0x5e2ea0` SYNC_FIELDS_5E2EA0 — was SWAT_FN_FN_5E2EA0 - copy [0x9bc] to [0x78c]/[0x10c] with releases (tentative pattern)
- `0x5e3330` RESET_FIELDS_5E3330 — was SWAT_FN_FN_5E3330 - 61a160(0) zero fields+releases (tentative pattern)
- `0x5e9c70` BROADCAST_475760_5E9C70 — was SWAT_FN_FN_5E9C70 - loop 475760(param) count+0x2e0 then 477690 (tentative pattern)
- `0x5eb300` FIND_EVENT_5EB300 — was SWAT_FN_FN_5EB300 - 46ccb0 lookup event error %s is not a valid event (tentative pattern)
- `0x5ec030` INIT_FROM_NAME_5EC030 — was SWAT_FN_FN_5EC030 - name loop strcmp empty clear u16+0xc0 (tentative pattern)
- `0x5ecc00` POP_IF_EXPIRED_5ECC00 — was SWAT_FN_FN_5ECC00 - count gate lookup compare [0x98] (tentative pattern)
- `0x5ee590` SET_SLOT_U16_5EE590 — was SWAT_FN_FN_5EE590 - slot param1 stride 0x14 +0x10 = param2 guarded (tentative pattern)
- `0x5ee960` SYNC_VEC3_5EE960 — was SWAT_FN_FN_5EE960 - release [0x38] copy vec3 +0x1c (tentative pattern)
- `0x5f0f10` CHECK_FLOAT_GATE_5F0F10 — was SWAT_FN_FN_5F0F10 - float+0x54 gate string nonempty strcmp (tentative pattern)
- `0x5f2d30` SET_FLOAT_5F2D30 — was SWAT_FN_FN_5F2D30 - float via 62a37c store [0x434] + 5f2b70 (tentative pattern)
- `0x5f3ba0` DISPATCH_5F3BA0 — was SWAT_FN_FN_5F3BA0 - byte+0x30&1 gate 476ed0/476e70 (tentative pattern)
- `0x5f3ce0` RESET_IF_SET_5F3CE0 — was SWAT_FN_FN_5F3CE0 - byte+0x1c gate 476e10 release clear (tentative pattern)
- `0x5f3d50` SET_TEXT_IF_5F3D50 — was SWAT_FN_FN_5F3D50 - param2&&*param1 release+TEXT_SET (tentative pattern)
- `0x5f8a70` TICK_5F8A70 — was SWAT_FN_FN_5F8A70 - byte+0x404 state 1/3 float compares (tentative pattern)
- `0x5fff10` COPY_DIMS_5FFF10 — was SWAT_FN_FN_5FFF10 - copy u16 fields from two params (tentative pattern)
- `0x600c80` SET_STATE1_600C80 — was SWAT_FN_FN_600C80 - byte+0x428==0: register 477dc0 set =1 (tentative pattern)
- `0x602bc0` GET_POS_602BC0 — was SWAT_FN_FN_602BC0 - 42d5d0 lookup fields 1c/20 from [0x5c] (tentative pattern)
- `0x604750` RESET_SCALE_604750 — was SWAT_FN_FN_604750 - release [0x660] [1e4]=1.0 + 60de40 (tentative pattern)
- `0x605fb0` SET_ID_PLUS1_605FB0 — was SWAT_FN_FN_605FB0 - 42da60 lookup short store +1 at +0x84 (tentative pattern)
- `0x60ba00` SYNC_FIELDS_B_60BA00 — was SWAT_FN_FN_60BA00 - 5ef500 + vec3 copy twin +328 (tentative pattern)
- `0x60c290` LOAD_CSG_EXP_60C290 — was SWAT_FN_FN_60C290 - s_csg_exp via 42f330 gated (tentative pattern)
- `0x60d880` SYNC_FIELDS_C_60D880 — was SWAT_FN_FN_60D880 - sync fields twin +354 (tentative pattern)
- `0x60e020` SYNC_FIELDS_D_60E020 — was SWAT_FN_FN_60E020 - sync fields twin +328 (tentative pattern)
- `0x612000` RELEASE_SYNC_612000 — was SWAT_FN_FN_612000 - 5ef500 + 476f60 count gate (tentative pattern)
- `0x616fb0` RESET_IF1_616FB0 — was SWAT_FN_FN_616FB0 - if [0x1c]!=1 error; releases; [0x1c]=-1 (tentative pattern)
- `0x618260` CLEAR_FIELDS_618260 — was SWAT_FN_FN_618260 - releases + zero fields + 472670 x2 (tentative pattern)
- `0x618700` CHECK_TRIGGER_618700 — was SWAT_FN_FN_618700 - trigger byte+0x4a4==1 check (tentative pattern)
- `0x618b20` DISPATCH_STR_618B20 — was SWAT_FN_FN_618B20 - str at [0x5c]+4 empty defaults else 5e37f0 (tentative pattern)
- `0x61a170` DISPATCH_MODE_61A170 — was SWAT_FN_FN_61A170 - mode [8]==0/1 gate to 61a3b0 (tentative pattern)
- `0x61ab90` COPY_FIELDS_61AB90 — was SWAT_FN_FN_61AB90 - copy param1 triple to [3..5] (tentative pattern)
- `0x621bf0` FIND_BY_MODE_621BF0 — was SWAT_FN_FN_621BF0 - 42e170(0x10) mode branch (tentative pattern)
- `0x6222c0` SET_HANDGUN_6222C0 — was SWAT_FN_FN_6222C0 - s_handgun via 4754e0 set state 2 (tentative pattern)
- `0x624810` LOAD_GRAVITY_624810 — was SWAT_FN_FN_624810 - Gravity cvar sprintf/parse DAT_6bd37c (tentative pattern)
- `0x627ac0` RESET_FIELDS_627AC0 — was SWAT_FN_FN_627AC0 - releases + [0x58]=100 zero fields (tentative pattern)
- `0x628c20` SET_VPTRS_65D56C_628C20 — was SWAT_FN_FN_628C20 - resets subobject vptrs LAB_65d56c (tentative pattern)
- `0x628c90` RESET_FIELDS_628C90 — was SWAT_FN_FN_628C90 - release [8] zero fields 472670 x2 (tentative pattern)
- `0x629b70` CRT_THROW_STRTOOLONG_629B70 — was SWAT_FN_FN_629B70 - EH throw string-too-long helper (tentative pattern)
- `0x62bd10` CRT_FPUTS_62BD10 — was SWAT_FN_FN_62BD10 - locked fwrite strlen check return count==len-1 (tentative pattern)
- `0x62c398` CRT_LOCKED_SCAN_62C398 — was SWAT_FN_FN_62C398 - locked scan DAT_6bd730 via 63189a (tentative pattern)
- `0x62c406` CRT_ITOA_CORE_62C406 — was SWAT_FN_FN_62C406 - itoa core sign + radix div/mod loop
- `0x62c4e0` CRT_SCAN_INIT_62C4E0 — was SWAT_FN_FN_62C4E0 - scan state init 0x42 call 63189a (tentative pattern)
- `0x62cf5a` CRT_BEGIN_THREAD_62CF5A — was SWAT_FN_FN_62CF5A - alloc TLS obj + CreateThread (tentative pattern)
- `0x62d93c` CRT_TOLOWER_62D93C — was SWAT_FN_FN_62D93C - A-Z +0x20 tolower with locale fallback
- `0x62e7fe` CRT_FILE_OP_62E7FE — was SWAT_FN_FN_62E7FE - file op dispatch gate (tentative pattern)
- `0x62e946` CRT_TLS_SAVE_62E946 — was SWAT_FN_FN_62E946 - stores EBP frame fields into TLS block (tentative pattern)
- `0x62ec5c` CRT_TLS_INIT_62EC5C — was SWAT_FN_FN_62EC5C - critsec init + TlsAlloc/SetValue init (tentative pattern)
- `0x62ee81` CRT_PARSE_FLOAT_62EE81 — was SWAT_FN_FN_62EE81 - float parse via 63639a/636314 (tentative pattern)
- `0x62ef00` CRT_ISCTYPE_CORE_62EF00 — was SWAT_FN_FN_62EF00 - ctype table core mask test (tentative pattern)
- `0x62f0ec` CRT_FORMAT_INT_62F0EC — was SWAT_FN_FN_62F0EC - int64 format via 636b91/636b1a (tentative pattern)
- `0x62f20f` CRT_FORMAT_INT_B_62F20F — was SWAT_FN_FN_62F20F - format int twin (tentative pattern)
- `0x630457` CRT_HEAP_INIT_630457 — was SWAT_FN_FN_630457 - HeapCreate 0x1000 mode dispatch (tentative pattern)
- `0x6304b4` CRT_HEAP_ALLOC_INIT_6304B4 — was SWAT_FN_FN_6304B4 - HeapAlloc 0x140 init globals (tentative pattern)
- `0x63113f` CRT_HEAP_FREE_NODE_63113F — was SWAT_FN_FN_63113F - VirtualFree unlink HeapFree node (tentative pattern)
- `0x631257` CRT_FIND_HEAP_NODE_631257 — was SWAT_FN_FN_631257 - walk LOOP list range check (tentative pattern)
- `0x6320c0` CRT_WCSCPY_6320C0 — was SWAT_FN_FN_6320C0 - wide strcpy dword loop (tentative pattern)
- `0x633599` CRT_LOCKED_READ_633599 — was SWAT_FN_FN_633599 - fd-locked wrapper inner 6335fe (tentative pattern)
- `0x6337d7` CRT_LOCKED_63383C_6337D7 — was SWAT_FN_FN_6337D7 - fd-locked wrapper inner 63383c (tentative pattern)
- `0x633b83` CRT_LSEEK_LOCKED_633B83 — was SWAT_FN_FN_633B83 - fd-locked wrapper to CRT_LSEEK_633BE8
- `0x633c5b` CRT_CLOSE_WRAPPER_633C5B — was SWAT_FN_FN_633C5B - fd-locked wrapper inner 633cb8 errno9 (tentative pattern)
- `0x634957` CRT_ROUND_MODE_634957 — was SWAT_FN_FN_634957 - frnd classify rounding mode return 2 (tentative pattern)
- `0x634b34` CRT_STRTOK_634B34 — was SWAT_FN_FN_634B34 - quote-aware token scan 0x22 (tentative pattern)
- `0x635361` CRT_GET_CP_635361 — was SWAT_FN_FN_635361 - codepage -2/-3 OEMCP getter (tentative pattern)
- `0x635ff7` CRT_BIT_CLEAR_635FF7 — was SWAT_FN_FN_635FF7 - clear bit param2 in bit array (tentative pattern)
- `0x636b1a` CRT_FORMAT_636B1A — was SWAT_FN_FN_636B1A - leading-zero format helper (tentative pattern)
- `0x636b91` CRT_PARSE_636B91 — was SWAT_FN_FN_636B91 - parse via 636bed + 6381c0 (tentative pattern)
- `0x636cac` CRT_LOCKED_636D09_636CAC — was SWAT_FN_FN_636CAC - locale-locked wrapper to 636d09 (tentative pattern)
- `0x6370f6` CRT_LOCKED_63714F_6370F6 — was SWAT_FN_FN_6370F6 - locale-locked wrapper to 63714f (tentative pattern)
- `0x6373ab` CRT_OPEN_STD_6373AB — was SWAT_FN_FN_6373AB - fd table std handle assign (tentative pattern)
- `0x637427` CRT_GET_HANDLE_637427 — was SWAT_FN_FN_637427 - fd table validate return handle (tentative pattern)
- `0x6374e8` CRT_LOCK_FD_6374E8 — was SWAT_FN_FN_6374E8 - per-fd critsec init+enter (tentative pattern)
- `0x637b47` CRT_STR_CONV_637B47 — was SWAT_FN_FN_637B47 - locale string conversion gated (tentative pattern)
- `0x638144` CRT_FORMAT_DATE_638144 — was SWAT_FN_FN_638144 - month-name date format (tentative pattern)
- `0x638988` CRT_RET_638988 — was SWAT_FN_FN_638988 - empty return stub (tentative pattern)
- `0x63913f` CRT_COUNT_UNTIL_ZERO_63913F — was SWAT_FN_FN_63913F - count int* until zero (tentative pattern)
- `0x6399f6` CRT_STRRCHR_6399F6 — was SWAT_FN_FN_6399F6 - strrchr locale-locked scan

Ambiguous residue from pdj classification, named from REA heads (field setters/getters, recursive tree-clear templates distinguished by cleanup target, packet builders by opcode byte, CRT helpers in 0x62xxxx-0x63xxxx).

## Batch 3C-36 — EH_CTOR handler-immediate name correction (102)

- `0x4174d0` EH_CTOR_63B6BB_4174D0 — was SWAT_FN_FN_4174D0 - SEH-frame EH ctor handler 0x63b6bb (name corrected from -1 push capture, Batch 3C-32)
- `0x4175b0` EH_CTOR_63B6DB_4175B0 — was SWAT_FN_FN_4175B0 - SEH-frame EH ctor handler 0x63b6db (name corrected from -1 push capture, Batch 3C-32)
- `0x417690` EH_CTOR_63B6FB_417690 — was SWAT_FN_FN_417690 - SEH-frame EH ctor handler 0x63b6fb (name corrected from -1 push capture, Batch 3C-32)
- `0x417770` EH_CTOR_63B71B_417770 — was SWAT_FN_FN_417770 - SEH-frame EH ctor handler 0x63b71b (name corrected from -1 push capture, Batch 3C-32)
- `0x417930` EH_CTOR_63B75B_417930 — was SWAT_FN_FN_417930 - SEH-frame EH ctor handler 0x63b75b (name corrected from -1 push capture, Batch 3C-32)
- `0x417a10` EH_CTOR_63B77B_417A10 — was SWAT_FN_FN_417A10 - SEH-frame EH ctor handler 0x63b77b (name corrected from -1 push capture, Batch 3C-32)
- `0x417af0` EH_CTOR_63B79B_417AF0 — was SWAT_FN_FN_417AF0 - SEH-frame EH ctor handler 0x63b79b (name corrected from -1 push capture, Batch 3C-32)
- `0x417bd0` EH_CTOR_63B7BB_417BD0 — was SWAT_FN_FN_417BD0 - SEH-frame EH ctor handler 0x63b7bb (name corrected from -1 push capture, Batch 3C-32)
- `0x417cb0` EH_CTOR_63B7DB_417CB0 — was SWAT_FN_FN_417CB0 - SEH-frame EH ctor handler 0x63b7db (name corrected from -1 push capture, Batch 3C-32)
- `0x417e70` EH_CTOR_63B81B_417E70 — was SWAT_FN_FN_417E70 - SEH-frame EH ctor handler 0x63b81b (name corrected from -1 push capture, Batch 3C-32)
- `0x417f50` EH_CTOR_63B83B_417F50 — was SWAT_FN_FN_417F50 - SEH-frame EH ctor handler 0x63b83b (name corrected from -1 push capture, Batch 3C-32)
- `0x418030` EH_CTOR_63B85B_418030 — was SWAT_FN_FN_418030 - SEH-frame EH ctor handler 0x63b85b (name corrected from -1 push capture, Batch 3C-32)
- `0x418110` EH_CTOR_63B87B_418110 — was SWAT_FN_FN_418110 - SEH-frame EH ctor handler 0x63b87b (name corrected from -1 push capture, Batch 3C-32)
- `0x4181f0` EH_CTOR_63B89B_4181F0 — was SWAT_FN_FN_4181F0 - SEH-frame EH ctor handler 0x63b89b (name corrected from -1 push capture, Batch 3C-32)
- `0x4183b0` EH_CTOR_63B8DB_4183B0 — was SWAT_FN_FN_4183B0 - SEH-frame EH ctor handler 0x63b8db (name corrected from -1 push capture, Batch 3C-32)
- `0x418490` EH_CTOR_63B8FB_418490 — was SWAT_FN_FN_418490 - SEH-frame EH ctor handler 0x63b8fb (name corrected from -1 push capture, Batch 3C-32)
- `0x418570` EH_CTOR_63B91B_418570 — was SWAT_FN_FN_418570 - SEH-frame EH ctor handler 0x63b91b (name corrected from -1 push capture, Batch 3C-32)
- `0x418650` EH_CTOR_63B93B_418650 — was SWAT_FN_FN_418650 - SEH-frame EH ctor handler 0x63b93b (name corrected from -1 push capture, Batch 3C-32)
- `0x418730` EH_CTOR_63B95B_418730 — was SWAT_FN_FN_418730 - SEH-frame EH ctor handler 0x63b95b (name corrected from -1 push capture, Batch 3C-32)
- `0x4188f0` EH_CTOR_63B99B_4188F0 — was SWAT_FN_FN_4188F0 - SEH-frame EH ctor handler 0x63b99b (name corrected from -1 push capture, Batch 3C-32)
- `0x4189d0` EH_CTOR_63B9BB_4189D0 — was SWAT_FN_FN_4189D0 - SEH-frame EH ctor handler 0x63b9bb (name corrected from -1 push capture, Batch 3C-32)
- `0x418ab0` EH_CTOR_63B9DB_418AB0 — was SWAT_FN_FN_418AB0 - SEH-frame EH ctor handler 0x63b9db (name corrected from -1 push capture, Batch 3C-32)
- `0x418b90` EH_CTOR_63B9FB_418B90 — was SWAT_FN_FN_418B90 - SEH-frame EH ctor handler 0x63b9fb (name corrected from -1 push capture, Batch 3C-32)
- `0x418c70` EH_CTOR_63BA1B_418C70 — was SWAT_FN_FN_418C70 - SEH-frame EH ctor handler 0x63ba1b (name corrected from -1 push capture, Batch 3C-32)
- `0x418e30` EH_CTOR_63BA5B_418E30 — was SWAT_FN_FN_418E30 - SEH-frame EH ctor handler 0x63ba5b (name corrected from -1 push capture, Batch 3C-32)
- `0x418f10` EH_CTOR_63BA7B_418F10 — was SWAT_FN_FN_418F10 - SEH-frame EH ctor handler 0x63ba7b (name corrected from -1 push capture, Batch 3C-32)
- `0x418ff0` EH_CTOR_63BA9B_418FF0 — was SWAT_FN_FN_418FF0 - SEH-frame EH ctor handler 0x63ba9b (name corrected from -1 push capture, Batch 3C-32)
- `0x4190d0` EH_CTOR_63BABB_4190D0 — was SWAT_FN_FN_4190D0 - SEH-frame EH ctor handler 0x63babb (name corrected from -1 push capture, Batch 3C-32)
- `0x4191b0` EH_CTOR_63BADB_4191B0 — was SWAT_FN_FN_4191B0 - SEH-frame EH ctor handler 0x63badb (name corrected from -1 push capture, Batch 3C-32)
- `0x419370` EH_CTOR_63BB1B_419370 — was SWAT_FN_FN_419370 - SEH-frame EH ctor handler 0x63bb1b (name corrected from -1 push capture, Batch 3C-32)
- `0x419450` EH_CTOR_63BB3B_419450 — was SWAT_FN_FN_419450 - SEH-frame EH ctor handler 0x63bb3b (name corrected from -1 push capture, Batch 3C-32)
- `0x419530` EH_CTOR_63BB5B_419530 — was SWAT_FN_FN_419530 - SEH-frame EH ctor handler 0x63bb5b (name corrected from -1 push capture, Batch 3C-32)
- `0x419610` EH_CTOR_63BB7B_419610 — was SWAT_FN_FN_419610 - SEH-frame EH ctor handler 0x63bb7b (name corrected from -1 push capture, Batch 3C-32)
- `0x4196f0` EH_CTOR_63BB9B_4196F0 — was SWAT_FN_FN_4196F0 - SEH-frame EH ctor handler 0x63bb9b (name corrected from -1 push capture, Batch 3C-32)
- `0x4198b0` EH_CTOR_63BBDB_4198B0 — was SWAT_FN_FN_4198B0 - SEH-frame EH ctor handler 0x63bbdb (name corrected from -1 push capture, Batch 3C-32)
- `0x419990` EH_CTOR_63BBFB_419990 — was SWAT_FN_FN_419990 - SEH-frame EH ctor handler 0x63bbfb (name corrected from -1 push capture, Batch 3C-32)
- `0x419a70` EH_CTOR_63BC1B_419A70 — was SWAT_FN_FN_419A70 - SEH-frame EH ctor handler 0x63bc1b (name corrected from -1 push capture, Batch 3C-32)
- `0x419b50` EH_CTOR_63BC3B_419B50 — was SWAT_FN_FN_419B50 - SEH-frame EH ctor handler 0x63bc3b (name corrected from -1 push capture, Batch 3C-32)
- `0x419c30` EH_CTOR_63BC5B_419C30 — was SWAT_FN_FN_419C30 - SEH-frame EH ctor handler 0x63bc5b (name corrected from -1 push capture, Batch 3C-32)
- `0x419df0` EH_CTOR_63BC9B_419DF0 — was SWAT_FN_FN_419DF0 - SEH-frame EH ctor handler 0x63bc9b (name corrected from -1 push capture, Batch 3C-32)
- `0x419ed0` EH_CTOR_63BCBB_419ED0 — was SWAT_FN_FN_419ED0 - SEH-frame EH ctor handler 0x63bcbb (name corrected from -1 push capture, Batch 3C-32)
- `0x419fb0` EH_CTOR_63BCDB_419FB0 — was SWAT_FN_FN_419FB0 - SEH-frame EH ctor handler 0x63bcdb (name corrected from -1 push capture, Batch 3C-32)
- `0x41a090` EH_CTOR_63BCFB_41A090 — was SWAT_FN_FN_41A090 - SEH-frame EH ctor handler 0x63bcfb (name corrected from -1 push capture, Batch 3C-32)
- `0x41a170` EH_CTOR_63BD1B_41A170 — was SWAT_FN_FN_41A170 - SEH-frame EH ctor handler 0x63bd1b (name corrected from -1 push capture, Batch 3C-32)
- `0x41a330` EH_CTOR_63BD5B_41A330 — was SWAT_FN_FN_41A330 - SEH-frame EH ctor handler 0x63bd5b (name corrected from -1 push capture, Batch 3C-32)
- `0x41a410` EH_CTOR_63BD7B_41A410 — was SWAT_FN_FN_41A410 - SEH-frame EH ctor handler 0x63bd7b (name corrected from -1 push capture, Batch 3C-32)
- `0x41a5d0` EH_CTOR_63BDBB_41A5D0 — was SWAT_FN_FN_41A5D0 - SEH-frame EH ctor handler 0x63bdbb (name corrected from -1 push capture, Batch 3C-32)
- `0x41a6b0` EH_CTOR_63BDDB_41A6B0 — was SWAT_FN_FN_41A6B0 - SEH-frame EH ctor handler 0x63bddb (name corrected from -1 push capture, Batch 3C-32)
- `0x41a870` EH_CTOR_63BE1B_41A870 — was SWAT_FN_FN_41A870 - SEH-frame EH ctor handler 0x63be1b (name corrected from -1 push capture, Batch 3C-32)
- `0x42d010` EH_CTOR_63D098_42D010 — was SWAT_FN_FN_42D010 - SEH-frame EH ctor handler 0x63d098 (name corrected from -1 push capture, Batch 3C-32)
- `0x44e5d0` EH_CTOR_63F0A3_44E5D0 — was SWAT_FN_FN_44E5D0 - SEH-frame EH ctor handler 0x63f0a3 (name corrected from -1 push capture, Batch 3C-32)
- `0x4b62f0` EH_CTOR_646CE8_4B62F0 — was SWAT_FN_FN_4B62F0 - SEH-frame EH ctor handler 0x646ce8 (name corrected from -1 push capture, Batch 3C-32)
- `0x4b7670` EH_CTOR_647058_4B7670 — was SWAT_FN_FN_4B7670 - SEH-frame EH ctor handler 0x647058 (name corrected from -1 push capture, Batch 3C-32)
- `0x4d93b0` EH_CTOR_64800B_4D93B0 — was SWAT_FN_FN_4D93B0 - SEH-frame EH ctor handler 0x64800b (name corrected from -1 push capture, Batch 3C-32)
- `0x4f04e0` EH_CTOR_648E7B_4F04E0 — was SWAT_FN_FN_4F04E0 - SEH-frame EH ctor handler 0x648e7b (name corrected from -1 push capture, Batch 3C-32)
- `0x4f0780` EH_CTOR_648EBB_4F0780 — was SWAT_FN_FN_4F0780 - SEH-frame EH ctor handler 0x648ebb (name corrected from -1 push capture, Batch 3C-32)
- `0x4f2fd0` EH_CTOR_6490EB_4F2FD0 — was SWAT_FN_FN_4F2FD0 - SEH-frame EH ctor handler 0x6490eb (name corrected from -1 push capture, Batch 3C-32)
- `0x5055c0` EH_CTOR_649A5B_5055C0 — was SWAT_FN_FN_5055C0 - SEH-frame EH ctor handler 0x649a5b (name corrected from -1 push capture, Batch 3C-32)
- `0x51b200` EH_CTOR_64A5EB_51B200 — was SWAT_FN_FN_51B200 - SEH-frame EH ctor handler 0x64a5eb (name corrected from -1 push capture, Batch 3C-32)
- `0x51b440` EH_CTOR_64A6CE_51B440 — was SWAT_FN_FN_51B440 - SEH-frame EH ctor handler 0x64a6ce (name corrected from -1 push capture, Batch 3C-32)
- `0x51d080` EH_CTOR_64A85B_51D080 — was SWAT_FN_FN_51D080 - SEH-frame EH ctor handler 0x64a85b (name corrected from -1 push capture, Batch 3C-32)
- `0x5af4d0` EH_CTOR_65222B_5AF4D0 — was SWAT_FN_FN_5AF4D0 - SEH-frame EH ctor handler 0x65222b (name corrected from -1 push capture, Batch 3C-32)
- `0x5b0870` EH_CTOR_6523EB_5B0870 — was SWAT_FN_FN_5B0870 - SEH-frame EH ctor handler 0x6523eb (name corrected from -1 push capture, Batch 3C-32)
- `0x5b2160` EH_CTOR_65275B_5B2160 — was SWAT_FN_FN_5B2160 - SEH-frame EH ctor handler 0x65275b (name corrected from -1 push capture, Batch 3C-32)
- `0x5b3060` EH_CTOR_65294B_5B3060 — was SWAT_FN_FN_5B3060 - SEH-frame EH ctor handler 0x65294b (name corrected from -1 push capture, Batch 3C-32)
- `0x5b3700` EH_CTOR_6529DB_5B3700 — was SWAT_FN_FN_5B3700 - SEH-frame EH ctor handler 0x6529db (name corrected from -1 push capture, Batch 3C-32)
- `0x5b6610` EH_CTOR_652CE3_5B6610 — was SWAT_FN_FN_5B6610 - SEH-frame EH ctor handler 0x652ce3 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c9470` EH_CTOR_6545B3_5C9470 — was SWAT_FN_FN_5C9470 - SEH-frame EH ctor handler 0x6545b3 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c96d0` EH_CTOR_654613_5C96D0 — was SWAT_FN_FN_5C96D0 - SEH-frame EH ctor handler 0x654613 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c9780` EH_CTOR_654633_5C9780 — was SWAT_FN_FN_5C9780 - SEH-frame EH ctor handler 0x654633 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c9b90` EH_CTOR_6546F3_5C9B90 — was SWAT_FN_FN_5C9B90 - SEH-frame EH ctor handler 0x6546f3 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c9d20` EH_CTOR_654733_5C9D20 — was SWAT_FN_FN_5C9D20 - SEH-frame EH ctor handler 0x654733 (name corrected from -1 push capture, Batch 3C-32)
- `0x5c9dd0` EH_CTOR_654753_5C9DD0 — was SWAT_FN_FN_5C9DD0 - SEH-frame EH ctor handler 0x654753 (name corrected from -1 push capture, Batch 3C-32)
- `0x5ca040` EH_CTOR_6547B3_5CA040 — was SWAT_FN_FN_5CA040 - SEH-frame EH ctor handler 0x6547b3 (name corrected from -1 push capture, Batch 3C-32)
- `0x5ca0f0` EH_CTOR_6547D3_5CA0F0 — was SWAT_FN_FN_5CA0F0 - SEH-frame EH ctor handler 0x6547d3 (name corrected from -1 push capture, Batch 3C-32)
- `0x5ca280` EH_CTOR_654813_5CA280 — was SWAT_FN_FN_5CA280 - SEH-frame EH ctor handler 0x654813 (name corrected from -1 push capture, Batch 3C-32)
- `0x5ca330` EH_CTOR_654833_5CA330 — was SWAT_FN_FN_5CA330 - SEH-frame EH ctor handler 0x654833 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cb130` EH_CTOR_654A13_5CB130 — was SWAT_FN_FN_5CB130 - SEH-frame EH ctor handler 0x654a13 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cb8f0` EH_CTOR_654B23_5CB8F0 — was SWAT_FN_FN_5CB8F0 - SEH-frame EH ctor handler 0x654b23 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cbaa0` EH_CTOR_654B63_5CBAA0 — was SWAT_FN_FN_5CBAA0 - SEH-frame EH ctor handler 0x654b63 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cddb0` EH_CTOR_654EE0_5CDDB0 — was SWAT_FN_FN_5CDDB0 - SEH-frame EH ctor handler 0x654ee0 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cea10` EH_CTOR_654FE8_5CEA10 — was SWAT_FN_FN_5CEA10 - SEH-frame EH ctor handler 0x654fe8 (name corrected from -1 push capture, Batch 3C-32)
- `0x5cf380` EH_CTOR_655140_5CF380 — was SWAT_FN_FN_5CF380 - SEH-frame EH ctor handler 0x655140 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d7040` EH_CTOR_655728_5D7040 — was SWAT_FN_FN_5D7040 - SEH-frame EH ctor handler 0x655728 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d7160` EH_CTOR_655768_5D7160 — was SWAT_FN_FN_5D7160 - SEH-frame EH ctor handler 0x655768 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d71e0` EH_CTOR_655788_5D71E0 — was SWAT_FN_FN_5D71E0 - SEH-frame EH ctor handler 0x655788 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d7260` EH_CTOR_6557A8_5D7260 — was SWAT_FN_FN_5D7260 - SEH-frame EH ctor handler 0x6557a8 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d72e0` EH_CTOR_6557C8_5D72E0 — was SWAT_FN_FN_5D72E0 - SEH-frame EH ctor handler 0x6557c8 (name corrected from -1 push capture, Batch 3C-32)
- `0x5d73c0` EH_CTOR_6557E8_5D73C0 — was SWAT_FN_FN_5D73C0 - SEH-frame EH ctor handler 0x6557e8 (name corrected from -1 push capture, Batch 3C-32)
- `0x5e1dd0` EH_CTOR_6570E8_5E1DD0 — was SWAT_FN_FN_5E1DD0 - SEH-frame EH ctor handler 0x6570e8 (name corrected from -1 push capture, Batch 3C-32)
- `0x5eb200` EH_CTOR_6573DB_5EB200 — was SWAT_FN_FN_5EB200 - SEH-frame EH ctor handler 0x6573db (name corrected from -1 push capture, Batch 3C-32)
- `0x5f5090` EH_CTOR_658283_5F5090 — was SWAT_FN_FN_5F5090 - SEH-frame EH ctor handler 0x658283 (name corrected from -1 push capture, Batch 3C-32)
- `0x5faaa0` EH_CTOR_658B38_5FAAA0 — was SWAT_FN_FN_5FAAA0 - SEH-frame EH ctor handler 0x658b38 (name corrected from -1 push capture, Batch 3C-32)
- `0x5feaa0` EH_CTOR_65940B_5FEAA0 — was SWAT_FN_FN_5FEAA0 - SEH-frame EH ctor handler 0x65940b (name corrected from -1 push capture, Batch 3C-32)
- `0x606c80` EH_CTOR_65A288_606C80 — was SWAT_FN_FN_606C80 - SEH-frame EH ctor handler 0x65a288 (name corrected from -1 push capture, Batch 3C-32)
- `0x606cf0` EH_CTOR_65A2A8_606CF0 — was SWAT_FN_FN_606CF0 - SEH-frame EH ctor handler 0x65a2a8 (name corrected from -1 push capture, Batch 3C-32)
- `0x616840` EH_CTOR_65B4A3_616840 — was SWAT_FN_FN_616840 - SEH-frame EH ctor handler 0x65b4a3 (name corrected from -1 push capture, Batch 3C-32)
- `0x621ef0` EH_CTOR_65C326_621EF0 — was SWAT_FN_FN_621EF0 - SEH-frame EH ctor handler 0x65c326 (name corrected from -1 push capture, Batch 3C-32)

Batch 3C-32 classifier captured the first push (-1) instead of the EH handler immediate (second push). Renames to EH_CTOR_<handlerimm>_<addr> from stored pdj ops; verification: verify_hooks + delta apply + record-names as usual.

## Batch 3C-37 — WRAP_ upgrades for targets named in tiny sweeps + self-suffix resolutions

- `0x4e03d0` WRAP_4E03F0_4E03D0 — was SWAT_FN_WRAP_4E03D0 - was SWAT_FN_WRAP_4E03D0 - self-suffix resolved: forwards (param,0,1) to 4e03f0
- `0x4e9030` WRAP_4E90B0_4E9030 — was SWAT_FN_WRAP_4E9030 - was SWAT_FN_WRAP_4E9030 - dispatch by param3 1/2/3 to 4e90b0 bases (tentative pattern)
- `0x5362e0` GATED_CALL_537680_5362E0 — was SWAT_FN_WRAP_5362E0 - was SWAT_FN_WRAP_5362E0 - if [this+0x24] call 537680(param) (tentative pattern)
- `0x552380` WRAP_BIG_47CA40_552380 — was SWAT_FN_WRAP_47CA40 - was SWAT_FN_WRAP_47CA40 - wrapper to BIG_47CA40 blob (bare prefix drop)
- `0x559330` WRAP_559350_559330 — was SWAT_FN_WRAP_559330 - was SWAT_FN_WRAP_559330 - forwards args +1 to 559350
- `0x55e8f0` WRAP_GATED_CALL_5560A0_55E8F0 — was SWAT_FN_WRAP_57E800 - was SWAT_FN_WRAP_57E800 - wrapper to GATED_CALL_5560A0_57E800 (tiny sweep)
- `0x55f4e0` WRAP_GATED_CALL_56B440_55F4E0 — was SWAT_FN_WRAP_568280 - was SWAT_FN_WRAP_568280 - wrapper to GATED_CALL_56B440_568280 (tiny sweep)
- `0x55f650` WRAP_VCALLC_55F650 — was SWAT_FN_WRAP_5687B0 - was SWAT_FN_WRAP_5687B0 - wrapper to VCALLC_5687B0 (tiny sweep)
- `0x59c490` DISPATCH_VCALL24_59C490 — was SWAT_FN_WRAP_59C490 - was SWAT_FN_WRAP_59C490 - 59b670(param1,param2,0) then 3x vcall param2+0x24 (tentative pattern)
- `0x5a08b0` WRAP_INIT_FROM_THIS_BYTE_5A08B0 — was SWAT_FN_WRAP_5A3600 - was SWAT_FN_WRAP_5A3600 - wrapper to INIT_FROM_THIS_BYTE_5A3600
- `0x5a2860` WRAP_GATED_CALL_59DC40_5A2860 — was SWAT_FN_WRAP_5A2C50 - was SWAT_FN_WRAP_5A2C50 - wrapper to GATED_CALL_59DC40_5A2C50 (tiny sweep)
- `0x5a2870` WRAP_GATED_CALL_62D225_5A2870 — was SWAT_FN_WRAP_59DCB0 - was SWAT_FN_WRAP_59DCB0 - wrapper to GATED_CALL_62D225_59DCB0 (tiny sweep)
- `0x5d7000` WRAP_IS_BIT_SET_5D7000 — was SWAT_FN_WRAP_5D4A20 - was SWAT_FN_WRAP_5D4A20 - wrapper to IS_BIT_SET_5D4A20 (tiny sweep)
- `0x5d7360` WRAP_COMPARE_BITSETS_5D7360 — was SWAT_FN_WRAP_5D5690 - was SWAT_FN_WRAP_5D5690 - wrapper to COMPARE_BITSETS_5D5690 (tiny sweep)
- `0x5da8f0` WRAP_GATED_CALL_5DAC20_5DA8F0 — was SWAT_FN_WRAP_5DAC00 - was SWAT_FN_WRAP_5DAC00 - wrapper to GATED_CALL_5DAC20_5DAC00 (tiny sweep)
- `0x5e8700` WRAP_VCALL5C_5E8700 — was SWAT_FN_WRAP_623E30 - was SWAT_FN_WRAP_623E30 - wrapper to VCALL5C_623E30 (tiny sweep)
- `0x5e8710` WRAP_VCALL60_5E8710 — was SWAT_FN_WRAP_623E40 - was SWAT_FN_WRAP_623E40 - wrapper to VCALL60_623E40 (tiny sweep)
- `0x61a160` WRAP_GATED_CALL_471250_61A160 — was SWAT_FN_WRAP_6271A0 - was SWAT_FN_WRAP_6271A0 - wrapper to GATED_CALL_471250_6271A0 (tiny sweep)
- `0x61ab60` WRAP_GATED_CALL_471250_61AB60 — was SWAT_FN_WRAP_6274C0 - was SWAT_FN_WRAP_6274C0 - wrapper to GATED_CALL_471250_6274C0 (tiny sweep)

WRAP_<addr> renamed to WRAP_<target-stem>_<addr> (bare) where targets became semantic in 3C-24..31; 5 self-suffix wrappers resolved by decompile (targets 4e03f0/4e90b0/537680/559350/vcall24 dispatch). Remaining WRAP_ (26) await target naming in section sweeps.

## Batch 3C-38 — 0x577000-0x587000 section sweep (70 placeholders, Tier-2 pattern names)

- `0x577060` HANDLE_GET_577060 — was SWAT_FN_FN_577060 - two-level handle lookup param1+0x10 table tag check (tentative pattern)
- `0x5772d0` CHECK_VCALL14_5772D0 — was SWAT_FN_FN_5772D0 - vcall+0x14==2 gate compare (tentative pattern)
- `0x5773c0` UPDATE_PAIR_5773C0 — was SWAT_FN_FN_5773C0 - 55ec60 lookups + NEGATE_FIELD_573E70 (tentative pattern)
- `0x577670` RELEASE_ALL_577670 — was SWAT_FN_FN_577670 - vcall+0xc gate delete [0x19] free array [0x22] (tentative pattern)
- `0x578500` SUM1C_578500 — was SWAT_FN_FN_578500 - sum template prologue base 0x98 (tentative pattern)
- `0x5785b0` SET_RECT_FROM2_5785B0 — was SWAT_FN_FN_5785B0 - store pair + SetRect defaults (tentative pattern)
- `0x57a1b0` INIT_TABLE_57A1B0 — was SWAT_FN_FN_57A1B0 - alloc param2*4+4 fill via ftol loop (tentative pattern)
- `0x57a650` STEP_57A650 — was SWAT_FN_FN_57A650 - sign step via global vcall+4/+8 (tentative pattern)
- `0x57a870` BUILD_SHORTS_57A870 — was SWAT_FN_FN_57A870 - cap 0x7ff loop 564510 shorts (tentative pattern)
- `0x57ad70` INIT_STATE_57AD70 — was SWAT_FN_FN_57AD70 - DAT_73e3c0=this 5878c0 state fields (tentative pattern)
- `0x57afa0` UPDATE_STATE_57AFA0 — was SWAT_FN_FN_57AFA0 - param1==4 gate counter DAT_6f83bc (tentative pattern)
- `0x57b0e0` ACCUMULATE_A_57B0E0 — was SWAT_FN_FN_57B0E0 - float accumulate fields gated by [0xf4] (tentative pattern)
- `0x57b2c0` ACCUMULATE_B_57B2C0 — was SWAT_FN_FN_57B2C0 - float accumulate twin (tentative pattern)
- `0x57b390` PROCESS_57B390 — was SWAT_FN_FN_57B390 - ushort list walk big (tentative pattern)
- `0x57b790` CHECK_LIST_57B790 — was SWAT_FN_FN_57B790 - bool list walk big (tentative pattern)
- `0x57b9c0` CHECK_LIST_B_57B9C0 — was SWAT_FN_FN_57B9C0 - bool list walk twin (tentative pattern)
- `0x57bc50` CTOR_665BC4_57BC50 — was SWAT_FN_FN_57BC50 - base 56b5d0 + vptr 665bc4 + 55f520 alloc (tentative pattern)
- `0x57c150` PROCESS_57C150 — was SWAT_FN_FN_57C150 - vcall+0xc gated process (tentative pattern)
- `0x57c2d0` RELEASE_IF_PARAM0_57C2D0 — was SWAT_FN_FN_57C2D0 - ensure-prologue; param0 delete [0x13]; vcall obj+0x1c (tentative pattern)
- `0x57c360` DRAW_57C360 — was SWAT_FN_FN_57C360 - byte+0x14&1 gate draw vcall (tentative pattern)
- `0x57c4f0` DRAW_B_57C4F0 — was SWAT_FN_FN_57C4F0 - flags 1|2 gate draw (tentative pattern)
- `0x57c660` UPDATE_57C660 — was SWAT_FN_FN_57C660 - byte+0x14&0x10 gate update (tentative pattern)
- `0x57ca10` ALLOC_NODE_57CA10 — was SWAT_FN_FN_57CA10 - if [0xc]==0: 57d240 resolve alloc 0x20 (tentative pattern)
- `0x57caf0` FIND_OR_CREATE_57CAF0 — was SWAT_FN_FN_57CAF0 - ensure-prologue find-or-create (tentative pattern)
- `0x57ce70` PROCESS_BIG_57CE70 — was SWAT_FN_FN_57CE70 - ushort walk big (tentative pattern)
- `0x57d240` SCAN_STR_57D240 — was SWAT_FN_FN_57D240 - char scan loop local buffer (tentative pattern)
- `0x57d680` RELEASE_ALL_B_57D680 — was SWAT_FN_FN_57D680 - delete [0x30], string [0x31], frees, HEAP_CLEAR x3 (tentative pattern)
- `0x57df30` PROCESS_BIG_B_57DF30 — was SWAT_FN_FN_57DF30 - big process unreachable blocks (tentative pattern)
- `0x57e410` DISPATCH_57E410 — was SWAT_FN_FN_57E410 - ensure-prologue loop over [0xe] (tentative pattern)
- `0x57e6c0` CREATE_NODE_57E6C0 — was SWAT_FN_FN_57E6C0 - alloc 0xc via 570580 init (tentative pattern)
- `0x57e840` GET_OR_CREATE_57E840 — was SWAT_FN_FN_57E840 - 56b670 find else alloc 0x88 ctor (tentative pattern)
- `0x57e9f0` SUM1C_B_57E9F0 — was SWAT_FN_FN_57E9F0 - sum vcall+0x1c base 0x1c8 (tentative pattern)
- `0x57eaf0` SUM_LOOP_57EAF0 — was SWAT_FN_FN_57EAF0 - 56e4f0 accumulation loop (tentative pattern)
- `0x57ed20` CTOR_665C5C_57ED20 — was SWAT_FN_FN_57ED20 - base 56b930 HEAP_INIT vptr 665c5c (tentative pattern)
- `0x57f010` PROCESS_C_57F010 — was SWAT_FN_FN_57F010 - bool process big (tentative pattern)
- `0x57f3e0` PROCESS_57F3E0 — was SWAT_FN_FN_57F3E0 - stack struct process (tentative pattern)
- `0x57f650` PROCESS_B_57F650 — was SWAT_FN_FN_57F650 - float locals process (tentative pattern)
- `0x581090` BLEND_BYTES_581090 — was SWAT_FN_FN_581090 - palette DAT_73e440 add clamp 255 per byte (tentative pattern)
- `0x581150` COLLECT2_581150 — was SWAT_FN_FN_581150 - iterate [0x8c] records into locals (tentative pattern)
- `0x5811f0` COLLECT2_B_5811F0 — was SWAT_FN_FN_5811F0 - collect via vcall+0x14 (tentative pattern)
- `0x581cb0` FIND_BEST_581CB0 — was SWAT_FN_FN_581CB0 - 1e8 best-init search (tentative pattern)
- `0x582310` FIND_BY_ID_582310 — was SWAT_FN_FN_582310 - stride 0x54 records lookup (tentative pattern)
- `0x5825f0` PROCESS_5825F0 — was SWAT_FN_FN_5825F0 - calls FIND_BEST_581CB0 + 800-float buf (tentative pattern)
- `0x582da0` SUM_SCORES_582DA0 — was SWAT_FN_FN_582DA0 - weighted sum formula fields (tentative pattern)
- `0x582e60` INIT_ARRAYS_582E60 — was SWAT_FN_FN_582E60 - alloc param4<<5 and param4*8 arrays (tentative pattern)
- `0x582f90` GET_BY_HANDLE_582F90 — was SWAT_FN_FN_582F90 - two-level handle lookup (tentative pattern)
- `0x5830e0` PROCESS_FLOATS_5830E0 — was SWAT_FN_FN_5830E0 - float locals process (tentative pattern)
- `0x583680` FIND_PATH_583680 — was SWAT_FN_FN_583680 - path find via global+0x54 (tentative pattern)
- `0x583aa0` CLEAR_LIST_583AA0 — was SWAT_FN_FN_583AA0 - walk +0xc chain free [8]/[4] (tentative pattern)
- `0x583b80` BUILD_LIST_583B80 — was SWAT_FN_FN_583B80 - stack locals list build (tentative pattern)
- `0x583e70` BUILD_KEY_583E70 — was SWAT_FN_FN_583E70 - key array indices via 556070/(diff)/0x54 (tentative pattern)
- `0x583fe0` FIND_MANY_583FE0 — was SWAT_FN_FN_583FE0 - vcall+0x28 gate zero 0x1f stack (tentative pattern)
- `0x584200` LOCKED_COPY_584200 — was SWAT_FN_FN_584200 - dims via GET_DIMS_56B120, surface lock 56b160 (tentative pattern)
- `0x584320` LOCKED_COPY_B_584320 — was SWAT_FN_FN_584320 - locked copy twin (tentative pattern)
- `0x584530` LOCKED_COPY_C_584530 — was SWAT_FN_FN_584530 - locked copy EH variant (tentative pattern)
- `0x5847a0` LOCKED_SCAN_5847A0 — was SWAT_FN_FN_5847A0 - dims>>1 lock pointers scan (tentative pattern)
- `0x584900` LOCKED_SCAN_B_584900 — was SWAT_FN_FN_584900 - locked scan twin (tentative pattern)
- `0x584a60` LOCKED_SCAN_C_584A60 — was SWAT_FN_FN_584A60 - locked scan variant (tentative pattern)
- `0x584c40` LOCKED_SCAN_D_584C40 — was SWAT_FN_FN_584C40 - locked scan variant (tentative pattern)
- `0x585240` LOCKED_COPY_585240 — was SWAT_FN_FN_585240 - dims stride compute + lock (tentative pattern)
- `0x585360` LOCKED_COPY_B_585360 — was SWAT_FN_FN_585360 - locked copy twin (tentative pattern)
- `0x5854a0` INIT_STATE_5854A0 — was SWAT_FN_FN_5854A0 - local vptr 65d7b4 state init (tentative pattern)
- `0x585bc0` LOCKED_UPDATE_585BC0 — was SWAT_FN_FN_585BC0 - critsec +0x20 enter gated [0x38] (tentative pattern)
- `0x585cb0` LOCKED_UPDATE_B_585CB0 — was SWAT_FN_FN_585CB0 - byte+4&4 gate critsec update (tentative pattern)
- `0x585e40` LOCKED_PROCESS_585E40 — was SWAT_FN_FN_585E40 - critsec local process (tentative pattern)
- `0x585f90` WAIT_EVENT_585F90 — was SWAT_FN_FN_585F90 - WaitForSingleObject 100ms loop (tentative pattern)
- `0x586360` READ_BMP_HEADER_586360 — was SWAT_FN_FN_586360 - read 0xe magic 0x4d42 then 0x28 header (tentative pattern)
- `0x586440` PROCESS_PIXELS_586440 — was SWAT_FN_FN_586440 - pixel process dims stride (tentative pattern)
- `0x5865d0` PROCESS_PIXELS_B_5865D0 — was SWAT_FN_FN_5865D0 - pixel process twin (tentative pattern)
- `0x586770` INIT_STATE_B_586770 — was SWAT_FN_FN_586770 - init state twin vptr 65d7b4 (tentative pattern)

All FN_FN_ placeholders in 0x577000-0x587000 named from REA heads at Tier-2 pattern threshold: surface-lock pixel processors (584xxx/585xxx/586xxx), packet builders by opcode, state-machine helpers, matrix/sum templates. Bare names, tentative pattern comments. Deferred in-note: large process bodies (57f3e0/57f650/581cb0/582310/5830e0) named by dominant shape only.

## Batch 3C-37 — WRAP_ upgrades for targets named in tiny sweeps + self-suffix resolutions

- `0x4e03d0` WRAP_4E03F0_4E03D0 — was SWAT_FN_WRAP_4E03D0 - was SWAT_FN_WRAP_4E03D0 - self-suffix resolved: forwards (param,0,1) to 4e03f0
- `0x4e9030` WRAP_4E90B0_4E9030 — was SWAT_FN_WRAP_4E9030 - was SWAT_FN_WRAP_4E9030 - dispatch by param3 1/2/3 to 4e90b0 bases (tentative pattern)
- `0x5362e0` GATED_CALL_537680_5362E0 — was SWAT_FN_WRAP_5362E0 - was SWAT_FN_WRAP_5362E0 - if [this+0x24] call 537680(param) (tentative pattern)
- `0x552380` WRAP_BIG_47CA40_552380 — was SWAT_FN_WRAP_47CA40 - was SWAT_FN_WRAP_47CA40 - wrapper to BIG_47CA40 blob (bare prefix drop)
- `0x559330` WRAP_559350_559330 — was SWAT_FN_WRAP_559330 - was SWAT_FN_WRAP_559330 - forwards args +1 to 559350
- `0x55e8f0` WRAP_GATED_CALL_5560A0_55E8F0 — was SWAT_FN_WRAP_57E800 - was SWAT_FN_WRAP_57E800 - wrapper to GATED_CALL_5560A0_57E800 (tiny sweep)
- `0x55f4e0` WRAP_GATED_CALL_56B440_55F4E0 — was SWAT_FN_WRAP_568280 - was SWAT_FN_WRAP_568280 - wrapper to GATED_CALL_56B440_568280 (tiny sweep)
- `0x55f650` WRAP_VCALLC_55F650 — was SWAT_FN_WRAP_5687B0 - was SWAT_FN_WRAP_5687B0 - wrapper to VCALLC_5687B0 (tiny sweep)
- `0x59c490` DISPATCH_VCALL24_59C490 — was SWAT_FN_WRAP_59C490 - was SWAT_FN_WRAP_59C490 - 59b670(param1,param2,0) then 3x vcall param2+0x24 (tentative pattern)
- `0x5a08b0` WRAP_INIT_FROM_THIS_BYTE_5A08B0 — was SWAT_FN_WRAP_5A3600 - was SWAT_FN_WRAP_5A3600 - wrapper to INIT_FROM_THIS_BYTE_5A3600
- `0x5a2860` WRAP_GATED_CALL_59DC40_5A2860 — was SWAT_FN_WRAP_5A2C50 - was SWAT_FN_WRAP_5A2C50 - wrapper to GATED_CALL_59DC40_5A2C50 (tiny sweep)
- `0x5a2870` WRAP_GATED_CALL_62D225_5A2870 — was SWAT_FN_WRAP_59DCB0 - was SWAT_FN_WRAP_59DCB0 - wrapper to GATED_CALL_62D225_59DCB0 (tiny sweep)
- `0x5d7000` WRAP_IS_BIT_SET_5D7000 — was SWAT_FN_WRAP_5D4A20 - was SWAT_FN_WRAP_5D4A20 - wrapper to IS_BIT_SET_5D4A20 (tiny sweep)
- `0x5d7360` WRAP_COMPARE_BITSETS_5D7360 — was SWAT_FN_WRAP_5D5690 - was SWAT_FN_WRAP_5D5690 - wrapper to COMPARE_BITSETS_5D5690 (tiny sweep)
- `0x5da8f0` WRAP_GATED_CALL_5DAC20_5DA8F0 — was SWAT_FN_WRAP_5DAC00 - was SWAT_FN_WRAP_5DAC00 - wrapper to GATED_CALL_5DAC20_5DAC00 (tiny sweep)
- `0x5e8700` WRAP_VCALL5C_5E8700 — was SWAT_FN_WRAP_623E30 - was SWAT_FN_WRAP_623E30 - wrapper to VCALL5C_623E30 (tiny sweep)
- `0x5e8710` WRAP_VCALL60_5E8710 — was SWAT_FN_WRAP_623E40 - was SWAT_FN_WRAP_623E40 - wrapper to VCALL60_623E40 (tiny sweep)
- `0x61a160` WRAP_GATED_CALL_471250_61A160 — was SWAT_FN_WRAP_6271A0 - was SWAT_FN_WRAP_6271A0 - wrapper to GATED_CALL_471250_6271A0 (tiny sweep)
- `0x61ab60` WRAP_GATED_CALL_471250_61AB60 — was SWAT_FN_WRAP_6274C0 - was SWAT_FN_WRAP_6274C0 - wrapper to GATED_CALL_471250_6274C0 (tiny sweep)

WRAP_<addr> renamed to WRAP_<target-stem>_<addr> (bare) where targets became semantic in 3C-24..31; 5 self-suffix wrappers resolved by decompile (targets 4e03f0/4e90b0/537680/559350/vcall24 dispatch). Remaining WRAP_ (26) await target naming in section sweeps.

## Batch 3C-39 — 0x587000-0x5a7000 sections (587 tail 3 + 597 section 90 placeholders, Tier-2 REA-head names)

- `0x5874f0` PROCESS_5874F0 — was SWAT_FN_FN_5874F0 - bool process big stack locals (tentative pattern)
- `0x587a90` FIND_FLOAT_587A90 — was SWAT_FN_FN_587A90 - DAT_6b1e74[param6] -1 sentinel float lookup (tentative pattern)
- `0x588140` FIND_588140 — was SWAT_FN_FN_588140 - stores param7 + float search (tentative pattern)
- `0x59a2f0` SNAPSHOT_GLOBALS_59A2F0 — was SWAT_FN_FN_59A2F0 - globals DAT_73f46c/468 from fields +30/+a4 ROUND (tentative pattern)
- `0x59a450` SNAPSHOT_GLOBALS_B_59A450 — was SWAT_FN_FN_59A450 - globals snapshot twin fields +90/fc/b4 (tentative pattern)
- `0x59a5a0` PROCESS_BIG_59A5A0 — was SWAT_FN_FN_59A5A0 - param2>>1 loop resize-ish process (tentative pattern)
- `0x59ac90` COPY_STR_59AC90 — was SWAT_FN_FN_59AC90 - string copy local buffer (tentative pattern)
- `0x59aff0` INIT_CTX_59AFF0 — was SWAT_FN_FN_59AFF0 - validate s_1_1_3 + 0x38 init callbacks into ctx (tentative pattern)
- `0x59b100` INFLATE_STATE_59B100 — was SWAT_FN_FN_59B100 - zlib inflate state switch loop (tentative pattern)
- `0x59b530` CRC32_59B530 — was SWAT_FN_FN_59B530 - CRC32 table DAT_665e08 update loop
- `0x59b6f0` ALLOC2_59B6F0 — was SWAT_FN_FN_59B6F0 - alloc via vcall+0x20(1,0x40) + (8,0x5a0) (tentative pattern)
- `0x59c4d0` ADLER_59C4D0 — was SWAT_FN_FN_59C4D0 - hi/lo16 accumulate checksum loop (tentative pattern)
- `0x59c670` INFLATE_PROCESS_59C670 — was SWAT_FN_FN_59C670 - inflate process big (tentative pattern)
- `0x59ce40` INFLATE_CODES_59CE40 — was SWAT_FN_FN_59CE40 - oversubscribed dynamic bit lengths via 59cef0 (tentative pattern)
- `0x59cef0` INFLATE_CORE_59CEF0 — was SWAT_FN_FN_59CEF0 - huffman decode core (tentative pattern)
- `0x59d3c0` INFLATE_FIXED_59D3C0 — was SWAT_FN_FN_59D3C0 - fixed block entry tables DAT_666284/66300 (tentative pattern)
- `0x59d580` INFLATE_BITS_59D580 — was SWAT_FN_FN_59D580 - bit pull window fields (tentative pattern)
- `0x59d6c0` INFLATE_PROCESS_B_59D6C0 — was SWAT_FN_FN_59D6C0 - inflate process twin (tentative pattern)
- `0x59da50` CTOR_666470_59DA50 — was SWAT_FN_FN_59DA50 - ctor vptr 666470 pair DTOR_666470_59DB40 (tentative pattern)
- `0x59dbb0` PROCESS_59DBB0 — was SWAT_FN_FN_59DBB0 - stack128 process (tentative pattern)
- `0x59dfc0` RELEASE_STRINGS_59DFC0 — was SWAT_FN_FN_59DFC0 - refcount release strings +0xbc/+0x14 zero (tentative pattern)
- `0x59e110` DTOR_666494_59E110 — was SWAT_FN_FN_59E110 - first vptr 666494 (tentative pattern)
- `0x59e310` CLEAR_WALK_59E310 — was SWAT_FN_FN_59E310 - walk+erase iter 5ba310 erase 5adb60 (tentative pattern)
- `0x59e3d0` CLEAR_WALK_B_59E3D0 — was SWAT_FN_FN_59E3D0 - walk+erase iter 5d4510 erase 5ab850 (tentative pattern)
- `0x59e810` FIND_LT_59E810 — was SWAT_FN_FN_59E810 - walk [0x1dc] list u16+4 < param3 (tentative pattern)
- `0x59e900` LOCKED_PROCESS_59E900 — was SWAT_FN_FN_59E900 - critsec local process (tentative pattern)
- `0x59eb70` INIT_CRITSEC_59EB70 — was SWAT_FN_FN_59EB70 - vptr LAB_66647c InitializeCriticalSection(this+2) (tentative pattern)
- `0x59ed20` CLEAR_WALK_C_59ED20 — was SWAT_FN_FN_59ED20 - walk+erase iter 5b5cf0 erase 5abd00 (tentative pattern)
- `0x59edf0` CLEAR_WALK_D_59EDF0 — was SWAT_FN_FN_59EDF0 - walk+erase iter 5ab170 erase 5aabd0 (tentative pattern)
- `0x59eec0` CLEAR_WALK_E_59EEC0 — was SWAT_FN_FN_59EEC0 - walk+erase iter 5ab410 erase 5ac1c0 (tentative pattern)
- `0x59ef90` CLEAR_WALK_F_59EF90 — was SWAT_FN_FN_59EF90 - walk+erase iter 5ab4f0 erase 5ac890 (tentative pattern)
- `0x59f060` CLEAR_WALK_G_59F060 — was SWAT_FN_FN_59F060 - walk+erase iter 5d44c0 erase 5acd10 (tentative pattern)
- `0x59f130` DTOR_6664AC_59F130 — was SWAT_FN_FN_59F130 - first vptr 6664ac release chain (tentative pattern)
- `0x59f380` LOCKED_PROCESS_B_59F380 — was SWAT_FN_FN_59F380 - critsec+8 process (tentative pattern)
- `0x59f580` LOCKED_SET_59F580 — was SWAT_FN_FN_59F580 - critsec enter param compare loop (tentative pattern)
- `0x59f670` LOCKED_CLEAR_59F670 — was SWAT_FN_FN_59F670 - critsec if [0x38] 5b6800(1) clear (tentative pattern)
- `0x59f700` LOCKED_CALL_59F700 — was SWAT_FN_FN_59F700 - critsec call 59f670 gated (tentative pattern)
- `0x59f8c0` LOCKED_ADDREF_59F8C0 — was SWAT_FN_FN_59F8C0 - critsec 59f670 + param InterlockedIncrement (tentative pattern)
- `0x59fa80` CREATE_OBJ_11EC_59FA80 — was SWAT_FN_FN_59FA80 - alloc 0x11ec + ctor 5a44b0 (tentative pattern)
- `0x59fb40` LOCKED_PROCESS_C_59FB40 — was SWAT_FN_FN_59FB40 - critsec process (tentative pattern)
- `0x59fd10` LOCKED_FIND_59FD10 — was SWAT_FN_FN_59FD10 - critsec find return int* (tentative pattern)
- `0x59ff00` RELEASE_CHAIN_59FF00 — was SWAT_FN_FN_59FF00 - 5d4b80 release states x6 (tentative pattern)
- `0x5a0020` LOCKED_SET_5A0020 — was SWAT_FN_FN_5A0020 - critsec if [0xec]!=param set (tentative pattern)
- `0x5a0130` PROCESS_BIG_5A0130 — was SWAT_FN_FN_5A0130 - 1024-byte buffer process (tentative pattern)
- `0x5a02c0` LOCKED_PROCESS_5A02C0 — was SWAT_FN_FN_5A02C0 - critsec param+8 process (tentative pattern)
- `0x5a0400` LOCKED_PROCESS_B_5A0400 — was SWAT_FN_FN_5A0400 - critsec process twin (tentative pattern)
- `0x5a0540` LOCKED_INIT_5A0540 — was SWAT_FN_FN_5A0540 - critsec INIT_FROM_THIS_BYTE_5A3600 (tentative pattern)
- `0x5a06f0` RELEASE_STRING_5A06F0 — was SWAT_FN_FN_5A06F0 - refcount release at +0x2c (tentative pattern)
- `0x5a07d0` RELEASE_STRING_B_5A07D0 — was SWAT_FN_FN_5A07D0 - refcount release at +0x3c (tentative pattern)
- `0x5a08e0` INIT_FROM_STR_5A08E0 — was SWAT_FN_FN_5A08E0 - *this=*param byte 484a40 STRING_ERASE_4659B0 (tentative pattern)
- `0x5a0a40` LOCKED_PROCESS_C_5A0A40 — was SWAT_FN_FN_5A0A40 - critsec process C (tentative pattern)
- `0x5a0bd0` LOCKED_WALK_5A0BD0 — was SWAT_FN_FN_5A0BD0 - critsec walk template (tentative pattern)
- `0x5a0ca0` LOCKED_WALK_B_5A0CA0 — was SWAT_FN_FN_5A0CA0 - critsec walk twin (tentative pattern)
- `0x5a0d90` PARSE_FLAG_5A0D90 — was SWAT_FN_FN_5A0D90 - byte flag parse local18 (tentative pattern)
- `0x5a0e80` PROCESS_BIG_B_5A0E80 — was SWAT_FN_FN_5A0E80 - big process stack params (tentative pattern)
- `0x5a11f0` PROCESS_BIG_C_5A11F0 — was SWAT_FN_FN_5A11F0 - process locals (tentative pattern)
- `0x5a1420` PROCESS_BIG_D_5A1420 — was SWAT_FN_FN_5A1420 - process critsec local (tentative pattern)
- `0x5a1820` PROCESS_BIG_E_5A1820 — was SWAT_FN_FN_5A1820 - process locals (tentative pattern)
- `0x5a1a40` LOCKED_GET_5A1A40 — was SWAT_FN_FN_5A1A40 - critsec get [0x84] fallback (tentative pattern)
- `0x5a1b30` LOCKED_SET_5A1B30 — was SWAT_FN_FN_5A1B30 - critsec lookup param+0xc (tentative pattern)
- `0x5a1c20` LOCKED_SET_B_5A1C20 — was SWAT_FN_FN_5A1C20 - critsec set twin (tentative pattern)
- `0x5a1d60` LOCKED_FIND_5A1D60 — was SWAT_FN_FN_5A1D60 - critsec find bool (tentative pattern)
- `0x5a1e50` LOCKED_FIND_B_5A1E50 — was SWAT_FN_FN_5A1E50 - critsec find twin (tentative pattern)
- `0x5a1ff0` LOCKED_SET_C_5A1FF0 — was SWAT_FN_FN_5A1FF0 - critsec set C (tentative pattern)
- `0x5a20b0` LOCKED_WALK_C_5A20B0 — was SWAT_FN_FN_5A20B0 - critsec walk template C (tentative pattern)
- `0x5a2180` INIT_BASE_5A2180 — was SWAT_FN_FN_5A2180 - [1]=0 vptr LAB_66647c base init (tentative pattern)
- `0x5a23b0` CLEAR_WALK_5A23B0 — was SWAT_FN_FN_5A23B0 - walk+erase iter 5ba310 erase 486050 (tentative pattern)
- `0x5a24c0` INIT_WITH_ADDREF_5A24C0 — was SWAT_FN_FN_5A24C0 - vptr LAB_66647c param addref (tentative pattern)
- `0x5a2720` RELEASE_CHAIN_B_5A2720 — was SWAT_FN_FN_5A2720 - vptr 6664b4 release states 9.. (tentative pattern)
- `0x5a2900` CLEAR_LIST_B_5A2900 — was SWAT_FN_FN_5A2900 - vptr 6664bc list unlink loop (tentative pattern)
- `0x5a2d10` PROCESS_5A2D10 — was SWAT_FN_FN_5A2D10 - stack params process (tentative pattern)
- `0x5a30b0` PROCESS_B_5A30B0 — was SWAT_FN_FN_5A30B0 - process local38 array (tentative pattern)
- `0x5a32d0` PROCESS_C_5A32D0 — was SWAT_FN_FN_5A32D0 - process locals (tentative pattern)
- `0x5a3720` CREATE_NODE_WRAPPED_5A3720 — was SWAT_FN_FN_5A3720 - alloc 0x10 + CTOR_66680C_5B7F80 (tentative pattern)
- `0x5a3820` PROCESS_D_5A3820 — was SWAT_FN_FN_5A3820 - process byte scan (tentative pattern)
- `0x5a3ac0` MAP_CHAR_5A3AC0 — was SWAT_FN_FN_5A3AC0 - toupper switch -0x42 map to 0..6 (tentative pattern)
- `0x5a3d00` CALL_5B8050_5A3D00 — was SWAT_FN_FN_5A3D00 - calls SET_U16TRIPLE_5B8050(0,0) init (tentative pattern)
- `0x5a3e90` PROCESS_E_5A3E90 — was SWAT_FN_FN_5A3E90 - CRT_CHKSTK probe process (tentative pattern)
- `0x5a4120` FIND_CDKEY_5A4120 — was SWAT_FN_FN_5A4120 - PTR_s_SOFTWARE_WON_CDKeys table (tentative pattern)
- `0x5a44b0` INIT_WRAPPED_5A44B0 — was SWAT_FN_FN_5A44B0 - 5a00d0 + 5bf3c0 init (tentative pattern)
- `0x5a45b0` DTOR_666500_5A45B0 — was SWAT_FN_FN_5A45B0 - first vptr 666500 release (tentative pattern)
- `0x5a47a0` RELEASE_CHAIN_C_5A47A0 — was SWAT_FN_FN_5A47A0 - critsec local release [0x8c] refcount (tentative pattern)
- `0x5a48f0` CLEAR_LIST_B_5A48F0 — was SWAT_FN_FN_5A48F0 - walk [0x60] list free links (tentative pattern)
- `0x5a49e0` CLEAR_LIST_C_5A49E0 — was SWAT_FN_FN_5A49E0 - walk list free links twin (tentative pattern)
- `0x5a4ad0` DTOR_6664E0_5A4AD0 — was SWAT_FN_FN_5A4AD0 - first vptr 6664e0 (tentative pattern)
- `0x5a4e90` PACKET_INIT_5A4E90 — was SWAT_FN_FN_5A4E90 - stream ctor 5b9bf0(4,1) APPEND_BYTE/WORD packet init (tentative pattern)
- `0x5a4fa0` PROCESS_B_5A4FA0 — was SWAT_FN_FN_5A4FA0 - process locals (tentative pattern)
- `0x5a52c0` PROCESS_B_B_5A52C0 — was SWAT_FN_FN_5A52C0 - process stream 5b9bf0 (tentative pattern)
- `0x5a6210` READ_U16_DISPATCH_5A6210 — was SWAT_FN_FN_5A6210 - GET_U16_5B8DC0 + 5b8b30 + 5d8740 (tentative pattern)
- `0x5a6660` PROCESS_C_5A6660 — was SWAT_FN_FN_5A6660 - process locals (tentative pattern)
- `0x5a69a0` PROCESS_D_5A69A0 — was SWAT_FN_FN_5A69A0 - process locals twin (tentative pattern)
- `0x5a6bc0` PROCESS_E_5A6BC0 — was SWAT_FN_FN_5A6BC0 - process locals (tentative pattern)
- `0x5a6e30` PROCESS_F_5A6E30 — was SWAT_FN_FN_5A6E30 - loop 0x100 process (tentative pattern)

Address-order continuation: 0x587000-0x597000 had only 3 placeholders left (large bodies 714-976 bytes, deep-read heads), combined with 0x597000-0x5a7000 section (90). Region includes embedded zlib inflate (CRC32_59B530 table loop, INFLATE_CORE_59CEF0 oversubscribed codes, INFLATE_FIXED_59D3C0), critsec-locked walk/clear templates in 0x59exxx-0x5a2xxx, and packet builders. Bare names, tentative pattern comments; large process bodies named by dominant shape only.

## Batch 3C-40 — 0x5a7000-0x5b7000 section sweep (153 placeholders, Tier-2 REA-head names)

- `0x5a70b0` PROCESS_5A70B0 — was SWAT_FN_FN_5A70B0 - EH process deref (tentative pattern)
- `0x5a7240` PROCESS_B_5A7240 — was SWAT_FN_FN_5A7240 - 128-byte buffer process (tentative pattern)
- `0x5a7380` INIT_FIELDS_5A7380 — was SWAT_FN_FN_5A7380 - 5bf190 init byte+fields (tentative pattern)
- `0x5a7520` RELEASE_CHAIN_5A7520 — was SWAT_FN_FN_5A7520 - release [0x85e] refcount chain (tentative pattern)
- `0x5a7660` DTOR_666520_5A7660 — was SWAT_FN_FN_5A7660 - first vptr 666520 releases (tentative pattern)
- `0x5a7b30` RESOLVE_5A7B30 — was SWAT_FN_FN_5A7B30 - 5a8150 + 5a70b0 resolve (tentative pattern)
- `0x5a7bd0` CREATE_OBJ_70_5A7BD0 — was SWAT_FN_FN_5A7BD0 - alloc 0x70 + 4653f0(0) (tentative pattern)
- `0x5a7d20` RELEASE_REF_5A7D20 — was SWAT_FN_FN_5A7D20 - release [0x68] refcount (tentative pattern)
- `0x5a7dd0` RELEASE_REF_B_5A7DD0 — was SWAT_FN_FN_5A7DD0 - release [0x6c] refcount (tentative pattern)
- `0x5a7f30` RELEASE_REF_C_5A7F30 — was SWAT_FN_FN_5A7F30 - release [0xa4] refcount (tentative pattern)
- `0x5a8050` RELEASE_REF_D_5A8050 — was SWAT_FN_FN_5A8050 - release [0x98] refcount (tentative pattern)
- `0x5a8150` CREATE_OBJ_84_5A8150 — was SWAT_FN_FN_5A8150 - alloc 0x84 + 5b65a0 (tentative pattern)
- `0x5a8290` RELEASE_STRING_5A8290 — was SWAT_FN_FN_5A8290 - refcount release string [in_ECX+100] (tentative pattern)
- `0x5a8320` CREATE_OBJ_48_5A8320 — was SWAT_FN_FN_5A8320 - alloc 0x48 [0xcc]=100000 sentinel (tentative pattern)
- `0x5a8470` INIT_OR_CREATE_5A8470 — was SWAT_FN_FN_5A8470 - [0x33]=0x186a4 sentinel gated create (tentative pattern)
- `0x5a8c60` STR_ASSIGN_B_5A8C60 — was SWAT_FN_FN_5A8C60 - string assign self-append throw 629d9c (tentative pattern)
- `0x5a8d90` STR_RESIZE_5A8D90 — was SWAT_FN_FN_5A8D90 - len clamp throw detach 484920 (tentative pattern)
- `0x5a8ec0` STR_ASSIGN_C_5A8EC0 — was SWAT_FN_FN_5A8EC0 - string assign twin (tentative pattern)
- `0x5a8ff0` CLEAR_WALK_5A8FF0 — was SWAT_FN_FN_5A8FF0 - walk+erase iter 5d4510 erase 5ab850 (tentative pattern)
- `0x5a91a0` CLEAR_WALK_B_5A91A0 — was SWAT_FN_FN_5A91A0 - walk+erase iter 5ab170 erase 5aabd0 (tentative pattern)
- `0x5a9260` FIND_LT_STR_5A9260 — was SWAT_FN_FN_5A9260 - walk compare via WSTR_COMPARE_5AEA00 (tentative pattern)
- `0x5a9350` CLEAR_WALK_C_5A9350 — was SWAT_FN_FN_5A9350 - walk+erase iter 5ab410 erase 5ac1c0 (tentative pattern)
- `0x5a9410` STR_INIT_5A9410 — was SWAT_FN_FN_5A9410 - byte init EH (tentative pattern)
- `0x5a9630` CLEAR_WALK_D_5A9630 — was SWAT_FN_FN_5A9630 - walk+erase iter 5ab4f0 erase 5ac890 (tentative pattern)
- `0x5a96f0` CLEAR_WALK_E_5A96F0 — was SWAT_FN_FN_5A96F0 - walk+erase iter 5d44c0 erase 5acd10 (tentative pattern)
- `0x5a97b0` PROCESS_5A97B0 — was SWAT_FN_FN_5A97B0 - 4-local process (tentative pattern)
- `0x5a99b0` ADDREF_PARAM_5A99B0 — was SWAT_FN_FN_5A99B0 - addref [0xc] + ADDREF_COPY_5B5800 via param (tentative pattern)
- `0x5a9b90` CLEAR_LIST_5A9B90 — was SWAT_FN_FN_5A9B90 - walk [0x30] list free (tentative pattern)
- `0x5a9c30` RELEASE_REF_5A9C30 — was SWAT_FN_FN_5A9C30 - release [0x20] refcount (tentative pattern)
- `0x5a9cf0` RELEASE_REF_B_5A9CF0 — was SWAT_FN_FN_5A9CF0 - release [0x10] refcount (tentative pattern)
- `0x5a9d80` CLEAR_WALK_5A9D80 — was SWAT_FN_FN_5A9D80 - walk+erase iter 5ba310 erase 5adb60 (tentative pattern)
- `0x5a9e40` CLEAR_WALK_B_5A9E40 — was SWAT_FN_FN_5A9E40 - walk+erase iter 5ba310 erase 5adf70 (tentative pattern)
- `0x5a9f90` STR_RESERVE_5A9F90 — was SWAT_FN_FN_5A9F90 - len+param overflow throw CRT_THROW_STRTOOLONG (tentative pattern)
- `0x5aa060` STR_INSERT_5AA060 — was SWAT_FN_FN_5AA060 - string insert core bounds throw self-insert (tentative pattern)
- `0x5aa2f0` FIND_LT_B_5AA2F0 — was SWAT_FN_FN_5AA2F0 - BST [3] key walk (tentative pattern)
- `0x5aa3e0` ERASE_RANGE_5AA3E0 — was SWAT_FN_FN_5AA3E0 - walk+erase iter 5ba310 erase 5adb60 range (tentative pattern)
- `0x5aa490` FIND_STR_5AA490 — was SWAT_FN_FN_5AA490 - walk compare WSTR_COMPARE_5AEA00 (tentative pattern)
- `0x5aa5f0` ERASE_RANGE_B_5AA5F0 — was SWAT_FN_FN_5AA5F0 - walk+erase iter 5d4510 erase 5ab850 (tentative pattern)
- `0x5aa6a0` STR_INIT_B_5AA6A0 — was SWAT_FN_FN_5AA6A0 - byte init EH twin (tentative pattern)
- `0x5aa7c0` FIND_LT_C_5AA7C0 — was SWAT_FN_FN_5AA7C0 - BST [3] walk twin (tentative pattern)
- `0x5aa8b0` ERASE_RANGE2_5AA8B0 — was SWAT_FN_FN_5AA8B0 - walk+erase iter 5ba310 erase 486050 (tentative pattern)
- `0x5aa9c0` ERASE_RANGE2_B_5AA9C0 — was SWAT_FN_FN_5AA9C0 - walk+erase iter 5b5cf0 erase 5abd00 (tentative pattern)
- `0x5aaa70` FIND_CMP_5AAA70 — was SWAT_FN_FN_5AAA70 - walk COMPARE_6B_5B2020 compare (tentative pattern)
- `0x5aabd0` ITER_INC_5AB170_5AABD0 — was SWAT_FN_FN_5AABD0 - iterator increment via ITER_NEXT45_5AB170 (tentative pattern)
- `0x5aafb0` ERASE_RANGE2_C_5AAFB0 — was SWAT_FN_FN_5AAFB0 - walk+erase iter 5ab170 erase 5aabd0 (tentative pattern)
- `0x5ab060` INIT_FROM_OBJ_5AB060 — was SWAT_FN_FN_5AB060 - copy fields from param obj (tentative pattern)
- `0x5ab1c0` FIND_LT_B_5AB1C0 — was SWAT_FN_FN_5AB1C0 - BST walk u16 [4] (tentative pattern)
- `0x5ab5b0` CLEAR_WALK_H_5AB5B0 — was SWAT_FN_FN_5AB5B0 - walk+erase iter 5ba310 erase 5adf70 (tentative pattern)
- `0x5ab850` ITER_INC_5D4510_5AB850 — was SWAT_FN_FN_5AB850 - iterator increment via 5d4510 (tentative pattern)
- `0x5abd00` ITER_INC_5B5CF0_5ABD00 — was SWAT_FN_FN_5ABD00 - iterator increment via ITER_NEXT11_5B5CF0 (tentative pattern)
- `0x5ac1c0` ITER_INC_5AB410_5AC1C0 — was SWAT_FN_FN_5AC1C0 - iterator increment via ITER_NEXT55_5AB410 (tentative pattern)
- `0x5ac640` INSERT_NODE_5AC640 — was SWAT_FN_FN_5AC640 - alloc 0x58 node key copy 5ae5f0 (tentative pattern)
- `0x5ac890` ITER_INC_5AB4F0_5AC890 — was SWAT_FN_FN_5AC890 - iterator increment via ITER_NEXT35_5AB4F0 (tentative pattern)
- `0x5acd10` ITER_INC_5D44C0_5ACD10 — was SWAT_FN_FN_5ACD10 - iterator increment via 5d44c0 (tentative pattern)
- `0x5ad130` ERASE_RANGE2_D_5AD130 — was SWAT_FN_FN_5AD130 - walk+erase iter 5ba310 erase 5adb60 (tentative pattern)
- `0x5ad1f0` ERASE_RANGE2_E_5AD1F0 — was SWAT_FN_FN_5AD1F0 - walk+erase iter 5ba310 erase 5adf70 (tentative pattern)
- `0x5ad310` INSERT_NODE_B_5AD310 — was SWAT_FN_FN_5AD310 - alloc 0x18 node copy pair 5ae6f0 (tentative pattern)
- `0x5ad560` INSERT_NODE_C_5AD560 — was SWAT_FN_FN_5AD560 - alloc 0x30 node copy 5ae710 (tentative pattern)
- `0x5ad830` INSERT_NODE_D_5AD830 — was SWAT_FN_FN_5AD830 - alloc 0x48 node copy 5ae860 (tentative pattern)
- `0x5adb60` ITER_INC_5BA310_5ADB60 — was SWAT_FN_FN_5ADB60 - iterator increment via ITER_NEXT15_5BA310 (tentative pattern)
- `0x5adf70` ITER_INC_5BA310_5ADF70 — was SWAT_FN_FN_5ADF70 - iterator increment twin (tentative pattern)
- `0x5ae400` STR_INIT_5AE400 — was SWAT_FN_FN_5AE400 - byte init EH null check (tentative pattern)
- `0x5ae5f0` COPY_PAIR_5AE5F0 — was SWAT_FN_FN_5AE5F0 - pair copy string assign 484a90 (tentative pattern)
- `0x5ae710` STR_ASSIGN_5AE710 — was SWAT_FN_FN_5AE710 - string assign variant (tentative pattern)
- `0x5ae860` COPY_FIELDS_5AE860 — was SWAT_FN_FN_5AE860 - copy fields [1]/[4] (tentative pattern)
- `0x5aed70` DTOR_666638_5AED70 — was SWAT_FN_FN_5AED70 - first vptr 666638 RELEASE_WSA + timer dtor (tentative pattern)
- `0x5af3f0` INIT_CRITSEC_B_5AF3F0 — was SWAT_FN_FN_5AF3F0 - vptr LAB_66647c critsec init + INIT_FROM_THIS_5B1420 (tentative pattern)
- `0x5af550` DTOR_666664_5AF550 — was SWAT_FN_FN_5AF550 - first vptr 666664 dispatch release (tentative pattern)
- `0x5af6b0` LOCKED_FIND_5AF6B0 — was SWAT_FN_FN_5AF6B0 - critsec+8 find walk [0x60] (tentative pattern)
- `0x5af760` LOCKED_FIND_B_5AF760 — was SWAT_FN_FN_5AF760 - critsec find twin (tentative pattern)
- `0x5af810` LOCKED_FIND_C_5AF810 — was SWAT_FN_FN_5AF810 - critsec find twin C (tentative pattern)
- `0x5af9d0` SOCK_RECV_5AF9D0 — was SWAT_FN_FN_5AF9D0 - socket recv critsec sockaddr (tentative pattern)
- `0x5afbb0` SOCK_CONNECT_5AFBB0 — was SWAT_FN_FN_5AFBB0 - socket connect u_short port sockaddr (tentative pattern)
- `0x5afd00` SOCK_GETNAME_5AFD00 — was SWAT_FN_FN_5AFD00 - socket getname sockaddr out (tentative pattern)
- `0x5afe10` SOCK_GATED_5AFE10 — was SWAT_FN_FN_5AFE10 - HAS_ID_5AF8E0 gated socket op ret 0x186ae (tentative pattern)
- `0x5afeb0` SOCK_SELECT_5AFEB0 — was SWAT_FN_FN_5AFEB0 - fd_set x2 timeval select (tentative pattern)
- `0x5affe0` SOCK_SELECT_B_5AFFE0 — was SWAT_FN_FN_5AFFE0 - fd_set gated select (tentative pattern)
- `0x5b0090` SOCK_SELECT_C_5B0090 — was SWAT_FN_FN_5B0090 - fd_set gated select twin (tentative pattern)
- `0x5b0140` SOCK_RECV_B_5B0140 — was SWAT_FN_FN_5B0140 - socket recv buf/len (tentative pattern)
- `0x5b0260` SOCK_RECV_C_5B0260 — was SWAT_FN_FN_5B0260 - socket recv twin (tentative pattern)
- `0x5b0380` SOCK_SENDTO_5B0380 — was SWAT_FN_FN_5B0380 - sockaddr* to sendto critsec (tentative pattern)
- `0x5b04c0` SOCK_RECVFROM_5B04C0 — was SWAT_FN_FN_5B04C0 - sockaddr out recvfrom (tentative pattern)
- `0x5b0600` SOCK_NAME_5B0600 — was SWAT_FN_FN_5B0600 - sockaddr zero/name critsec (tentative pattern)
- `0x5b0690` SOCK_CLOSE_5B0690 — was SWAT_FN_FN_5B0690 - shutdown+closesocket linger retry
- `0x5b0900` RELEASE_ALL_5B0900 — was SWAT_FN_FN_5B0900 - walk-clear [0x90] free (tentative pattern)
- `0x5b0a70` CREATE_OBJ_84_5B0A70 — was SWAT_FN_FN_5B0A70 - alloc 0x84 ctor (tentative pattern)
- `0x5b0b60` CREATE_OBJ_6C_5B0B60 — was SWAT_FN_FN_5B0B60 - alloc 0x6c ctor (tentative pattern)
- `0x5b0cb0` CREATE_OBJ_88_5B0CB0 — was SWAT_FN_FN_5B0CB0 - alloc 0x88 ctor (tentative pattern)
- `0x5b0db0` CREATE_OBJ_90_5B0DB0 — was SWAT_FN_FN_5B0DB0 - alloc 0x90 ctor (tentative pattern)
- `0x5b0f20` CREATE_OBJ_70_5B0F20 — was SWAT_FN_FN_5B0F20 - alloc 0x70 + 4653f0 (tentative pattern)
- `0x5b1000` CREATE_OBJ_AC_5B1000 — was SWAT_FN_FN_5B1000 - alloc 0xac ctor (tentative pattern)
- `0x5b1130` CREATE_OBJ_74_5B1130 — was SWAT_FN_FN_5B1130 - alloc 0x74 ctor (tentative pattern)
- `0x5b1270` CREATE_OBJ_74_B_5B1270 — was SWAT_FN_FN_5B1270 - alloc 0x74 return-null ctor (tentative pattern)
- `0x5b1350` RELEASE_REF_5B1350 — was SWAT_FN_FN_5B1350 - release [0x70] refcount (tentative pattern)
- `0x5b1510` INIT_FROM_CHAR_5B1510 — was SWAT_FN_FN_5B1510 - byte param at [4] zero fields (tentative pattern)
- `0x5b1650` RESOLVE_HOST_5B1650 — was SWAT_FN_FN_5B1650 - gethostbyname hostent port (tentative pattern)
- `0x5b1870` PROCESS_5B1870 — was SWAT_FN_FN_5B1870 - locals process (tentative pattern)
- `0x5b1990` INIT_SOCKADDR_5B1990 — was SWAT_FN_FN_5B1990 - AF_INET=2 pair fields (tentative pattern)
- `0x5b1aa0` INIT_SOCKADDR_B_5B1AA0 — was SWAT_FN_FN_5B1AA0 - copy param 4 dwords to +0x14 (tentative pattern)
- `0x5b1ba0` INIT_SOCKADDR_IP_5B1BA0 — was SWAT_FN_FN_5B1BA0 - htonl/htons AF_INET store (tentative pattern)
- `0x5b1cb0` FIND_COLON_5B1CB0 — was SWAT_FN_FN_5B1CB0 - _memchr colon scan (tentative pattern)
- `0x5b1d50` FORMAT_ADDR_5B1D50 — was SWAT_FN_FN_5B1D50 - inet_ntoa format (tentative pattern)
- `0x5b1ec0` RESOLVE_AND_FMT_5B1EC0 — was SWAT_FN_FN_5B1EC0 - resolve via 5b1d40 format (tentative pattern)
- `0x5b20c0` INIT_WITH_5AF3F0_5B20C0 — was SWAT_FN_FN_5B20C0 - INIT_CRITSEC_B_5AF3F0 + zero fields (tentative pattern)
- `0x5b21f0` RELEASE_ALL_B_5B21F0 — was SWAT_FN_FN_5B21F0 - walk-clear [0x90] twin (tentative pattern)
- `0x5b2370` LOCKED_SET_5B2370 — was SWAT_FN_FN_5B2370 - critsec if [0x78]!=param set (tentative pattern)
- `0x5b2420` LOCKED_SET_B_5B2420 — was SWAT_FN_FN_5B2420 - critsec [0x7c] twin (tentative pattern)
- `0x5b2560` PROCESS_5B2560 — was SWAT_FN_FN_5B2560 - big process unreachable blocks (tentative pattern)
- `0x5b2850` LOCKED_SET_C_5B2850 — was SWAT_FN_FN_5B2850 - critsec [0x80] twin (tentative pattern)
- `0x5b2900` LOCKED_PROCESS_5B2900 — was SWAT_FN_FN_5B2900 - critsec this+2 process (tentative pattern)
- `0x5b2a90` REGISTER_5B2A90 — was SWAT_FN_FN_5B2A90 - critsec register obj (tentative pattern)
- `0x5b2c00` LOCKED_PROCESS_B_5B2C00 — was SWAT_FN_FN_5B2C00 - critsec process B (tentative pattern)
- `0x5b2db0` RELEASE_PAIR_5B2DB0 — was SWAT_FN_FN_5B2DB0 - 465bc0+5b6800 x2 fields (tentative pattern)
- `0x5b2ed0` RELEASE_REFS_5B2ED0 — was SWAT_FN_FN_5B2ED0 - release [0x70]/[0x74] refcounts (tentative pattern)
- `0x5b2f70` CTOR_666588_5B2F70 — was SWAT_FN_FN_5B2F70 - twin ctor vptr 666588 (tentative pattern)
- `0x5b3160` INIT_SOCKET_FIELDS_5B3160 — was SWAT_FN_FN_5B3160 - zero mode fields DAT_6b3d18/6b160c (tentative pattern)
- `0x5b31f0` PROCESS_BIG_5B31F0 — was SWAT_FN_FN_5B31F0 - 1024 buf TIMER_REMAINING loop (tentative pattern)
- `0x5b3580` WRAP_GET_OR_CLOSE_5B3580 — was SWAT_FN_FN_5B3580 - if [0x1f] GET_OR_CLOSE_5B3500 (tentative pattern)
- `0x5b3790` DTOR_66672C_5B3790 — was SWAT_FN_FN_5B3790 - first vptr 66672c EM_FREE member (tentative pattern)
- `0x5b38b0` PROCESS_TIMER_5B38B0 — was SWAT_FN_FN_5B38B0 - TIMER_REMAINING + SOCK_SELECT_C_5B0090 (tentative pattern)
- `0x5b3be0` START_MODE2_5B3BE0 — was SWAT_FN_FN_5B3BE0 - [0xa8]=2 CREATE_OBJ_88_5B0CB0 (tentative pattern)
- `0x5b3d40` LOCKED_PROCESS_5B3D40 — was SWAT_FN_FN_5B3D40 - global DAT_73f798 gate critsec (tentative pattern)
- `0x5b3e90` SOCK_RECV_LOOP_5B3E90 — was SWAT_FN_FN_5B3E90 - TIMER_REMAINING loop SOCK_RECV_B_5B0140 (tentative pattern)
- `0x5b3f30` SOCK_DISPATCH_5B3F30 — was SWAT_FN_FN_5B3F30 - TIMER gate GET_BYTE51 dispatch sendto/recv (tentative pattern)
- `0x5b41f0` DTOR_666608_5B41F0 — was SWAT_FN_FN_5B41F0 - first vptr 666608 walk release (tentative pattern)
- `0x5b4310` CLEAR_WALK_H_5B4310 — was SWAT_FN_FN_5B4310 - walk+erase iter 5b5cf0 erase 5abd00 (tentative pattern)
- `0x5b43e0` PROCESS_5B43E0 — was SWAT_FN_FN_5B43E0 - walk [0x38] dict (tentative pattern)
- `0x5b4550` LOCKED_FIND_5B4550 — was SWAT_FN_FN_5B4550 - critsec+0x18 find param (tentative pattern)
- `0x5b4610` LOCKED_FIND_B_5B4610 — was SWAT_FN_FN_5B4610 - critsec+0x18 find twin (tentative pattern)
- `0x5b4720` LOCKED_FIND_C_5B4720 — was SWAT_FN_FN_5B4720 - critsec+0x18 DWORD find (tentative pattern)
- `0x5b4cb0` DTOR_666794_5B4CB0 — was SWAT_FN_FN_5B4CB0 - first vptr 666794 RELEASE_WSA unregister (tentative pattern)
- `0x5b4da0` PROCESS_5B4DA0 — was SWAT_FN_FN_5B4DA0 - walk lists [0x38]/[0x74] (tentative pattern)
- `0x5b4f60` LOCKED_PROCESS_5B4F60 — was SWAT_FN_FN_5B4F60 - critsec local34 process (tentative pattern)
- `0x5b51c0` LOCKED_INSERT_5B51C0 — was SWAT_FN_FN_5B51C0 - critsec this+6 insert (tentative pattern)
- `0x5b5350` LOCKED_PROCESS_C_5B5350 — was SWAT_FN_FN_5B5350 - critsec timeval process (tentative pattern)
- `0x5b5650` STR_SUBSTR_5B5650 — was SWAT_FN_FN_5B5650 - substring build bounds throw (tentative pattern)
- `0x5b5950` STR_FIND_5B5950 — was SWAT_FN_FN_5B5950 - find in string bounds (tentative pattern)
- `0x5b5a10` FIND_LT_C_5B5A10 — was SWAT_FN_FN_5B5A10 - BST [3] walk twin (tentative pattern)
- `0x5b5c40` ERASE_RANGE_C_5B5C40 — was SWAT_FN_FN_5B5C40 - walk+erase iter 5b5cf0 erase 5abd00 (tentative pattern)
- `0x5b5d40` FIND_LT_D_5B5D40 — was SWAT_FN_FN_5B5D40 - BST walk twin D (tentative pattern)
- `0x5b5f70` ERASE_RANGE_D_5B5F70 — was SWAT_FN_FN_5B5F70 - walk+erase iter 5ba310 erase 486050 (tentative pattern)
- `0x5b6020` FIND_GE_C_5B6020 — was SWAT_FN_FN_5B6020 - FIND_LOWER_5B6490 + walk (tentative pattern)
- `0x5b6200` INSERT_NODE_E_5B6200 — was SWAT_FN_FN_5B6200 - alloc 0x14 node copy pair 5b64c0 (tentative pattern)
- `0x5b6680` SET_VIA_5B6790_5B6680 — was SWAT_FN_FN_5B6680 - 5b6790(1) then [0xf]=param1 (tentative pattern)
- `0x5b6840` LOCKED_CLEAR_5B6840 — was SWAT_FN_FN_5B6840 - critsec+8 if [0x34]!=100000 loop (tentative pattern)
- `0x5b68e0` LOCKED_CLEAR_B_5B68E0 — was SWAT_FN_FN_5B68E0 - critsec gated [0x34]!=100000 (tentative pattern)
- `0x5b6990` LOCKED_GET_5B6990 — was SWAT_FN_FN_5B6990 - critsec+2 byte [0xe] gate (tentative pattern)
- `0x5b6af0` LOCKED_GET_B_5B6AF0 — was SWAT_FN_FN_5B6AF0 - critsec+2 [0xd]==100000 loop (tentative pattern)
- `0x5b6c50` INIT_CRITSEC_EVENT_5B6C50 — was SWAT_FN_FN_5B6C50 - InitializeCriticalSection(this+1) CreateEventA vptr 6667dc (tentative pattern)
- `0x5b6d50` DTOR_6667D4_5B6D50 — was SWAT_FN_FN_5B6D50 - first vptr 6667d4 via 5b6e20 (tentative pattern)
- `0x5b6e20` CLEAR_LIST_5B6E20 — was SWAT_FN_FN_5B6E20 - flag+0x34 loop release [0x30] nodes (tentative pattern)
- `0x5b6ec0` LOCKED_PROCESS_D_5B6EC0 — was SWAT_FN_FN_5B6EC0 - critsec+4 param process (tentative pattern)
- `0x5b6fe0` LOCKED_PROCESS_E_5B6FE0 — was SWAT_FN_FN_5B6FE0 - critsec+4 DWORD tick (tentative pattern)

Address-order continuation: string family (assign/resize/insert/substr/find), recursive tree-clear and iterator increment templates distinguished by cleanup/iterator targets, BST find variants, socket layer (5afxxx-5b06xx: recv/sendto/connect/select/close), critsec-locked walks in 5b2xxx-5b6xxx, sentinel-node creators. Bare names, tentative pattern comments; large process bodies named by dominant shape only.

## Batch 3C-41 — 0x5b7000-0x5c7000 section sweep (129 placeholders, Tier-2 REA-head names)

- `0x5b7160` LOCKED_PROCESS_5B7160 — was SWAT_FN_FN_5B7160 - critsec local process (tentative pattern)
- `0x5b7600` CREATE_SHARED_NODE_5B7600 — was SWAT_FN_FN_5B7600 - alloc 0x10 node vptr 6665fc addref this (tentative pattern)
- `0x5b77a0` CTOR_666778_5B77A0 — was SWAT_FN_FN_5B77A0 - TIMER_CTOR_5B9A90 base + vptr 666778 critsec init (tentative pattern)
- `0x5b78e0` CLEAR_WALK_5B78E0 — was SWAT_FN_FN_5B78E0 - walk+erase iter 5ba310 erase 486050 (tentative pattern)
- `0x5b79b0` DTOR_6667F0_5B79B0 — was SWAT_FN_FN_5B79B0 - first vptr 6667f0 (tentative pattern)
- `0x5b7a90` LOCKED_PROCESS_B_5B7A90 — was SWAT_FN_FN_5B7A90 - critsec+0x18 process (tentative pattern)
- `0x5b7bc0` LOCKED_SET_5B7BC0 — was SWAT_FN_FN_5B7BC0 - critsec+6 GetTickCount store (tentative pattern)
- `0x5b7cc0` LOCKED_PROCESS_C_5B7CC0 — was SWAT_FN_FN_5B7CC0 - critsec process C (tentative pattern)
- `0x5b7ee0` INIT_66680C_5B7EE0 — was SWAT_FN_FN_5B7EE0 - vptr 66680c string init (tentative pattern)
- `0x5b8280` PROCESS_MATH_5B8280 — was SWAT_FN_FN_5B8280 - uint math process (tentative pattern)
- `0x5b8b30` GET_AT_5B8B30 — was SWAT_FN_FN_5B8B30 - bounds-checked array get (tentative pattern)
- `0x5b8c40` INIT_FROM_62D8CF_5B8C40 — was SWAT_FN_FN_5B8C40 - FUN_62d8cf(param1) byte init (tentative pattern)
- `0x5b8e20` SET_VALUE_5B8E20 — was SWAT_FN_FN_5B8E20 - detach 409b10 then set value (tentative pattern)
- `0x5b8f70` SET_VALUE_B_5B8F70 — was SWAT_FN_FN_5B8F70 - detach 485400 then set twin (tentative pattern)
- `0x5b9070` CREATE_WRAPPED_5B9070 — was SWAT_FN_FN_5B9070 - GET_TYPED_5B8DE0 + alloc0x10 + get_at + ctor66680c (tentative pattern)
- `0x5b92c0` REG_QUERY_DWORD_5B92C0 — was SWAT_FN_FN_5B92C0 - RegQueryValueExA dword out (tentative pattern)
- `0x5b93a0` REG_SET_5B93A0 — was SWAT_FN_FN_5B93A0 - registry set via CLOSE_REGKEY_5B92A0 (tentative pattern)
- `0x5ba000` STR_RESERVE_B_5BA000 — was SWAT_FN_FN_5BA000 - len overflow throw CRT_THROW_STRTOOLONG (tentative pattern)
- `0x5ba0c0` CLEAR_WALK_B_5BA0C0 — was SWAT_FN_FN_5BA0C0 - walk+erase iter 5ba310 erase 486050 variant (tentative pattern)
- `0x5ba260` ERASE_RANGE_F_5BA260 — was SWAT_FN_FN_5BA260 - walk+erase range (tentative pattern)
- `0x5ba360` ITER_NEXT_B_5BA360 — was SWAT_FN_FN_5BA360 - iterator advance via [2] flag+0x15 (tentative pattern)
- `0x5ba440` FIND_GE_D_5BA440 — was SWAT_FN_FN_5BA440 - BST walk [3] key (tentative pattern)
- `0x5ba6e0` INSERT_NODE_F_5BA6E0 — was SWAT_FN_FN_5BA6E0 - alloc 0x18 node flag+0x15 (tentative pattern)
- `0x5ba7b0` FIND_LT_D_5BA7B0 — was SWAT_FN_FN_5BA7B0 - BST [3] walk twin (tentative pattern)
- `0x5baa20` INSERT_NODE_G_5BAA20 — was SWAT_FN_FN_5BAA20 - alloc 0x18 copy pair COPY_ADDREF0_5BAD60 (tentative pattern)
- `0x5badd0` WSA_ERROR_STR_5BADD0 — was SWAT_FN_FN_5BADD0 - error code switch returns s_WS_ strings
- `0x5bbe90` INIT_SENTINEL_C_5BBE90 — was SWAT_FN_FN_5BBE90 - 5b65a0 + alloc 0xc selflist sentinel (tentative pattern)
- `0x5bbfb0` CLEAR_WALK_I_5BBFB0 — was SWAT_FN_FN_5BBFB0 - walk+erase iter ITER_NEXT39_5C11F0 (tentative pattern)
- `0x5bc080` RELEASE_REF_5BC080 — was SWAT_FN_FN_5BC080 - release [0x80] refcount (tentative pattern)
- `0x5bc1d0` CREATE_OBJ_5BC1D0 — was SWAT_FN_FN_5BC1D0 - alloc + 4654f0 + 5bc2e0 (tentative pattern)
- `0x5bc2e0` INIT_OBJ_5BC2E0 — was SWAT_FN_FN_5BC2E0 - vptr LAB_66647c 11-param init (tentative pattern)
- `0x5bc3f0` RELEASE_REF_B_5BC3F0 — was SWAT_FN_FN_5BC3F0 - release [0x10] refcount (tentative pattern)
- `0x5bc490` SEND_RAND3_5BC490 — was SWAT_FN_FN_5BC490 - rand+tick store PACKET_BEGIN appends 3,1,5 (tentative pattern)
- `0x5bc550` PROCESS_5BC550 — was SWAT_FN_FN_5BC550 - param2 fields +0xc/+8 process (tentative pattern)
- `0x5bc6a0` FIND_IN_LIST_5BC6A0 — was SWAT_FN_FN_5BC6A0 - 463c20 lookup gated [0x34]==100000 (tentative pattern)
- `0x5bc870` ITERATE_LIST_5BC870 — was SWAT_FN_FN_5BC870 - 5c1140 find walk [0x48] u16 count (tentative pattern)
- `0x5bc950` PROCESS_LIST_5BC950 — was SWAT_FN_FN_5BC950 - walk [0x54] list (tentative pattern)
- `0x5bcaf0` PROCESS_LIST_B_5BCAF0 — was SWAT_FN_FN_5BCAF0 - 128-buf list walk (tentative pattern)
- `0x5bcd70` FIND_OR_CREATE_B_5BCD70 — was SWAT_FN_FN_5BCD70 - FIND_CMP_5C0C80 gate vcall+0x10 (tentative pattern)
- `0x5bce90` PROCESS_LIST_C_5BCE90 — was SWAT_FN_FN_5BCE90 - list process C (tentative pattern)
- `0x5bd0f0` PROCESS_TIME_5BD0F0 — was SWAT_FN_FN_5BD0F0 - CRT_TIME_62D225 + 62ac9d process (tentative pattern)
- `0x5bd4c0` CLEAR_WALK_J_5BD4C0 — was SWAT_FN_FN_5BD4C0 - walk+erase iter 466fb0 erase 5c1b30 (tentative pattern)
- `0x5bd590` INIT_FLAGS_5BD590 — was SWAT_FN_FN_5BD590 - INIT_CRITSEC_B_5AF3F0 bytes +0x40/+0x42 (tentative pattern)
- `0x5bd6b0` RELEASE_STRING_B_5BD6B0 — was SWAT_FN_FN_5BD6B0 - refcount release [0x53..] (tentative pattern)
- `0x5bd890` SEND_PACKET_B_5BD890 — was SWAT_FN_FN_5BD890 - stream ctor 5b9bf0 concat byte+0x94 (tentative pattern)
- `0x5bdd20` RELEASE_REF_F_5BDD20 — was SWAT_FN_FN_5BDD20 - release [0xa8] refcount (tentative pattern)
- `0x5bded0` LOCKED_PROCESS_5BDED0 — was SWAT_FN_FN_5BDED0 - critsec LOCKED_CLEAR_5B6840 gated [0xa8] (tentative pattern)
- `0x5be060` LOCKED_SET_5BE060 — was SWAT_FN_FN_5BE060 - critsec if [0x98]!=param set (tentative pattern)
- `0x5be1b0` LOCKED_PROCESS_B_5BE1B0 — was SWAT_FN_FN_5BE1B0 - critsec process B (tentative pattern)
- `0x5be390` CREATE_WRAPPED_5BE390 — was SWAT_FN_FN_5BE390 - GET_ADDREF_A4_5A7AD0 + vcall+0x18 (tentative pattern)
- `0x5be4f0` LOCKED_GET_5BE4F0 — was SWAT_FN_FN_5BE4F0 - critsec release [0xa8] get (tentative pattern)
- `0x5be5c0` SEND_STREAM_5BE5C0 — was SWAT_FN_FN_5BE5C0 - stream ctor 5b9bf0 concat (tentative pattern)
- `0x5be740` LOCKED_CREATE_5BE740 — was SWAT_FN_FN_5BE740 - critsec 5b0750 dispatch alloc (tentative pattern)
- `0x5be8d0` LOCKED_SET_B_5BE8D0 — was SWAT_FN_FN_5BE8D0 - critsec if [0xa4]!=param set (tentative pattern)
- `0x5be980` RELEASE_BOTH_5BE980 — was SWAT_FN_FN_5BE980 - LOCKED_CLEAR + fields [0xa0]/[0xa4] compare (tentative pattern)
- `0x5beac0` LOCKED_PROCESS_C_5BEAC0 — was SWAT_FN_FN_5BEAC0 - critsec process C (tentative pattern)
- `0x5bec20` LOCKED_PROCESS_D_5BEC20 — was SWAT_FN_FN_5BEC20 - critsec process D (tentative pattern)
- `0x5bee80` LOCKED_GET_B_5BEE80 — was SWAT_FN_FN_5BEE80 - critsec this+0xc get (tentative pattern)
- `0x5befb0` PROCESS_STR_5BEFB0 — was SWAT_FN_FN_5BEFB0 - u16 walk process (tentative pattern)
- `0x5bf190` INIT_CRITSEC_C_5BF190 — was SWAT_FN_FN_5BF190 - 5b65a0 + InitializeCriticalSection(this+0x11) (tentative pattern)
- `0x5bf3c0` INIT_NODE_SELF_5BF3C0 — was SWAT_FN_FN_5BF3C0 - INIT_CRITSEC_C + alloc 0x30 selflist (tentative pattern)
- `0x5bf470` INIT_NODE_SELF_B_5BF470 — was SWAT_FN_FN_5BF470 - init node self twin (tentative pattern)
- `0x5bf580` RELEASE_REF_G_5BF580 — was SWAT_FN_FN_5BF580 - release [0xf4] refcount walk [0xa8] (tentative pattern)
- `0x5bf650` GET_STR_PAIR_5BF650 — was SWAT_FN_FN_5BF650 - if [0xac]==0 INIT_FROM_THIS_5B1420 else copy bytes (tentative pattern)
- `0x5bf8a0` CREATE_OBJ_8_5BF8A0 — was SWAT_FN_FN_5BF8A0 - if [0xb4] alloc 8 (tentative pattern)
- `0x5bfa60` CREATE_OBJ_BIG_5BFA60 — was SWAT_FN_FN_5BFA60 - alloc 0x2254 + INIT_FROM_STR_5A08E0 (tentative pattern)
- `0x5bfc10` PROCESS_GATED_5BFC10 — was SWAT_FN_FN_5BFC10 - byte+0x39 gate LOCKED_CLEAR_5B6840 (tentative pattern)
- `0x5bfe80` PROCESS_LOOP_5BFE80 — was SWAT_FN_FN_5BFE80 - [0xd]==100000 loop 5b7480 (tentative pattern)
- `0x5c0150` POLL_5C0150 — was SWAT_FN_FN_5C0150 - loop vcall+0x10 codes 0x186d8/9 (tentative pattern)
- `0x5c0300` CHECK_FIELD_5C0300 — was SWAT_FN_FN_5C0300 - byte+0xb8 && [0xfc] u16>9 check (tentative pattern)
- `0x5c03d0` POLL_B_5C03D0 — was SWAT_FN_FN_5C03D0 - loop TIMER_MINA0_5BF310 + CREATE_OBJ_74_5B1130 (tentative pattern)
- `0x5c0490` INIT_SENTINELS_5C0490 — was SWAT_FN_FN_5C0490 - [0xe8]=[0xf0]=0x186a4 [0xec]=0 (tentative pattern)
- `0x5c05a0` RELEASE_SYNC_5C05A0 — was SWAT_FN_FN_5C05A0 - WRAP_5B7480_5B7790 + [0x34]==0x186a1 gate (tentative pattern)
- `0x5c0640` MERGE_LISTS_5C0640 — was SWAT_FN_FN_5C0640 - two-list merge walk byte copy (tentative pattern)
- `0x5c0760` FIND_CMP_B_5C0760 — was SWAT_FN_FN_5C0760 - walk compare COMPARE_6B_5B2020 (tentative pattern)
- `0x5c0890` STR_ASSIGN_D_5C0890 — was SWAT_FN_FN_5C0890 - STR_ASSIGN_B_5A8C60 via param+4 (tentative pattern)
- `0x5c09a0` RELEASE_REF_H_5C09A0 — was SWAT_FN_FN_5C09A0 - release [0x28] refcount (tentative pattern)
- `0x5c0a60` FIND_CMP_C_5C0A60 — was SWAT_FN_FN_5C0A60 - walk compare twin (tentative pattern)
- `0x5c0d60` ITER_INC_5C11F0_5C0D60 — was SWAT_FN_FN_5C0D60 - iterator increment via ITER_NEXT39_5C11F0 (tentative pattern)
- `0x5c1140` ERASE_RANGE_F_5C1140 — was SWAT_FN_FN_5C1140 - walk+erase iter 5c11f0 erase 5c0d60 (tentative pattern)
- `0x5c12b0` ERASE_RANGE_G_5C12B0 — was SWAT_FN_FN_5C12B0 - walk+erase iter 5ba310 erase 486050 range (tentative pattern)
- `0x5c13c0` COUNT_DIV28_5C13C0 — was SWAT_FN_FN_5C13C0 - (cap-begin)/0x28 count (tentative pattern)
- `0x5c1680` INSERT_NODE_F_5C1680 — was SWAT_FN_FN_5C1680 - alloc 0x3c node copy 5c25c0 (tentative pattern)
- `0x5c18d0` FIND_CMP_D_5C18D0 — was SWAT_FN_FN_5C18D0 - walk compare COMPARE_6B twin (tentative pattern)
- `0x5c1b70` INSERT_NODE_G_5C1B70 — was SWAT_FN_FN_5C1B70 - alloc 0x18 copy pair COPY_ADDREF1_5BAD20 (tentative pattern)
- `0x5c1de0` INSERT_NODE_H_5C1DE0 — was SWAT_FN_FN_5C1DE0 - alloc 0x3c copy 5c2750 (tentative pattern)
- `0x5c2100` COPY_OBJ_5C2100 — was SWAT_FN_FN_5C2100 - copy *param2 fields (tentative pattern)
- `0x5c2280` COPY_RANGE_5C2280 — was SWAT_FN_FN_5C2280 - range copy param3 (tentative pattern)
- `0x5c2410` COPY_RANGE_B_5C2410 — was SWAT_FN_FN_5C2410 - range copy return param3 (tentative pattern)
- `0x5c25c0` STR_ASSIGN_D_5C25C0 — was SWAT_FN_FN_5C25C0 - string assign EH (tentative pattern)
- `0x5c2750` STR_ASSIGN_E_5C2750 — was SWAT_FN_FN_5C2750 - pair copy + STRING_ERASE_4659B0 (tentative pattern)
- `0x5c28c0` INIT_FROM_STR_5C28C0 — was SWAT_FN_FN_5C28C0 - local30 str init (tentative pattern)
- `0x5c2a00` CLEAR_WALK_I_5C2A00 — was SWAT_FN_FN_5C2A00 - walk+erase iter 486680 erase 485990 (tentative pattern)
- `0x5c2af0` INIT_CRITSEC_OBJ_5C2AF0 — was SWAT_FN_FN_5C2AF0 - InitializeCriticalSection(this) (tentative pattern)
- `0x5c2c00` RELEASE_REF_5C2C00 — was SWAT_FN_FN_5C2C00 - release [0x10] refcount (tentative pattern)
- `0x5c2ca0` INIT_URL1_5C2CA0 — was SWAT_FN_FN_5C2CA0 - DAT_73fbf8=this byte s_www_sierra_com copy (tentative pattern)
- `0x5c2e00` INIT_URL2_5C2E00 — was SWAT_FN_FN_5C2E00 - DAT_73fc18 string DAT_6b6590 (tentative pattern)
- `0x5c2f50` FIND_OR_ADD_5C2F50 — was SWAT_FN_FN_5C2F50 - FIND_STR_C_5C5D60 + 4844c0 (tentative pattern)
- `0x5c30c0` INIT_URL3_5C30C0 — was SWAT_FN_FN_5C30C0 - DAT_73fc28 s__wonwebproxy_txt (tentative pattern)
- `0x5c3200` PROCESS_URL_5C3200 — was SWAT_FN_FN_5C3200 - 512 buf critsec process (tentative pattern)
- `0x5c3400` INIT_6668C8_5C3400 — was SWAT_FN_FN_5C3400 - 5b65a0 + INIT_CRITSEC_OBJ_5C2AF0 + vptr 6668c8 (tentative pattern)
- `0x5c35d0` RELEASE_CHAIN_5C35D0 — was SWAT_FN_FN_5C35D0 - release [0x11c] chain (tentative pattern)
- `0x5c3790` STR_INSERT_B_5C3790 — was SWAT_FN_FN_5C3790 - memmove insert bounds (tentative pattern)
- `0x5c39e0` PARSE_URL_5C39E0 — was SWAT_FN_FN_5C39E0 - strstr DAT_6b657c + strchr slash (tentative pattern)
- `0x5c3b80` PARSE_HEADERS_5C3B80 — was SWAT_FN_FN_5C3B80 - strchr colon Content-Length table (tentative pattern)
- `0x5c3d40` PARSE_HTTP_5C3D40 — was SWAT_FN_FN_5C3D40 - skip spaces HTTP parse (tentative pattern)
- `0x5c4170` PROCESS_5C4170 — was SWAT_FN_FN_5C4170 - INIT_FROM_THIS_5B1420 process (tentative pattern)
- `0x5c4310` PROCESS_B_5C4310 — was SWAT_FN_FN_5C4310 - process locals (tentative pattern)
- `0x5c4940` FIND_STR_B_5C4940 — was SWAT_FN_FN_5C4940 - string find (tentative pattern)
- `0x5c4f80` CREATE_OBJ_74_B_5C4F80 — was SWAT_FN_FN_5C4F80 - alloc 0x74 + 5b65a0 (tentative pattern)
- `0x5c5040` CREATE_OBJ_A4_5C5040 — was SWAT_FN_FN_5C5040 - alloc 0xa4 overlap addr flag-only in rizin (tentative pattern)
- `0x5c5290` PROCESS_5C5290 — was SWAT_FN_FN_5C5290 - byte+0x39 gate process (tentative pattern)
- `0x5c5550` COPY_FIELDS_5C5550 — was SWAT_FN_FN_5C5550 - copy [0xf0]/[0x104] fields (tentative pattern)
- `0x5c56c0` PROCESS_5C56C0 — was SWAT_FN_FN_5C56C0 - 5b7480 + [0x88] gate overlap addr (tentative pattern)
- `0x5c5850` DISPATCH_5C5850 — was SWAT_FN_FN_5C5850 - state 0x12d/12e dispatch 5c56c0 else 5c5040 (tentative pattern)
- `0x5c5bd0` ITER_NEXT_B_5C5BD0 — was SWAT_FN_FN_5C5BD0 - iterator advance [0x1d] flag (tentative pattern)
- `0x5c5cd0` INSERT_NODE_I_5C5CD0 — was SWAT_FN_FN_5C5CD0 - alloc 0x20 node flag+0x1d (tentative pattern)
- `0x5c5d60` FIND_STR_C_5C5D60 — was SWAT_FN_FN_5C5D60 - walk [0x1d] fallback DAT_65f0b0 (tentative pattern)
- `0x5c5df0` STR_INIT_C_5C5DF0 — was SWAT_FN_FN_5C5DF0 - str init local18 (tentative pattern)
- `0x5c5f40` STR_INIT_D_5C5F40 — was SWAT_FN_FN_5C5F40 - str init twin (tentative pattern)
- `0x5c60f0` INIT_66647C_B_5C60F0 — was SWAT_FN_FN_5C60F0 - vptr LAB_66647c zero fields (tentative pattern)
- `0x5c61e0` DTOR_6668F0_5C61E0 — was SWAT_FN_FN_5C61E0 - first vptr 6668f0 walk [0x19] (tentative pattern)
- `0x5c6350` PROCESS_5C6350 — was SWAT_FN_FN_5C6350 - INIT_FROM_THIS_5B1420 process (tentative pattern)
- `0x5c6450` PROCESS_BIG_5C6450 — was SWAT_FN_FN_5C6450 - uint process big (tentative pattern)
- `0x5c6af0` DTOR_6668F8_5C6AF0 — was SWAT_FN_FN_5C6AF0 - first vptr 6668f8 (tentative pattern)
- `0x5c6c40` CLEAR_LIST_C_5C6C40 — was SWAT_FN_FN_5C6C40 - walk [0x14] list free (tentative pattern)
- `0x5c6ce0` SEND_PACKET_5C6CE0 — was SWAT_FN_FN_5C6CE0 - APPEND_DWORD flags mode appends WRITE_WIDE (tentative pattern)
- `0x5c6da0` CLEAR_LIST_D_5C6DA0 — was SWAT_FN_FN_5C6DA0 - unlink loop [0x34] RELEASE_REF_5CC2F0 (tentative pattern)
- `0x5c6ea0` CREATE_OBJ_54_5C6EA0 — was SWAT_FN_FN_5C6EA0 - alloc 0x54 byte+0x94=4 (tentative pattern)

Address-order continuation: string family (assign/resize/insert/substr/parse), recursive tree-clear and iterator templates distinguished by cleanup/iterator targets, BST finds, socket layer cont. (5b0xxx-5b06xx in prior section pattern), critsec-locked walks, sentinel-node creators, URL/HTTP parse helpers (5c2xxx-5c3xxx). Bare names, tentative pattern comments; large process bodies named by dominant shape only. Overlap addrs 5c5040/5c56c0 flagged (rizin function exists only as flag).

## Batch 3C-42 — 0x5c7000-0x5d7000 section sweep (135 placeholders, Tier-2 REA-head names)

- `0x5c7050` DTOR_666500_5C7050 — was SWAT_FN_FN_5C7050 - first vptr 666500 release [0x40] refcount (tentative pattern)
- `0x5c7210` SEND_PACKET_5C7210 — was SWAT_FN_FN_5C7210 - 5b9bf0 5b9d60(5) 5b9d90(2,0x67) append SEND_PACKET_5C6CE0 (tentative pattern)
- `0x5c7380` INIT_OBJ_SENTINELS_5C7380 — was SWAT_FN_FN_5C7380 - INIT_NODE_SELF_5BF3C0(param) alloc 0xc sentinel [0x41] (tentative pattern)
- `0x5c7490` CLEAR_LIST_5C7490 — was SWAT_FN_FN_5C7490 - free fields [0x46]/[0x47] walk sentinel [0x41] (tentative pattern)
- `0x5c7660` PROCESS_LIST_5C7660 — was SWAT_FN_FN_5C7660 - addref param walk [0x104] (tentative pattern)
- `0x5c7740` CREATE_OBJ_54_5C7740 — was SWAT_FN_FN_5C7740 - alloc 0x54 vptr LAB_66647c (tentative pattern)
- `0x5c7890` SEND_PACKET_B_5C7890 — was SWAT_FN_FN_5C7890 - twin SEND_PACKET_5C7210 with 0x71 dword [0x108] (tentative pattern)
- `0x5c7d90` ERASE_RANGE_5C7D90 — was SWAT_FN_FN_5C7D90 - walk iter ITER_NEXT29_5D2450 erase 5c7f80 cleanup CLEAR_TREE_5C6C40_5C8360 (tentative pattern)
- `0x5c7f80` ERASE_NODE_5C7F80 — was SWAT_FN_FN_5C7F80 - rb-tree erase iter 5d2450 byte+0x29 color (tentative pattern)
- `0x5c8470` INIT_666940_5C8470 — was SWAT_FN_FN_5C8470 - WRAP_5B0850_5BDCC0() sentinel alloc callback 62a5a5(this+0x30,4,0x3d) (tentative pattern)
- `0x5c86c0` CREATE_OBJ_40_5C86C0 — was SWAT_FN_FN_5C86C0 - alloc 0x40 vptr LAB_66647c (tentative pattern)
- `0x5c87b0` CLEAR_FIELDS_5C87B0 — was SWAT_FN_FN_5C87B0 - clear [0xc] via 5cffb0 free [0xc]/[0xd] string [3] release (tentative pattern)
- `0x5c8880` DTOR_666940_5C8880 — was SWAT_FN_FN_5C8880 - first vptr 666940 release [0x6d] refcount (tentative pattern)
- `0x5c8a00` LOCKED_PROCESS_5C8A00 — was SWAT_FN_FN_5C8A00 - EnterCriticalSection(this+8) PROCESS_5C8B10(param) (tentative pattern)
- `0x5c8b10` PROCESS_5C8B10 — was SWAT_FN_FN_5C8B10 - addref param[8] vcall (tentative pattern)
- `0x5c8c00` PROCESS_BIG_5C8C00 — was SWAT_FN_FN_5C8C00 - big process unreachable blocks (tentative pattern)
- `0x5c9510` RELEASE_STRING_5C9510 — was SWAT_FN_FN_5C9510 - char-refcount release [0x6c] (tentative pattern)
- `0x5c95f0` RELEASE_STRING_B_5C95F0 — was SWAT_FN_FN_5C95F0 - char-refcount release [0x68] (tentative pattern)
- `0x5c9830` RELEASE_REF_5C9830 — was SWAT_FN_FN_5C9830 - release [0x84] then [0x78] fields (tentative pattern)
- `0x5c9960` RELEASE_STRING_C_5C9960 — was SWAT_FN_FN_5C9960 - char-refcount release [0x78] (tentative pattern)
- `0x5c9a60` RELEASE_REF_B_5C9A60 — was SWAT_FN_FN_5C9A60 - release [0x88] then [0x78] fields (tentative pattern)
- `0x5c9c40` RELEASE_STRING_D_5C9C40 — was SWAT_FN_FN_5C9C40 - char-refcount release [0x68] (tentative pattern)
- `0x5c9e80` RELEASE_STRING_E_5C9E80 — was SWAT_FN_FN_5C9E80 - char-refcount release [0x6c] (tentative pattern)
- `0x5c9f60` RELEASE_STRING_F_5C9F60 — was SWAT_FN_FN_5C9F60 - char-refcount release [0x68] (tentative pattern)
- `0x5ca1a0` RELEASE_STRING_G_5CA1A0 — was SWAT_FN_FN_5CA1A0 - char-refcount release [0x68] (tentative pattern)
- `0x5ca3e0` CLEAR_WALK_5CA3E0 — was SWAT_FN_FN_5CA3E0 - walk list [0x78] (tentative pattern)
- `0x5ca500` RELEASE_REF_C_5CA500 — was SWAT_FN_FN_5CA500 - release [0x64] refcount (tentative pattern)
- `0x5ca5d0` RELEASE_STRING_H_5CA5D0 — was SWAT_FN_FN_5CA5D0 - char-refcount release [0x64] (tentative pattern)
- `0x5ca6b0` RELEASE_STRING_I_5CA6B0 — was SWAT_FN_FN_5CA6B0 - char-refcount release [0x64] (tentative pattern)
- `0x5ca790` RELEASE_STRING_J_5CA790 — was SWAT_FN_FN_5CA790 - char-refcount release [0x64] (tentative pattern)
- `0x5ca870` RELEASE_STRING_K_5CA870 — was SWAT_FN_FN_5CA870 - char-refcount release [0x6c] (tentative pattern)
- `0x5ca950` RELEASE_STRING_L_5CA950 — was SWAT_FN_FN_5CA950 - char-refcount release [0x6c] (tentative pattern)
- `0x5caa00` CREATE_OBJ_68_5CAA00 — was SWAT_FN_FN_5CAA00 - gated byte+0xbc alloc 0x68 EH_CTOR_654FE8_5CEA10 (tentative pattern)
- `0x5caaf0` RELEASE_REF_D_5CAAF0 — was SWAT_FN_FN_5CAAF0 - release [0x64] refcount twin (tentative pattern)
- `0x5cab90` PROCESS_BIG_B_5CAB90 — was SWAT_FN_FN_5CAB90 - critsec local process (tentative pattern)
- `0x5caf10` CREATE_OBJ_B0_5CAF10 — was SWAT_FN_FN_5CAF10 - alloc 0xb0 7-param (tentative pattern)
- `0x5cb010` CREATE_OBJ_60_5CB010 — was SWAT_FN_FN_5CB010 - alloc 0x60 vptr 666c80 EH_CTOR_654FE8_5CEA10 (tentative pattern)
- `0x5cb1e0` CLEAR_WALK_B_5CB1E0 — was SWAT_FN_FN_5CB1E0 - walk [0x64] gated [0x70]==0 (tentative pattern)
- `0x5cb300` CREATE_OBJ_7C_5CB300 — was SWAT_FN_FN_5CB300 - alloc 0x7c EH_CTOR_654FE8_5CEA10 u16 param (tentative pattern)
- `0x5cb440` CLEAR_WALK_C_5CB440 — was SWAT_FN_FN_5CB440 - walk [0x6c] gated [0x78]==0 (tentative pattern)
- `0x5cb560` CREATE_OBJ_90_5CB560 — was SWAT_FN_FN_5CB560 - alloc 0x90 (tentative pattern)
- `0x5cb6a0` CREATE_OBJ_9C_5CB6A0 — was SWAT_FN_FN_5CB6A0 - alloc 0x9c (tentative pattern)
- `0x5cb7d0` CREATE_OBJ_64_5CB7D0 — was SWAT_FN_FN_5CB7D0 - alloc 100 EH_CTOR_654FE8_5CEA10 (tentative pattern)
- `0x5cb970` CREATE_OBJ_70_5CB970 — was SWAT_FN_FN_5CB970 - alloc 0x70 (tentative pattern)
- `0x5cbb20` CREATE_OBJ_70_B_5CBB20 — was SWAT_FN_FN_5CBB20 - alloc 0x70 via DTOR_666DB4_5CD220(this) (tentative pattern)
- `0x5cbc20` CREATE_NODE12_5CBC20 — was SWAT_FN_FN_5CBC20 - alloc 0xc node byte param3 (tentative pattern)
- `0x5cbd40` CREATE_OBJ_80_5CBD40 — was SWAT_FN_FN_5CBD40 - alloc 0x80 (tentative pattern)
- `0x5cbeb0` CLEAR_WALK_D_5CBEB0 — was SWAT_FN_FN_5CBEB0 - walk [0x78] twin of CLEAR_WALK_5CA3E0 (tentative pattern)
- `0x5cbfa0` CREATE_NODE12_B_5CBFA0 — was SWAT_FN_FN_5CBFA0 - alloc 0xc node twin (tentative pattern)
- `0x5cc0c0` CREATE_OBJ_74_5CC0C0 — was SWAT_FN_FN_5CC0C0 - alloc 0x74 (tentative pattern)
- `0x5cc210` CLEAR_WALK_E_5CC210 — was SWAT_FN_FN_5CC210 - walk [0x6c] via LIST_ERASE_5C7E80 (tentative pattern)
- `0x5cc320` CREATE_OBJ_88_5CC320 — was SWAT_FN_FN_5CC320 - alloc 0x88 (tentative pattern)
- `0x5cc480` CREATE_OBJ_84_5CC480 — was SWAT_FN_FN_5CC480 - alloc 0x84 via DTOR_666D98_5CCFC0(this) (tentative pattern)
- `0x5cc5a0` CREATE_OBJ_84_B_5CC5A0 — was SWAT_FN_FN_5CC5A0 - alloc 0x84 via 5cef30(this) (tentative pattern)
- `0x5cc6b0` CREATE_OBJ_78_5CC6B0 — was SWAT_FN_FN_5CC6B0 - alloc 0x78 via WRAP_5CEA10_5CFB10(this) (tentative pattern)
- `0x5cc9a0` RELEASE_REF_E_5CC9A0 — was SWAT_FN_FN_5CC9A0 - release [0x84] then [0x78] fields twin of RELEASE_REF_5C9830 (tentative pattern)
- `0x5ccb90` RELEASE_STRING_M_5CCB90 — was SWAT_FN_FN_5CCB90 - char-refcount release [0x78] (tentative pattern)
- `0x5cd040` RELEASE_STRING_N_5CD040 — was SWAT_FN_FN_5CD040 - char-refcount release [0x78] twin (tentative pattern)
- `0x5cd280` RELEASE_REF_F_5CD280 — was SWAT_FN_FN_5CD280 - release [0x68] refcount (tentative pattern)
- `0x5cd360` SEND_PACKET_C_5CD360 — was SWAT_FN_FN_5CD360 - SWAT_FN_PACKET_BEGIN_5CEA90(0x12) gated byte+0x6c (tentative pattern)
- `0x5cd5e0` HANDLE_OP17_5CD5E0 — was SWAT_FN_FN_5CD5E0 - opcode 0x17 check else ret 0x18704 GET_U16_5B8DC0 reads (tentative pattern)
- `0x5cd61e` PROCESS_OP_5CD61E — was SWAT_FN_FN_5CD61E - GET_U16_5B8DC0 reads interior addr inside HANDLE_OP17_5CD5E0 rizin flag only (tentative pattern)
- `0x5cd930` FIND_OR_CREATE_5CD930 — was SWAT_FN_FN_5CD930 - if [0x5c]!=0 via 5cda10 else alloc 0x40 (tentative pattern)
- `0x5cda70` PROCESS_BIG_C_5CDA70 — was SWAT_FN_FN_5CDA70 - big process (tentative pattern)
- `0x5cdf00` PROCESS_5CDF00 — was SWAT_FN_FN_5CDF00 - process (tentative pattern)
- `0x5ce3f0` INIT_FIELDS_5CE3F0 — was SWAT_FN_FN_5CE3F0 - EH_CTOR_654FE8_5CEA10(param) bytes +0x19/+0x1d zero fields (tentative pattern)
- `0x5ce520` CLEAR_FIELDS_5CE520 — was SWAT_FN_FN_5CE520 - clear [0x8c] via 5cffb0 free fields (tentative pattern)
- `0x5ced90` INIT_SENTINEL_5CED90 — was SWAT_FN_FN_5CED90 - 5ce990() byte init alloc 0xc sentinel (tentative pattern)
- `0x5cee50` CLEAR_WALK_F_5CEE50 — was SWAT_FN_FN_5CEE50 - walk [0x7c] (tentative pattern)
- `0x5cef30` INIT_FIELDS_B_5CEF30 — was SWAT_FN_FN_5CEF30 - EH_CTOR_654FE8_5CEA10(param) byte+0x19/+0x1e sentinel alloc (tentative pattern)
- `0x5cf0a0` PROCESS_BIG_D_5CF0A0 — was SWAT_FN_FN_5CF0A0 - GET_U16_5B8DC0-driven process (tentative pattern)
- `0x5cf2c0` RELEASE_REF_G_5CF2C0 — was SWAT_FN_FN_5CF2C0 - release [0xb] refcount (tentative pattern)
- `0x5cf430` CLEAR_FIELDS_B_5CF430 — was SWAT_FN_FN_5CF430 - clear [0x98] via 5d03f0 free fields (tentative pattern)
- `0x5cf540` INIT_FIELDS_C_5CF540 — was SWAT_FN_FN_5CF540 - EH_CTOR_654FE8_5CEA10(param) *param2 byte fields (tentative pattern)
- `0x5cf680` BUILD_PACKET_5CF680 — was SWAT_FN_FN_5CF680 - PACKET_BEGIN 0x34 fields [0x60]/[0x70] writes SWAT_FN_CTOR_666550/GATED_CALL_5C8A00_5CEBE0 (tentative pattern)
- `0x5cfb80` RELEASE_STRING_O_5CFB80 — was SWAT_FN_FN_5CFB80 - char-refcount release [0x68] free(-1) variant (tentative pattern)
- `0x5cfdb0` FIND_LT_5CFDB0 — was SWAT_FN_FN_5CFDB0 - BST ushort key walk [3] (tentative pattern)
- `0x5cfef0` COPY_LIST_5CFEF0 — was SWAT_FN_FN_5CFEF0 - pairwise u16 copy between lists (tentative pattern)
- `0x5cffb0` ERASE_RANGE_5CFFB0 — was SWAT_FN_FN_5CFFB0 - walk iter ITER_NEXT15_5BA310 erase 486050 cleanup CLEAR_TREE_5B6760_5D06D0 (tentative pattern)
- `0x5d0060` INSERT_NODE_5D0060 — was SWAT_FN_FN_5D0060 - alloc 0x18 insert node flag+0x15 (tentative pattern)
- `0x5d01c0` FIND_LT_B_5D01C0 — was SWAT_FN_FN_5D01C0 - BST ushort key walk twin (tentative pattern)
- `0x5d03f0` ERASE_RANGE_B_5D03F0 — was SWAT_FN_FN_5D03F0 - walk iter ITER_NEXT15_5BA310 erase 486050 cleanup CLEAR_TREE_5B6760_5D07A0 (tentative pattern)
- `0x5d04a0` INSERT_NODE_B_5D04A0 — was SWAT_FN_FN_5D04A0 - alloc 0x18 insert node twin (tentative pattern)
- `0x5d05a0` CLEAR_TREE_5D05A0 — was SWAT_FN_FN_5D05A0 - walk iter ITER_NEXT15_5BA310 erase 486050 cleanup 486430 + 5b6760 + free (tentative pattern)
- `0x5d0640` INSERT_NODE_C_5D0640 — was SWAT_FN_FN_5D0640 - alloc 0x18 COPY_ADDREF_PAIR_5D0A90 key copy flag+0x15 (tentative pattern)
- `0x5d0710` INSERT_NODE_D_5D0710 — was SWAT_FN_FN_5D0710 - alloc 0x18 COPY_ADDREF_PAIR_5D0A90 twin (tentative pattern)
- `0x5d0840` INSERT_NODE_E_5D0840 — was SWAT_FN_FN_5D0840 - alloc 0x18 COPY_ADDREF_PAIR_5D0A90 count+1 (tentative pattern)
- `0x5d0dc0` PROCESS_BIG_E_5D0DC0 — was SWAT_FN_FN_5D0DC0 - huge process locals (tentative pattern)
- `0x5d1520` STR_ASSIGN_5D1520 — was SWAT_FN_FN_5D1520 - 409b10 detach assign len+8 fallback (tentative pattern)
- `0x5d17c0` INIT_OBJ_5D17C0 — was SWAT_FN_FN_5D17C0 - vptr LAB_66647c alloc 0x2c field byte init (tentative pattern)
- `0x5d18f0` CLEAR_WALK_G_5D18F0 — was SWAT_FN_FN_5D18F0 - walk iter ITER_NEXT29_5D2450 erase 5d2a10 cleanup CLEAR_TREE_5D2340_5D2DF0 + 5d4830 (tentative pattern)
- `0x5d19c0` CLEAR_WALK_H_5D19C0 — was SWAT_FN_FN_5D19C0 - walk iter ITER_NEXT11_5B5CF0 erase 5d2e30 cleanup DELETE_DTOR_5D3200_5D3200 (tentative pattern)
- `0x5d1a80` DTOR_666E64_5D1A80 — was SWAT_FN_FN_5D1A80 - first vptr 666e64 release [0xe] refcount (tentative pattern)
- `0x5d1b60` SEND_LIST_5D1B60 — was SWAT_FN_FN_5D1B60 - walk [0x24] 5b9d90 writes (tentative pattern)
- `0x5d1cb0` CREATE_OBJ_3C_5D1CB0 — was SWAT_FN_FN_5D1CB0 - byte+0x94=4 alloc 0x3c INIT_OBJ_5D17C0 (tentative pattern)
- `0x5d1d60` INIT_OBJ_B_5D1D60 — was SWAT_FN_FN_5D1D60 - INIT_NODE_SELF_5BF3C0(param) zero fields (tentative pattern)
- `0x5d1e80` RELEASE_FIELDS_5D1E80 — was SWAT_FN_FN_5D1E80 - string release [0x4a] fields (tentative pattern)
- `0x5d2040` SEND_PACKET_D_5D2040 — was SWAT_FN_FN_5D2040 - twin SEND_PACKET_5C7210 with 0xe (tentative pattern)
- `0x5d23a0` ERASE_RANGE_C_5D23A0 — was SWAT_FN_FN_5D23A0 - walk iter ITER_NEXT29_5D2450 erase 5d2a10 cleanup CLEAR_TREE_5D2340_5D2DF0 (tentative pattern)
- `0x5d24a0` ERASE_RANGE_D_5D24A0 — was SWAT_FN_FN_5D24A0 - walk iter ITER_NEXT11_5B5CF0 erase 5d2e30 cleanup DELETE_DTOR_5D3200_5D3200 (tentative pattern)
- `0x5d2550` INSERT_NODE_F_5D2550 — was SWAT_FN_FN_5D2550 - ushort-key insert via WRAP_555A50_5D43C0/COPY_PAIR_5D4560 (tentative pattern)
- `0x5d27a0` INSERT_NODE_G_5D27A0 — was SWAT_FN_FN_5D27A0 - insert via FIND_STR_5D3AE0 fallback / WSTR_COMPARE_5AEA00 (tentative pattern)
- `0x5d2a10` ERASE_NODE_B_5D2A10 — was SWAT_FN_FN_5D2A10 - rb-tree erase iter ITER_NEXT29_5D2450 byte+0x29 (tentative pattern)
- `0x5d2e30` ERASE_NODE_C_5D2E30 — was SWAT_FN_FN_5D2E30 - rb-tree erase iter ITER_NEXT11_5B5CF0 byte+0x11 (tentative pattern)
- `0x5d3240` FIND_LT_C_5D3240 — was SWAT_FN_FN_5D3240 - BST ushort key walk twin (tentative pattern)
- `0x5d3470` ERASE_NODE_D_5D3470 — was SWAT_FN_FN_5D3470 - rb-tree erase iter 5d44c0 byte+0x21 (tentative pattern)
- `0x5d3890` INSERT_NODE_H_5D3890 — was SWAT_FN_FN_5D3890 - alloc 0x24 COPY_PAIR_5D4560 count+1 byte+0x21 (tentative pattern)
- `0x5d3ae0` FIND_STR_5D3AE0 — was SWAT_FN_FN_5D3AE0 - walk string key [4] DAT_ fallback (tentative pattern)
- `0x5d3d30` ERASE_NODE_E_5D3D30 — was SWAT_FN_FN_5D3D30 - rb-tree erase iter 5d4510 byte+0x2d (tentative pattern)
- `0x5d4150` INSERT_NODE_I_5D4150 — was SWAT_FN_FN_5D4150 - alloc 0x30 COPY_PAIR_B_5D46E0 byte+0x2d (tentative pattern)
- `0x5d4560` COPY_PAIR_5D4560 — was SWAT_FN_FN_5D4560 - u16 pair copy (tentative pattern)
- `0x5d46e0` COPY_PAIR_B_5D46E0 — was SWAT_FN_FN_5D46E0 - byte pair copy variant (tentative pattern)
- `0x5d48f0` INIT_BITSET_5D48F0 — was SWAT_FN_FN_5D48F0 - words=(n+7)/8 alloc via 5dbf60 (tentative pattern)
- `0x5d4c30` PROCESS_BITSET_5D4C30 — was SWAT_FN_FN_5D4C30 - SWAT_FN_FIND_LAST_BIT_5D48C0 sized bitset op 5aa270/5ab690 (tentative pattern)
- `0x5d4e40` INIT_BITSET_B_5D4E40 — was SWAT_FN_FN_5D4E40 - wordcount=(bits*8+0x1f)>>5 via CLEAR_RANGE_5D4BF0 (tentative pattern)
- `0x5d4f60` PROCESS_UINTS_5D4F60 — was SWAT_FN_FN_5D4F60 - uint-array op param2/param3 (tentative pattern)
- `0x5d5020` PROCESS_UINTS_B_5D5020 — was SWAT_FN_FN_5D5020 - uint-array op twin (tentative pattern)
- `0x5d50d0` ZERO_FILL_5D50D0 — was SWAT_FN_FN_5D50D0 - zero-fill loops (tentative pattern)
- `0x5d52a0` MULTIPLY_UINTS_5D52A0 — was SWAT_FN_FN_5D52A0 - recursive split-half base <0x11 via ZERO_FILL_5D50D0 (tentative pattern)
- `0x5d5540` BIGINT_ADD_5D5540 — was SWAT_FN_FN_5D5540 - dispatch copy GATED_CALL_5D4AE0_5D4BC0 / GATED_CALL_5D4BF0_5D5910 / cmp-loop CMP_BIGINT_5D5980 (tentative pattern)
- `0x5d55d0` BIGINT_ADD_B_5D55D0 — was SWAT_FN_FN_5D55D0 - dispatch twin sign xor byte+0x1c (tentative pattern)
- `0x5d5710` SHIFT_LEFT_5D5710 — was SWAT_FN_FN_5D5710 - word+bit shift by param3 grow via CLEAR_RANGE_5D4BF0 (tentative pattern)
- `0x5d5820` SHIFT_RIGHT_5D5820 — was SWAT_FN_FN_5D5820 - word+bit shift shrink twin (tentative pattern)
- `0x5d5980` CMP_BIGINT_5D5980 — was SWAT_FN_FN_5D5980 - WRAP_5D5230_5D56E0 compare loop -1/0/1 (tentative pattern)
- `0x5d5a30` PROCESS_BIGINT_5D5A30 — was SWAT_FN_FN_5D5A30 - bigint process EH (tentative pattern)
- `0x5d5c30` INIT_BIGINT_5D5C30 — was SWAT_FN_FN_5D5C30 - 62d8cf(param) byte at +0xc copy (tentative pattern)
- `0x5d5d90` PROCESS_BIGINT_B_5D5D90 — was SWAT_FN_FN_5D5D90 - bigint process EH 4-param (tentative pattern)
- `0x5d5f90` PROCESS_BIGINT_C_5D5F90 — was SWAT_FN_FN_5D5F90 - bigint process EH 32-byte local (tentative pattern)
- `0x5d6160` PROCESS_BIGINT_D_5D6160 — was SWAT_FN_FN_5D6160 - bigint process gated *(param4+0x1a)!=0 (tentative pattern)
- `0x5d6460` PROCESS_BIGINT_E_5D6460 — was SWAT_FN_FN_5D6460 - SWAT_FN_DTOR_667ED8_B + PROCESS_BIGINT_C_5D5F90 + FIND_LAST_BIT-driven (tentative pattern)
- `0x5d6590` ADD_BIGINT_5D6590 — was SWAT_FN_FN_5D6590 - FIND_LAST_BIT*2 SHIFT_LEFT_5D5710 into PROCESS_BIGINT_D_5D6160 ret bits+1 (tentative pattern)
- `0x5d6620` PROCESS_BIGINT_F_5D6620 — was SWAT_FN_FN_5D6620 - two SWAT_FN_DTOR_667ED8_B copies GATED_CALL_5D4AE0_5D4BC0 loop (tentative pattern)
- `0x5d67a0` PROCESS_BIGINT_G_5D67A0 — was SWAT_FN_FN_5D67A0 - bigint process EH 7-param (tentative pattern)
- `0x5d69f0` PROCESS_BIGINT_H_5D69F0 — was SWAT_FN_FN_5D69F0 - bigint big EH process (tentative pattern)
- `0x5d6f40` INIT_BIGINT_OBJ_5D6F40 — was SWAT_FN_FN_5D6F40 - vptr 6667ed8 INIT_BITSET_5D48F0 + INIT_BITSET_B_5D4E40 (tentative pattern)

Address-order continuation: packet senders (SEND_PACKET_5C7210/5C7890/5D2040 via 5b9bf0+5c6ce0, BUILD_PACKET_5CF680), opcode handler HANDLE_OP17_5CD5E0 (interior PROCESS_OP_5CD61E flag-only), a run of char-refcount RELEASE_STRING twins distinguished by field offset, CREATE_OBJ_* family via EH_CTOR_654FE8_5CEA10, sentinel INIT_* templates, rb-tree ERASE_NODE/ERASE_RANGE templates distinguished by iterator (5d2450/5b5cf0/5d44c0/5d4510) and color-byte offset, BST FIND_LT ushort walks, INSERT_NODE_* by node size/copy helper, and the bigint/bitset tail 0x5d48f0-0x5d6f40 (INIT_BITSET, SHIFT_LEFT/RIGHT, CMP_BIGINT, MULTIPLY_UINTS recursive, PROCESS_BIGINT_*). Bare names, tentative pattern comments; large process bodies named by dominant shape only.

## Batch 3C-43 — 0x5d7000-0x5e7000 section sweep (64 placeholders, Tier-2 REA-head names)

- `0x5d70d0` WRAP_5D6460_5D70D0 — was SWAT_FN_FN_5D70D0 - wraps PROCESS_BIGINT_E_5D6460 via 5d6e80/5d6ea0/5d4b80 (tentative pattern)
- `0x5d7440` WRAP_5D67A0_5D7440 — was SWAT_FN_FN_5D7440 - twin wrapping PROCESS_BIGINT_G_5D67A0 (tentative pattern)
- `0x5d7520` AES_INIT_5D7520 — was SWAT_FN_FN_5D7520 - T-table setup in_ECX+0x400/0x800/0xc00 (tentative pattern)
- `0x5d7840` AES_ROUND_5D7840 — was SWAT_FN_FN_5D7840 - T-table round loop key +0x1000 (tentative pattern)
- `0x5d7920` AES_ENCRYPT_5D7920 — was SWAT_FN_FN_5D7920 - 4-byte XOR [0x1068] T-table block (tentative pattern)
- `0x5d7df0` AES_ENCRYPT_B_5D7DF0 — was SWAT_FN_FN_5D7DF0 - twin key [0x10ac] (tentative pattern)
- `0x5d82c0` CLEAR_FIELDS_5D82C0 — was SWAT_FN_FN_5D82C0 - release [0x1050] string fields (tentative pattern)
- `0x5d83c0` PROCESS_GATED_5D83C0 — was SWAT_FN_FN_5D83C0 - gated byte+0x10b0 process (tentative pattern)
- `0x5d8740` PROCESS_BIG_5D8740 — was SWAT_FN_FN_5D8740 - gated [0x10b0] big process (tentative pattern)
- `0x5d8ae0` PROCESS_5D8AE0 — was SWAT_FN_FN_5D8AE0 - EH locals process (tentative pattern)
- `0x5d8c60` CTOR_5D8C60 — was SWAT_FN_FN_5D8C60 - 5db870 base + 6x 5d6e80 + 5d8df0 (tentative pattern)
- `0x5d8d10` CTOR_5D8D10 — was SWAT_FN_FN_5D8D10 - twin with 3 params (tentative pattern)
- `0x5d8e20` PROCESS_5D8E20 — was SWAT_FN_FN_5D8E20 - 5d8df0 + 5da280 + 5da6c0(this+0xd8) (tentative pattern)
- `0x5d8f90` PROCESS_B_5D8F90 — was SWAT_FN_FN_5D8F90 - twin (tentative pattern)
- `0x5d90f0` PROCESS_BIG_B_5D90F0 — was SWAT_FN_FN_5D90F0 - big process (tentative pattern)
- `0x5d9560` PROCESS_BIG_C_5D9560 — was SWAT_FN_FN_5D9560 - big process 3 params (tentative pattern)
- `0x5d99c0` PROCESS_5D99C0 — was SWAT_FN_FN_5D99C0 - int process (tentative pattern)
- `0x5d9b00` PROCESS_BIG_D_5D9B00 — was SWAT_FN_FN_5D9B00 - big process 4 params (tentative pattern)
- `0x5d9e20` PROCESS_5D9E20 — was SWAT_FN_FN_5D9E20 - 4x32-byte locals +0xd8 (tentative pattern)
- `0x5d9ff0` PROCESS_B_5D9FF0 — was SWAT_FN_FN_5D9FF0 - twin no params (tentative pattern)
- `0x5da0d0` PROCESS_C_5DA0D0 — was SWAT_FN_FN_5DA0D0 - 3 params (tentative pattern)
- `0x5da280` INIT_5DA280 — was SWAT_FN_FN_5DA280 - byte param + zero fields init (tentative pattern)
- `0x5da370` NEXT_5DA370 — was SWAT_FN_FN_5DA370 - index++ read byte (tentative pattern)
- `0x5da420` PEEK_5DA420 — was SWAT_FN_FN_5DA420 - read byte without advance (tentative pattern)
- `0x5da530` GET_AT_5DA530 — was SWAT_FN_FN_5DA530 - byte at index (tentative pattern)
- `0x5da6c0` DECODE_VALUE_5DA6C0 — was SWAT_FN_FN_5DA6C0 - length-prefixed decode via NEXT/PEEK/GET_AT (tentative pattern)
- `0x5da7f0` STR_REPLACE_5DA7F0 — was SWAT_FN_FN_5DA7F0 - STR_INSERT_5AA060(in_ECX,0,-1) then read (tentative pattern)
- `0x5da920` PROCESS_BIG_E_5DA920 — was SWAT_FN_FN_5DA920 - big process (tentative pattern)
- `0x5dac20` BIT_WRITE_5DAC20 — was SWAT_FN_FN_5DAC20 - bit accumulator [0xa0]/[0xa4] __allshr (tentative pattern)
- `0x5daf40` MD5_TRANSFORM_5DAF40 — was SWAT_FN_FN_5DAF40 - MD5 round constants d76aa478
- `0x5db710` PROCESS_5DB710 — was SWAT_FN_FN_5DB710 - 5db810(this+0x10,0x10) + string release (tentative pattern)
- `0x5db870` CTOR_5DB870 — was SWAT_FN_FN_5DB870 - init fields + 5da770 (tentative pattern)
- `0x5db930` PROCESS_5DB930 — was SWAT_FN_FN_5DB930 - if [8] 5dac00 then process (tentative pattern)
- `0x5dbac0` PROCESS_BIG_5DBAC0 — was SWAT_FN_FN_5DBAC0 - big bit process (tentative pattern)
- `0x5dbcf0` GET_TIME_5DBCF0 — was SWAT_FN_FN_5DBCF0 - _FILETIME locals (tentative pattern)
- `0x5dbe50` ENCODE_5DBE50 — was SWAT_FN_FN_5DBE50 - 5dbf60(8,0) loop (tentative pattern)
- `0x5dbf60` STR_RESIZE_5DBF60 — was SWAT_FN_FN_5DBF60 - length/capacity resize throw 629b70
- `0x5dc040` STR_APPEND_5DC040 — was SWAT_FN_FN_5DC040 - grow by param_1 (tentative pattern)
- `0x5dc1c0` CTOR_BIG_5DC1C0 — was SWAT_FN_FN_5DC1C0 - huge ctor chain (tentative pattern)
- `0x5de4d0` DTOR_667F08_5DE4D0 — was SWAT_FN_FN_5DE4D0 - first vptr 667f08 release fields
- `0x5de850` PROCESS_HUGE_5DE850 — was SWAT_FN_FN_5DE850 - huge process (tentative pattern)
- `0x5e04a0` SET_MASK_5E04A0 — was SWAT_FN_FN_5E04A0 - 1<<param fields 0xab2/0xab4/0xcbc/0xcba (tentative pattern)
- `0x5e0640` LOAD_RES_5E0640 — was SWAT_FN_FN_5E0640 - 5 params resource lookup 622ab0/622a30 (tentative pattern)
- `0x5e09d0` PROCESS_5E09D0 — was SWAT_FN_FN_5E09D0 - 42e3b0 byte+0xaf4 (tentative pattern)
- `0x5e0de0` PROCESS_5E0DE0 — was SWAT_FN_FN_5E0DE0 - 42db10/622a40/622a30 (tentative pattern)
- `0x5e0eb0` VEC_MATH_5E0EB0 — was SWAT_FN_FN_5E0EB0 - float vector math (tentative pattern)
- `0x5e1e20` INIT_5E1E20 — was SWAT_FN_FN_5E1E20 - 460fa0/461010 object init (tentative pattern)
- `0x5e1f30` GATED_PROCESS_5E1F30 — was SWAT_FN_FN_5E1F30 - [0xa68] gated 61a5b0/624650 (tentative pattern)
- `0x5e2050` FLOAT_PROCESS_5E2050 — was SWAT_FN_FN_5E2050 - float vcall+0x78 (tentative pattern)
- `0x5e2160` FLOAT_PROCESS_B_5E2160 — was SWAT_FN_FN_5E2160 - float compare [0x20d]/[0x27c] (tentative pattern)
- `0x5e2460` PROCESS_5E2460 — was SWAT_FN_FN_5E2460 - [0xa54] short 61b300 (tentative pattern)
- `0x5e2650` PROCESS_BIG_5E2650 — was SWAT_FN_FN_5E2650 - big char* process (tentative pattern)
- `0x5e2ef0` PROCESS_5E2EF0 — was SWAT_FN_FN_5E2EF0 - 61a1f0==1 branch (tentative pattern)
- `0x5e4a70` CMD_HIDE_5E4A70 — was SWAT_FN_FN_5E4A70 - console command format s.hide/s.unhide %s
- `0x5e4bf0` SET_STATE_5E4BF0 — was SWAT_FN_FN_5E4BF0 - param0 clears fields else copies from param (tentative pattern)
- `0x5e51b0` SET_STATE_B_5E51B0 — was SWAT_FN_FN_5E51B0 - twin via 41e9f0 fields (tentative pattern)
- `0x5e52c0` SET_STATE_C_5E52C0 — was SWAT_FN_FN_5E52C0 - twin (tentative pattern)
- `0x5e56b0` EVAC_DONE_5E56B0 — was SWAT_FN_FN_5E56B0 - switch [0xb30] CIVIL/OFFIC/SUS_EVAC_DONE strings
- `0x5e57c0` RESET_5E57C0 — was SWAT_FN_FN_5E57C0 - release fields + reset flags (tentative pattern)
- `0x5e5850` SET_STATE_D_5E5850 — was SWAT_FN_FN_5E5850 - twin (tentative pattern)
- `0x5e5b10` SET_STATE_E_5E5B10 — was SWAT_FN_FN_5E5B10 - twin (tentative pattern)
- `0x5e5dd0` REGISTER_EVENT_5E5DD0 — was SWAT_FN_FN_5E5DD0 - 46ccb0(itemdrop) -1 error is not a valid event
- `0x5e6030` REGISTER_EVENT_B_5E6030 — was SWAT_FN_FN_5E6030 - twin + 46caa0 registration
- `0x5e6310` ANGLE_PROCESS_5E6310 — was SWAT_FN_FN_5E6310 - degrees-to-radians 0.017453292 float params (tentative pattern)

Address-order continuation into the crypto/bitstream library: AES-style T-table init/round/encrypt twins (5d7520-5d7df0), MD5_TRANSFORM_5DAF40 (round constants), bit accumulator BIT_WRITE_5DAC20, byte-stream NEXT/PEEK/GET_AT + DECODE_VALUE_5DA6C0, STR_RESIZE_5DBF60/STR_APPEND_5DC040, bigint wrappers WRAP_5D6460/5D67A0, then the big game-object block 5dc1c0-5e6310 (huge ctor/process bodies, state setters, evac-done strings, event registration, console CMD_HIDE). Bare names, tentative pattern comments; large bodies named by dominant shape only.

## Batch 3C-44 — 0x5e7000-0x5f0000 section sweep (33 placeholders, Tier-2 REA-head names)

- `0x5e7190` PROCESS_GATED_5E7190 — was SWAT_FN_FN_5E7190 - [0x9a8]==2 selects [0x928] else [0x914], object lookup, param0 clears fields (tentative pattern)
- `0x5e72d0` SET_ANGLE_5E72D0 — was SWAT_FN_FN_5E72D0 - float clamp DAT_7402e8, wrap +/-6.2831855 rad, calls 5e78a0 (tentative pattern)
- `0x5e75d0` VEC_MATH_5E75D0 — was SWAT_FN_FN_5E75D0 - sin/cos on [0x9f4], floats [0x9f0]/[0x9d4] (tentative pattern)
- `0x5e77b0` SET_ANGLE_B_5E77B0 — was SWAT_FN_FN_5E77B0 - release [0x6e0], store [0x6ec], 5e7a60 (tentative pattern)
- `0x5e78a0` SET_ANGLE_C_5E78A0 — was SWAT_FN_FN_5E78A0 - release [0x740], store [0x74c], 5e7a60 twin (tentative pattern)
- `0x5e7990` SET_ANGLE_D_5E7990 — was SWAT_FN_FN_5E7990 - release [0x798]/[0x780], store [0x7a4]/[0x78c] (tentative pattern)
- `0x5e7a60` ANGLE_DIST_5E7A60 — was SWAT_FN_FN_5E7A60 - float10 ABS(param1-param2) accumulate [0x7d4] (tentative pattern)
- `0x5e7d30` PROCESS_MASK_5E7D30 — was SWAT_FN_FN_5E7D30 - [0x84c] mask loop over DAT_6b8cb8 table (tentative pattern)
- `0x5e7fa0` SET_FROM_5E7FA0 — was SWAT_FN_FN_5E7FA0 - 622a40 byte to [0x8d0], param2==0 clears else copies [0x8e4] (tentative pattern)
- `0x5e80c0` PROCESS_5E80C0 — was SWAT_FN_FN_5E80C0 - 5 params, [0x870] release, u16 fields (tentative pattern)
- `0x5e8220` SET_STATE_F_5E8220 — was SWAT_FN_FN_5E8220 - param==0 clears fields else copies from param (tentative pattern)
- `0x5e84e0` PROCESS_B_5E84E0 — was SWAT_FN_FN_5E84E0 - 3 params u16 fields (tentative pattern)
- `0x5e8830` VEC_MATH_B_5E8830 — was SWAT_FN_FN_5E8830 - sin/cos rotations [0x9ec]/[0x9f0]/[0x9f4] (tentative pattern)
- `0x5e8900` VEC_MATH_C_5E8900 — was SWAT_FN_FN_5E8900 - float compares [0x834] (tentative pattern)
- `0x5e93d0` SET_BITS_5E93D0 — was SWAT_FN_FN_5E93D0 - param<<0xc into 0x876/0x88a/0x8ca/0xc1e/0xc32 (tentative pattern)
- `0x5e9a60` CLEAR_5E9A60 — was SWAT_FN_FN_5E9A60 - 61a5c0, [0x9f0]=0 release, fields zero (tentative pattern)
- `0x5e9eb0` PROCESS_C_5E9EB0 — was SWAT_FN_FN_5E9EB0 - 6 params u16 fields (tentative pattern)
- `0x5ea1f0` PROCESS_D_5EA1F0 — was SWAT_FN_FN_5EA1F0 - 3 params, in_EDX (tentative pattern)
- `0x5ea370` PROCESS_BIG_5EA370 — was SWAT_FN_FN_5EA370 - float param, 5943 units (tentative pattern)
- `0x5eaa30` PROCESS_5EAA30 — was SWAT_FN_FN_5EAA30 - (uint, int*, float*) [0xa54]<0x29, table PTR_DAT_6b8d3c (tentative pattern)
- `0x5ead90` DTOR_5EAD90 — was SWAT_FN_FN_5EAD90 - vptr 65d56c at +0x128, 46c0f0, vptr 65d784 at +0x100, 555c80(1) (tentative pattern)
- `0x5eae20` SET_5EAE20 — was SWAT_FN_FN_5EAE20 - [0x144]=[0x138], release [0x12c], [0x138]=param (tentative pattern)
- `0x5eaf00` LOOKUP_5EAF00 — was SWAT_FN_FN_5EAF00 - 46caa0([0x138],param) -1 -> 46cb60, 46cd70 s__invalid__ (tentative pattern)
- `0x5eb370` CTOR_BIG_5EB370 — was SWAT_FN_FN_5EB370 - 434140 + 472ce0/473d30/4716a0 chain (tentative pattern)
- `0x5eb8e0` CTOR_667FE4_5EB8E0 — was SWAT_FN_FN_5EB8E0 - vptr 667fe4 + 65d56c subobjects, 460f90 x2 (tentative pattern)
- `0x5ec350` CTOR_BIG_5EC350 — was SWAT_FN_FN_5EC350 - 434140 + 473d30/471930/474410 chain (tentative pattern)
- `0x5eda60` PROCESS_HUGE_5EDA60 — was SWAT_FN_FN_5EDA60 - huge float/vector process 10201 units (tentative pattern)
- `0x5ee4f0` SET_SLOT_5EE4F0 — was SWAT_FN_FN_5EE4F0 - param<4, 434160/434740/474be0, slot *0x38 / *0x14 (tentative pattern)
- `0x5ee9b0` PROCESS_5EE9B0 — was SWAT_FN_FN_5EE9B0 - 4756b0(param,0x3a83126f), 41e9c0, 472b10, vcall+0x74 (tentative pattern)
- `0x5eeb70` SET_ANGLE_E_5EEB70 — was SWAT_FN_FN_5EEB70 - float wrap +/-6.2831855 (tentative pattern)
- `0x5ef500` PROCESS_5EF500 — was SWAT_FN_FN_5EF500 - 476230([0xb4]), [0xcd]==1 vcall+0x88, loop [0xbb]*0x14 (tentative pattern)
- `0x5ef5c0` PROCESS_5EF5C0 — was SWAT_FN_FN_5EF5C0 - release [0xe], copy [0x11..0x13], switch [0xcd] 1/2/3 vcalls (tentative pattern)
- `0x5efc70` PROCESS_5EFC70 — was SWAT_FN_FN_5EFC70 - [0x9e] gated, 16-entry local table (tentative pattern)

Address-order continuation of the big game-object block: angle setters + trig vector math (5e72d0-5ee9b0), state setters/slot table (SET_SLOT_5EE4F0), big ctor chains (CTOR_BIG_5EB370/5EC350, CTOR_667FE4_5EB8E0), DTOR_5EAD90, and huge process bodies named by dominant shape (PROCESS_HUGE_5EDA60). Bare names, tentative pattern comments.

## Batch 3C-45 — 0x5f0000 block sweep (62 placeholders, Tier-2 REA-head names)

- `0x5f0000` VEC_MATH_5F0000 — was SWAT_FN_FN_5F0000 - float fields [0x1e4]/[0x24]/[0x1cc] matrix-ish math (tentative pattern)
- `0x5f0130` PROCESS_5F0130 — was SWAT_FN_FN_5F0130 - (float*, param, uint, float*) gated [0x84], [0xcd]==1, param&0x100000 (tentative pattern)
- `0x5f02d0` PROCESS_B_5F02D0 — was SWAT_FN_FN_5F02D0 - 6 params, gated [0x210], [0x334]==1 (tentative pattern)
- `0x5f08b0` CTOR_BIG_5F08B0 — was SWAT_FN_FN_5F08B0 - 434140 + 477c50/4716a0/472a70 chain (tentative pattern)
- `0x5f0ac0` DTOR_668168_5F0AC0 — was SWAT_FN_FN_5F0AC0 - first vptr 668168 subobjects (tentative pattern)
- `0x5f0b60` LOAD_PARAMS_5F0B60 — was SWAT_FN_FN_5F0B60 - 42d2b0 spawnflags, 42d300 Frequency/RandomAdd (tentative pattern)
- `0x5f1090` CTOR_BIG_5F1090 — was SWAT_FN_FN_5F1090 - 434140 + 474020/4778e0 + vptr 6681b8 (tentative pattern)
- `0x5f1300` CTOR_BIG_5F1300 — was SWAT_FN_FN_5F1300 - 5ece40 + 472a70 chain (tentative pattern)
- `0x5f16a0` CTOR_BIG_5F16A0 — was SWAT_FN_FN_5F16A0 - 460f90 chain + dense 65d56c subobjects (tentative pattern)
- `0x5f1da0` SET_ANGLE_5F1DA0 — was SWAT_FN_FN_5F1DA0 - float wrap +/-6.2831855 rad (tentative pattern)
- `0x5f2610` SET_TIME_5F2610 — was SWAT_FN_FN_5F2610 - DAT_6b044c into [0x47c], release fields (tentative pattern)
- `0x5f26c0` PROCESS_FLOAT_5F26C0 — was SWAT_FN_FN_5F26C0 - float10 (float*, float) many locals (tentative pattern)
- `0x5f2b70` PROCESS_5F2B70 — was SWAT_FN_FN_5F2B70 - [0x434]<0 float local PTR (tentative pattern)
- `0x5f2dc0` CTOR_BIG_5F2DC0 — was SWAT_FN_FN_5F2DC0 - 434140 + vptr 668324, [5]=0x10 (tentative pattern)
- `0x5f3090` DTOR_6682C4_5F3090 — was SWAT_FN_FN_5F3090 - first vptr 6682c4 subobjects (tentative pattern)
- `0x5f3120` SET_SLOT_5F3120 — was SWAT_FN_FN_5F3120 - 42d590(param) slot [0x40]*0x22, __ftol to u16 (tentative pattern)
- `0x5f3800` CTOR_BIG_5F3800 — was SWAT_FN_FN_5F3800 - 434140 + 4716a0/474020 chain (tentative pattern)
- `0x5f3a50` DTOR_668368_5F3A50 — was SWAT_FN_FN_5F3A50 - vptr 668368 + 4768b0/460f90 subobjects (tentative pattern)
- `0x5f4030` CTOR_BIG_5F4030 — was SWAT_FN_FN_5F4030 - 434140 + 472ce0, vptr 668408, [0xc]=0x14, alloc 0x5a4 (tentative pattern)
- `0x5f4230` DTOR_6683B8_5F4230 — was SWAT_FN_FN_5F4230 - vptr 6683b8 subobjects (tentative pattern)
- `0x5f42f0` PROCESS_5F42F0 — was SWAT_FN_FN_5F42F0 - 434750, locals PTR, 0xfff init (tentative pattern)
- `0x5f45f0` PROCESS_TIME_5F45F0 — was SWAT_FN_FN_5F45F0 - DAT_6b044c loop [0x6c] slots *0x48 (tentative pattern)
- `0x5f46c0` PROCESS_TOKEN_5F46C0 — was SWAT_FN_FN_5F46C0 - 45ea10([0x20]), 62b9d0 token parse, 559300 (tentative pattern)
- `0x5f4850` SET_MODE_5F4850 — was SWAT_FN_FN_5F4850 - switch param 0..3 states (tentative pattern)
- `0x5f4920` PROCESS_BIG_5F4920 — was SWAT_FN_FN_5F4920 - 300-char buffers process 5909 units (tentative pattern)
- `0x5f4c40` PROCESS_5F4C40 — was SWAT_FN_FN_5F4C40 - 62a7b7 format with 8x300 buffers (tentative pattern)
- `0x5f4de0` PROCESS_TIME_B_5F4DE0 — was SWAT_FN_FN_5F4DE0 - DAT_6b044c + param float loop (tentative pattern)
- `0x5f50f0` INIT_5F50F0 — was SWAT_FN_FN_5F50F0 - 460fa0/461010 object init (tentative pattern)
- `0x5f5200` CTOR_BIG_5F5200 — was SWAT_FN_FN_5F5200 - 434140 + 473d30/4778e0/4716a0 (tentative pattern)
- `0x5f5500` DTOR_668410_5F5500 — was SWAT_FN_FN_5F5500 - vptr 668410 subobjects (tentative pattern)
- `0x5f5840` CTOR_BIG_5F5840 — was SWAT_FN_FN_5F5840 - 5ece40 + 473d30 chain (tentative pattern)
- `0x5f64d0` CTOR_BIG_5F64D0 — was SWAT_FN_FN_5F64D0 - 5ece40 + 472ec0/4716a0/473d30 chain (tentative pattern)
- `0x5f68a0` CTOR_BIG_5F68A0 — was SWAT_FN_FN_5F68A0 - 434140 + 472a70 x3 (tentative pattern)
- `0x5f6cf0` DTOR_6685C8_5F6CF0 — was SWAT_FN_FN_5F6CF0 - vptr 6685c8 subobjects + 4773c0 (tentative pattern)
- `0x5f75a0` CTOR_BIG_5F75A0 — was SWAT_FN_FN_5F75A0 - 5ece40 + 4716a0/472a70 (tentative pattern)
- `0x5f7870` SET_PARAMS_5F7870 — was SWAT_FN_FN_5F7870 - 5eda60 + 42d2b0 State + 42d300 RunAngle (tentative pattern)
- `0x5f7b80` SET_STATE_G_5F7B80 — was SWAT_FN_FN_5F7B80 - [0x404]=2, copy [0x418] (tentative pattern)
- `0x5f7c60` SET_STATE_H_5F7C60 — was SWAT_FN_FN_5F7C60 - [0x404]=0 (tentative pattern)
- `0x5f7d60` SET_STATE_I_5F7D60 — was SWAT_FN_FN_5F7D60 - [0x404]=1 (tentative pattern)
- `0x5f7e30` SET_STATE_J_5F7E30 — was SWAT_FN_FN_5F7E30 - [0x404]=3 (tentative pattern)
- `0x5f7f20` PROCESS_PHYS_5F7F20 — was SWAT_FN_FN_5F7F20 - vcall+0x54 kinematic t + 0.5*t*t (tentative pattern)
- `0x5f8040` CTOR_BIG_5F8040 — was SWAT_FN_FN_5F8040 - 5f75a0 base + chain (tentative pattern)
- `0x5f8580` DTOR_6686D4_5F8580 — was SWAT_FN_FN_5F8580 - vptr 6686d4 subobjects (tentative pattern)
- `0x5f87c0` PROCESS_VEC_5F87C0 — was SWAT_FN_FN_5F87C0 - float locals + char buffer (tentative pattern)
- `0x5f9890` CTOR_BIG_5F9890 — was SWAT_FN_FN_5F9890 - 434140 + vptr 6687f8, [5]=0x40 (tentative pattern)
- `0x5f9b70` DTOR_6687A0_5F9B70 — was SWAT_FN_FN_5F9B70 - vptr 6687a0 subobjects (tentative pattern)
- `0x5f9c00` PROCESS_5F9C00 — was SWAT_FN_FN_5F9C00 - 42d7f0(param), DAT_6bac74 counter, slot *0x50 (tentative pattern)
- `0x5fa100` CTOR_BIG_5FA100 — was SWAT_FN_FN_5FA100 - 434140 + vptr 66888c, [5]=0x20 (tentative pattern)
- `0x5fa4d0` PROCESS_BIG_5FA4D0 — was SWAT_FN_FN_5FA4D0 - 9 params, floats + char buffers (tentative pattern)
- `0x5fabd0` CTOR_BIG_5FABD0 — was SWAT_FN_FN_5FABD0 - 5ece40 + 472ce0/472a70 chain 10761 units (tentative pattern)
- `0x5fb5b0` CTOR_BIG_5FB5B0 — was SWAT_FN_FN_5FB5B0 - 460f90 chain dense subobjects (tentative pattern)
- `0x5fb8d0` PROCESS_HUGE_5FB8D0 — was SWAT_FN_FN_5FB8D0 - huge 3-param process 16667 units (tentative pattern)
- `0x5fc9f0` PROCESS_STATE_5FC9F0 — was SWAT_FN_FN_5FC9F0 - [0x101]&1, [0x129]==1, 4306c0 (tentative pattern)
- `0x5fce90` SET_STATE_K_5FCE90 — was SWAT_FN_FN_5FCE90 - [0x544]=1, [0x5f4] string (tentative pattern)
- `0x5fdb90` PROCESS_5FDB90 — was SWAT_FN_FN_5FDB90 - vcall+0xb4, [0x10d] float, 64-int stack array (tentative pattern)
- `0x5fe0a0` GET_SIDE_5FE0A0 — was SWAT_FN_FN_5FE0A0 - vcall+0xd0, [0x3a] vs +/-0.1 return 1/2/0 (tentative pattern)
- `0x5feb00` CTOR_BIG_5FEB00 — was SWAT_FN_FN_5FEB00 - 5fabd0 base + 473d30/472a70 chain (tentative pattern)
- `0x5fedd0` CTOR_BIG_5FEDD0 — was SWAT_FN_FN_5FEDD0 - dense 65d56c subobject init (tentative pattern)
- `0x5ff5b0` PROCESS_MODE_5FF5B0 — was SWAT_FN_FN_5FF5B0 - switch [0x129] case 1, 6389e0 (tentative pattern)
- `0x5ff720` PROCESS_MODE_B_5FF720 — was SWAT_FN_FN_5FF720 - switch [0x129] 1/4/6 return, 5 param gate, [0x207] accumulate (tentative pattern)
- `0x5ffa90` SET_MODE_B_5FFA90 — was SWAT_FN_FN_5FFA90 - [0x129] set, param==1 4306c0 (tentative pattern)
- `0x5fff70` CTOR_BIG_5FFF70 — was SWAT_FN_FN_5FFF70 - 5ece40 + 477c50/4716a0/474410 chain (tentative pattern)

Address-order continuation: dense object-model block - ctor/dtor pairs for many game classes (CTOR_BIG_* via 434140/5ece40 bases and 65d56c subobjects, DTOR_<vptr>_*), angle/vector/float math helpers, state machines (SET_STATE_*, SET_MODE_*, PROCESS_MODE_* on [0x129]), param loaders (42d2b0/42d300), and huge process bodies named by shape only. Bare names, tentative pattern comments.

## Batch 3C-46 — 0x600000 block sweep (74 placeholders, Tier-2 REA-head names)

- `0x600550` PROCESS_BIG_600550 — was SWAT_FN_FN_600550 - 3 params big process 6738 units (tentative pattern)
- `0x600bb0` PROCESS_600BB0 — was SWAT_FN_FN_600BB0 - 472530, 4307e0(&DAT_697a30) loop, [0x10a]==1 (tentative pattern)
- `0x600e90` PROCESS_600E90 — was SWAT_FN_FN_600E90 - gated [0x10a]==1, 42fbd0(0), 6389e0 string, 4727b0 (tentative pattern)
- `0x601260` REG_CLASS_601260 — was SWAT_FN_FN_601260 - one-time DAT_740fe9&1 init: 601370, UseGeneric/UseToolkit strings (tentative pattern)
- `0x601410` GET_DELAY_601410 — was SWAT_FN_FN_601410 - [0x43c]&0x20 gated, float [0x47c] vs 5.0, returns 1 (tentative pattern)
- `0x6015a0` CTOR_668B98_6015A0 — was SWAT_FN_FN_6015A0 - 5fff70 base + 4716a0 + vptr 668b98 + DAT_740fe8 (tentative pattern)
- `0x601710` CTOR_668C60_601710 — was SWAT_FN_FN_601710 - 5fff70 base + 4778e0/4716a0 + vptr 668c60 (tentative pattern)
- `0x601890` DTOR_668C60_601890 — was SWAT_FN_FN_601890 - vptr 668c60 subobjects + 6003b0 (tentative pattern)
- `0x601b40` CTOR_601B40 — was SWAT_FN_FN_601B40 - 5fff70 base + 4716a0/4778e0 x2 (tentative pattern)
- `0x601d50` DTOR_668D28_601D50 — was SWAT_FN_FN_601D50 - vptr 668d28 subobjects (tentative pattern)
- `0x601fb0` PROCESS_601FB0 — was SWAT_FN_FN_601FB0 - [0x155]==1 gates 602640, then 600e90, [0x16c] 1/2, string [0x160] (tentative pattern)
- `0x6022b0` CTOR_668DF4_6022B0 — was SWAT_FN_FN_6022B0 - 5fff70 base + 4778e0 + vptr 668df4 (tentative pattern)
- `0x602550` INIT_602550 — was SWAT_FN_FN_602550 - 460fa0 of [0x10], 460fa0 of param2[0x10] (tentative pattern)
- `0x602640` SET_STRING_602640 — was SWAT_FN_FN_602640 - 4778e0, [param1+0x10] string copy (tentative pattern)
- `0x602960` PROCESS_602960 — was SWAT_FN_FN_602960 - float distance [0x5c] vs param2 fields, 100 (tentative pattern)
- `0x602a40` CHECK_DIST_602A40 — was SWAT_FN_FN_602A40 - [0x5c] short [0xef4] bitmask 1<<[param2+0xaf4], ABS(float)*5.0 (tentative pattern)
- `0x602d20` CTOR_602D20 — was SWAT_FN_FN_602D20 - 434140 + 555bd0 (tentative pattern)
- `0x602f30` DTOR_668EBC_602F30 — was SWAT_FN_FN_602F30 - vptr 668ebc, 477240/476fb0, 555c80(1) (tentative pattern)
- `0x603020` DTOR_668EC4_603020 — was SWAT_FN_FN_603020 - vptr 668ec4 + subobject 668ebc (tentative pattern)
- `0x6031f0` CMD_6031F0 — was SWAT_FN_FN_6031F0 - param2==3 check else error, 42db30, 603320 with 0x3ea (tentative pattern)
- `0x603280` PROCESS_603280 — was SWAT_FN_FN_603280 - [0x2d1] string, 603320 call (tentative pattern)
- `0x603ac0` CTOR_668F1C_603AC0 — was SWAT_FN_FN_603AC0 - 608d90 base + 4778e0 + vptr 668f1c (tentative pattern)
- `0x603ca0` PROCESS_603CA0 — was SWAT_FN_FN_603CA0 - 609360 then release [0x178], [0x278]=1, [0x210]=0 (tentative pattern)
- `0x604040` CTOR_604040 — was SWAT_FN_FN_604040 - 603ac0 base + 4716a0 chain (tentative pattern)
- `0x6042f0` PROCESS_6042F0 — was SWAT_FN_FN_6042F0 - 3 params, floats, local_4c (tentative pattern)
- `0x6047e0` PROCESS_VEC_6047E0 — was SWAT_FN_FN_6047E0 - (param, float*) many float locals (tentative pattern)
- `0x604a70` SET_TIME_604A70 — was SWAT_FN_FN_604A70 - release [0x620], set [0x62c]=0x4cbebc20 float, 5ef500 (tentative pattern)
- `0x604cb0` CTOR_604CB0 — was SWAT_FN_FN_604CB0 - 604040 base + 4716a0/4778e0 chain (tentative pattern)
- `0x604fa0` DTOR_6690A4_604FA0 — was SWAT_FN_FN_604FA0 - vptr 6690a4 subobjects (tentative pattern)
- `0x6052d0` PROCESS_6052D0 — was SWAT_FN_FN_6052D0 - 603e20, 472530, 430830(5000), 4727b0 (tentative pattern)
- `0x6053a0` PROCESS_TIME_6053A0 — was SWAT_FN_FN_6053A0 - [0x278] gate 609a40, DAT_6b044c vs [0x734]+1.0 (tentative pattern)
- `0x6054f0` PROCESS_VEC_6054F0 — was SWAT_FN_FN_6054F0 - many float locals (tentative pattern)
- `0x605a50` CTOR_605A50 — was SWAT_FN_FN_605A50 - 434140 + 472be0/474020 chain (tentative pattern)
- `0x606210` CTOR_669208_606210 — was SWAT_FN_FN_606210 - 434140 + vptr 669208, [5]=100 (tentative pattern)
- `0x6065b0` PROCESS_ARGS_6065B0 — was SWAT_FN_FN_6065B0 - (params, count) validates >=1, 44d2a0, 430cf0 args (tentative pattern)
- `0x6065d2` PROCESS_ARGS_B_6065D2 — was SWAT_FN_FN_6065D2 - twin via unaff_EDI count (tentative pattern)
- `0x606660` PROCESS_EVENT_606660 — was SWAT_FN_FN_606660 - param&0xff 0x13/0xb/0x12/0x14, 42e290/42e9a0/42e360/42f540 (tentative pattern)
- `0x606740` PROCESS_606740 — was SWAT_FN_FN_606740 - compare [0x10] vs [0x1c] loops 0x1a/0x14 strides (tentative pattern)
- `0x606980` CTOR_606980 — was SWAT_FN_FN_606980 - 434140 + 4778e0 x2 + 472a70 (tentative pattern)
- `0x606b20` DTOR_66924C_606B20 — was SWAT_FN_FN_606B20 - vptr 66924c subobjects (tentative pattern)
- `0x606d60` PROCESS_606D60 — was SWAT_FN_FN_606D60 - 42dc90, 62ac9d, 434760 worldspawn, 1000-int array (tentative pattern)
- `0x607010` PROCESS_HUGE_607010 — was SWAT_FN_FN_607010 - huge process 22947 units (tentative pattern)
- `0x607bd0` PROCESS_607BD0 — was SWAT_FN_FN_607BD0 - 62ae30, 559200, 434750, 42d570, 42e130, [0x5c]==3 (tentative pattern)
- `0x608140` CTOR_608140 — was SWAT_FN_FN_608140 - 434140 + 473d30/472ce0 (tentative pattern)
- `0x608490` CTOR_608490 — was SWAT_FN_FN_608490 - 434140 + 473d30/4778e0 (tentative pattern)
- `0x6088f0` DTOR_669304_6088F0 — was SWAT_FN_FN_6088F0 - vptr 669304 subobjects (tentative pattern)
- `0x608d90` CTOR_608D90 — was SWAT_FN_FN_608D90 - 5ece40 + 472a70/472530 chain 4845 units (tentative pattern)
- `0x609230` DTOR_669358_609230 — was SWAT_FN_FN_609230 - vptr 669358, 476e10/4768b0, 460f90 (tentative pattern)
- `0x609360` SET_PARAMS_609360 — was SWAT_FN_FN_609360 - 5eda60 + 41d360(this+0x1c) + 42d300 gravity (tentative pattern)
- `0x6096b0` PROCESS_6096B0 — was SWAT_FN_FN_6096B0 - (param, float) floats, local_54/48 (tentative pattern)
- `0x609a40` PROCESS_FLOAT_609A40 — was SWAT_FN_FN_609A40 - float param, float stack locals (tentative pattern)
- `0x609e80` PROCESS_VEC_609E80 — was SWAT_FN_FN_609E80 - float param, floats at [0x4b0] (tentative pattern)
- `0x60a280` CTOR_60A280 — was SWAT_FN_FN_60A280 - 608d90 + 472a70 x3 chain (tentative pattern)
- `0x60a610` DTOR_669420_60A610 — was SWAT_FN_FN_60A610 - vptr 669420 subobjects (tentative pattern)
- `0x60a6c0` SET_PARAMS_60A6C0 — was SWAT_FN_FN_60A6C0 - 609360 + 42d300(&DAT_6bc124)/fuserand (tentative pattern)
- `0x60ab20` PROCESS_60AB20 — was SWAT_FN_FN_60AB20 - [0x690]!=4, release [0x684], float10 math (tentative pattern)
- `0x60ae80` CTOR_6694EC_60AE80 — was SWAT_FN_FN_60AE80 - 60a280 base + 473d30 + vptr 6694ec (tentative pattern)
- `0x60b410` PROCESS_60B410 — was SWAT_FN_FN_60B410 - many float locals (tentative pattern)
- `0x60ba80` CTOR_6695B4_60BA80 — was SWAT_FN_FN_60BA80 - 60a280 + 473d30/472a70 + vptr 6695b4 (tentative pattern)
- `0x60bd00` PROCESS_60BD00 — was SWAT_FN_FN_60BD00 - param, float10, local_80/68 PTR (tentative pattern)
- `0x60c5b0` CTOR_60C5B0 — was SWAT_FN_FN_60C5B0 - 60a280 + 473d30/4778e0/472a70 chain (tentative pattern)
- `0x60c900` DTOR_66967C_60C900 — was SWAT_FN_FN_60C900 - vptr 66967c subobjects (tentative pattern)
- `0x60cef0` PROCESS_60CEF0 — was SWAT_FN_FN_60CEF0 - 6978 units, shorts, floats (tentative pattern)
- `0x60d8f0` CTOR_60D8F0 — was SWAT_FN_FN_60D8F0 - 608d90 + 472ec0/473d30/472a70 chain (tentative pattern)
- `0x60de40` PROCESS_60DE40 — was SWAT_FN_FN_60DE40 - [0x548] string 6389e0 (tentative pattern)
- `0x60e120` CTOR_669808_60E120 — was SWAT_FN_FN_60E120 - 434140 + 4778e0 + vptr 669808 (tentative pattern)
- `0x60e310` PROCESS_60E310 — was SWAT_FN_FN_60E310 - 3 params, 128-byte local, DAT_6bc2xx (tentative pattern)
- `0x60e440` CTOR_60E440 — was SWAT_FN_FN_60E440 - 434140 + 473d30 x2 chain (tentative pattern)
- `0x60e650` DTOR_669858_60E650 — was SWAT_FN_FN_60E650 - vptr 669858 subobjects (tentative pattern)
- `0x60e9b0` CTOR_60E9B0 — was SWAT_FN_FN_60E9B0 - 434140 + 473d30/472a70 chain (tentative pattern)
- `0x60ec80` PROCESS_60EC80 — was SWAT_FN_FN_60EC80 - 430..., shorts, floats (tentative pattern)
- `0x60ef50` CTOR_60EF50 — was SWAT_FN_FN_60EF50 - 5ece40 + 472be0 chain 8047 units (tentative pattern)
- `0x60f6c0` DTOR_60F6C0 — was SWAT_FN_FN_60F6C0 - subobjects + 4768b0 (tentative pattern)
- `0x60f820` PROCESS_HUGE_60F820 — was SWAT_FN_FN_60F820 - huge float process 8702 units (tentative pattern)

Address-order continuation: another dense game-object block - ctor/dtor pairs (CTOR_<vptr>_* via 5fff70/608d90/60a280 bases, DTOR_<vptr>_*), param loaders (SET_PARAMS_* via 42d300 keys gravity/fuserand), event/command dispatch (PROCESS_EVENT_606660, CMD_6031F0), class registration (REG_CLASS_601260), and huge process bodies named by shape only (PROCESS_HUGE_607010, PROCESS_HUGE_60F820). Bare names, tentative pattern comments.

## Batch 3C-47 — 0x610000 block sweep (54 placeholders, Tier-2 REA-head names)

- `0x610330` PROCESS_HUGE_610330 — was SWAT_FN_FN_610330 - huge process 20701 units (tentative pattern)
- `0x610ff0` PROCESS_FLOAT_610FF0 — was SWAT_FN_FN_610FF0 - 611130(this+0x604,0)&2, 472b10, [0x5ec] vs DAT_6b044c (tentative pattern)
- `0x611130` PROCESS_611130 — was SWAT_FN_FN_611130 - (float*, int) returns uint flags 3238 units (tentative pattern)
- `0x611500` PROCESS_VEC_611500 — was SWAT_FN_FN_611500 - (float*, float) 5234 units (tentative pattern)
- `0x611a60` PROCESS_611A60 — was SWAT_FN_FN_611A60 - int param, floats local_70 (tentative pattern)
- `0x612250` PROCESS_VEC_B_612250 — was SWAT_FN_FN_612250 - 2 floats sin/cos 5032 units (tentative pattern)
- `0x6126a0` CTOR_6699EC_6126A0 — was SWAT_FN_FN_6126A0 - 5ece40 + 4716a0 + vptr 6699ec + DAT_7419a0 (tentative pattern)
- `0x612b30` CTOR_612B30 — was SWAT_FN_FN_612B30 - 5ece40 + 4716a0/473d30 chain (tentative pattern)
- `0x613420` PROCESS_FLOAT_613420 — was SWAT_FN_FN_613420 - float param 9618 units (tentative pattern)
- `0x614100` PROCESS_614100 — was SWAT_FN_FN_614100 - param, floats [0x418]/[0x420], 41e950 (tentative pattern)
- `0x614330` PROCESS_FLOAT_614330 — was SWAT_FN_FN_614330 - float, [0x4c8]*DAT_741a6c (tentative pattern)
- `0x614580` PROCESS_HUGE_614580 — was SWAT_FN_FN_614580 - huge float process 11752 units (tentative pattern)
- `0x615130` ANGLE_DIFF_615130 — was SWAT_FN_FN_615130 - 2 floats wrap +/-2pi, [0x10c], +/-pi clamp (tentative pattern)
- `0x615420` CTOR_615420 — was SWAT_FN_FN_615420 - 5ece40 + 4716a0/472a70 chain (tentative pattern)
- `0x615ee0` PROCESS_RAND_615EE0 — was SWAT_FN_FN_615EE0 - 4727b0, 42e170(1)/(0x800), _rand &1 (tentative pattern)
- `0x615fe0` GET_DIST_615FE0 — was SWAT_FN_FN_615FE0 - 4727b0, float diffs [0x4a8..] (tentative pattern)
- `0x616250` CTOR_616250 — was SWAT_FN_FN_616250 - 434140 + 472ce0/473d30 chain (tentative pattern)
- `0x616920` DTOR_669C9C_616920 — was SWAT_FN_FN_616920 - vptr 669c9c subobjects 669cfc/6632c8 (tentative pattern)
- `0x616b30` PROCESS_616B30 — was SWAT_FN_FN_616B30 - DAT_6b044c, release [0x170] (tentative pattern)
- `0x616d30` PROCESS_616D30 — was SWAT_FN_FN_616D30 - 2991 units float (tentative pattern)
- `0x617080` PROCESS_617080 — was SWAT_FN_FN_617080 - 2688 units float (tentative pattern)
- `0x6172a0` PROCESS_6172A0 — was SWAT_FN_FN_6172A0 - twin 2984 units float (tentative pattern)
- `0x617f70` PROCESS_617F70 — was SWAT_FN_FN_617F70 - (param, int) param2+0x12 short, [0x1c] byte 0/99, vcall+0x1c (tentative pattern)
- `0x618180` PROCESS_618180 — was SWAT_FN_FN_618180 - release [0x19] fields, 4727b0, Item trigger - no entity set (tentative pattern)
- `0x6182d0` CTOR_6182D0 — was SWAT_FN_FN_6182D0 - 618940 + 4716a0(2,0)/472a70(1,1) chain (tentative pattern)
- `0x618420` PROCESS_618420 — was SWAT_FN_FN_618420 - [0x1c]==100 semtex, Blowing semtex - entity not found (tentative pattern)
- `0x618750` PROCESS_618750 — was SWAT_FN_FN_618750 - 4727b0, 434780(&DAT_6a635c), 617f70, PickLock (tentative pattern)
- `0x6189e0` SET_BITS_6189E0 — was SWAT_FN_FN_6189E0 - 1<<param into [0x10]/[0xe] (tentative pattern)
- `0x618da0` PROCESS_618DA0 — was SWAT_FN_FN_618DA0 - 4727b0, BGeneric trigger - no entity set, trigger_device (tentative pattern)
- `0x618ed0` GET_SIDE_B_618ED0 — was SWAT_FN_FN_618ED0 - 4727b0, 434780 actor, 5e8830, [0x20] vs local_8 +/-24 return 0/2/1 (tentative pattern)
- `0x6191e0` PROCESS_6191E0 — was SWAT_FN_FN_6191E0 - 4727b0, PTR_DAT_69d040, [0x278], 44fe0([0x5f0]), 622ab0, Cannot pick up %s (tentative pattern)
- `0x619da0` INIT_619DA0 — was SWAT_FN_FN_619DA0 - 476800(1,1), [0x1b]=param, alloc 0xd4, 626640 (tentative pattern)
- `0x619f00` DTOR_619F00 — was SWAT_FN_FN_619F00 - release in_ECX[2]/[1]/[0] via vcall(1) (tentative pattern)
- `0x619fa0` PROCESS_619FA0 — was SWAT_FN_FN_619FA0 - locals PTR, exception frames (tentative pattern)
- `0x61a220` PROCESS_61A220 — was SWAT_FN_FN_61A220 - 4 params, [param1+8]==2, local PTR (tentative pattern)
- `0x61a3b0` PROCESS_61A3B0 — was SWAT_FN_FN_61A3B0 - (param, int*, int*, int, int) 443ca0 char field, [param4+0x7c]/[0x40] (tentative pattern)
- `0x61a5c0` PROCESS_61A5C0 — was SWAT_FN_FN_61A5C0 - 2662 units locals PTR (tentative pattern)
- `0x61a870` PROCESS_61A870 — was SWAT_FN_FN_61A870 - 476000, [0x1a] = DAT_6b044c-fVar <= 0.5, vcall+0x10 x2, 625760 (tentative pattern)
- `0x61a990` PROCESS_61A990 — was SWAT_FN_FN_61A990 - 62b9d0 sound /itemsound , 476f60/476fb0/476ed0/476fd0 (tentative pattern)
- `0x61b300` PROCESS_BIG_61B300 — was SWAT_FN_FN_61B300 - (float*, char*) 8933 units, 42e170(1) (tentative pattern)
- `0x61bdd0` PROCESS_61BDD0 — was SWAT_FN_FN_61BDD0 - (x5, int, uint) 4557 units (tentative pattern)
- `0x61c190` PROCESS_VEC_61C190 — was SWAT_FN_FN_61C190 - floats 5511 units (tentative pattern)
- `0x61c790` PROCESS_61C790 — was SWAT_FN_FN_61C790 - 6 params floats, char buffers (tentative pattern)
- `0x61d6d0` CTOR_61D6D0 — was SWAT_FN_FN_61D6D0 - 618940 + 4716a0(2,1) x2 + 472a70(1,1) x2 (tentative pattern)
- `0x61d920` DTOR_61D920 — was SWAT_FN_FN_61D920 - vptr fields [0x7c]=66aad4, 555c80/555c50, 4768b0 (tentative pattern)
- `0x61dfd0` CTOR_61DFD0 — was SWAT_FN_FN_61DFD0 - 405940, 460fa0(&PTR_LAB_6bcd14), 4754e0(&DAT_6c0d28,1) (tentative pattern)
- `0x61e090` CTOR_61E090 — was SWAT_FN_FN_61E090 - twin 4754e0(&DAT_6c0d28,0) (tentative pattern)
- `0x61e150` PROCESS_HUGE_61E150 — was SWAT_FN_FN_61E150 - huge 17254 units (tentative pattern)
- `0x61f300` PROCESS_61F300 — was SWAT_FN_FN_61F300 - (byte, byte) 2603 units, local PTR (tentative pattern)
- `0x61f590` PROCESS_61F590 — was SWAT_FN_FN_61F590 - 2129 units, 6-ptr stack array, 128-byte buffers (tentative pattern)
- `0x61f780` GET_VEC_61F780 — was SWAT_FN_FN_61F780 - vcall+0x30, float diffs [0x764]/[0x1c] (tentative pattern)
- `0x61f8a0` PROCESS_61F8A0 — was SWAT_FN_FN_61F8A0 - [0x88]+0x84 string, 444cc0, 405940, 15-int stack array (tentative pattern)
- `0x61fbc0` PROCESS_61FBC0 — was SWAT_FN_FN_61FBC0 - char param 3824 units floats (tentative pattern)
- `0x61ff50` PROCESS_VEC_61FF50 — was SWAT_FN_FN_61FF50 - (float*, char) 5523 units (tentative pattern)

Address-order continuation: AI/actor behavior block - huge process bodies (PROCESS_HUGE_610330, PROCESS_HUGE_614580, PROCESS_HUGE_61E150), float/vector math helpers (PROCESS_VEC_*), angle-diff and distance helpers (ANGLE_DIFF_615130, GET_DIST_615FE0), trigger/entity processing (Item trigger / BGeneric trigger / semtex messages, PROCESS_618420/618DA0/6191E0), sound command parser PROCESS_61A990, ctor/dtor pairs (CTOR_<vptr>_*, DTOR_*), and bit-field setter SET_BITS_6189E0. Bare names, tentative pattern comments.

## Batch 3C-48 — 0x620000 block sweep (104 placeholders, Tier-2 REA-head names)

- `0x6205f0` CTOR_6205F0 — was SWAT_FN_FN_6205F0 - 61d6d0 base, [0x8b]=66831c, [0x8d]=0x14, alloc 0x194 (tentative pattern)
- `0x620800` DTOR_620800 — was SWAT_FN_FN_620800 - subobjects 66831c etc (tentative pattern)
- `0x620b40` SET_WEAPON_620B40 — was SWAT_FN_FN_620B40 - [0x88]+0x2c clamp 10, [0x95], [0x88]+0x3c clamp, [0x9a] (tentative pattern)
- `0x620c30` PROCESS_620C30 — was SWAT_FN_FN_620C30 - [0x254] loop, [0x220]+0x30 (tentative pattern)
- `0x620e60` SET_FIELDS_620E60 — was SWAT_FN_FN_620E60 - [0x254]=param1, [0x268]=param2, [0x27c]=0, 620c30 (tentative pattern)
- `0x621230` FIND_MAX_621230 — was SWAT_FN_FN_621230 - [0x84] gate, [0x268] entries *0x14 max byte (tentative pattern)
- `0x621340` CTOR_621340 — was SWAT_FN_FN_621340 - 61d6d0 base, [0x8b]=6632c8, [0x8d]=2, alloc 0x34 (tentative pattern)
- `0x621510` DTOR_621510 — was SWAT_FN_FN_621510 - 6632c8 subobjects (tentative pattern)
- `0x621670` SET_BITS_B_621670 — was SWAT_FN_FN_621670 - 6189e0 + 5e0db0, [0x230] fields bit (tentative pattern)
- `0x621830` PROCESS_621830 — was SWAT_FN_FN_621830 - [0x8c]+0x10/0x28 both 0 branch vcall+0xe8 (tentative pattern)
- `0x621f70` PROCESS_621F70 — was SWAT_FN_FN_621F70 - 5ee590, 618bf0, vcall+0xc, 5ee4f0, 622a40 (tentative pattern)
- `0x6220a0` DTOR_6220A0 — was SWAT_FN_FN_6220A0 - subobjects (tentative pattern)
- `0x622310` PROCESS_622310 — was SWAT_FN_FN_622310 - [0x290] weapon state, 4754e0 handgun, [0x1a4] time (tentative pattern)
- `0x622450` PROCESS_622450 — was SWAT_FN_FN_622450 - 2 params, local PTR buffers (tentative pattern)
- `0x6227f0` DTOR_66AE5C_6227F0 — was SWAT_FN_FN_6227F0 - vptr 66ae5c array release (tentative pattern)
- `0x622920` SET_NAME_622920 — was SWAT_FN_FN_622920 - [0x1c]=param, switch [0xb0] READY/TAKING_OUT/... strings (tentative pattern)
- `0x622b80` PROCESS_622B80 — was SWAT_FN_FN_622B80 - [8] <= param error, vcall+0x3c (tentative pattern)
- `0x622dc0` PROCESS_622DC0 — was SWAT_FN_FN_622DC0 - [0xb0] 1/2 -> 5, 618ac0, 4024d0 (tentative pattern)
- `0x622f30` PROCESS_622F30 — was SWAT_FN_FN_622F30 - [0xb0]==2 vcall+0x60/+0xc with PUTTING_AWAY string (tentative pattern)
- `0x623040` PROCESS_623040 — was SWAT_FN_FN_623040 - switch [0xb0] states + 2 calls (tentative pattern)
- `0x623150` PROCESS_623150 — was SWAT_FN_FN_623150 - switch [0xb0] twin (tentative pattern)
- `0x623250` PROCESS_623250 — was SWAT_FN_FN_623250 - switch [0xb0] twin B (tentative pattern)
- `0x623350` PROCESS_623350 — was SWAT_FN_FN_623350 - [0xb0] 1/2 -> 622dc0, vcall+0x5c/+0x30 (tentative pattern)
- `0x623560` PROCESS_623560 — was SWAT_FN_FN_623560 - switch [0xb0] twin with params (tentative pattern)
- `0x623700` PROCESS_623700 — was SWAT_FN_FN_623700 - [0xb0]==0 vcall+0x30 (tentative pattern)
- `0x623880` PROCESS_623880 — was SWAT_FN_FN_623880 - switch [0xb0] twin C (tentative pattern)
- `0x623940` PROCESS_623940 — was SWAT_FN_FN_623940 - switch [0xb0] twin D (tentative pattern)
- `0x623a00` PROCESS_623A00 — was SWAT_FN_FN_623A00 - [0xb0]==0 vcall+0x24/+0x30 (tentative pattern)
- `0x623b40` PROCESS_623B40 — was SWAT_FN_FN_623B40 - switch [0xb0] twin E (tentative pattern)
- `0x623c00` PROCESS_623C00 — was SWAT_FN_FN_623C00 - switch [0xb0] twin F (tentative pattern)
- `0x623cf0` PROCESS_623CF0 — was SWAT_FN_FN_623CF0 - [0xb0]==0 vcall+0x30/+0xc (tentative pattern)
- `0x624040` COUNT_624040 — was SWAT_FN_FN_624040 - [0x5c]==1, 477680 x loop 0x28 step 0x14 (tentative pattern)
- `0x624170` PROCESS_VEC_624170 — was SWAT_FN_FN_624170 - 2 floats 6504 units (tentative pattern)
- `0x624680` PROCESS_624680 — was SWAT_FN_FN_624680 - param, [4]+param*4 obj vcall+0x38 (tentative pattern)
- `0x624950` CTOR_624950 — was SWAT_FN_FN_624950 - 4738d0, vptr 66aed4, [10]=param, [0xb]=[param+0x6c] (tentative pattern)
- `0x624be0` PROCESS_624BE0 — was SWAT_FN_FN_624BE0 - 477e00 loop 0x90 step 0x24, [0x40]=0xff (tentative pattern)
- `0x624d90` PROCESS_624D90 — was SWAT_FN_FN_624D90 - (param, float, param4) vcall+0x14, [0x1c]==0 (tentative pattern)
- `0x625310` PROCESS_625310 — was SWAT_FN_FN_625310 - 4749a0 count loop 61a990(item), [0x10]==-1 (tentative pattern)
- `0x6254b0` PROCESS_6254B0 — was SWAT_FN_FN_6254B0 - 474710, param2>0 Queuing transition %s, time %.2f (tentative pattern)
- `0x625780` CTOR_625780 — was SWAT_FN_FN_625780 - 624950 base, [0x2f]=66831c, [0x31]=2, alloc 0x2c (tentative pattern)
- `0x625a50` DTOR_625A50 — was SWAT_FN_FN_625A50 - subobjects 6632c8/66831c (tentative pattern)
- `0x626180` PROCESS_HUGE_626180 — was SWAT_FN_FN_626180 - (int, char) 7686 units (tentative pattern)
- `0x6266f0` DTOR_6266F0 — was SWAT_FN_FN_6266F0 - subobjects 66aecc (tentative pattern)
- `0x6267d0` PROCESS_6267D0 — was SWAT_FN_FN_6267D0 - [0x2c]+0x734 float, 474730, clamp 0..1 (tentative pattern)
- `0x6269b0` PROCESS_FLOAT_6269B0 — was SWAT_FN_FN_6269B0 - 472b10([0x2c]+0x7bc), 5e8d60([0x804]-...) (tentative pattern)
- `0x627000` CTOR_627000 — was SWAT_FN_FN_627000 - 4738d0, vptr 66aed4, [10]=param (tentative pattern)
- `0x6271d0` PROCESS_FLOAT_6271D0 — was SWAT_FN_FN_6271D0 - angle wrap [0x78c]-[0x704] (tentative pattern)
- `0x627840` PROCESS_FLOAT_627840 — was SWAT_FN_FN_627840 - angle wrap [0x10c]-[0x704], +/-pi (tentative pattern)
- `0x6279a0` CTOR_6279A0 — was SWAT_FN_FN_6279A0 - 4738d0, vptr 66aed4, [10]=param twin (tentative pattern)
- `0x627f10` CTOR_627F10 — was SWAT_FN_FN_627F10 - 4738d0, vptr 66aed4, 4716a0(1,1) x2 (tentative pattern)
- `0x6280a0` DTOR_66AFA8_6280A0 — was SWAT_FN_FN_6280A0 - vptr 66afa8, 602c30(1), 4768b0, 6039c0 (tentative pattern)
- `0x628490` PROCESS_628490 — was SWAT_FN_FN_628490 - [0xcc]!=0, [0x2c]+0xa54 short, 472b10, [0x68] vs time (tentative pattern)
- `0x628600` SET_VEC_628600 — was SWAT_FN_FN_628600 - [0xcc]/[0xd0], __ftol x8 into locals (tentative pattern)
- `0x628760` SET_VEC_B_628760 — was SWAT_FN_FN_628760 - twin with [0xb4] param (tentative pattern)
- `0x6288c0` PROCESS_6288C0 — was SWAT_FN_FN_6288C0 - [0xcc], [0x2c]+0xcac floats [0x30]/[0x34], 470890(0,3), [0xb4] (tentative pattern)
- `0x628a80` CTOR_628A80 — was SWAT_FN_FN_628A80 - 474410/474020/4741b0 chain (tentative pattern)
- `0x628ce0` PROCESS_628CE0 — was SWAT_FN_FN_628CE0 - (float*, u16, u16, p, p, int, uint) [0xdf0]<2 or >5, float local (tentative pattern)
- `0x628f90` SET_STATE_L_628F90 — was SWAT_FN_FN_628F90 - param==0 clears [0x50]/[0x55]/[0x74] via release (tentative pattern)
- `0x629100` PROCESS_629100 — was SWAT_FN_FN_629100 - [5] short 0/1 states, [0xa68], +0x83c field (tentative pattern)
- `0x629270` PROCESS_629270 — was SWAT_FN_FN_629270 - [0xdf0] 1<byte<6, release fields (tentative pattern)
- `0x629600` PROCESS_629600 — was SWAT_FN_FN_629600 - 5e75d0(this+0x46), [0x74], angle wrap (tentative pattern)
- `0x629810` PROCESS_629810 — was SWAT_FN_FN_629810 - 41e9c0 local, [0x50], 5e75d0, [0x74], 5e8d60 angle (tentative pattern)
- `0x62a010` PROCESS_62A010 — was SWAT_FN_FN_62A010 - 7 params, EH frames (tentative pattern)
- `0x62a813` EH_FREE_62A813 — was SWAT_FN_FN_62A813 - exception cleanup LPVOID, DAT_7424c4==3, 6316f1(9) (tentative pattern)
- `0x62a93a` EH_HANDLER_62A93A — was SWAT_FN_FN_62A93A - uint, DAT_7424c4==3, 630850 (tentative pattern)
- `0x62ab91` GET_CWD_62AB91 — was SWAT_FN_FN_62AB91 - GetCurrentDirectoryA, 62ac66 (tentative pattern)
- `0x62ad1b` EXIT_62AD1B — was SWAT_FN_FN_62AD1B - TerminateProcess, DAT_741de4, 741de0/741ddc (tentative pattern)
- `0x62ae5f` FIND_FIRST_62AE5F — was SWAT_FN_FN_62AE5F - FindFirstFileA, ___timet_from_ft
- `0x62af2c` FIND_NEXT_62AF2C — was SWAT_FN_FN_62AF2C - FindNextFileA twin
- `0x62b0a7` FREAD_62B0A7 — was SWAT_FN_FN_62B0A7 - read param2*param3 bytes into buffer (tentative pattern)
- `0x62b1be` FWRITE_62B1BE — was SWAT_FN_FN_62B1BE - write twin (tentative pattern)
- `0x62b2ea` FSEEK_62B2EA — was SWAT_FN_FN_62B2EA - file seek/read from 0x10 offset, 633b83 (tentative pattern)
- `0x62b477` FSEEK_B_62B477 — was SWAT_FN_FN_62B477 - 62b2ea, param3 flags 0/1/2 validation (tentative pattern)
- `0x62b510` MEMMOVE_62B510 — was SWAT_FN_FN_62B510 - overlapping copy
- `0x62b9d0` STRNICMP_62B9D0 — was SWAT_FN_FN_62B9D0 - byte compare loop with count, DAT_741eb0 (tentative pattern)
- `0x62c09d` TOUPPER_62C09D — was SWAT_FN_FN_62C09D - a-z to A-Z, DAT_741eb0 locale path
- `0x62c169` QSORT_CORE_62C169 — was SWAT_FN_FN_62C169 - sort with callback param4, 30-int stack arrays (tentative pattern)
- `0x62c583` STRUPR_62C583 — was SWAT_FN_FN_62C583 - uppercase in place
- `0x62c6dd` FLOAT_HELPER_62C6DD — was SWAT_FN_FN_62C6DD - float10 conversion (tentative pattern)
- `0x62c84d` FLUSH_ALL_62C84D — was SWAT_FN_FN_62C84D - 6316f1(2), DAT_7434e0 loop over DAT_7424c8, 62db61 (tentative pattern)
- `0x62c922` FLOAT_HELPER_B_62C922 — was SWAT_FN_FN_62C922 - float10 conversion 4 params (tentative pattern)
- `0x62ccd7` PATH_PARSE_62CCD7 — was SWAT_FN_FN_62CCD7 - _strlen, param1[1]==0x3a drive letter, 6355a8 (tentative pattern)
- `0x62ce1e` SET_CWD_62CE1E — was SWAT_FN_FN_62CE1E - SetCurrentDirectoryA, GetCurrentDirectoryA 0x105 (tentative pattern)
- `0x62d0a3` MALLOC_62D0A3 — was SWAT_FN_FN_62D0A3 - param1*param2 size, EH (tentative pattern)
- `0x62d3a0` PROCESS_62D3A0 — was SWAT_FN_FN_62D3A0 - (int*, 4 more params) EH (tentative pattern)
- `0x62d560` LOOKUP_62D560 — was SWAT_FN_FN_62D560 - [param2+0x10]+0xc list, *piVar==param5 or _strcmp(+8) (tentative pattern)
- `0x62d659` LOOKUP_B_62D659 — was SWAT_FN_FN_62D659 - twin (tentative pattern)
- `0x62d9ab` TOLOWER_62D9AB — was SWAT_FN_FN_62D9AB - A-Z to a-z, DAT_741eb0 locale
- `0x62dbe4` TIME_NORM_62DBE4 — was SWAT_FN_FN_62DBE4 - [4]/[5] time fields normalized /0xc %0xc (tentative pattern)
- `0x62ddc8` TZ_LOOKUP_62DDC8 — was SWAT_FN_FN_62DDC8 - 62ecc3, malloc 0x24, DAT_741e18 (tentative pattern)
- `0x62df6d` FLOAT_HELPER_C_62DF6D — was SWAT_FN_FN_62DF6D - float10 conversion twin of 62c6dd (tentative pattern)
- `0x62e3f5` EH_DISPATCH_62E3F5 — was SWAT_FN_FN_62E3F5 - 0x19930520 magic, EH dispatch (tentative pattern)
- `0x62e490` EH_HANDLER_B_62E490 — was SWAT_FN_FN_62E490 - EH try/except, param5 range check (tentative pattern)
- `0x62e643` EH_CALL_62E643 — was SWAT_FN_FN_62E643 - 62ecc3, 62a010, 62a13b (tentative pattern)
- `0x62e74a` EH_WALK_62E74A — was SWAT_FN_FN_62E74A - loop over param3 list *8, param4 (tentative pattern)
- `0x62e879` EH_62E879 — was SWAT_FN_FN_62E879 - 62ecc3 x2, 7 params (tentative pattern)
- `0x62e9be` EH_62E9BE — was SWAT_FN_FN_62E9BE - param3/4 bytes, checks [4]/[8] (tentative pattern)
- `0x62ed2a` TLS_FREE_62ED2A — was SWAT_FN_FN_62ED2A - TlsGetValue(DAT_6bda50), 62a813 on fields +0x24/0x28/0x30 (tentative pattern)
- `0x62edca` ATEXIT_62EDCA — was SWAT_FN_FN_62EDCA - 62ecc3, [0x60] callback, 635f97 (tentative pattern)
- `0x62f14d` FMT_NUMBER_62F14D — was SWAT_FN_FN_62F14D - (p, int, int, int*, char) sign - handling, DAT_6bdc68 (tentative pattern)
- `0x62f264` FMT_NUMBER_B_62F264 — was SWAT_FN_FN_62F264 - param3[1] trailing zero handling (tentative pattern)
- `0x62f30b` FMT_FLOAT_62F30B — was SWAT_FN_FN_62F30B - 636b91/636b1a float format (tentative pattern)
- `0x62f414` FMT_PARSE_62F414 — was SWAT_FN_FN_62F414 - byte* param2, EH (tentative pattern)
- `0x62f743` MSIZE_62F743 — was SWAT_FN_FN_62F743 - LPCVOID, DAT_7424c4==3, 6316f1(9), malloc size query (tentative pattern)

Address-order continuation: first half weapon/actor state machine (0x620xxx-0x628xxx) around the [0xb0] weapon-state byte with READY/TAKING_OUT/PUTTING_AWAY/RELOADING/USING/CANCELLING string tables, ctor/dtor pairs, angle/vec helpers; second half is the CRT library (0x62axxx-0x62fxxx): file API wrappers (FindFirstFileA/FindNextFileA/SetCurrentDirectoryA), fread/fwrite/fseek, MEMMOVE_62B510, locale TOUPPER/TOLOWER/STRUPR, qsort core, float10 conversion helpers, exception-handling internals (EH_*), TLS/atexit and float-formatting (FMT_*). Bare names, tentative pattern comments.

## Batch 3C-49 — 0x630000 block sweep (72 placeholders, Tier-2 REA-head names)

- `0x63030f` OS_VERSION_63030F — was SWAT_FN_FN_63030F - GetVersionExA, memcpy i\\x03c, GetEnvironment (tentative pattern)
- `0x630527` HEAP_FREE_630527 — was SWAT_FN_FN_630527 - param_2 addr, DAT_7424b8 heap, 0x204 buckets (tentative pattern)
- `0x630850` HEAP_ALLOC_630850 — was SWAT_FN_FN_630850 - param size, align 0x10, heap (tentative pattern)
- `0x630b59` HEAP_NEW_REGION_630B59 — was SWAT_FN_FN_630B59 - HeapReAlloc DAT_7424b8, HeapAlloc 0x41c4 (tentative pattern)
- `0x630c0a` HEAP_INIT_REGION_630C0A — was SWAT_FN_FN_630C0A - bucket init loop 0x204 (tentative pattern)
- `0x630d05` HEAP_REALLOC_630D05 — was SWAT_FN_FN_630D05 - size align 0x10, bucket index (tentative pattern)
- `0x630ffb` HEAP_GROW_630FFB — was SWAT_FN_FN_630FFB - VirtualAlloc 0x400000, DAT_6bdca8 (tentative pattern)
- `0x631195` VIRTUAL_FREE_631195 — was SWAT_FN_FN_631195 - PTR_LOOP_006bdc9c, VirtualFree 0x3ff000 (tentative pattern)
- `0x6312f3` HEAP_BLOCK_6312F3 — was SWAT_FN_FN_6312F3 - PTR_LOOP_006bfcb8 lookup (tentative pattern)
- `0x6314fb` HEAP_BLOCK_B_6314FB — was SWAT_FN_FN_6314FB - byte buffer param_1[1] etc (tentative pattern)
- `0x63161f` HEAP_BLOCK_C_63161F — was SWAT_FN_FN_63161F - param_1+0x18+((param2-[0x10])>>0xc)*8 (tentative pattern)
- `0x631782` FILE_FLUSH_631782 — was SWAT_FN_FN_631782 - param_2[3] flags 0x82/0x40, [1]=0, [0]=[2] (tentative pattern)
- `0x63189a` PRINTF_CORE_63189A — was SWAT_FN_FN_63189A - format parse 13439 units, 511-byte local (tentative pattern)
- `0x6322fa` FLOAT_HELPER_D_6322FA — was SWAT_FN_FN_6322FA - FPU ST0 conversion (tentative pattern)
- `0x632e76` FLOAT_DIV_632E76 — was SWAT_FN_FN_632E76 - param_2 mantissa 0x700 compare DAT_6bff4c (tentative pattern)
- `0x63307c` FLOAT_MOD_63307C — was SWAT_FN_FN_63307C - ST0/ST1 fmod (tentative pattern)
- `0x6333fb` MKTIME_6333FB — was SWAT_FN_FN_6333FB - year 0x76c/0x8a range, DAT_6c047c month table, leap (tentative pattern)
- `0x6334bd` FILE_FILLBUF_6334BD — was SWAT_FN_FN_6334BD - param_1[3] &0x83/0x40, 0x10c flags (tentative pattern)
- `0x6335fe` MULTIBYTE_6335FE — was SWAT_FN_FN_6335FE - param>>5 DAT_7423a0, (param&0x1f)*0x24 (tentative pattern)
- `0x63383c` MULTIBYTE_B_63383C — was SWAT_FN_FN_63383C - DWORD variants, 1028-byte local (tentative pattern)
- `0x6339c7` FILE_TABLE_INIT_6339C7 — was SWAT_FN_FN_6339C7 - _malloc(0x480), DAT_7424a0=0x20, loop 0x120 step 9, STARTUPINFO (tentative pattern)
- `0x633cb8` CLOSE_FD_633CB8 — was SWAT_FN_FN_633CB8 - 6374a6 handle, CloseHandle, fd 1/2 dup check (tentative pattern)
- `0x633d66` FLUSH_STREAMS_633D66 — was SWAT_FN_FN_633D66 - 6370cd(param[4]), DAT_6bd730/6bd750, DAT_741e10 (tentative pattern)
- `0x633e1d` FOPEN_633E1D — was SWAT_FN_FN_633E1D - mode a/r/... 0x109 flags, DAT (tentative pattern)
- `0x633f8d` FILE_ALLOC_B_633F8D — was SWAT_FN_FN_633F8D - 6316f1(2), DAT_7434e0 loop, _malloc(0x38), InitializeCriticalSection (tentative pattern)
- `0x63458c` GET_FD_HANDLE_63458C — was SWAT_FN_FN_63458C - param<DAT_7424a0, (param&0x1f)*0x24, [param>>5]&1, 6374e8 (tentative pattern)
- `0x634827` FLOAT_FRAC_634827 — was SWAT_FN_FN_634827 - double param_3 vs param_4, 0x7ff00000 exponent (tentative pattern)
- `0x6349bc` EXCEPT_HANDLER_6349BC — was SWAT_FN_FN_6349BC - _EXCEPTION_POINTERS, 62ecc3, 634afa, UnhandledExceptionFilter (tentative pattern)
- `0x634b8c` ENV_INIT_634B8C — was SWAT_FN_FN_634B8C - DAT_7434ec, 63558c, DAT_741de8 env, _strlen, malloc count*4+4 (tentative pattern)
- `0x634c45` ENV_PATH_634C45 — was SWAT_FN_FN_634C45 - GetModuleFileNameA DAT_741ee0 0x104, 634cde parse (tentative pattern)
- `0x634cde` CMDLINE_PARSE_634CDE — was SWAT_FN_FN_634CDE - quote handling, param_4/5 out (tentative pattern)
- `0x634e92` GET_ENV_634E92 — was SWAT_FN_FN_634E92 - GetEnvironmentStringsW, DAT_741fe4, WideCharToMultiByte (tentative pattern)
- `0x634ffd` WRITE_FILE_634FFD — was SWAT_FN_FN_634FFD - DWORD param, WriteFile, 260-char local (tentative pattern)
- `0x6351b4` SET_CODEPAGE_6351B4 — was SWAT_FN_FN_6351B4 - 6316f1(0x19), code page, GetCPInfo, DAT_742164 (tentative pattern)
- `0x635407` INIT_CTYPE_635407 — was SWAT_FN_FN_635407 - GetCPInfo(DAT_742164), 256-byte tables x4 (tentative pattern)
- `0x6355a8` STRCPY_N_6355A8 — was SWAT_FN_FN_6355A8 - param_3 count, DAT_74217c, _strncpy (tentative pattern)
- `0x635825` TIME_ENCODE_635825 — was SWAT_FN_FN_635825 - param[0]<0, 0x3f480..0x7ffc0b7f range, DAT_6bd990, 62ddc8, 635c3a (tentative pattern)
- `0x6359b3` TZ_INIT_6359B3 — was SWAT_FN_FN_6359B3 - 6316f1(0xc), GetTimeZoneInformation DAT_742000 (tentative pattern)
- `0x635c5b` DST_CHECK_635C5B — was SWAT_FN_FN_635C5B - DAT_6bd994, param[5] vs DAT_6c0430/440, 635e07 calls (tentative pattern)
- `0x635e07` DOW_CALC_635E07 — was SWAT_FN_FN_635E07 - 11 params, (p3&3)==0 ? DAT_6c0448[p4] : DAT_6c047c[p4*4], %7 (tentative pattern)
- `0x63604d` BIT_GET_63604D — was SWAT_FN_FN_63604D - param_1+param_2/0x20, 1<<(0x1f-param%0x20), 635fae/635ff7 (tentative pattern)
- `0x63611b` BIT_SHIFT_63611B — was SWAT_FN_FN_63611B - shift words right by param%0x20 (tentative pattern)
- `0x6361a8` LD_TO_DOUBLE_6361A8 — was SWAT_FN_FN_6361A8 - u16[5] exponent 0x7fff, 0x3fff bias, mantissa (tentative pattern)
- `0x63639a` FMT_FLOAT_CORE_63639A — was SWAT_FN_FN_63639A - printf float core 8218 units (tentative pattern)
- `0x63686b` LCMAP_63686B — was SWAT_FN_FN_63686B - (DWORD, LPCSTR, int, LPWORD, UINT, LCID, int), LCMapString (tentative pattern)
- `0x6369ff` POSIX_FLAGS_6369FF — was SWAT_FN_FN_6369FF - param bits -> 0x10/8/4/2/1/0x80000 open flags (tentative pattern)
- `0x636a91` POSIX_FLAGS_B_636A91 — was SWAT_FN_FN_636A91 - reverse mapping (tentative pattern)
- `0x636bed` DOUBLE_TO_10B_636BED — was SWAT_FN_FN_636BED - u16 exponent 0x7ff0>>4, 0x80000000, normalize (tentative pattern)
- `0x636d09` MB_TO_WC_636D09 — was SWAT_FN_FN_636D09 - (LPWSTR, byte*, uint), DAT_741eb0, MultiByteToWideChar (tentative pattern)
- `0x636e84` MB_LEN_636E84 — was SWAT_FN_FN_636E84 - ctype &8, 62ef00(byte,8) (tentative pattern)
- `0x6371b8` LOCALE_INFO_6371B8 — was SWAT_FN_FN_6371B8 - param_2[0] 1..5 -> 8/4/0x11/0x12, 40-byte local (tentative pattern)
- `0x637288` FILE_ALLOC_637288 — was SWAT_FN_FN_637288 - 6316f1(0x12), DAT_7423a0 loop 0x120 step 9, [2]==0 (tentative pattern)
- `0x6375c5` OPEN_FILE_6375C5 — was SWAT_FN_FN_6375C5 - CreateFileA-style, SECURITY_ATTRIBUTES, param_2&0x80 (tentative pattern)
- `0x637917` DOUBLE_HELPER_637917 — was SWAT_FN_FN_637917 - (uint, uint, int*) returns float10 (tentative pattern)
- `0x6379ea` DOUBLE_CLASS_6379EA — was SWAT_FN_FN_6379EA - exponent 0x7ff0, 6378bd return 0x200/4/2/1 (tentative pattern)
- `0x637abe` MESSAGEBOX_637ABE — was SWAT_FN_FN_637ABE - LoadLibraryA user32, GetProcAddress MessageBoxA/GetActiveWindow (tentative pattern)
- `0x637bc4` CRT_INIT_637BC4 — was SWAT_FN_FN_637BC4 - param 2/4/8/0xb/0xf, DAT_742130 code ptr, 6316f1(1) (tentative pattern)
- `0x637e5d` ADD_10B_637E5D — was SWAT_FN_FN_637E5D - ___add_12, 0x404e, uints (tentative pattern)
- `0x637f24` DIV_10B_637F24 — was SWAT_FN_FN_637F24 - (int*, int*) long division u16 (tentative pattern)
- `0x6381c0` STRTO_DOUBLE_6381C0 — was SWAT_FN_FN_6381C0 - (int, uint, uint, int, byte, short*) parse float (tentative pattern)
- `0x638453` FP_EXCEPT_638453 — was SWAT_FN_FN_638453 - uint* params, 0xc000008f/0xc0000093 exception codes (tentative pattern)
- `0x638706` ROUND_DOUBLE_638706 — was SWAT_FN_FN_638706 - (uint, double*, uint), param&0x1f, 638988(1) (tentative pattern)
- `0x638ab0` WRITE_FILE_B_638AB0 — was SWAT_FN_FN_638AB0 - DWORD, WriteFile 4064-byte local (tentative pattern)
- `0x638ce3` MB_TO_WC_B_638CE3 — was SWAT_FN_FN_638CE3 - (LCID, DWORD, byte*, int, byte*, int, UINT), _cpinfo, GetCPInfo (tentative pattern)
- `0x638f60` PUT_ENV_638F60 — was SWAT_FN_FN_638F60 - 6391a6(param,=), DAT_741dc4/741dc8, SetEnvironmentVariableA (tentative pattern)
- `0x6391a6` STRCHR_6391A6 — was SWAT_FN_FN_6391A6 - _strchr, DAT_74217c, DAT_742280 ctype &4 (tentative pattern)
- `0x63931a` GET_FILE_TIME_63931A — was SWAT_FN_FN_63931A - FILETIME, SYSTEMTIME, GetFileTime (tentative pattern)
- `0x639451` PATH_MODE_639451 — was SWAT_FN_FN_639451 - drive/root detection, 0x8000/0x4040, 6399f6 (tentative pattern)
- `0x639509` STAT_639509 — was SWAT_FN_FN_639509 - 639bcb(param,&DAT_6b9b4), _WIN32_FIND_DATAA, SYSTEMTIME (tentative pattern)
- `0x639861` STRCMP_MB_639861 — was SWAT_FN_FN_639861 - byte compare, DAT_74217c, 6389e0 fallback (tentative pattern)
- `0x639a68` FULL_PATH_639A68 — was SWAT_FN_FN_639A68 - (LPSTR, LPCSTR, DWORD), 62ab6a, _malloc(0x104) (tentative pattern)
- `0x639bcb` STRSPN_639BCB — was SWAT_FN_FN_639BCB - scan param_1 chars against param_2 set, ctype &4 (tentative pattern)

Address-order continuation: entire block is CRT internals - heap manager (HEAP_ALLOC/FREE/REALLOC/REGION/GROW around DAT_7424b8 and 0x204-byte buckets), stdio FILE table (FILE_TABLE_INIT, FOPEN, CLOSE_FD, FILE_FILLBUF, FLUSH_STREAMS), printf core PRINTF_CORE_63189A + FMT_FLOAT_CORE_63639A, locale/multibyte (INIT_CTYPE, MB_TO_WC, LCMAP), time (TIME_ENCODE, TZ_INIT, DST_CHECK, DOW_CALC, MKTIME), 80-bit float helpers (ADD_10B/DIV_10B/FP_EXCEPT), environment, path/full-path and stat. Bare names, tentative pattern comments.

## Batch 3C-51 — 0x4e0000 block sweep (54 placeholders, Tier-2 REA-head names)

- `0x4e03f0` PROCESS_4E03F0 — was SWAT_FN_FN_4E03F0 - (int, int, char) param2+0xb1c byte <5, [0x14+iVar4*..] (tentative pattern)
- `0x4e0540` PROCESS_4E0540 — was SWAT_FN_FN_4E0540 - (p, int, p) sentinel 9999999 local, 4e6f80(param3,&local) (tentative pattern)
- `0x4e06b0` PROCESS_4E06B0 — was SWAT_FN_FN_4E06B0 - 4e6f80(param), local_c += 0x12, 4e0bf0 (tentative pattern)
- `0x4e1200` PROCESS_4E1200 — was SWAT_FN_FN_4E1200 - (int*, int, int, short) 48fff0, [2] (tentative pattern)
- `0x4e32e0` PROCESS_4E32E0 — was SWAT_FN_FN_4E32E0 - (int, p) [0x16] short, 4727b0, 4dda30, [0x278]/[0xdf0] (tentative pattern)
- `0x4e3450` PROCESS_4E3450 — was SWAT_FN_FN_4E3450 - (int, p) 4dda30, [0x16] (tentative pattern)
- `0x4e3590` PROCESS_4E3590 — was SWAT_FN_FN_4E3590 - (int, p) 4727b0(&DAT_697a30), 434780, 4dda30 (tentative pattern)
- `0x4e3740` PROCESS_4E3740 — was SWAT_FN_FN_4E3740 - twin of PROCESS_4E3590 (tentative pattern)
- `0x4e4850` PROCESS_4E4850 — was SWAT_FN_FN_4E4850 - (char, char) [0x24+param2*0x138], 9999999 checks, DAT_6c9860 (tentative pattern)
- `0x4e4c40` PROCESS_4E4C40 — was SWAT_FN_FN_4E4C40 - [0x48c0] loop entries *0x688, 48fff0, [0x774] (tentative pattern)
- `0x4e6470` PROCESS_4E6470 — was SWAT_FN_FN_4E6470 - (int*, p, p) 4d12c0, sentinels 9999999/DAT_6c98ec (tentative pattern)
- `0x4e7050` INIT_STATIC_4E7050 — was SWAT_FN_FN_4E7050 - one-time DAT_6c98e0 flags: sentinels 9999999, 62a776(&DAT_4e72b0) (tentative pattern)
- `0x4e72c0` PROCESS_4E72C0 — was SWAT_FN_FN_4E72C0 - (int*, int*, char, char) many float locals (tentative pattern)
- `0x4e7780` PROCESS_4E7780 — was SWAT_FN_FN_4E7780 - (int*, int*, p, char) many locals (tentative pattern)
- `0x4e8dd0` INIT_4E8DD0 — was SWAT_FN_FN_4E8DD0 - [0xc]/[0x10]=9999999 fields (tentative pattern)
- `0x4e90b0` PROCESS_4E90B0 — was SWAT_FN_FN_4E90B0 - (int, int*, int*, char) loop short param_4 (tentative pattern)
- `0x4e92f0` SET_FLAG_4E92F0 — was SWAT_FN_FN_4E92F0 - param 1/2, DAT_6c9888+0x1519c loop, [0x4ad]=1 (tentative pattern)
- `0x4e9560` PROCESS_4E9560 — was SWAT_FN_FN_4E9560 - (int*, int*, p x7) [0x358]=param (tentative pattern)
- `0x4e9820` PROCESS_4E9820 — was SWAT_FN_FN_4E9820 - (float, int*, int*, p) 502ff0(param3), sentinels (tentative pattern)
- `0x4e9aa0` PROCESS_4E9AA0 — was SWAT_FN_FN_4E9AA0 - (int*, char) [0x300] 1..3, *in_ECX 3/4 (tentative pattern)
- `0x4e9cd0` PROCESS_BIG_4E9CD0 — was SWAT_FN_FN_4E9CD0 - 8 params 7445 units (tentative pattern)
- `0x4ea350` PROCESS_4EA350 — was SWAT_FN_FN_4EA350 - (p, u16*, p) param_2[1], local PTR (tentative pattern)
- `0x4ea4e0` PROCESS_4EA4E0 — was SWAT_FN_FN_4EA4E0 - (float, char) __ftol, *in_ECX==2 (tentative pattern)
- `0x4ea670` INIT_4EA670 — was SWAT_FN_FN_4EA670 - zero [0x3bc]/[0x3bd]/[0x3d4]/[0x3c0], 503ca0 x3 (tentative pattern)
- `0x4ea830` PROCESS_4EA830 — was SWAT_FN_FN_4EA830 - (int, byte, byte) [4]=param1, Initializing... string (tentative pattern)
- `0x4eabe0` PROCESS_4EABE0 — was SWAT_FN_FN_4EABE0 - (int*, p, short, u16, byte, byte) [0x450]=1, [0x464] short (tentative pattern)
- `0x4ead40` PROCESS_4EAD40 — was SWAT_FN_FN_4EAD40 - float param, [4], [0x278]/[0xdf0] 2/3 (tentative pattern)
- `0x4eaec0` PROCESS_4EAEC0 — was SWAT_FN_FN_4EAEC0 - 7 params, many ints (tentative pattern)
- `0x4ebb70` PROCESS_4EBB70 — was SWAT_FN_FN_4EBB70 - (int*) [0x304..0x30c] sentinel checks vs DAT_6c995c (tentative pattern)
- `0x4ebc80` PROCESS_4EBC80 — was SWAT_FN_FN_4EBC80 - float param, [1]+0xd08, __ftol (tentative pattern)
- `0x4ebf60` PROCESS_4EBF60 — was SWAT_FN_FN_4EBF60 - 5524 units, many locals (tentative pattern)
- `0x4ec350` PROCESS_4EC350 — was SWAT_FN_FN_4EC350 - (int, p) [0xc..0x14] sentinels, 4bb500 (tentative pattern)
- `0x4ec570` PROCESS_4EC570 — was SWAT_FN_FN_4EC570 - float, [4]+0xaf4 byte <10, [0xa68], __ftol, 505110/505140 percent (tentative pattern)
- `0x4ec950` PROCESS_BIG_4EC950 — was SWAT_FN_FN_4EC950 - float 9069 units (tentative pattern)
- `0x4ed060` PROCESS_4ED060 — was SWAT_FN_FN_4ED060 - (p) param walk piVar list (tentative pattern)
- `0x4ed3d0` PROCESS_4ED3D0 — was SWAT_FN_FN_4ED3D0 - (float, char) DAT_6c9888+0x278f4, 4d2eb0(this+0xc), 5037a0, 4edb40 (tentative pattern)
- `0x4ed470` PROCESS_4ED470 — was SWAT_FN_FN_4ED470 - (int*) in_ECX+0xc piVar, 48fff0, sentinels (tentative pattern)
- `0x4ed6e0` PROCESS_4ED6E0 — was SWAT_FN_FN_4ED6E0 - (p,p,p) 5065 units, local_3a4, 8-byte local (tentative pattern)
- `0x4edb40` PROCESS_4EDB40 — was SWAT_FN_FN_4EDB40 - (p, char) param2==0 branch (tentative pattern)
- `0x4edc20` PROCESS_4EDC20 — was SWAT_FN_FN_4EDC20 - (p, char) 5897 units returns byte (tentative pattern)
- `0x4ee130` PROCESS_4EE130 — was SWAT_FN_FN_4EE130 - (p, float) 4601 units (tentative pattern)
- `0x4ee360` PROCESS_4EE360 — was SWAT_FN_FN_4EE360 - float, [0x3ea] short local_18/16 (tentative pattern)
- `0x4ee540` PROCESS_4EE540 — was SWAT_FN_FN_4EE540 - (int*) [4], [0xa68], 4d6cf0([0x78c]) (tentative pattern)
- `0x4ee760` PROCESS_4EE760 — was SWAT_FN_FN_4EE760 - (p) [0x378..0x380] sentinels vs DAT_6c995c (tentative pattern)
- `0x4ee960` PROCESS_4EE960 — was SWAT_FN_FN_4EE960 - (int, int*, p, int) [param1+4] obj [0x278]/[0xdf0] (tentative pattern)
- `0x4eeb70` PROCESS_4EEB70 — was SWAT_FN_FN_4EEB70 - 6269 units (tentative pattern)
- `0x4ef100` PROCESS_4EF100 — was SWAT_FN_FN_4EF100 - (int*) bool, local buffers (tentative pattern)
- `0x4ef3c0` PROCESS_4EF3C0 — was SWAT_FN_FN_4EF3C0 - (int, p, p, p) param+0x50 u16, [0x3bc], 4efa40 (tentative pattern)
- `0x4ef480` PROCESS_4EF480 — was SWAT_FN_FN_4EF480 - (uint, p, p, p) [0xc]/[0x10] locals (tentative pattern)
- `0x4ef5d0` PROCESS_4EF5D0 — was SWAT_FN_FN_4EF5D0 - 5 params, 4ef7e0(this+0xc, [0x50] u16, [4], ...) (tentative pattern)
- `0x4ef670` PROCESS_4EF670 — was SWAT_FN_FN_4EF670 - 5 params, locals (tentative pattern)
- `0x4ef7e0` PROCESS_4EF7E0 — was SWAT_FN_FN_4EF7E0 - 11 params (tentative pattern)
- `0x4efa40` PROCESS_4EFA40 — was SWAT_FN_FN_4EFA40 - 13 params (tentative pattern)
- `0x4efbd0` PROCESS_4EFBD0 — was SWAT_FN_FN_4EFBD0 - 12 params (tentative pattern)

Address-order continuation into the dense spatial/UI region: coordinate-sentinel code (9999999 / DAT_006c995c meaning no-position) across PROCESS_* bodies, entity-position helpers (4dda30, 4727b0), bigint-free float targets (__ftol), big 8-param and multi-param processes (PROCESS_BIG_4E9CD0, PROCESS_BIG_4EC950), static one-time init (DAT_6c98e0 flags), and a chain of 11-13 param dispatchers at 0x4ef7e0-0x4efbd0. Bare names, tentative pattern comments.

## Batch 3C-52 — 0x4f0000 block sweep (38 placeholders, Tier-2 REA-head names)

- `0x4f0200` PROCESS_4F0200 — was SWAT_FN_FN_4F0200 - (p, p, char, p) copies param1[0..2] to param4, 4d12c0 if short -1 else 4cbcb (tentative pattern)
- `0x4f0540` INIT_4F0540 — was SWAT_FN_FN_4F0540 - 434140, 473d30, [0x10]=0, [0xd]=9999999 (tentative pattern)
- `0x4f07e0` INIT_4F07E0 — was SWAT_FN_FN_4F07E0 - 434140 + 473d30/4716a0 chain (tentative pattern)
- `0x4f0ac0` DTOR_4F0AC0 — was SWAT_FN_FN_4F0AC0 - 460f90 chain + subobjects (tentative pattern)
- `0x4f0ec0` PROCESS_4F0EC0 — was SWAT_FN_FN_4F0EC0 - sentinel local_24[9]=9999999 loop (tentative pattern)
- `0x4f17c0` PROCESS_BIG_4F17C0 — was SWAT_FN_FN_4F17C0 - char param 8030 units (tentative pattern)
- `0x4f2580` PROCESS_BIG_4F2580 — was SWAT_FN_FN_4F2580 - 5 params 12808 units (tentative pattern)
- `0x4f2de0` PROCESS_4F2DE0 — was SWAT_FN_FN_4F2DE0 - 10 params, param9 gate, 4f2fd0, 4f1400 (tentative pattern)
- `0x4f3060` PROCESS_BIG_4F3060 — was SWAT_FN_FN_4F3060 - (int, int*, p) 9850 units char return (tentative pattern)
- `0x4f77d0` PROCESS_4F77D0 — was SWAT_FN_FN_4F77D0 - (p, int, int, int*, byte) extraout vars (tentative pattern)
- `0x4f9360` PROCESS_4F9360 — was SWAT_FN_FN_4F9360 - [0x59c] 1/3/4, 4e8fd0(1,1), 4e9030 (tentative pattern)
- `0x4f94c0` PROCESS_4F94C0 — was SWAT_FN_FN_4F94C0 - (int, p) [0x46e], [4]+0xb1c<5, 507680, DAT_6c9888+0x14 (tentative pattern)
- `0x4f9720` PROCESS_BIG_4F9720 — was SWAT_FN_FN_4F9720 - float param 13032 units (tentative pattern)
- `0x4fa170` PROCESS_BIG_4FA170 — was SWAT_FN_FN_4FA170 - float param 9828 units (tentative pattern)
- `0x4fa940` PROCESS_4FA940 — was SWAT_FN_FN_4FA940 - (int*, p) local_84, [0x58] stack, 40-byte local (tentative pattern)
- `0x4fae70` SET_CMD_STATE_4FAE70 — was SWAT_FN_FN_4FAE70 - [0x165]=9, [0x164]=param3 char, log string (tentative pattern)
- `0x4fb220` PROCESS_4FB220 — was SWAT_FN_FN_4FB220 - (p, char, int*, p) double, 4654 units (tentative pattern)
- `0x4fb6a0` PROCESS_BIG_4FB6A0 — was SWAT_FN_FN_4FB6A0 - float 9441 units (tentative pattern)
- `0x4fbda0` SET_CMD_STATE_B_4FBDA0 — was SWAT_FN_FN_4FBDA0 - [0x594]=0x1d, [0x590]=param3, Officer %d changed to command st... (tentative pattern)
- `0x4fbe70` PROCESS_4FBE70 — was SWAT_FN_FN_4FBE70 - (p, int*, p, char, p) local_98..., 100-byte local (tentative pattern)
- `0x4fc010` PROCESS_4FC010 — was SWAT_FN_FN_4FC010 - DAT_6c9888 + [0x164]*0x138, 4e5b70(this+0xde,...), 4bbee0 (tentative pattern)
- `0x4fc2e0` PROCESS_4FC2E0 — was SWAT_FN_FN_4FC2E0 - (int*, p, p, char) [0x165]!=4, [0x176..0x17c]=9999999 (tentative pattern)
- `0x4fc4d0` PROCESS_BIG_4FC4D0 — was SWAT_FN_FN_4FC4D0 - float 10937 units (tentative pattern)
- `0x4fcd90` PROCESS_4FCD90 — was SWAT_FN_FN_4FCD90 - (p, p) 5489 units (tentative pattern)
- `0x4fd190` PROCESS_4FD190 — was SWAT_FN_FN_4FD190 - (int*, char, byte*) 2662 units (tentative pattern)
- `0x4fd3a0` PROCESS_4FD3A0 — was SWAT_FN_FN_4FD3A0 - (p, p, int*, int*) 4d6680 x2, 4d6a60 (tentative pattern)
- `0x4fd5a0` PROCESS_4FD5A0 — was SWAT_FN_FN_4FD5A0 - (u16*, p, char) 4232 units (tentative pattern)
- `0x4fd900` PROCESS_4FD900 — was SWAT_FN_FN_4FD900 - uint param 5806 units (tentative pattern)
- `0x4fde50` INIT_4FDE50 — was SWAT_FN_FN_4FDE50 - (u16*) vptr 65d56c, [1]=0 (tentative pattern)
- `0x4fdef0` PROCESS_4FDEF0 — was SWAT_FN_FN_4FDEF0 - (int*, p, p) local_a8 many (tentative pattern)
- `0x4fe630` SET_CMD_STATE_C_4FE630 — was SWAT_FN_FN_4FE630 - [0x644]=param4, [0x594]==0x11, [0x590]==param3 (tentative pattern)
- `0x4fe840` PROCESS_4FE840 — was SWAT_FN_FN_4FE840 - (int*, int*, byte, p, char) 6523 units (tentative pattern)
- `0x4fee00` SET_CMD_STATE_D_4FEE00 — was SWAT_FN_FN_4FEE00 - [0x594]=0xb, Officer %d changed... (tentative pattern)
- `0x4ff070` SET_CMD_STATE_E_4FF070 — was SWAT_FN_FN_4FF070 - [0x594]=0x12, 4fe120, 4f4580 (tentative pattern)
- `0x4ff2f0` SET_CMD_STATE_F_4FF2F0 — was SWAT_FN_FN_4FF2F0 - [0x594]=0x14, Officer %d changed... (tentative pattern)
- `0x4ff560` PROCESS_4FF560 — was SWAT_FN_FN_4FF560 - (uint, p, uint) 6009 units (tentative pattern)
- `0x4ffa70` SET_CMD_STATE_G_4FFA70 — was SWAT_FN_FN_4FFA70 - [0x594]==0x18, sentinels (tentative pattern)
- `0x4ffca0` PROCESS_4FFCA0 — was SWAT_FN_FN_4FFCA0 - (int, p, char) 3814 units (tentative pattern)

Address-order continuation: officer command-state machinery ([0x594] state id + [0x590] officer with 'Officer %d changed to command state' logs), spatial/position processes with the 9999999 sentinel, several big float/param processes (PROCESS_BIG_4F9720, PROCESS_BIG_4FC4D0), init/dtor pairs, and 4d6680/4d6a60 list helpers. Bare names, tentative pattern comments.

## Batch 3C-53 — 0x500000 block sweep (65 placeholders, Tier-2 REA-head names)

- `0x500000` PROCESS_500000 — was SWAT_FN_FN_500000 - (uint, p, char) 4441 units, local_4c (tentative pattern)
- `0x5003f0` PROCESS_5003F0 — was SWAT_FN_FN_5003F0 - (int*, int*, p, char, char) 3350 units (tentative pattern)
- `0x5006d0` PROCESS_5006D0 — was SWAT_FN_FN_5006D0 - (int, int*, p, int*) 5709 units (tentative pattern)
- `0x500a40` SET_CMD_STATE_H_500A40 — was SWAT_FN_FN_500A40 - [0x594]==0x1b, param short *0x3a0 +0x48 + DAT_6c988c, [0x61c] (tentative pattern)
- `0x500b20` SET_CMD_STATE_I_500B20 — was SWAT_FN_FN_500B20 - short param, local_b0..., cmd-state fields (tentative pattern)
- `0x500d20` PROCESS_500D20 — was SWAT_FN_FN_500D20 - 7 params returns byte, local_44/40 (tentative pattern)
- `0x500ee0` PROCESS_500EE0 — was SWAT_FN_FN_500EE0 - 48fff0, [4] obj [0x278]/[0xdf0] (tentative pattern)
- `0x501180` PROCESS_501180 — was SWAT_FN_FN_501180 - (p, p) 5743 units shorts (tentative pattern)
- `0x5015a0` PROCESS_5015A0 — was SWAT_FN_FN_5015A0 - (p) 4e65b0, local_80/7c, 100-byte local (tentative pattern)
- `0x5016c0` PROCESS_5016C0 — was SWAT_FN_FN_5016C0 - (p) 4ee760(DAT_6c9920), [8]==3, [0x594]==5, [0x5c4] (tentative pattern)
- `0x501a20` SET_POS_501A20 — was SWAT_FN_FN_501A20 - (p, p, int*, int*, p, byte) [0x2f4]=param1[0]... (tentative pattern)
- `0x501ef0` PROCESS_501EF0 — was SWAT_FN_FN_501EF0 - (char, p) [0x2f0]==5, 4f2580 (tentative pattern)
- `0x5021b0` PROCESS_5021B0 — was SWAT_FN_FN_5021B0 - sentinel local_10, 503fb0(&local), piVar (tentative pattern)
- `0x502560` INIT_STATIC_502560 — was SWAT_FN_FN_502560 - one-time DAT_6c9af0, sentinels 9999999 (tentative pattern)
- `0x502990` PROCESS_BIG_502990 — was SWAT_FN_FN_502990 - 11 params, local_345 etc (tentative pattern)
- `0x5031f0` PROCESS_5031F0 — was SWAT_FN_FN_5031F0 - (int*, int) local_365, 316-byte local (tentative pattern)
- `0x5034d0` PROCESS_5034D0 — was SWAT_FN_FN_5034D0 - switch removed warning, local_37c/local_1a4 (tentative pattern)
- `0x503830` PROCESS_503830 — was SWAT_FN_FN_503830 - switch [0x2f0] cases, sentinels, 504080 (tentative pattern)
- `0x503980` COPY_503980 — was SWAT_FN_FN_503980 - (int) 5040e0(param), copies fields, [0x2f0]/[0x2f4] (tentative pattern)
- `0x503ab0` CHECK_503AB0 — was SWAT_FN_FN_503AB0 - (int*, int*, int*, int*, p) compares [0x2f4]/[0x2f8]/[0x2fc]/[0x304]/[0x308] tol 0x12 (tentative pattern)
- `0x503e10` PROCESS_503E10 — was SWAT_FN_FN_503E10 - (p, p, p, int) [0]/[1] list, 555a50 (tentative pattern)
- `0x503ef0` REMOVE_NODE_503EF0 — was SWAT_FN_FN_503EF0 - (int) [2]==param, [0]=[param+0x14], [param+0x18] (tentative pattern)
- `0x5047b0` PROCESS_5047B0 — was SWAT_FN_FN_5047B0 - (int*, p, p, char) 4e6440, [8] (tentative pattern)
- `0x5048c0` PROCESS_5048C0 — was SWAT_FN_FN_5048C0 - (int*, p, int*) double, [1] count loop, sVar2 3 (tentative pattern)
- `0x504ac0` PROCESS_504AC0 — was SWAT_FN_FN_504AC0 - (p, char*, uint) 3069 units, local_58 (tentative pattern)
- `0x504db0` PROCESS_504DB0 — was SWAT_FN_FN_504DB0 - (p, p, char, int*, p) floats, 4e6ef0 (tentative pattern)
- `0x506e00` PROCESS_506E00 — was SWAT_FN_FN_506E00 - (int, int, int, byte) 4919 units, extraout vars (tentative pattern)
- `0x5070e0` PROCESS_5070E0 — was SWAT_FN_FN_5070E0 - (int, int, int, byte, char) 4415 units (tentative pattern)
- `0x5078f0` RANDOMIZE_5078F0 — was SWAT_FN_FN_5078F0 - _rand %0x15, 505110, [param2+0xd44]/[0xd58] (tentative pattern)
- `0x507a20` PROCESS_507A20 — was SWAT_FN_FN_507A20 - float, [0x58a]=0, [0xd9] 3..7, 48fff0 (tentative pattern)
- `0x507db0` SET_507DB0 — was SWAT_FN_FN_507DB0 - (int*, p) [0x474]=param2, [0x46e]=1, [0x470]=param1, 4c10c0(this+0xc), 4ec6c0 (tentative pattern)
- `0x507f40` PROCESS_BIG_507F40 — was SWAT_FN_FN_507F40 - float, [0x164], local_28[10] (tentative pattern)
- `0x508590` PROCESS_508590 — was SWAT_FN_FN_508590 - (p, char) vcall+0x1c, [0x46e], [0x127] <99, 4de4b0 (tentative pattern)
- `0x508750` PROCESS_508750 — was SWAT_FN_FN_508750 - (float, char) [0x127], [0x125], [0x164] (tentative pattern)
- `0x5088a0` PROCESS_5088A0 — was SWAT_FN_FN_5088A0 - [0x127], DAT_6a774c vs [0x466], [0x164]==2, 4de4b0, [0x129]/[0x125] (tentative pattern)
- `0x508cd0` PROCESS_508CD0 — was SWAT_FN_FN_508CD0 - [4]+0xe30 5/1, DAT_6a774c, 4ef0c0(0), 4e8fd0(3,0), [0x4a4] (tentative pattern)
- `0x508d80` PROCESS_508D80 — was SWAT_FN_FN_508D80 - vcall+8, 4e8fd0(1,0)/(3,0), 42e290, local_8 (tentative pattern)
- `0x508f40` PROCESS_508F40 — was SWAT_FN_FN_508F40 - float, vcall+8, 4e8fd0(1,0), [0x11b] (tentative pattern)
- `0x509170` PROCESS_509170 — was SWAT_FN_FN_509170 - (float, char) iStack_2c.., auStack_34 (tentative pattern)
- `0x5094a0` PROCESS_5094A0 — was SWAT_FN_FN_5094A0 - (float, char) local_24 (tentative pattern)
- `0x5098f0` PROCESS_5098F0 — was SWAT_FN_FN_5098F0 - (char, float) local_78... (tentative pattern)
- `0x509d70` PROCESS_BIG_509D70 — was SWAT_FN_FN_509D70 - (char, float) 10381 units (tentative pattern)
- `0x50af70` PROCESS_50AF70 — was SWAT_FN_FN_50AF70 - (p, char), [1] obj [0x278]/[0xdf0]==1, 5e52c0(0), 42e290 (tentative pattern)
- `0x50b190` PROCESS_50B190 — was SWAT_FN_FN_50B190 - (int, p) auStack_3c (tentative pattern)
- `0x50b4d0` PROCESS_BIG_50B4D0 — was SWAT_FN_FN_50B4D0 - (p) 7233 units (tentative pattern)
- `0x50bd70` PROCESS_50BD70 — was SWAT_FN_FN_50BD70 - float, local_4c PTR, local_34[10] (tentative pattern)
- `0x50c440` SET_50C440 — was SWAT_FN_FN_50C440 - (int*, p) 4e65b0(0x14), [0x28]=param1[0]... (tentative pattern)
- `0x50c6c0` PROCESS_50C6C0 — was SWAT_FN_FN_50C6C0 - (p, char, char) cStack_89, uStack_84... (tentative pattern)
- `0x50cbc0` PROCESS_50CBC0 — was SWAT_FN_FN_50CBC0 - float 4849 units, EH locals (tentative pattern)
- `0x50cfe0` PROCESS_50CFE0 — was SWAT_FN_FN_50CFE0 - (int*, int, p) 4e65b0(0x14) x2 (tentative pattern)
- `0x50d520` SET_50D520 — was SWAT_FN_FN_50D520 - (p x4, char, char, p) [0x18]=param6, [0xfe]/[0xff], 5126e0(this+4,...) (tentative pattern)
- `0x50d9a0` SET_50D9A0 — was SWAT_FN_FN_50D9A0 - twin [0x18]=0, 5126e0(...,6)/(...,0) (tentative pattern)
- `0x50dd80` PROCESS_50DD80 — was SWAT_FN_FN_50DD80 - (p, int*, float) 5929 units, local_34 (tentative pattern)
- `0x50e2e0` PROCESS_50E2E0 — was SWAT_FN_FN_50E2E0 - (p) 50dd80([0x38],this+0x28,param), Officers preparing to open a doo... (tentative pattern)
- `0x50eb20` PROCESS_50EB20 — was SWAT_FN_FN_50EB20 - (p) [0xfc], 434780(&DAT_69723c), [0x4a4]!=2 (tentative pattern)
- `0x50ec30` PROCESS_50EC30 — was SWAT_FN_FN_50EC30 - uint param bool, [0x66]!=-1, [0xfe]/[0xff], DAT_6c9888 + [..+0x19]*0x688 (tentative pattern)
- `0x50ef10` PROCESS_50EF10 — was SWAT_FN_FN_50EF10 - (p x3) 512ed0(0x13), 50dd80, 512ed0(0xe), 4e5a20, 4cd380(this+0x3c,...) (tentative pattern)
- `0x50f180` PROCESS_50F180 — was SWAT_FN_FN_50F180 - (p x3) 512ed0(0x12), 50dd80, 512ed0(0x11) (tentative pattern)
- `0x50f270` PROCESS_50F270 — was SWAT_FN_FN_50F270 - [0x65]!=-1, DAT_6c9888+[..]*0x688, [0x774], [0xa68], [0x7c0] (tentative pattern)
- `0x50f3c0` PROCESS_50F3C0 — was SWAT_FN_FN_50F3C0 - (p x3) 512ed0(0x1d)/(0x1c) (tentative pattern)
- `0x50f570` PROCESS_50F570 — was SWAT_FN_FN_50F570 - (p) 50dd80([0x38],this+0x28), Officers in position to clear ro... (tentative pattern)
- `0x50f760` PROCESS_50F760 — was SWAT_FN_FN_50F760 - (p) 4e5a20, 4d2e00(this+0x28, [0xd6c]==1), [0x1d] loop, [0xb8] (tentative pattern)
- `0x50f900` PROCESS_50F900 — was SWAT_FN_FN_50F900 - (p, p) 512ed0(0x17), [0x1d] loop, DAT_6c9888+0x770/0x77c (tentative pattern)
- `0x50fc30` PROCESS_50FC30 — was SWAT_FN_FN_50FC30 - (int, p) sentinel local_10, 4e6f80(param+0x1c), 512ed0(0x16) (tentative pattern)
- `0x50ffd0` PROCESS_50FFD0 — was SWAT_FN_FN_50FFD0 - (p, p) 512ed0(0x15), [0x1d] loop, 48fff0, [0x774] (tentative pattern)

Address-order continuation: officer AI/command logic around the DAT_006c9888 officer array ([0x164] slot * 0x688 stride), [0x594] command-state ids, 512ed0 event dispatch codes, 4de4b0/4e8fd0 action helpers, plus position/sentinel processes, big bodies (PROCESS_BIG_509D70, PROCESS_BIG_50B4D0, PROCESS_502990), a one-time init INIT_STATIC_502560 and 4e65b0-backed EH inits. Bare names, tentative pattern comments.

## Batch 3C-54 — 0x510000 block sweep (46 placeholders, Tier-2 REA-head names)

- `0x510310` PROCESS_510310 — was SWAT_FN_FN_510310 - (p, p) 512ed0(0x14), [0x1d] loop, DAT_6c9888+0x770/0x77c (tentative pattern)
- `0x510640` PROCESS_510640 — was SWAT_FN_FN_510640 - (int, p) sentinel local_10, 4e6f80(param+0x1c), 512ed0(0x18) (tentative pattern)
- `0x5109e0` PROCESS_5109E0 — was SWAT_FN_FN_5109E0 - (int, p) 512ed0(0x19), [0x60]=param, 5126e0(...8), [0x65] (tentative pattern)
- `0x510bd0` PROCESS_510BD0 — was SWAT_FN_FN_510BD0 - (p, p, p) 512ed0(0x1a), [0x1d] loop (tentative pattern)
- `0x510ee0` PROCESS_510EE0 — was SWAT_FN_FN_510EE0 - (p, p) [0x14]==0x1b, [0x66]==-1, officer loop (tentative pattern)
- `0x511090` PROCESS_511090 — was SWAT_FN_FN_511090 - (p, int*) 7060 units (tentative pattern)
- `0x511710` PROCESS_BIG_511710 — was SWAT_FN_FN_511710 - (p, p) 8664 units (tentative pattern)
- `0x511e30` PROCESS_511E30 — was SWAT_FN_FN_511E30 - (p, p) local_3c, local_38 (tentative pattern)
- `0x512040` PROCESS_512040 — was SWAT_FN_FN_512040 - (int*) sentinels 9999999/DAT_006c9f14 (tentative pattern)
- `0x512230` PROCESS_512230 — was SWAT_FN_FN_512230 - bool, 42e300, [0x1d] loop, DAT_6c9888 + idx*0x1a2 + 0x1df *4 (tentative pattern)
- `0x5124f0` RESET_5124F0 — was SWAT_FN_FN_5124F0 - [0x108]=1, [0xfe]/[0xff]=0, [0x60..0x63]=0, 4e5ae0/4e5a20 (tentative pattern)
- `0x5126e0` PROCESS_5126E0 — was SWAT_FN_FN_5126E0 - (int*, p, char, p) 6586 units (tentative pattern)
- `0x512b70` PROCESS_512B70 — was SWAT_FN_FN_512B70 - 2953 units, large locals (tentative pattern)
- `0x513010` PROCESS_BIG_513010 — was SWAT_FN_FN_513010 - (p) 5906 units (tentative pattern)
- `0x513570` PROCESS_513570 — was SWAT_FN_FN_513570 - 512230, [0xf8], [0x14]==0x10, DAT_6c9888+0x278f4 float, [0xf9] (tentative pattern)
- `0x513730` PROCESS_513730 — was SWAT_FN_FN_513730 - (int*, p) loop [0x19], [0xbc] (tentative pattern)
- `0x513a00` PROCESS_BIG_513A00 — was SWAT_FN_FN_513A00 - (char, char) 7927 units (tentative pattern)
- `0x514080` PROCESS_HUGE_514080 — was SWAT_FN_FN_514080 - (int*, int*, int, int*) 12396 units (tentative pattern)
- `0x514a30` PROCESS_514A30 — was SWAT_FN_FN_514A30 - [0x1d] loop, DAT_6c9888+0x770/0x77c, DAT_006c9f14 (tentative pattern)
- `0x514c10` PROCESS_514C10 — was SWAT_FN_FN_514C10 - local_58, local_34 PTR, local_4c (tentative pattern)
- `0x514ce0` PROCESS_514CE0 — was SWAT_FN_FN_514CE0 - twin of PROCESS_514C10 (tentative pattern)
- `0x514de0` PROCESS_514DE0 — was SWAT_FN_FN_514DE0 - (int, char, char) [0x66]!=-1, [0x19+idx] (tentative pattern)
- `0x515220` SET_OFFICER_515220 — was SWAT_FN_FN_515220 - (char, byte) [0x1d] loop, [0x19+i]==param1 set param2, 4fd510(1,...) (tentative pattern)
- `0x5153c0` PROCESS_5153C0 — was SWAT_FN_FN_5153C0 - (int, char, char) DAT_6c9888+0xc, 507680 (tentative pattern)
- `0x5157b0` PROCESS_5157B0 — was SWAT_FN_FN_5157B0 - [0x48c0] loop entries *0x688, sentinels, DAT_006c9f14 (tentative pattern)
- `0x515950` FIND_OFFICER_515950 — was SWAT_FN_FN_515950 - short param, loop [0x1d], [0x77c..0x784] sentinels (tentative pattern)
- `0x515a40` PROCESS_515A40 — was SWAT_FN_FN_515A40 - (int, int) [0x1d] loop char entries (tentative pattern)
- `0x515b20` PROCESS_515B20 — was SWAT_FN_FN_515B20 - (int, int*, p) 108-char stack buffer (tentative pattern)
- `0x515cd0` PROCESS_515CD0 — was SWAT_FN_FN_515CD0 - (p, int) [0x1d] loop, [0x77c..0x784] sentinels (tentative pattern)
- `0x515e10` PROCESS_515E10 — was SWAT_FN_FN_515E10 - (p, p) [0x1d] loop [0x774] obj (tentative pattern)
- `0x515eb0` FIND_NEAREST_515EB0 — was SWAT_FN_FN_515EB0 - (p) sentinel local_10, loop [0x1d] (tentative pattern)
- `0x51a3c0` CREATE_OBJ_98_51A3C0 — was SWAT_FN_FN_51A3C0 - alloc 0x98, vptr 663120 (tentative pattern)
- `0x51a5f0` PROCESS_51A5F0 — was SWAT_FN_FN_51A5F0 - (p, p, int) 42d400(&local, color, &param3) (tentative pattern)
- `0x51a870` SET_51A870 — was SWAT_FN_FN_51A870 - (p, int, p*, p) [0x8c]=param1, [0x78]=param2 (tentative pattern)
- `0x51afb0` PROCESS_51AFB0 — was SWAT_FN_FN_51AFB0 - (p*) [5], __ftol, 800-float local, 56296.. (tentative pattern)
- `0x51b9f0` PROCESS_BIG_51B9F0 — was SWAT_FN_FN_51B9F0 - float 8153 units (tentative pattern)
- `0x51c250` CREATE_OBJ_60_51C250 — was SWAT_FN_FN_51C250 - alloc 0x60, vptr 663120 (tentative pattern)
- `0x51c4f0` CREATE_OBJ_24_51C4F0 — was SWAT_FN_FN_51C4F0 - alloc 0x24 (tentative pattern)
- `0x51c890` PROCESS_51C890 — was SWAT_FN_FN_51C890 - (int*, int, p) [0x3c..0x44]=param1[0..2], 4708c0 (tentative pattern)
- `0x51cf80` DTOR_51CF80 — was SWAT_FN_FN_51CF80 - 477370, 474410 x2, 472a70 chain (tentative pattern)
- `0x51dd70` PROCESS_51DD70 — was SWAT_FN_FN_51DD70 - 10 params, [0x3c..]=param2 fields (tentative pattern)
- `0x51dea0` PROCESS_51DEA0 — was SWAT_FN_FN_51DEA0 - (p) [9] ushort 0x7fff, vcall, float stack args (tentative pattern)
- `0x51e290` DTOR_51E290 — was SWAT_FN_FN_51E290 - 477370, 474410 x2, 472a70 chain twin (tentative pattern)
- `0x51f6d0` PROCESS_51F6D0 — was SWAT_FN_FN_51F6D0 - (p, byte) local_21c, 256-byte buffers x2 (tentative pattern)
- `0x51feb0` PROCESS_51FEB0 — was SWAT_FN_FN_51FEB0 - (POINT*) PtInRect(this[0x16]+0x60), vcall+0x20/+0x6c (tentative pattern)
- `0x51ff50` CTOR_51FF50 — was SWAT_FN_FN_51FF50 - 51f6d0 base, 555bd0(0x14), vptr 663434/6633c4, [0x1c]=1 (tentative pattern)

Address-order continuation: officer-squad list processing on DAT_006c9888 entries ([0x1d] count, [0x19+i] officer slots), 512ed0 event codes, 5126e0 core, sentinel position checks (9999999/DAT_006c9f14), object factory ctors (663120 vtable), dtors via 477370/474410/472a70, and a UI-point process with PtInRect. Bare names, tentative pattern comments.

## Batch 3C-55 — 0x520000 block sweep (31 placeholders, Tier-2 REA-head names)

- `0x5201d0` PROCESS_5201D0 — was SWAT_FN_FN_5201D0 - (POINT*) PtInRect(this[0x16]+0x60), vcall+0x20/+0x6c (tentative pattern)
- `0x5204b0` CTOR_5204B0 — was SWAT_FN_FN_5204B0 - 536350 base 6 params, [0x20..0x22]=0, vptr 663464, fields zero (tentative pattern)
- `0x5205f0` PROCESS_5205F0 — was SWAT_FN_FN_5205F0 - 407890, [0xb0] wrap count (tentative pattern)
- `0x520960` PROCESS_520960 — was SWAT_FN_FN_520960 - (p, p) 3016 units, 256-char stack (tentative pattern)
- `0x5218a0` PROCESS_5218A0 — was SWAT_FN_FN_5218A0 - [9], [0x2d], 406580(Baz 20pt Lt BLUE Estab), 432b20, [0x22] div/mod, [0x1c] (tentative pattern)
- `0x521b00` PROCESS_521B00 — was SWAT_FN_FN_521B00 - 3000-char stack, piStack_bd0 (tentative pattern)
- `0x522070` PROCESS_522070 — was SWAT_FN_FN_522070 - (char*, p*) strlen loop, 3000-char local (tentative pattern)
- `0x5221c0` PROCESS_5221C0 — was SWAT_FN_FN_5221C0 - nested 5x9 loops of 460fa0 calls (tentative pattern)
- `0x522310` PROCESS_522310 — was SWAT_FN_FN_522310 - 62bc2e(param, &DAT_6a98e4), 3000-char local, 0x14/200 (tentative pattern)
- `0x522560` PROCESS_522560 — was SWAT_FN_FN_522560 - (int*) 536bc0(param), [0x23] string (tentative pattern)
- `0x522940` PROCESS_522940 — was SWAT_FN_FN_522940 - 5 params, 42e1f0, 536350 (tentative pattern)
- `0x522a10` PROCESS_522A10 — was SWAT_FN_FN_522A10 - (int*) 536bc0, [0x23] string (tentative pattern)
- `0x522ec0` DEBRIEF_522EC0 — was SWAT_FN_FN_522EC0 - vcall 800x600, teamdeathmatchdebrief.con, 422aa0 (tentative pattern)
- `0x5231e0` DEBRIEF_B_5231E0 — was SWAT_FN_FN_5231E0 - 42e250/42e360, DAT_6c0ddc+0x4dc [0x50] string, 407890 (tentative pattern)
- `0x5233c0` PROCESS_5233C0 — was SWAT_FN_FN_5233C0 - (p*) [0x19], 42e360, string (tentative pattern)
- `0x523460` PROCESS_523460 — was SWAT_FN_FN_523460 - 42e250/42e360, 407c20, [0x10], 40fed0 (tentative pattern)
- `0x523510` PROCESS_BIG_523510 — was SWAT_FN_FN_523510 - (int*) 9675 units (tentative pattern)
- `0x523c40` PROCESS_HUGE_523C40 — was SWAT_FN_FN_523C40 - (int, p*, p) 20089 units (tentative pattern)
- `0x524aa0` PROCESS_524AA0 — was SWAT_FN_FN_524AA0 - 6 params, local_34[4] (tentative pattern)
- `0x524bb0` PROCESS_BIG_524BB0 — was SWAT_FN_FN_524BB0 - 7551 units (tentative pattern)
- `0x525230` PROCESS_525230 — was SWAT_FN_FN_525230 - (p*) 439340(*param), [0x16]=1, 4368b0/4368e0/436910/436940, 414790, 256-byte local (tentative pattern)
- `0x5252f0` PROCESS_5252F0 — was SWAT_FN_FN_5252F0 - (int) [0x90], [param+0x6c] strchr '.', (tentative pattern)
- `0x525400` PROCESS_525400 — was SWAT_FN_FN_525400 - (p*) 439310, DAT_6c0ddc+0x4dc fields 0x84/0x8c, 42e230 (tentative pattern)
- `0x525880` PROCESS_525880 — was SWAT_FN_FN_525880 - 54ba00(&DAT_6a9c28,4,&DAT_6a9d74, stack params) (tentative pattern)
- `0x525980` PROCESS_525980 — was SWAT_FN_FN_525980 - double [0x80]-[0x78], RECT local, __ftol clamp 0x20 (tentative pattern)
- `0x525b10` PROCESS_525B10 — was SWAT_FN_FN_525B10 - 54be10, [0x8c] short, timeGetTime loop (tentative pattern)
- `0x525ea0` PROCESS_525EA0 — was SWAT_FN_FN_525EA0 - 5454 units, timeGetTime, RECT (tentative pattern)
- `0x526350` PROCESS_526350 — was SWAT_FN_FN_526350 - (int*) [0xd1] gate, coords <0x200, double [0x70]-[0x60] (tentative pattern)
- `0x526470` PROCESS_526470 — was SWAT_FN_FN_526470 - (int*) [0xd2] gate, double [0x70-0x68] (tentative pattern)
- `0x526750` PROCESS_526750 — was SWAT_FN_FN_526750 - (p, float, p) local_20[2] (tentative pattern)
- `0x526a50` PROCESS_526A50 — was SWAT_FN_FN_526A50 - (char*) 5853 units, 128/504-byte locals (tentative pattern)

Address-order continuation: UI/debrief/menu code - debrief screen loading (teamdeathmatchdebrief.con), text rendering via 406580 with font setup, PtInRect hit-testing, timeGetTime-gated draws, 3000-char text buffers, double-precision coordinate math, plus big bodies (PROCESS_HUGE_523C40 20k units, PROCESS_BIG_523510, PROCESS_BIG_524BB0). Bare names, tentative pattern comments.

## Batch 3C-56 — 0x530000 block sweep (34 placeholders, Tier-2 REA-head names)

- `0x534230` PROCESS_534230 — was SWAT_FN_FN_534230 - (p*) string [0] DAT_6c0d28, 460fa0 (tentative pattern)
- `0x534530` PROCESS_534530 — was SWAT_FN_FN_534530 - (p*) 460fa0 on param[0..2] strings (tentative pattern)
- `0x534770` PROCESS_534770 — was SWAT_FN_FN_534770 - (int) 534860(param, &local_10), local_10 string (tentative pattern)
- `0x534860` PROCESS_534860 — was SWAT_FN_FN_534860 - (p*, char) 460fa0(DAT_6c0d28), strlen loop over *param (tentative pattern)
- `0x534f50` PROCESS_534F50 — was SWAT_FN_FN_534F50 - (int*) DAT_6ca370, [0xe], vcall+0x80, [0x23] string, 4063c0 (tentative pattern)
- `0x5354f0` PROCESS_5354F0 — was SWAT_FN_FN_5354F0 - (byte*, p*) param != 0x186a4 return, [0] string (tentative pattern)
- `0x535c00` PROCESS_535C00 — was SWAT_FN_FN_535C00 - (char*) 62ab18 format 006ad7a8 with [0x8c] string and [0x60..] dwords, 256 buffer (tentative pattern)
- `0x536350` BASE_CTOR_536350 — was SWAT_FN_FN_536350 - 6 params base ctor (tentative pattern)
- `0x536720` PROCESS_536720 — was SWAT_FN_FN_536720 - (int, uint) param&0xa0000000==0x20000000, [0x70], param==0x45, [0x38] loop [0x34] (tentative pattern)
- `0x536bf0` PROCESS_536BF0 — was SWAT_FN_FN_536BF0 - (p, p, int*, p*, p) [0x74]=param5, 62b9d0(edit:,5), [0x70]=0 (tentative pattern)
- `0x536d30` PROCESS_536D30 — was SWAT_FN_FN_536D30 - 7205 units, [0x1a] string, 128/1024/260 buffers (tentative pattern)
- `0x537110` PROCESS_537110 — was SWAT_FN_FN_537110 - (p*) *param string, local_10 (tentative pattern)
- `0x537680` PROCESS_537680 — was SWAT_FN_FN_537680 - (char*) strlen loop, 100-byte stack, PTR table (tentative pattern)
- `0x537db0` SET_537DB0 — was SWAT_FN_FN_537DB0 - (int) [0xbc], param==1, DAT_6ca510, 537640 (tentative pattern)
- `0x537e40` PROCESS_537E40 — was SWAT_FN_FN_537E40 - (p) DAT_6ca370, [0xe] (tentative pattern)
- `0x5381e0` PROCESS_5381E0 — was SWAT_FN_FN_5381E0 - (int, p*, byte*) 5354f0(param,...), param!=0x186a4 (tentative pattern)
- `0x5388a0` PROCESS_5388A0 — was SWAT_FN_FN_5388A0 - [0xc0], 555a50 (tentative pattern)
- `0x538e40` PROCESS_538E40 — was SWAT_FN_FN_538E40 - [0xd0] string (tentative pattern)
- `0x5390b0` PROCESS_5390B0 — was SWAT_FN_FN_5390B0 - 535710, [0x24], [0xe8], [0xd0] strlen (tentative pattern)
- `0x5392e0` PROCESS_5392E0 — was SWAT_FN_FN_5392E0 - (int, int) 46dfb0(param,0x28,0x29,...), 535cc0 (tentative pattern)
- `0x539710` PROCESS_539710 — was SWAT_FN_FN_539710 - [0xe0]=0, [0xd0] string, [0xec], 432b60 (tentative pattern)
- `0x539a40` SET_539A40 — was SWAT_FN_FN_539A40 - (p) [0xf0]=param, [0xfc] release (tentative pattern)
- `0x539dd0` PROCESS_539DD0 — was SWAT_FN_FN_539DD0 - [0x108]/[0x10c]=0, [0xf8] vs [0xf4] loop, [0xfc] chars (tentative pattern)
- `0x539f90` PROCESS_539F90 — was SWAT_FN_FN_539F90 - 538e40, DAT_6ca374==this, [0x114], timeGetTime [0x104]/[0x100] (tentative pattern)
- `0x53ad60` PROCESS_53AD60 — was SWAT_FN_FN_53AD60 - switch [0xbc] 0..3 -> [0xb0] (tentative pattern)
- `0x53b0a0` PROCESS_53B0A0 — was SWAT_FN_FN_53B0A0 - (p, int) 46dfb0(param,0x28,0x29,...), 538500 (tentative pattern)
- `0x53b260` PROCESS_53B260 — was SWAT_FN_FN_53B260 - (p) 460fa0(param), 46e6d0(&local,0) (tentative pattern)
- `0x53c010` PROCESS_53C010 — was SWAT_FN_FN_53C010 - [0x7b]/[0x7c], [0x110], 53e260, [0x104]/[0xfc], vcall+0x74 (tentative pattern)
- `0x53e090` PROCESS_53E090 — was SWAT_FN_FN_53E090 - [0x24], [0x1ec]+0x114, [0xbc]==1, 55f750(DAT_6c0ddc+500, 0xa07860, this+0x60) (tentative pattern)
- `0x53e2e0` PROCESS_53E2E0 — was SWAT_FN_FN_53E2E0 - [0x44]/[0x45], [0x31] loop vcall+0x54, [0x41]/[0x40] (tentative pattern)
- `0x53e8c0` PROCESS_53E8C0 — was SWAT_FN_FN_53E8C0 - [0xc0], alloc 0x1c (tentative pattern)
- `0x53eca0` PROCESS_53ECA0 — was SWAT_FN_FN_53ECA0 - (char*, int*) 46dfb0(param,...) (tentative pattern)
- `0x53f0b0` PROCESS_53F0B0 — was SWAT_FN_FN_53F0B0 - [0xec]==1, local_10=this (tentative pattern)
- `0x53f590` PROCESS_53F590 — was SWAT_FN_FN_53F590 - (char*, int*) 46dfb0(param,0x28,0x29,&local,&param), 535cc0 (tentative pattern)

Address-order continuation: control/menu UI family - string-managing controls (460fa0 sets), 46dfb0 message dispatch with (0x28,0x29) ids, edit-field handling (62b9d0 edit:), timeGetTime-gated updates, global active-control pointer DAT_6ca510/374, base ctor BASE_CTOR_536350 shared by later classes, and big bodies PROCESS_536D30 (7205 units) with 128/1024/260-byte buffers. Bare names, tentative pattern comments.

## Batch 3C-57 — 0x540000 block sweep (57 placeholders, Tier-2 REA-head names)

- `0x540100` CTOR_540100 — was SWAT_FN_FN_540100 - 536350 base + vptr 6642d0, fields zero (tentative pattern)
- `0x540280` SET_GLOBALS_540280 — was SWAT_FN_FN_540280 - (p*) DAT_6ca530/528/52c/534 from param fields (tentative pattern)
- `0x5403b0` PROCESS_5403B0 — was SWAT_FN_FN_5403B0 - 5713 units, stack-array artifact (tentative pattern)
- `0x540a10` PROCESS_540A10 — was SWAT_FN_FN_540A10 - [0x88]/[0x8c], 439310, 543600(...,0xe,...), 543500(0x16,...), 42e250/42e230 (tentative pattern)
- `0x5411c0` CREATE_OBJ_78_5411C0 — was SWAT_FN_FN_5411C0 - [0x88]==0 alloc 0x78 (tentative pattern)
- `0x541250` CREATE_OBJ_78_B_541250 — was SWAT_FN_FN_541250 - twin alloc 0x78 (tentative pattern)
- `0x541350` PROCESS_541350 — was SWAT_FN_FN_541350 - (p) local_810, 2048-char buffer, 926+256 locals (tentative pattern)
- `0x5415c0` PROCESS_5415C0 — was SWAT_FN_FN_5415C0 - (p*, p) DAT_6c0ddc+0x4fc short, local_34 (tentative pattern)
- `0x541670` PROCESS_BIG_541670 — was SWAT_FN_FN_541670 - (int*, p) 7310 units (tentative pattern)
- `0x541b00` PROCESS_BIG_541B00 — was SWAT_FN_FN_541B00 - (p) 5070 units (tentative pattern)
- `0x542b90` PROCESS_542B90 — was SWAT_FN_FN_542B90 - (p, p) 414790, 42d830(param,0), 460fa0, 2048-char buffer (tentative pattern)
- `0x543500` PROCESS_543500 — was SWAT_FN_FN_543500 - 6 params, local_34[4] (tentative pattern)
- `0x543600` PROCESS_543600 — was SWAT_FN_FN_543600 - 4 params, [0x7c], local_34 (tentative pattern)
- `0x543870` PROCESS_543870 — was SWAT_FN_FN_543870 - 5 params, 42e1f0 (tentative pattern)
- `0x543a40` PROCESS_543A40 — was SWAT_FN_FN_543A40 - (p) [0x1f] piVar (tentative pattern)
- `0x543ce0` PROCESS_543CE0 — was SWAT_FN_FN_543CE0 - (int, p, p) switch param 21000 case (tentative pattern)
- `0x544160` CTOR_544160 — was SWAT_FN_FN_544160 - 536350 base + vptr 6644d8, fields zero (tentative pattern)
- `0x5442a0` CREATE_OBJ_20_5442A0 — was SWAT_FN_FN_5442A0 - alloc 0x20 (tentative pattern)
- `0x544560` PROCESS_HUGE_544560 — was SWAT_FN_FN_544560 - (int, p*, p) 23673 units (tentative pattern)
- `0x545610` PROCESS_545610 — was SWAT_FN_FN_545610 - timeGetTime, [0x80]/[0x88] vcall+0x10, 44e7f0, [0x8c] (tentative pattern)
- `0x545ab0` PROCESS_545AB0 — was SWAT_FN_FN_545AB0 - (p) local_58[32], local_34 (tentative pattern)
- `0x546160` PROCESS_546160 — was SWAT_FN_FN_546160 - stack params 0xd, 0x42d compare [0x42a]*0x24 (tentative pattern)
- `0x546570` PROCESS_546570 — was SWAT_FN_FN_546570 - 4 params, 54ba00(0,0,0,&DAT_6ca650,0,1), [0x1a]=param2 (tentative pattern)
- `0x546a20` PROCESS_546A20 — was SWAT_FN_FN_546A20 - 5 params, param4/param5 booleans (tentative pattern)
- `0x546b20` PROCESS_546B20 — was SWAT_FN_FN_546B20 - (p, p) 54ba00(0,0,briefing_background,0,0,42e1f0==0) (tentative pattern)
- `0x546d30` PROCESS_546D30 — was SWAT_FN_FN_546D30 - 476fb0, alloc 0x1c (tentative pattern)
- `0x5474c0` PROCESS_5474C0 — was SWAT_FN_FN_5474C0 - 5 params, 54ba00(&DAT_6ae778,1,Okay prompt,0,0x808080,param3) (tentative pattern)
- `0x547980` PROCESS_547980 — was SWAT_FN_FN_547980 - DAT_6ca530/52c gates, 42e230, DAT_6c9268+0x1bc/0x1c0 (tentative pattern)
- `0x547ae0` PROCESS_547AE0 — was SWAT_FN_FN_547AE0 - (int, p, p) DAT_6ca708 vcall+0x54 (tentative pattern)
- `0x547cd0` DTOR_547CD0 — was SWAT_FN_FN_547CD0 - vptr subobject (tentative pattern)
- `0x547ea0` PROCESS_547EA0 — was SWAT_FN_FN_547EA0 - (char*, x4) 62b9d0(param,&DAT_6aee10,2), strstr(OpsOps) (tentative pattern)
- `0x549050` PROCESS_BIG_549050 — was SWAT_FN_FN_549050 - 8206 units, local_244..241 (tentative pattern)
- `0x5495f0` PROCESS_5495F0 — was SWAT_FN_FN_5495F0 - DWORD timeGetTime, 543000, [0x24], [0x80] (tentative pattern)
- `0x549810` PROCESS_549810 — was SWAT_FN_FN_549810 - (char) local_388[891], local_434 PTR, DAT_6c0ddc+0x4.. (tentative pattern)
- `0x5499b0` PROCESS_5499B0 — was SWAT_FN_FN_5499B0 - (p*) local_1c/18/14 (tentative pattern)
- `0x549fd0` PROCESS_549FD0 — was SWAT_FN_FN_549FD0 - (int*, char) 6237 units, [0x134] (tentative pattern)
- `0x54a3e0` SET_PREVIEW_54A3E0 — was SWAT_FN_FN_54A3E0 - (int) [0x138]=param, param==1 WP_C2_Preview etc (tentative pattern)
- `0x54a4c0` PROCESS_54A4C0 — was SWAT_FN_FN_54A4C0 - DAT_6c0ddc+0x4dc [0x44]!=0/2, [0x12c]=1, 43b500(0)/(1) (tentative pattern)
- `0x54a570` SET_54A570 — was SWAT_FN_FN_54A570 - (int) [0x13c]==param return, 439310, DAT_6c0ddc+0x4dc [0x30] (tentative pattern)
- `0x54a7b0` PROCESS_54A7B0 — was SWAT_FN_FN_54A7B0 - 439310, local_11 (tentative pattern)
- `0x54a8f0` PROCESS_54A8F0 — was SWAT_FN_FN_54A8F0 - (char) u16 fields (tentative pattern)
- `0x54aa80` PROCESS_54AA80 — was SWAT_FN_FN_54AA80 - (int*) DAT_6ca6c0 = [0x4dc][0x44], _DAT_6ca6bc (tentative pattern)
- `0x54ae70` PROCESS_54AE70 — was SWAT_FN_FN_54AE70 - 5 params, 42e1f0, RECT local_1c (tentative pattern)
- `0x54b050` PROCESS_54B050 — was SWAT_FN_FN_54B050 - (int*) 536bc0(param), DAT_6c0ddc+0x4d4==0, [0x23] string (tentative pattern)
- `0x54b120` PROCESS_54B120 — was SWAT_FN_FN_54B120 - 536590, [0x7c], 55f6d0([0x80],0xff00ff,0,0x3f800000), RECT local_54 (tentative pattern)
- `0x54ba00` PROCESS_54BA00 — was SWAT_FN_FN_54BA00 - (int, int, int, int*, p, byte*) 3395 units (tentative pattern)
- `0x54be90` PROCESS_54BE90 — was SWAT_FN_FN_54BE90 - [0x24]==0, [0x4c]==0, [0x48]/[0x60], DAT_6af13c++ Prompt %d, 55f300 (tentative pattern)
- `0x54bfa0` CTOR_65D6CC_54BFA0 — was SWAT_FN_FN_54BFA0 - vptr 65d6cc, 55fdb0, 555bd0(0x14), vptr 65d6c4 (tentative pattern)
- `0x54c6c0` PROCESS_54C6C0 — was SWAT_FN_FN_54C6C0 - switch param_2 0..8 -> 5/4 (tentative pattern)
- `0x54d5e0` PROCESS_54D5E0 — was SWAT_FN_FN_54D5E0 - (int*) [0x24]/[0x100], vcall [0x98]+0xc, (param[1]-[0x2c]-DAT_6ca764)/0x14 <0x10 (tentative pattern)
- `0x54d6b0` PROCESS_54D6B0 — was SWAT_FN_FN_54D6B0 - twin vcall [0x98]+0x20 (tentative pattern)
- `0x54dc90` PROCESS_54DC90 — was SWAT_FN_FN_54DC90 - (int, p, p) param==6000 vcall+0x9c (tentative pattern)
- `0x54deb0` PROCESS_54DEB0 — was SWAT_FN_FN_54DEB0 - (p) 3642 units (tentative pattern)
- `0x54e740` PROCESS_54E740 — was SWAT_FN_FN_54E740 - (int, p*, uint) 7515 units, param<0x30d41 (tentative pattern)
- `0x54eca0` PROCESS_54ECA0 — was SWAT_FN_FN_54ECA0 - DAT_006c9268 vcall+0x18, 44e7f0, 536520 (tentative pattern)
- `0x54f3d0` PROCESS_54F3D0 — was SWAT_FN_FN_54F3D0 - (int, p, p) 4500 units, local_314/310 (tentative pattern)
- `0x54f840` PROCESS_HUGE_54F840 — was SWAT_FN_FN_54F840 - (int, int*, int) 13980 units (tentative pattern)

Address-order continuation: briefing/menu UI classes on the shared 536350 base (6642d0/6644d8 vtables), prompt handling with the Prompt %d counter, weapon-preview selection, DAT_006c0ddc interface gates, 2048-char text buffers, and huge process bodies named by shape (PROCESS_HUGE_544560 23.7k units, PROCESS_HUGE_54F840 14k). Bare names, tentative pattern comments.

## Batch 3C-58 — 0x550000 block sweep (52 placeholders, Tier-2 REA-head names)

- `0x5501f0` PROCESS_5501F0 — was SWAT_FN_FN_5501F0 - DAT_006c9268 vcall+0x18, 44e7f0, 536520, [0x88] [0x30] entries [0xc3c] (tentative pattern)
- `0x5504d0` PROCESS_HUGE_5504D0 — was SWAT_FN_FN_5504D0 - (int, p*, int) 12156 units (tentative pattern)
- `0x551510` PROCESS_551510 — was SWAT_FN_FN_551510 - 3582 units bytes (tentative pattern)
- `0x551930` PROCESS_551930 — was SWAT_FN_FN_551930 - 6 params, 54d920 base (tentative pattern)
- `0x551b70` PROCESS_551B70 — was SWAT_FN_FN_551B70 - 6658 units, 256-byte buffers x2 (tentative pattern)
- `0x552030` PROCESS_552030 — was SWAT_FN_FN_552030 - DAT_6c9268+0x1c4 string, 47ccd0, [0x94]=0 (tentative pattern)
- `0x552190` PROCESS_552190 — was SWAT_FN_FN_552190 - 3 params, DAT_6c9268+0x1a8 count loop, [0x1a4] entries [0x34] strings (tentative pattern)
- `0x552270` PROCESS_552270 — was SWAT_FN_FN_552270 - (p) 47ccd0(param), RoomNotFound, 54daf0, 460fa0, [0x94], param+0x2c (tentative pattern)
- `0x5523a0` PROCESS_5523A0 — was SWAT_FN_FN_5523A0 - (int, p, p) param==0x55f4 (tentative pattern)
- `0x5526e0` PROCESS_5526E0 — was SWAT_FN_FN_5526E0 - DAT_006c9268 vcall+0x18, 44e7f0, [0xd4]/[0xd0]+0x32 timeGetTime (tentative pattern)
- `0x552ec0` SET_552EC0 — was SWAT_FN_FN_552EC0 - 6 params, [0x90]=param2, 460fa0, 54d990, DAT_6c9268+0x1bc fields 0xe4/0xe0 (tentative pattern)
- `0x553680` PROCESS_553680 — was SWAT_FN_FN_553680 - 11 params (tentative pattern)
- `0x553860` PROCESS_553860 — was SWAT_FN_FN_553860 - 6048 units, 256-byte local (tentative pattern)
- `0x553fa0` PROCESS_553FA0 — was SWAT_FN_FN_553FA0 - 7 params, local_48 (tentative pattern)
- `0x554250` PROCESS_554250 — was SWAT_FN_FN_554250 - 6791 units (tentative pattern)
- `0x556550` DTOR_665698_556550 — was SWAT_FN_FN_556550 - vptr 665698, timeGetTime, [0x107] vcall (tentative pattern)
- `0x556d30` GET_RECT_556D30 — was SWAT_FN_FN_556D30 - (p, LPRECT) GetWindowRect or GetSystemMetrics SetRect/OffsetRect clamp (tentative pattern)
- `0x556f00` PROCESS_556F00 — was SWAT_FN_FN_556F00 - PTR_DAT_6b0448, [0x87] (tentative pattern)
- `0x5570d0` PROCESS_5570D0 — was SWAT_FN_FN_5570D0 - [0x424]/[0x428] vcall+0x60, magic -0x7789fe3e, vcall+0x6c (tentative pattern)
- `0x5571e0` PROCESS_5571E0 — was SWAT_FN_FN_5571E0 - (int) DAT_6ca918++, timeGetTime, RECT, 300-byte local (tentative pattern)
- `0x557430` PROCESS_557430 — was SWAT_FN_FN_557430 - [0x107]/[4], [0x8e] counter, 55dee0/55dae0, 559590(1), PTR_DAT_6b0448+100, [0x91]!=3 (tentative pattern)
- `0x559350` PROCESS_559350 — was SWAT_FN_FN_559350 - 3201 units, stack args (tentative pattern)
- `0x5595e0` SYS_INFO_5595E0 — was SWAT_FN_FN_5595E0 - GetComputerNameA, _OSVERSIONINFOA, _MEMORYSTATUS (tentative pattern)
- `0x559ab0` PROCESS_559AB0 — was SWAT_FN_FN_559AB0 - 6960 units (int*) (tentative pattern)
- `0x559e70` PROCESS_559E70 — was SWAT_FN_FN_559E70 - 2959 units (int*) (tentative pattern)
- `0x55a0f0` PROCESS_55A0F0 — was SWAT_FN_FN_55A0F0 - 5 params, vcall+0xc/+4, PTR_DAT_6b0448+0x4c, *0x2c stride (tentative pattern)
- `0x55a3b0` PROCESS_55A3B0 — was SWAT_FN_FN_55A3B0 - (char*) [0x24]==0 (tentative pattern)
- `0x55a520` GET_OR_CREATE_55A520 — was SWAT_FN_FN_55A520 - 56b670 lookup; get-or-create map template family head - variants differ past head, tails not yet compared (tentative pattern)
- `0x55a8a0` GET_OR_CREATE_B_55A8A0 — was SWAT_FN_FN_55A8A0 - twin (uint, int) 56b670 lookup (tentative pattern)
- `0x55acd0` PROCESS_55ACD0 — was SWAT_FN_FN_55ACD0 - (p, int, int) 579060(0,0,0), SetRect [0x228]/[0x22c]/[0x220..224] (tentative pattern)
- `0x55b4b0` INIT_DDRAW_55B4B0 — was SWAT_FN_FN_55B4B0 - (int, int) DAT_6cae28..34 zero, [4]/[3]=params, DirectDrawEnumerateA(&LAB_0055cdc0,&DAT_006cae18)
- `0x55b890` PROCESS_55B890 — was SWAT_FN_FN_55B890 - 4 params, PTR_DAT_6b0448+0x6c/0x70, [0x3e4], [0x244]==3 (tentative pattern)
- `0x55ba20` PROCESS_55BA20 — was SWAT_FN_FN_55BA20 - [0x420] vcall+0x2c, [0x1f8]/[500] 55f520, 5686b0 vcall+0x28 (tentative pattern)
- `0x55bb40` PROCESS_55BB40 — was SWAT_FN_FN_55BB40 - (int, int) PTR_DAT_6b0448+100==0 uses [0x6c]/[0x70] (tentative pattern)
- `0x55bd80` PROCESS_55BD80 — was SWAT_FN_FN_55BD80 - 4447 units local_8c (tentative pattern)
- `0x55c0f0` PROCESS_55C0F0 — was SWAT_FN_FN_55C0F0 - [0x1f8]==0 alloc 0x38 (tentative pattern)
- `0x55cb70` PROCESS_55CB70 — was SWAT_FN_FN_55CB70 - 4704 units, stack arrays (tentative pattern)
- `0x55cfa0` PROCESS_55CFA0 — was SWAT_FN_FN_55CFA0 - 2 params, [0x4c]&0x40, [0x54]==0x10, [0xc]>0x27f (tentative pattern)
- `0x55d0f0` PROCESS_55D0F0 — was SWAT_FN_FN_55D0F0 - 2333 units, 9-ptr stack array (tentative pattern)
- `0x55d370` PROCESS_55D370 — was SWAT_FN_FN_55D370 - stack arrays [6]/[18]/[8] (tentative pattern)
- `0x55d830` GET_OR_CREATE_C_55D830 — was SWAT_FN_FN_55D830 - (uint, int, p) 56b670 lookup (tentative pattern)
- `0x55db90` GET_OR_CREATE_D_55DB90 — was SWAT_FN_FN_55DB90 - (uint, int) 55e270, 56b670 (tentative pattern)
- `0x55e060` GET_OR_CREATE_E_55E060 — was SWAT_FN_FN_55E060 - (uint, int) 56b670 (tentative pattern)
- `0x55e380` GET_OR_CREATE_F_55E380 — was SWAT_FN_FN_55E380 - (uint, int, p) 56b670 (tentative pattern)
- `0x55e6c0` PROCESS_55E6C0 — was SWAT_FN_FN_55E6C0 - (uint, p*, p*, float, p*) (tentative pattern)
- `0x55ea30` GET_OR_CREATE_G_55EA30 — was SWAT_FN_FN_55EA30 - (p, uint) 56b670 (tentative pattern)
- `0x55ed80` GET_OR_CREATE_H_55ED80 — was SWAT_FN_FN_55ED80 - (x3, uint) 56b670 (tentative pattern)
- `0x55f300` CREATE_OBJ_38_55F300 — was SWAT_FN_FN_55F300 - 3 params alloc 0x38 (tentative pattern)
- `0x55f750` RECT_HELPER_55F750 — was SWAT_FN_FN_55F750 - (p, p, tagRECT*) SetRect from 568710/5686e0 (tentative pattern)
- `0x55f8f0` GET_OR_CREATE_I_55F8F0 — was SWAT_FN_FN_55F8F0 - (uint, int) 56b670 (tentative pattern)
- `0x55fae0` CREATE_OBJ_44_55FAE0 — was SWAT_FN_FN_55FAE0 - 3 params alloc 0x44 (tentative pattern)
- `0x55fe70` PROCESS_55FE70 — was SWAT_FN_FN_55FE70 - [0x7e8] loop max 100, [0x18] chain (tentative pattern)

Address-order continuation: DirectDraw/UI infrastructure - DirectDrawEnumerateA surface setup (INIT_DDRAW_55B4B0), window RECT helpers (GetWindowRect/GetSystemMetrics clamping), system info via GetComputerNameA/OSVERSIONINFO/MEMORYSTATUS, display-mode and surface management around PTR_DAT_006b0448/DAT_006c9268, and the get-or-create map template family (0x55a520 head + 8 twins using 56b670 lookups). Bare names, tentative pattern comments; the 0x55a520 family tails are still undifferentiated (documented unknown area).

## Batch 3C-59 — 0x560000 block sweep (62 placeholders, Tier-2 REA-head names)

- `0x560100` PROCESS_560100 — was SWAT_FN_FN_560100 - (byte) stack params, 0x1000 clamp, vcall loop (tentative pattern)
- `0x560640` PROCESS_560640 — was SWAT_FN_FN_560640 - (p, int) loop param_2 (tentative pattern)
- `0x561110` PROCESS_561110 — was SWAT_FN_FN_561110 - (x5) loop param_3, PTR_DAT_6b0448 (tentative pattern)
- `0x561310` PROCESS_BIG_561310 — was SWAT_FN_FN_561310 - 4 params 9977 units floats (tentative pattern)
- `0x5619c0` PROCESS_5619C0 — was SWAT_FN_FN_5619C0 - [0x240]==4, [0x13c], 561a50, 583680(param2,param3,[0xa0],1), 561110 (tentative pattern)
- `0x561a50` PROCESS_561A50 — was SWAT_FN_FN_561A50 - (int) [0x50], [0x5c] count, [0x58] array (tentative pattern)
- `0x5645f0` PROCESS_5645F0 — was SWAT_FN_FN_5645F0 - (int*, int, int) 5055 units (tentative pattern)
- `0x564910` PROCESS_BIG_564910 — was SWAT_FN_FN_564910 - (int) 11135 units floats (tentative pattern)
- `0x565460` PROCESS_565460 — was SWAT_FN_FN_565460 - [0x2c]*[0x30], 0x1000 compare (tentative pattern)
- `0x5655a0` PROCESS_5655A0 — was SWAT_FN_FN_5655A0 - [1]/[0] arrays, [0xf13]/[0xd], [0x114] loop [0x110] (tentative pattern)
- `0x565730` PROCESS_565730 — was SWAT_FN_FN_565730 - alloc 0x800000, [1]/[0] (tentative pattern)
- `0x565950` PROCESS_565950 — was SWAT_FN_FN_565950 - 5920 units floats (tentative pattern)
- `0x565e00` DTOR_665868_565E00 — was SWAT_FN_FN_565E00 - vptr 665868, [10] loop (tentative pattern)
- `0x566580` PROCESS_566580 — was SWAT_FN_FN_566580 - vcall+0xc/+4, [0x10] (tentative pattern)
- `0x566690` PROCESS_566690 — was SWAT_FN_FN_566690 - twin of PROCESS_566580 (tentative pattern)
- `0x5667a0` PROCESS_5667A0 — was SWAT_FN_FN_5667A0 - twin with array [0xd] (tentative pattern)
- `0x566860` PROCESS_566860 — was SWAT_FN_FN_566860 - twin with 2 calls (tentative pattern)
- `0x566b30` PROCESS_566B30 — was SWAT_FN_FN_566B30 - (uint, RECT*, int) IsWindow([0x10]), local_64[20], [0x21c] (tentative pattern)
- `0x566e20` CTOR_566E20 — was SWAT_FN_FN_566E20 - 555bd0(0x14) x2, vptr 665894 at [1]/[7] (tentative pattern)
- `0x567170` GET_567170 — was SWAT_FN_FN_567170 - (int) loop [0x24] [0x20] array (tentative pattern)
- `0x567730` SET_PERCENT_567730 — was SWAT_FN_FN_567730 - [0x44]=param, 567370([0x74]), *param/100, 585d60(0), log2
- `0x567880` PROCESS_567880 — was SWAT_FN_FN_567880 - [0x3a4], 556e70 error Cannot send notifications for lo... (tentative pattern)
- `0x5679b0` PROCESS_5679B0 — was SWAT_FN_FN_5679B0 - [0x54]&4/&8 gated (tentative pattern)
- `0x567e70` PROCESS_567E70 — was SWAT_FN_FN_567E70 - [0x34], [0x54]&1/&4, [0x3c] float, [0x74]==2 (tentative pattern)
- `0x5682d0` PROCESS_5682D0 — was SWAT_FN_FN_5682D0 - vcall+8, 56b630, alloc 0x18 (tentative pattern)
- `0x568360` PROCESS_568360 — was SWAT_FN_FN_568360 - [10] loop vcall+0x14 (tentative pattern)
- `0x568400` PROCESS_568400 — was SWAT_FN_FN_568400 - vcall+0xc, 56b630, alloc 0x18 (tentative pattern)
- `0x5685a0` PROCESS_5685A0 — was SWAT_FN_FN_5685A0 - (int*) vcall+0xc/+4, [0xb]=PTR_DAT_6b0448+0x4c, param[0]/[1] (tentative pattern)
- `0x568ae0` PROCESS_568AE0 — was SWAT_FN_FN_568AE0 - (char*, p, p) 3537 units (tentative pattern)
- `0x568ca0` PROCESS_BIG_568CA0 — was SWAT_FN_FN_568CA0 - (u16*, u16*, int*, int) 11189 units (tentative pattern)
- `0x5696f0` PROCESS_5696F0 — was SWAT_FN_FN_5696F0 - (int) alloc from param size, local_48[12] (tentative pattern)
- `0x5699e0` MAP_INSERT_5699E0 — was SWAT_FN_FN_5699E0 - (u16) [4] + param*8, *in_ECX 0xffff, [0xe] array (tentative pattern)
- `0x569ab0` MAP_INSERT_B_569AB0 — was SWAT_FN_FN_569AB0 - twin (u16) (tentative pattern)
- `0x569e00` PROCESS_569E00 — was SWAT_FN_FN_569E00 - (CHAR) stack params, [0x6c]/[0x68] (tentative pattern)
- `0x56a910` MAP_FIND_56A910 — was SWAT_FN_FN_56A910 - (p, byte*, p) [8]!=0xffff, [0x10]+idx*8, 6389e0 compare, [0x24] (tentative pattern)
- `0x56a9d0` MAP_GET_56A9D0 — was SWAT_FN_FN_56A9D0 - (p) [8]!=0xffff, local_3c[5] (tentative pattern)
- `0x56ae90` PROCESS_56AE90 — was SWAT_FN_FN_56AE90 - (char*, char*) 555aa0 [0], [1], strlen (tentative pattern)
- `0x56b1f0` PROCESS_56B1F0 — was SWAT_FN_FN_56B1F0 - (uint, int*, RECT*) 4x tagRECT locals (tentative pattern)
- `0x56b470` TEXT_OUT_56B470 — was SWAT_FN_FN_56B470 - (COLORREF, int***) HDC, DrawText-ish
- `0x56b740` PROCESS_56B740 — was SWAT_FN_FN_56B740 - (int) u16 arrays (tentative pattern)
- `0x56b9c0` PROCESS_56B9C0 — was SWAT_FN_FN_56B9C0 - vcall+0xc/+4, [0xb]=PTR_DAT_6b0448+0x4c, vcall+0x28, [0x18] (tentative pattern)
- `0x56bb40` PROCESS_56BB40 — was SWAT_FN_FN_56BB40 - (int) 556070(param) -1, 555d10, [0x28]/[0x24] loop (tentative pattern)
- `0x56bca0` PROCESS_56BCA0 — was SWAT_FN_FN_56BCA0 - 8 params, [4]=param1, [5]=... (tentative pattern)
- `0x56bf30` PROCESS_56BF30 — was SWAT_FN_FN_56BF30 - (int, float*, int, float*) 3479 units (tentative pattern)
- `0x56c2b0` PROCESS_BIG_56C2B0 — was SWAT_FN_FN_56C2B0 - 10249 units (tentative pattern)
- `0x56c880` TRANSFORM_POINTS_56C880 — was SWAT_FN_FN_56C880 - (int, int) loop 800-float local, PTR_DAT_6b0448 (tentative pattern)
- `0x56c960` PROCESS_56C960 — was SWAT_FN_FN_56C960 - (uint) 57a320(param, local_60[24]), 564510(local,local,8,0xc), [0x1c] loop (tentative pattern)
- `0x56ca30` PROCESS_56CA30 — was SWAT_FN_FN_56CA30 - (float*, uint, int, byte, float, int) local_c80[799] (tentative pattern)
- `0x56cd90` PROCESS_56CD90 — was SWAT_FN_FN_56CD90 - (int, int, u16*, uint, int*, byte) 4057 units (tentative pattern)
- `0x56d010` PROCESS_56D010 — was SWAT_FN_FN_56D010 - (int, p) afStack_c84[6], afStack_c4c[785] (tentative pattern)
- `0x56d370` PROCESS_56D370 — was SWAT_FN_FN_56D370 - 8 params floats 5587 units (tentative pattern)
- `0x56d6e0` PROCESS_56D6E0 — was SWAT_FN_FN_56D6E0 - 7 params floats 4403 units (tentative pattern)
- `0x56d980` COPY_FLOATS_56D980 — was SWAT_FN_FN_56D980 - (float*, int*) loop copy to local_c80[800] (tentative pattern)
- `0x56db90` CTOR_56DB90 — was SWAT_FN_FN_56DB90 - 555bd0(0x14), [0x20]=6659a8 (tentative pattern)
- `0x56dcb0` DTOR_56DCB0 — was SWAT_FN_FN_56DCB0 - 555aa0 [0x70]/[0x90]... (tentative pattern)
- `0x56de30` PROCESS_56DE30 — was SWAT_FN_FN_56DE30 - (int, int*) local_58[24], 32-char stack (tentative pattern)
- `0x56e110` PROCESS_56E110 — was SWAT_FN_FN_56E110 - [0x7c], 555aa0 [0x90], [0x8c] loop (tentative pattern)
- `0x56e1f0` STREAM_PROCESS_56E1F0 — was SWAT_FN_FN_56E1F0 - (int*) [0x80]+0xc0, [0x7c]/[0x94] (tentative pattern)
- `0x56e460` STREAM_READ_56E460 — was SWAT_FN_FN_56E460 - (int*) vcall+0x18(local,8), vcall+0xc, [0x98]/[0x84] (tentative pattern)
- `0x56e5e0` STREAM_READ_B_56E5E0 — was SWAT_FN_FN_56E5E0 - (int*) locals stack (tentative pattern)
- `0x56faa0` VEC_MATH_56FAA0 — was SWAT_FN_FN_56FAA0 - (float*) local_40 floats (tentative pattern)
- `0x56ff50` VEC_DOT_56FF50 — was SWAT_FN_FN_56FF50 - (float*, float*) dot product param2[1]*param1[1]+...

Address-order continuation: 3D renderer/stream layer - float matrix and vertex transforms (TRANSFORM_POINTS_56C880, VEC_DOT_56FF50, 800-float stack buffers), HDC text output (TEXT_OUT_56B470), surface/size management around PTR_DAT_006b0448, bitmap maps (MAP_INSERT_5699E0/56A910 family, the documented BST map unknowns now family-named), stream object area (STREAM_* at 0x56e1f0-0x56e5e0, field roles still tentative), and big bodies (PROCESS_BIG_564910, PROCESS_BIG_568CA0, PROCESS_BIG_56C2B0). Bare names, tentative pattern comments.

## Batch 3C-60 — 0x570000 block sweep (28 placeholders, Tier-2 REA-head names) - final FN_FN block

- `0x570270` INIT_TRANSFORM_570270 — was SWAT_FN_FN_570270 - (p*, p) copies 12 dwords to in_ECX+0x7c, local_60[24] floats (tentative pattern)
- `0x570410` INIT_TRANSFORM_B_570410 — was SWAT_FN_FN_570410 - copies [0xc..0x14] then matrix (tentative pattern)
- `0x570630` CTOR_570630 — was SWAT_FN_FN_570630 - 555bd0(1), [0x1a]=665a00, [0x20]=65e944, vptr 6659fc (tentative pattern)
- `0x5706e0` PROCESS_5706E0 — was SWAT_FN_FN_5706E0 - (int, p) 6248 units floats, 600-byte local (tentative pattern)
- `0x570da0` DIST_570DA0 — was SWAT_FN_FN_570DA0 - (float*) subtract [0x10..0x18], SQRT length (tentative pattern)
- `0x571040` SET_FLAG_571040 — was SWAT_FN_FN_571040 - [0xc]&0x8000, param, [0x70] loop (tentative pattern)
- `0x5710d0` COPY_FIELDS_5710D0 — was SWAT_FN_FN_5710D0 - (p*) copies param[0..] to [8..] (tentative pattern)
- `0x5712d0` HIT_TEST_5712D0 — was SWAT_FN_FN_5712D0 - [0xc]&1, [8]==2, bounds [0x38]/[0x44]/[0x3c] (tentative pattern)
- `0x5718b0` PROCESS_5718B0 — was SWAT_FN_FN_5718B0 - (int) 556070(param)==-1, 555d10, 56e580(this), [0x24] loop floats (tentative pattern)
- `0x571ad0` CREATE_OBJ_438_571AD0 — was SWAT_FN_FN_571AD0 - alloc 0x438 (tentative pattern)
- `0x571ba0` RELEASE_ARRAY_571BA0 — was SWAT_FN_FN_571BA0 - [0x6b] loop vcall(1) on [8] array (tentative pattern)
- `0x571c70` CLEAR_ARRAY_571C70 — was SWAT_FN_FN_571C70 - 555c80(1), [0x1ac] count, [0x434]=0, [0x20] loop (tentative pattern)
- `0x571cd0` PROCESS_571CD0 — was SWAT_FN_FN_571CD0 - (uint, float*, uint*) zeros param2[0..2], [0x434]=0, [0xc]/[8] (tentative pattern)
- `0x571e80` CREATE_OBJ_3C_571E80 — was SWAT_FN_FN_571E80 - alloc 0x3c (tentative pattern)
- `0x571f10` PROCESS_571F10 — was SWAT_FN_FN_571F10 - 6 params, [2]=0, [1]=0 (tentative pattern)
- `0x5726c0` CREATE_OBJ_188_5726C0 — was SWAT_FN_FN_5726C0 - alloc 0x188 (tentative pattern)
- `0x572750` CTOR_572750 — was SWAT_FN_FN_572750 - 7 params, vptr 665a2c, [2]/[1]=0, [4]=param1 (tentative pattern)
- `0x572d10` CREATE_OBJ_170_572D10 — was SWAT_FN_FN_572D10 - alloc 0x170 (tentative pattern)
- `0x572da0` CTOR_572DA0 — was SWAT_FN_FN_572DA0 - vptr 665a2c, [8]=param6 (tentative pattern)
- `0x573460` FREE_573460 — was SWAT_FN_FN_573460 - (int) [0x50], 62a4c7(iVar1,0x94,[iVar1-4],4031...) (tentative pattern)
- `0x573510` COPY_ARRAY_573510 — was SWAT_FN_FN_573510 - (int) [0x9c], 573700(local), [0x98] copy loop >>1 (tentative pattern)
- `0x573700` SET_SIZE_573700 — was SWAT_FN_FN_573700 - (p) [0x9c]=param, [0x94], 62a4c7(...,0x82,...) (tentative pattern)
- `0x573850` PROCESS_573850 — was SWAT_FN_FN_573850 - stack arrays, uStack_2b0, puStack_2ac (tentative pattern)
- `0x574200` DTOR_574200 — was SWAT_FN_FN_574200 - vcall+0xc, [0x20]/[0x1e] vcall+0x14, 555aa0 [0x1f]/[0x21]/[0x2a], 555c80(1), [0x2b] chain (tentative pattern)
- `0x5756d0` PROCESS_BIG_5756D0 — was SWAT_FN_FN_5756D0 - (int, int) 11810 units render pipeline body (tentative pattern)
- `0x5760d0` PROCESS_5760D0 — was SWAT_FN_FN_5760D0 - (float*, float*, p, float) (tentative pattern)
- `0x576580` PROCESS_576580 — was SWAT_FN_FN_576580 - (float*) 3306 units render pipeline (tentative pattern)
- `0x576de0` PROCESS_576DE0 — was SWAT_FN_FN_576DE0 - (uint, float*, p*) (tentative pattern)

Address-order continuation and final FN_FN block: transform matrix init/copy (0x570270/570410), distance and hit-test helpers (DIST_570DA0, HIT_TEST_5712D0), object factories and dtors (665a2c/6659fc families), array copy/free via 62a4c7, and render pipeline bodies including the documented unknowns 0x5756d0 (PROCESS_BIG_5756D0) and 0x576580 (PROCESS_576580) now shape-named. Bare names, tentative pattern comments.

## Batch 3C-61 — WRAP upgrades round 3 (77 -> bare WRAP_<target-stem>_<addr>)

- `0x4022a0` WRAP_ARRAY_CONSTRUCT_4022A0 — was WRAP_62A5A5_4022A0 - wraps SWAT_FN_ARRAY_CONSTRUCT (0x62a5a5)
- `0x4289b0` WRAP_TEXT_SET_4289B0 — was WRAP_460FA0_4289B0 - wraps SWAT_FN_TEXT_SET (0x460fa0)
- `0x4713a0` WRAP_RETURN1_4713A0 — was WRAP_4711D0_4713A0 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x4713e0` WRAP_RETURN1_4713E0 — was WRAP_4711D0_4713E0 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x4717d0` WRAP_RETURN1_4717D0 — was WRAP_4711D0_4717D0 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x471810` WRAP_RETURN1_471810 — was WRAP_4711D0_471810 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x472d30` WRAP_RETURN1_472D30 — was WRAP_4711D0_472D30 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x472d70` WRAP_RETURN1_472D70 — was WRAP_4711D0_472D70 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x474460` WRAP_RETURN1_474460 — was WRAP_4711D0_474460 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x4744a0` WRAP_RETURN1_4744A0 — was WRAP_4711D0_4744A0 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x474b00` WRAP_RETURN1_474B00 — was WRAP_4711D0_474B00 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x474b80` WRAP_RETURN1_474B80 — was WRAP_4711D0_474B80 - wraps SWAT_FN_RETURN1 (0x4711d0)
- `0x4da0f0` WRAP_ELEMENT_RESET_4DA0F0 — was WRAP_4BB220_4DA0F0 - wraps SWAT_FN_ELEMENT_RESET (0x4bb220)
- `0x536880` WRAP_REGISTER_CB_54BE60_536880 — was SWAT_FN_WRAP_54BE60_A - wraps SWAT_FN_REGISTER_CB_54BE60 (0x54be60)
- `0x5368c0` WRAP_REGISTER_CB_54BE60_5368C0 — was SWAT_FN_WRAP_54BE60_B - wraps SWAT_FN_REGISTER_CB_54BE60 (0x54be60)
- `0x536970` WRAP_UI_DISPATCH_POINT_536970 — was SWAT_FN_WRAP_425070_A - wraps SWAT_FN_UI_DISPATCH_POINT (0x425070)
- `0x536a10` WRAP_UI_DISPATCH_POINT_536A10 — was SWAT_FN_WRAP_425070_B - wraps SWAT_FN_UI_DISPATCH_POINT (0x425070)
- `0x53f850` WRAP_BASE_CTOR_536350_53F850 — was WRAP_536350_53F850 - wraps BASE_CTOR_536350 (0x536350)
- `0x54b690` WRAP_BASE_CTOR_536350_54B690 — was WRAP_536350_54B690 - wraps BASE_CTOR_536350 (0x536350)
- `0x54d920` WRAP_BASE_CTOR_536350_54D920 — was WRAP_536350_54D920 - wraps BASE_CTOR_536350 (0x536350)
- `0x54ed60` WRAP_BASE_CTOR_536350_54ED60 — was WRAP_536350_54ED60 - wraps BASE_CTOR_536350 (0x536350)
- `0x550fb0` WRAP_BASE_CTOR_536350_550FB0 — was WRAP_536350_550FB0 - wraps BASE_CTOR_536350 (0x536350)
- `0x554950` WRAP_BASE_CTOR_536350_554950 — was WRAP_536350_554950 - wraps BASE_CTOR_536350 (0x536350)
- `0x554e10` WRAP_BROADCAST_VCALL8_44E7F0_554E10 — was WRAP_44E7F0_554E10 - wraps BROADCAST_VCALL8_44E7F0 (0x44e7f0)
- `0x55db70` WRAP_DRAW_B_57C4F0_55DB70 — was SWAT_FN_WRAP_57C4F0 - wraps DRAW_B_57C4F0 (0x57c4f0)
- `0x55e360` WRAP_ALLOC_NODE_57CA10_55E360 — was SWAT_FN_WRAP_57CA10 - wraps ALLOC_NODE_57CA10 (0x57ca10)
- `0x55e890` WRAP_GATED_CALL_556070_562770_55E890 — was SWAT_FN_WRAP_562770_55E890 - wraps GATED_CALL_556070_562770 (0x562770)
- `0x55f410` WRAP_GATED_CALL_56B1F0_5684E0_55F410 — was SWAT_FN_WRAP_5684E0_55F410 - wraps GATED_CALL_56B1F0_5684E0 (0x5684e0)
- `0x55f440` WRAP_GATED_CALL_56B3C0_568540_55F440 — was SWAT_FN_WRAP_568540_55F440 - wraps GATED_CALL_56B3C0_568540 (0x568540)
- `0x55fc20` WRAP_EM_COPY_55FC20 — was WRAP_559200_55FC20 - wraps SWAT_FN_EM_COPY (0x559200)
- `0x55fe10` WRAP_HEAP_FN_5560A0_55FE10 — was SWAT_FN_WRAP_5560A0_B - wraps SWAT_FN_HEAP_FN_5560A0 (0x5560a0)
- `0x568770` WRAP_SURFACE_LOCK_56B160_568770 — was SWAT_FN_WRAP_56B160_568770 - wraps SWAT_FN_SURFACE_LOCK_56B160 (0x56b160)
- `0x568790` WRAP_SURFACE_UNLOCK_56B1C0_568790 — was SWAT_FN_WRAP_56B1C0_568790 - wraps SWAT_FN_SURFACE_UNLOCK_56B1C0 (0x56b1c0)
- `0x583a60` WRAP_HEAP_INIT_583A60 — was WRAP_555BD0_583A60 - wraps SWAT_FN_HEAP_INIT (0x555bd0)
- `0x583d90` WRAP_VEC_PUSH_BACK_583D90 — was WRAP_555D10_583D90 - wraps SWAT_FN_VEC_PUSH_BACK (0x555d10)
- `0x583db0` WRAP_M68_CONV_PTR_ARRAY_OPS_REMOVE_583DB0 — was WRAP_555F30_583DB0 - wraps SWAT_FN_M68_CONV_PTR_ARRAY_OPS_REMOVE (0x555f30)
- `0x5861e0` WRAP_REFRESH_DIMS_56B070_5861E0 — was WRAP_56B070_5861E0 - wraps SWAT_FN_REFRESH_DIMS_56B070 (0x56b070)
- `0x5a9110` WRAP_EM_ALLOC_5A9110 — was WRAP_555A50_5A9110 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5ad7b0` WRAP_EM_ALLOC_5AD7B0 — was WRAP_555A50_5AD7B0 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5adae0` WRAP_EM_ALLOC_5ADAE0 — was WRAP_555A50_5ADAE0 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5af340` WRAP_CRT_BEGIN_THREAD_62CF5A_5AF340 — was WRAP_62CF5A_5AF340 - wraps CRT_BEGIN_THREAD_62CF5A (0x62cf5a)
- `0x5b14b0` WRAP_RESOLVE_HOST_5B1650_5B14B0 — was WRAP_5B1650_5B14B0 - wraps RESOLVE_HOST_5B1650 (0x5b1650)
- `0x5b4170` WRAP_TIMER_DTOR_5B9B00_5B4170 — was WRAP_5B9B00_5B4170 - wraps SWAT_FN_TIMER_DTOR_5B9B00 (0x5b9b00)
- `0x5b7790` WRAP_CRIT_FN_5B7480_5B7790 — was WRAP_5B7480_5B7790 - wraps SWAT_FN_CRIT_FN_5B7480 (0x5b7480)
- `0x5bcd30` WRAP_TIMER_REMAINING_5B6C20_5BCD30 — was WRAP_5B6C20_5BCD30 - wraps SWAT_FN_TIMER_REMAINING_5B6C20 (0x5b6c20)
- `0x5c1dc0` WRAP_EM_ALLOC_5C1DC0 — was WRAP_555A50_5C1DC0 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5c2050` WRAP_EM_ALLOC_5C2050 — was WRAP_555A50_5C2050 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5c7c20` WRAP_EM_ALLOC_5C7C20 — was WRAP_555A50_5C7C20 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5cfb10` WRAP_EH_CTOR_654FE8_5CEA10_5CFB10 — was WRAP_5CEA10_5CFB10 - wraps EH_CTOR_654FE8_5CEA10 (0x5cea10)
- `0x5d43c0` WRAP_EM_ALLOC_5D43C0 — was WRAP_555A50_5D43C0 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5d4440` WRAP_EM_ALLOC_5D4440 — was WRAP_555A50_5D4440 - wraps SWAT_FN_EM_ALLOC (0x555a50)
- `0x5d4b60` WRAP_GATED_CALL_555A50_5D4AE0_5D4B60 — was WRAP_5D4AE0_5D4B60 - wraps GATED_CALL_555A50_5D4AE0 (0x5d4ae0)
- `0x5d56e0` WRAP_COMPARE_ARRAYS_5D5230_5D56E0 — was WRAP_5D5230_5D56E0 - wraps COMPARE_ARRAYS_5D5230 (0x5d5230)
- `0x5d7380` WRAP_SHIFT_RIGHT_5D5820_5D7380 — was SWAT_FN_WRAP_5D5820 - wraps SHIFT_RIGHT_5D5820 (0x5d5820)
- `0x5daf20` WRAP_MD5_TRANSFORM_5DAF40_5DAF20 — was SWAT_FN_WRAP_5DAF40 - wraps MD5_TRANSFORM_5DAF40 (0x5daf40)
- `0x5e1330` WRAP_TEXT_SET_5E1330 — was WRAP_460FA0_5E1330 - wraps SWAT_FN_TEXT_SET (0x460fa0)
- `0x5eb280` WRAP_REGISTER_ENTRIES_5EB280 — was WRAP_46C770_5EB280 - wraps SWAT_FN_REGISTER_ENTRIES (0x46c770)
- `0x5eb2b0` WRAP_FILE_PARSE_46C260_5EB2B0 — was WRAP_46C260_5EB2B0 - wraps SWAT_FN_FILE_PARSE_46C260 (0x46c260)
- `0x5ec310` WRAP_FWD_443CA0_B_5EC310 — was WRAP_42D650_5EC310 - wraps SWAT_FN_FWD_443CA0_B (0x42d650)
- `0x615350` WRAP_ENTITY_BASE_CTOR_TAIL_615350 — was WRAP_434140_615350 - wraps SWAT_FN_ENTITY_BASE_CTOR_TAIL (0x434140)
- `0x61a1f0` WRAP_DATATABLE_FIND_EX_61A1F0 — was WRAP_4024D0_61A1F0 - wraps SWAT_FN_DATATABLE_FIND_EX (0x4024d0)
- `0x629eba` WRAP_CRT_ATEXIT_62A776_629EBA — was SWAT_FN_WRAP_62A776_B - wraps SWAT_FN_CRT_ATEXIT_62A776 (0x62a776)
- `0x629f12` WRAP_RTLUNWIND_629F12 — was WRAP_639270_629F12 - wraps SWAT_FN_RTLUNWIND (0x639270)
- `0x629feb` WRAP_EH_DISPATCH_62E3F5_629FEB — was WRAP_62E3F5_629FEB - wraps EH_DISPATCH_62E3F5 (0x62e3f5)
- `0x62a8d5` WRAP_CRT_LEAVE_CRITICAL_SECTION_62A8D5 — was WRAP_631752_62A8D5 - wraps SWAT_FN_CRT_LEAVE_CRITICAL_SECTION (0x631752)
- `0x62aafd` WRAP_CRT_LOCAL_UNWIND2_62AAFD — was WRAP_62A1FA_62AAFD - wraps SWAT_FN_CRT_LOCAL_UNWIND2 (0x62a1fa)
- `0x62bc9b` WRAP_CRT_ASYNC_CALL_62BC6A_62BC9B — was WRAP_62BC6A_62BC9B - wraps CRT_ASYNC_CALL_62BC6A (0x62bc6a)
- `0x62d1c5` WRAP_CRT_LEAVE_CRITICAL_SECTION_62D1C5 — was WRAP_631752_62D1C5 - wraps SWAT_FN_CRT_LEAVE_CRITICAL_SECTION (0x631752)
- `0x62d4b7` WRAP_CRT_EXCEPTION_STR_CTOR_62D892_62D4B7 — was WRAP_62D892_62D4B7 - wraps CRT_EXCEPTION_STR_CTOR_62D892 (0x62d892)
- `0x62dbd6` WRAP_TIME_NORM_62DBE4_62DBD6 — was WRAP_62DBE4_62DBD6 - wraps TIME_NORM_62DBE4 (0x62dbe4)
- `0x62f828` WRAP_CRT_LEAVE_CRITICAL_SECTION_62F828 — was WRAP_631752_62F828 - wraps SWAT_FN_CRT_LEAVE_CRITICAL_SECTION (0x631752)
- `0x631fdb` WRAP_FILE_FLUSH_631782_631FDB — was WRAP_631782_631FDB - wraps FILE_FLUSH_631782 (0x631782)
- `0x636314` WRAP_LD_TO_DOUBLE_6361A8_636314 — was WRAP_6361A8_636314 - wraps LD_TO_DOUBLE_6361A8 (0x6361a8)
- `0x63632a` WRAP_LD_TO_DOUBLE_6361A8_63632A — was WRAP_6361A8_63632A - wraps LD_TO_DOUBLE_6361A8 (0x6361a8)
- `0x636340` WRAP_FMT_FLOAT_CORE_63639A_636340 — was WRAP_63639A_636340 - wraps FMT_FLOAT_CORE_63639A (0x63639a)
- `0x63636d` WRAP_FMT_FLOAT_CORE_63639A_63636D — was WRAP_63639A_63636D - wraps FMT_FLOAT_CORE_63639A (0x63639a)
- `0x6369b4` WRAP_POSIX_FLAGS_6369FF_6369B4 — was WRAP_6369FF_6369B4 - wraps POSIX_FLAGS_6369FF (0x6369ff)

Mechanical upgrade of WRAP_<target-ADDR>_<addr> names whose target now has a descriptive registry name: the hex target is replaced by the target's name stem. Skipped: self-wraps, chained wraps (target still WRAP_), targets still shape-named, and names referenced by aliases.

## Batch GAP-1 — gap-code sweep: small wrapper stubs

- `0x005cb0f0` RETCONST_18704_005CB0F0 — returns constant 0x18704
- `0x005cebf0` WRAP_LOCKED_CLEAR_5B6840_005CEBF0 — thin wrapper of LOCKED_CLEAR_5B6840
- `0x005d0ad0` WRAP_CRT_ATEXIT_62A776_005D0AD0 — thin wrapper of CRT_ATEXIT_62A776
- `0x005d4870` WRAP_CRT_ATEXIT_62A776_005D4870 — thin wrapper of CRT_ATEXIT_62A776
- `0x005dc130` WRAP_CRT_ATEXIT_62A776_005DC130 — thin wrapper of CRT_ATEXIT_62A776
- `0x005de4b0` WRAP_ARRAY_DESTROY_005DE4B0 — thin wrapper of ARRAY_DESTROY
- `0x005e2cc0` WRAP_VCALL2C_6229C0_005E2CC0 — thin wrapper of VCALL2C_6229C0
- `0x005e3290` WRAP_WHEEL_NET_FIELD_DIRTY_005E3290 — thin wrapper of WHEEL_NET_FIELD_DIRTY
- `0x005e8620` WRAP_PROCESS_622B80_005E8620 — thin wrapper of PROCESS_622B80
- `0x005e8730` WRAP_PROCESS_623C00_005E8730 — thin wrapper of PROCESS_623C00
- `0x005eac20` WRAP_WORLD_TRACE_B_005EAC20 — thin wrapper of WORLD_TRACE_B
- `0x005ed880` WRAP_ARRAY_DESTROY_005ED880 — thin wrapper of ARRAY_DESTROY
- `0x005eff00` WRAP_TRACE_DISPATCH_005EFF00 — thin wrapper of TRACE_DISPATCH
- `0x005f32c0` WRAP_WHEEL_NET_FIELD_DIRTY_005F32C0 — thin wrapper of WHEEL_NET_FIELD_DIRTY
- `0x006014e0` WRAP_PROCESS_5F0130_006014E0 — thin wrapper of PROCESS_5F0130
- `0x006016f0` WRAP_ARRAY_DESTROY_006016F0 — thin wrapper of ARRAY_DESTROY
- `0x00603e50` WRAP_WHEEL_NET_FIELD_DIRTY_00603E50 — thin wrapper of WHEEL_NET_FIELD_DIRTY
- `0x00606500` WRAP_WHEEL_NET_FIELD_DIRTY_00606500 — thin wrapper of WHEEL_NET_FIELD_DIRTY
- `0x0060ae40` WRAP_PROCESS_VEC_609E80_0060AE40 — thin wrapper of PROCESS_VEC_609E80
- `0x0060b070` WRAP_SET_PARAMS_60A6C0_0060B070 — thin wrapper of SET_PARAMS_60A6C0
- `0x006153d0` WRAP_CRT_SPRINTF_006153D0 — thin wrapper of CRT_SPRINTF
- `0x006212c0` WRAP_CRT_SPRINTF_006212C0 — thin wrapper of CRT_SPRINTF
- `0x00629e84` WRAP_REGISTER_403300_629EAE_00629E84 — thin wrapper of REGISTER_403300_629EAE
- `0x0062ae04` WRAP_FLOAT_MOD_63307C_0062AE04 — thin wrapper of FLOAT_MOD_63307C
- `0x00639c60` WRAP_EM_FREE_00639C60 — thin wrapper of EM_FREE
- `0x00659400` WRAP_EM_FREE_00659400 — thin wrapper of EM_FREE

Auto-derived from the 197-function gap triage (rizin size pass); only unambiguous single-pattern functions.

## Patterns worth remembering

- **Data-section loader idiom** (0x4015a0 / 0x4018b0 / 0x401a60): line
  reader + BST-of-8-byte-nodes key lookup + per-section token-count
  validation, error via out-param string pointer, return 1 on failure /
  0 on `}` terminator. Expect many more instances across the exe for other
  data files (weapons, characters, etc.) â€” same shape, different section
  name in the error string.
- `DAT_006c0d28` = shared empty-string sentinel used when a text pointer
  is null (candidate: SWAT_STR_EMPTY).
- `FUN_00559330` = buffered line reader used by the section parsers.

## Batch 3C-5 â€” UI widget constructor and destructor family

Class factory `0x526a50` maps the class tags `button`, `progress`, `text`,
`edittext`, `textbutton`, `container`, `pulldownmenu`, and `togglebutton` to
these widget constructors/initializers. The composed button/text subclasses
confirm base relationships, and final vptrs distinguish each derived widget.
`0x534c10` was incorrectly labeled as a constructor; its cleanup behavior and
incoming destructor calls establish it as the shared UI widget base destructor.
Progress deleting destructor `0x5389a0` honors the delete flag before freeing,
while `0x5389c0` installs the progress vptr and chains to the base destructor.
See `notes/re/ui/ui-widget-constructor-family.md` for the full class-to-address table,
vptrs, and field/call details.

## Batch 3C-6 â€” control menu and command family

Read `[0x4b4360, 0x4bb000)` as a mixed UI/control region. Named the explicit
Show/Options menu handler, primary/tactical loadout item refresh paths, shoes
entry path, ControlDataTable-backed controller lifecycle and dispatch methods,
MenuSprite constructor/destructor pair, timed animation step, scroll control
builders, and equipment action state switch. Several vptr-based control
constructors remain generic until their table records and virtual slots identify
the concrete control types. Full behavior notes and the next caller/vtable
reads are in `notes/re/ui/control-menu-command-family.md`.

## Batch 3C-50 - 0x400000-0x4e0000 straggler sweep (89 placeholders, Tier-2 REA-head names)

- `0x4023b0` CREATE_OBJ_38_4023B0 - was SWAT_FN_FN_4023B0 - alloc 0x38, vptr 65d3b4, [3]=65d3f4 (tentative pattern)
- `0x409f10` CREATE_OBJ_3C_409F10 - was SWAT_FN_FN_409F10 - alloc 0x3c, vptr 65d3b4, [3]=65d5c4 (tentative pattern)
- `0x40e740` CREATE_OBJ_68_40E740 - was SWAT_FN_FN_40E740 - alloc 0x68, vptr 65d3b4, [3]=65d70c (tentative pattern)
- `0x411e30` CREATE_OBJ_38_B_411E30 - was SWAT_FN_FN_411E30 - alloc 0x38, vptr 65d3b4, [3]=65d820 (tentative pattern)
- `0x411ff0` PROCESS_BIG_411FF0 - was SWAT_FN_FN_411FF0 - (param, int) 4875 units, 3000-char buffer (tentative pattern)
- `0x413ce0` PROCESS_POINT_413CE0 - was SWAT_FN_FN_413CE0 - (POINT*) RECT fields [0xd]/[0xe]/[0xf], PtInRect-ish (tentative pattern)
- `0x4165e0` PROCESS_4165E0 - was SWAT_FN_FN_4165E0 - [0x24], [0x6c]/[0x68] loop 431f40 (tentative pattern)
- `0x416680` PROCESS_CHAR_416680 - was SWAT_FN_FN_416680 - IsCharAlphaNumericA, 62b99e, [0x21]=1 (tentative pattern)
- `0x416730` PROCESS_KEY_416730 - was SWAT_FN_FN_416730 - switch param 8 (backspace) string edit [0x60]/[0x68] (tentative pattern)
- `0x41c320` PROCESS_41C320 - was SWAT_FN_FN_41C320 - Client %d: Receiving initial upd, DAT_6c0ddc+0x770/0x4d8, vcall+0x40 (tentative pattern)
- `0x41c400` PROCESS_41C400 - was SWAT_FN_FN_41C400 - vcall+0x40, 44f0d0, [0xc148]/[0xc128] (tentative pattern)
- `0x41c500` PROCESS_41C500 - was SWAT_FN_FN_41C500 - param_1[2] == -0x215/-0x218, 472780(this+0x8c), 42c160 (tentative pattern)
- `0x41f480` PROCESS_41F480 - was SWAT_FN_FN_41F480 - Server: Client %d started, 42c360, 44ec50 (tentative pattern)
- `0x421750` PROCESS_KEY_B_421750 - was SWAT_FN_FN_421750 - switch 8, [0x82c] count, IsCharAlphaNumericA (tentative pattern)
- `0x422380` PROCESS_422380 - was SWAT_FN_FN_422380 - char* param, DAT_6c0ddc+0x4f4 (tentative pattern)
- `0x422650` CREATE_OBJ_1C_422650 - was SWAT_FN_FN_422650 - alloc 0x1c, DAT_6c0ddc (tentative pattern)
- `0x423600` PROCESS_CMD_423600 - was SWAT_FN_FN_423600 - +/- prefix, DAT_6c0ddc+0x4d4, [0x738] ushort chain (tentative pattern)
- `0x424cf0` PROCESS_STRING_424CF0 - was SWAT_FN_FN_424CF0 - param empty -> 421e50; strcmp DAT_698c3c/698c40; DAT_6c4038 (tentative pattern)
- `0x425640` CREATE_OBJ_54_425640 - was SWAT_FN_FN_425640 - alloc 0x54, vptr 65d3b4, [3]=65e478 (tentative pattern)
- `0x425ac0` PROCESS_HUGE_425AC0 - was SWAT_FN_FN_425AC0 - huge process 15374 units (tentative pattern)
- `0x427e80` PROCESS_427E80 - was SWAT_FN_FN_427E80 - (p, p, int*, p) 3000-char stack, lpString1 (tentative pattern)
- `0x4280a0` PROCESS_BIG_4280A0 - was SWAT_FN_FN_4280A0 - (p, int*, int*) 6808 units (tentative pattern)
- `0x42b140` CREATE_OBJ_38_42B140 - was SWAT_FN_FN_42B140 - alloc 0x38, [3]=65e4d8 (tentative pattern)
- `0x42b400` PROCESS_BIG_42B400 - was SWAT_FN_FN_42B400 - (p, int) 4926 units (tentative pattern)
- `0x42c530` CREATE_OBJ_38_42C530 - was SWAT_FN_FN_42C530 - alloc 0x38, [3]=65e500 (tentative pattern)
- `0x42c7a0` PROCESS_BIG_42C7A0 - was SWAT_FN_FN_42C7A0 - (p, int) 4924 units (tentative pattern)
- `0x42d0b0` DTOR_65E4E4_42D0B0 - was SWAT_FN_FN_42D0B0 - vptr 65e4e4, [8]=65e4f8, 555c80/555c50, 555aa0([4]) (tentative pattern)
- `0x43f250` PROCESS_43F250 - was SWAT_FN_FN_43F250 - (int, int, byte*) [0xc40] loop over [0xc3c] entries, [0x80] byte string (tentative pattern)
- `0x43fb90` DTOR_43FB90 - was SWAT_FN_FN_43FB90 - 460f90 chain x5 (tentative pattern)
- `0x44e080` PROCESS_44E080 - was SWAT_FN_FN_44E080 - (p, p, int*) 3892 units, ushort, 300-byte strings (tentative pattern)
- `0x44e350` PROCESS_44E350 - was SWAT_FN_FN_44E350 - 559330(param, 3000-char buf, 3000, param2) loop parse (tentative pattern)
- `0x44e930` LOCKED_APPEND_44E930 - was SWAT_FN_FN_44E930 - EnterCriticalSection(this+4), param (tentative pattern)
- `0x44eab0` LOCKED_CLEAR_44EAB0 - was SWAT_FN_FN_44EAB0 - EnterCriticalSection(this+4) loop (tentative pattern)
- `0x44ec90` PROCESS_44EC90 - was SWAT_FN_FN_44EC90 - (int, p, uint, p, uint, int) [0x14]=1, [0x18]=[8] (tentative pattern)
- `0x44efc0` PROCESS_44EFC0 - was SWAT_FN_FN_44EFC0 - (x4, int) 472610(param_2), [8] loop (tentative pattern)
- `0x453eb0` PROCESS_453EB0 - was SWAT_FN_FN_453EB0 - [0xb10], 455d10(param) ushort, [0x14] (tentative pattern)
- `0x465800` CREATE_OBJ_7C_465800 - was SWAT_FN_FN_465800 - alloc 0x7c (tentative pattern)
- `0x46ae50` PROCESS_VEC_46AE50 - was SWAT_FN_FN_46AE50 - (int, p, p, int, float, float) float locals (tentative pattern)
- `0x471a00` PROCESS_TIME_471A00 - was SWAT_FN_FN_471A00 - [0x10]/[0x28], [0x1c] vs DAT_6b044c-[0x20], __ftol (tentative pattern)
- `0x4847b0` DTOR_4847B0 - was SWAT_FN_FN_4847B0 - 460f90 chain + string [8] release (tentative pattern)
- `0x493330` PROCESS_493330 - was SWAT_FN_FN_493330 - vcall+0x54, DAT_6c0ddc+0x4d4 [0xc138], 506b50([0x42]) (tentative pattern)
- `0x495100` PROCESS_KEY_C_495100 - was SWAT_FN_FN_495100 - [0x24], switch param 0xa-0xd, flags [0x4c] (tentative pattern)
- `0x4990f0` PROCESS_4990F0 - was SWAT_FN_FN_4990F0 - [0x24], [0x38] count, [0x34] array, [0x40]==0x10 (tentative pattern)
- `0x49a550` PROCESS_49A550 - was SWAT_FN_FN_49A550 - 4918d0, [9], 5e9cc0/5e9d80, [0x21]+1 *10, [0x44]=time (tentative pattern)
- `0x49c5c0` PROCESS_KEY_D_49C5C0 - was SWAT_FN_FN_49C5C0 - [9]==0 && param==0x2a (*), [0xdf0] 3/4, [0x76] (tentative pattern)
- `0x49ca40` PROCESS_CHAR_49CA40 - was SWAT_FN_FN_49CA40 - IsCharAlphaNumericA, 62b99e, in_ECX+0x65 loop (tentative pattern)
- `0x49cb00` PROCESS_49CB00 - was SWAT_FN_FN_49CB00 - [0x24], 460fa0(this+0x194+[0x204]), 4915f0, [0x218]+0.5 vs time, [0x21c] toggle (tentative pattern)
- `0x4a04d0` PROCESS_BIG_4A04D0 - was SWAT_FN_FN_4A04D0 - (int, int, p) 13180 units (tentative pattern)
- `0x4a0f90` PROCESS_4A0F90 - was SWAT_FN_FN_4A0F90 - [0x24]=1, [0x30] chain (tentative pattern)
- `0x4a1fc0` CREATE_OBJ_44_4A1FC0 - was SWAT_FN_FN_4A1FC0 - alloc 0x44, vptr 65d3b4, [3]=661378 (tentative pattern)
- `0x4a2d40` PROCESS_4A2D40 - was SWAT_FN_FN_4A2D40 - (p, int) 4172 units, 300/3000 buffers (tentative pattern)
- `0x4a5c50` PROCESS_4A5C50 - was SWAT_FN_FN_4A5C50 - [0x2c], [0xc] ushort chain [0x14]*8, [0x28] array (tentative pattern)
- `0x4a6b40` PARSE_4A6B40 - was SWAT_FN_FN_4A6B40 - 62a7b7 5-field format 006a49c8, 300-byte fields (tentative pattern)
- `0x4a6cf0` PARSE_B_4A6CF0 - was SWAT_FN_FN_4A6CF0 - same format different field order (tentative pattern)
- `0x4a6e80` PARSE_C_4A6E80 - was SWAT_FN_FN_4A6E80 - 8-field format 006a49d8 (tentative pattern)
- `0x4a7060` PARSE_D_4A7060 - was SWAT_FN_FN_4A7060 - 4-field format 0069a8e0 (tentative pattern)
- `0x4a7200` PARSE_E_4A7200 - was SWAT_FN_FN_4A7200 - format 006a49c8 field order (tentative pattern)
- `0x4a7390` PARSE_F_4A7390 - was SWAT_FN_FN_4A7390 - format 006a49c8 (tentative pattern)
- `0x4a7580` PARSE_BIG_4A7580 - was SWAT_FN_FN_4A7580 - 10x300-byte locals (tentative pattern)
- `0x4a77d0` PARSE_BIG_B_4A77D0 - was SWAT_FN_FN_4A77D0 - 11x300-byte locals (tentative pattern)
- `0x4a7a10` PARSE_BIG_C_4A7A10 - was SWAT_FN_FN_4A7A10 - twin of PARSE_BIG_4A7580 (tentative pattern)
- `0x4a7c60` PARSE_BIG_D_4A7C60 - was SWAT_FN_FN_4A7C60 - twin of PARSE_BIG_B_4A77D0 (tentative pattern)
- `0x4a8250` PARSE_FLOAT_4A8250 - was SWAT_FN_FN_4A8250 - 9x300-byte locals, float10 (tentative pattern)
- `0x4ae290` PROCESS_BIG_4AE290 - was SWAT_FN_FN_4AE290 - (p, int) 7613 units (tentative pattern)
- `0x4b66a0` PROCESS_4B66A0 - was SWAT_FN_FN_4B66A0 - (int, int) many locals (tentative pattern)
- `0x4b7320` PROCESS_B_4B7320 - was SWAT_FN_FN_4B7320 - twin with locals (tentative pattern)
- `0x4b8180` PROCESS_4B8180 - was SWAT_FN_FN_4B8180 - unreachable blocks, string ptr (tentative pattern)
- `0x4b8300` PROCESS_4B8300 - was SWAT_FN_FN_4B8300 - (p, int) switch [param2+8] (tentative pattern)
- `0x4b8780` PROCESS_4B8780 - was SWAT_FN_FN_4B8780 - [0x24]==0, 4a8790(local, this+100, this+0x68) (tentative pattern)
- `0x4b89e0` PROCESS_BIG_4B89E0 - was SWAT_FN_FN_4B89E0 - (int) 6342 units (tentative pattern)
- `0x4b9980` PROCESS_4B9980 - was SWAT_FN_FN_4B9980 - (p, int) [param2+8]==5, 4aa710 (tentative pattern)
- `0x4c8b00` INIT_4C8B00 - was SWAT_FN_FN_4C8B00 - zero u16 fields (tentative pattern)
- `0x4d7f90` PROCESS_4D7F90 - was SWAT_FN_FN_4D7F90 - (int*, int, 3x p) [0xc] short count, [8] entries *0x48, param*param (tentative pattern)
- `0x4d8970` PROCESS_4D8970 - was SWAT_FN_FN_4D8970 - 7 params, floats (tentative pattern)
- `0x4d8d40` PROCESS_4D8D40 - was SWAT_FN_FN_4D8D40 - 7 params twin (tentative pattern)
- `0x4d9020` PROCESS_4D9020 - was SWAT_FN_FN_4D9020 - 8 params (tentative pattern)
- `0x4d9820` INIT_4D9820 - was SWAT_FN_FN_4D9820 - 4d99a0, 4d9f60, [0x15b]=0, [0x158..0x15a]=9999999, 45c7c0 (tentative pattern)
- `0x4d99a0` INIT_4D99A0 - was SWAT_FN_FN_4D99A0 - fields = 9999999 sentinel (tentative pattern)
- `0x4d9e00` DTOR_4D9E00 - was SWAT_FN_FN_4D9E00 - 4e66c0, 555aa0([0x1c0]), 504360, 62a4c7(this+0x1c4,0xc,0x19,thunk_503ca0) (tentative pattern)
- `0x4da190` DTOR_4DA190 - was SWAT_FN_FN_4DA190 - 555aa0 [0x420]/[0x424]... (tentative pattern)
- `0x4da3b0` DTOR_4DA3B0 - was SWAT_FN_FN_4DA3B0 - vptr 65d56c at [0x534], 555aa0 fields (tentative pattern)
- `0x4da570` INIT_4DA570 - was SWAT_FN_FN_4DA570 - sentinel fields 9999999 twin (tentative pattern)
- `0x4daa30` INIT_4DAA30 - was SWAT_FN_FN_4DAA30 - 4d99a0, 45c7c0 x3, [0x145]=662d00, 4d9fa0 (tentative pattern)
- `0x4db230` DTOR_662AF8_4DB230 - was SWAT_FN_FN_4DB230 - vptr 662af8, DAT_6c988c fields release (tentative pattern)
- `0x4dc2e0` INIT_4DC2E0 - was SWAT_FN_FN_4DC2E0 - 41e1a0, [0x48c0]=0, 4307e0(&DAT_696...) (tentative pattern)
- `0x4dc4f0` INIT_4DC4F0 - was SWAT_FN_FN_4DC4F0 - 472530, [0x1519c]=0, 4307e0(&DAT_6965b8) loop (tentative pattern)
- `0x4dd4b0` PROCESS_4DD4B0 - was SWAT_FN_FN_4DD4B0 - GetTickCount, 4727b0, [0x48c0] loop entries *0x688, 9999999 checks (tentative pattern)
- `0x4dd760` PROCESS_4DD760 - was SWAT_FN_FN_4DD760 - DAT_6c0ddc+0x200, locals (tentative pattern)
- `0x4dffa0` PROCESS_4DFFA0 - was SWAT_FN_FN_4DFFA0 - (p, uint, uint, p) 42daa0(param3), 443ca0 (tentative pattern)


## Audio/CMP batch (2026-12-24, see notes/re/audio/cmp-sound.md)

- `0x57a1b0` SWAT_FN_CMP_TABLES_BUILD - builds CMP code->delta + inverse tables (0xffff/0xfff) at engine+0x3a8
- `0x57d240` SWAT_FN_SOUND_STREAM_OPEN - opens sound stream by name (.cmp, then .wav, then default.wav)
- `0x57c800` SWAT_FN_SOUND_HEADER_LOAD - soundres vtable+4: CMP DNSE header or WAV RIFF/fmt/data parse (not in Ghidra inventory)
- `0x56b5d0` SWAT_FN_RESOURCE_CTOR_STREAM - stream-resource base ctor (name/id/refcount/filemgr)
- `0x56b630` SWAT_FN_RESOURCE_MARK_OPEN - open-state=1 + filemgr bind
- `0x56b650` SWAT_FN_RESOURCE_UNOPEN - state=0 when refcount hits 0
- `0x568250` SWAT_FN_SOUND_CLOSE - soundres close/release stream
- `0x5574f0` SWAT_FN_SOUND_NOT_FOUND - '%s: %s -- not found' report
- `0x556df0` SWAT_FN_SOUND_HEADER_FAIL - header-fail report via file manager
- `0x57caf0` SWAT_FN_SOUND_ACQUIRE_STREAM - voice stream acquire (<2s decode-all / WAV raw / CMP streaming)
- `0x57ce70` SWAT_FN_SOUND_DECODE_SHORT - decode short sound fully to memory + overlap-add tail
- `0x57ca10` SWAT_FN_SOUND_STREAM_SETUP - lazy streaming setup, cached adapter seek
- `0x57ce40` SWAT_FN_SOUND_DECODE_INIT - CMP decode init (delta=inverse[max], code length 8)
- `0x59a5a0` SWAT_FN_SOUND_DECODE_READ - CMP bitstream decode-read (sign bit, zero-code escape length, delta tables)
- `0x59a570` SWAT_FN_STREAM_ATTACH_SEEK - stream wrapper attach + seek
- `0x55d0f0` SWAT_FN_DSOUND_INIT - DirectSoundCreate + primary buffer 22050Hz stereo, tables build
- vtables: SWAT_VT_STREAM_RESOURCE_BASE 0x65e924, SWAT_VT_SOUNDRES 0x665be4, SWAT_VT_MOVIE_RESOURCE 0x665bc4, SWAT_VT_CMP_DECODE_STREAM 0x665c08, SWAT_VT_MEMORY_STREAM 0x65d7d8

## GSM/GSA model batch (2026-12-24, see notes/re/models/gsm-models.md)

- `0x5779d0` SWAT_FN_GSM_LOAD - GSkinMesh loader (magic alt/GSM, version 0x403-0x405, 14 sections into model object)
- `0x559ab0` SWAT_FN_GSA_LOAD - GSkinAnimation loader (version 0x401-0x402, skeleton count only, animated-bone map, frames)
- `0x573850` SWAT_FN_GSM_SKELETON_PARSE - shared skeleton+bones parse (0x82 skeletons, 0x94 bones)
- `0x5732d0` SWAT_FN_SKELETON_RESOURCE_CTOR - 0xa0 skeleton holder ctor (vptr 0x665a80)
- `0x5874f0` SWAT_FN_GSM_MATERIAL_PARSE - material parse (first map only kept, RGBx255 packed +0x2c)
- `0x5772d0` SWAT_FN_GSM_GRIP_PARSE - grip/gripper parse (name, 12 floats, bone id)
- `0x559e70` SWAT_FN_GSA_FRAME_PARSE - GSA frame parse (origin/root/bone quats/events)
- `0x5873c0` SWAT_FN_MATRIX_FROM_POS_QUAT - bone matrix compose from pos+quat
- `0x577860` SWAT_FN_GSM_GROUP_CMP - triangle-group qsort comparator
- magics: SWAT_G_GSM_MAGIC_ALT 0x665af8, SWAT_G_GSM_MAGIC 0x665b08, SWAT_G_GSA_MAGIC 0x665760; SWAT_G_SKIN_MATERIALS_PTR 0x6f83ac; SWAT_VT_SKELETON_RESOURCE 0x665a80
