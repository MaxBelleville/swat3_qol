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
