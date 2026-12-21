# swat.exe gap inventory (pass 2)

Rescan of `swat-named113.rzdb` (rizin `aflj` over the whole binary), last run after
batch 111. Re-run with `tools/sweep_plan.py plan <rzdb> <swat.exe> <start> <end>`;
a full-binary rescan means `0x401000 0x65d000`.

## Summary

| Category | Count | Meaning |
|---|---|---|
| True gaps (unnamed, non-library functions) | **0** | every function rizin knows carries a name |
| Fragments (`SWAT_FN_FRAG_*`) | 12 | named, but REA refuses to decompile them |
| Merged-blob markers (`SWAT_FN_BIG_*`, blob comments) | 23 | one rizin function spanning many merged functions |
| Library functions (`flirt.*` / `sym.imp.*`) | many | left with rizin's own names on purpose |

## Fragments (`SWAT_FN_FRAG_*`)

Resolved in batch 115: REA `resolve_containing_procedure` returns
`not_in_procedure` for all 12 and incoming references are empty - Ghidra never
disassembled these bytes. Rizin disassembly shows real code reachable only via
EH/unwind or vtable paths. Classifications (from rizin `pd`):

| Address | Classification |
|---|---|
| `0x56adf0` | game fn: `[+0x14]` load helper, EM_ALLOC/EM_FREE, ret 4 |
| `0x583dd0` | game fn: 0x18-record builder + VEC_PUSH_BACK, ret 8 |
| `0x62c844` | CRT: `push 1; call 0x62c84d; ret` |
| `0x62e7e8` | CRT EH filter (`cmp 0xe06d7363`) |
| `0x62e994` | CRT EH filter (`0xe06d7363` + throw-info `0x19930520`) |
| `0x632670` | CRT float helper core (`fld xword`, exp mask) |
| `0x632c26` | CRT wrapper storing x87 regs -> `0x632670` |
| `0x632c39` | CRT wrapper, swapped store order -> `0x632670` |
| `0x63312e` | CRT fragment (status-word `0x700` test) |
| `0x633334` | CRT float-to-int fragment (exp test `0x7fff0000`) |
| `0x63477e` | CRT fabs/compare fragment |
| `0x6347c1` | CRT `frndint` rounding fragment |

Pass 3 (naming) can refine the two game functions properly; the CRT fragments
are library internals.

## Merged-blob markers

Rizin analysis merged a whole region into a single function; REA returns one
giant pseudocode body (or nothing). They are registered as markers only. If we
ever want them split, the work is done in Ghidra by re-defining function
boundaries inside the blob, not by REA.

| Address | Size note |
|---|---|
| `0x474710` | 1 MB span |
| `0x497390` | 27.5k units |
| `0x4a8790` | 36k units |
| `0x4aba80` | 19.5k units |
| `0x4ae900` | 39.6k units |
| `0x4c39e0` | 39.2k units |
| `0x4e3a10` | 14k units |
| `0x4e4f00` | 16.5k units |
| `0x4eb0b0` | 15.1k units |
| `0x4f39d0` | 18.8k units |
| `0x4f8330` | 14.9k units |
| `0x505620` | 15.7k units |
| `0x50a710` | 14.8k units |
| `0x527140` | 26.4k units |
| `0x53c800` | 20.7k units |
| `0x55c350` | 15.9k units |
| `0x561c60` | 21.1k units |
| `0x56a000` | 18.7k units |
| `0x5779d0` | 22.7k units |
| `0x581290` | 17.3k units |
| `0x59b790` | 18.2k units |
| `0x5a54a0` | 14.7k units |
| `0x40bee0` | 65.2k units |

Giant analysis artifacts that are not real functions (kept as markers, never
decompiled as functions): `0x4306e0` (spans 1.9 MB), `0x4312e0` (spans 262 KB).

Blob triage 2026-12-21 (Ghidra `procedure_info` on the 23 markers): the
"blob" label is a Rizin-side artifact for almost all of them. Ghidra has
normal functions with plausible extents - 2 to 8.4 KB and 17 to 467 blocks
for 20 of them (e.g. `0x497390` 5,659 B/251 blocks, `0x40bee0` 8,411 B/467
blocks) - and `0x474710` is 13 B/3 blocks in Ghidra (the 1 MB span was
Rizin's). Only `0x5280A0` is a genuine giant (48,532 B, 2,135 blocks).
`0x4E4F00` and `0x4F39D0` were already rechecked as single functions. So no
split work is queued: the remaining task is reading the big functions, not
repairing boundaries.

## Unmapped code (discovered after the first pass)

The "0 true gaps" claim above only covered functions rizin already listed. A
coverage subtraction over `.text` (function ranges removed from the section)
found 4088 uncovered ranges / 742 KB, of which 1187 ranges >= 32 bytes were
tested by attempting function creation (`af @ start`):

- **276 new well-formed functions**, **51344 bytes** of previously unmapped code.
- Full list: `notes/process/gap-code-candidates.json` (addr + size).
- Many other ranges are data tables/jump tables/RTTI (e.g. the 128 KB block at
  `0x639c60-0x6593ea` before `.rdata`), not code.

These 276 functions need the normal sweep treatment (create in project, REA,
name) - the "gap-code pass" of pass 2.

## What is NOT in this list

- Unnamed functions inside already-swept ranges: none remain (was 70 before
  batch 101, all named since).
- The 0x6000 tail `0x657000-0x65d000`: 2 functions, both named.
- Empty windows (`0x647000-0x657000`): no functions at all.

## Gap-code pass status (2026-12-21, REA)

- 276 candidates. 70 are already resolved in the registry (66 hash
  duplicates, 4 exception-handler stubs).
- Byte classification of all candidates against `swat_original.exe` (same
  `_classify` rules as `sweep_plan`): 78 constant-return getters, 1 thunk,
  **197 non-trivial functions** - and all 197 have unique bodies (no
  duplicates among themselves).
- Most of the 206 uncreated candidates are not functions in the `.rzdb` yet;
  they need `af @ addr` in a project copy before the normal sweep/record.
- First REA chunk (0x5CB0F0..0x5CEBF0): the 0x5Cxxxx entries are packet
  handler stubs returning ids (0xB, 0xC, 0x10, 0x11, 0x14, 0x16, 0x22, 0x23,
  0x2C, 0x2E, 0x33) or the reject code 0x18704; a few are real handlers
  (0x5CC7B0, 0x5CD7D0 list teardown, 0x5CDA30, 0x5CEBF0).
- Continuation: decompile the remaining unique functions in chunks of ~16,
  classify them by the returned constant / callee family, then register a
  names JSON and continue the `.rzdb` chain.
- Rizin triage of the 197 (one project load, `af` + `afl` on a scratch copy,
  195 parsed): size min 1, median 102, p90 525, max 7,164 bytes. Buckets:
  <=16: 17, 17-64: 60, 65-256: 71, 257-1024: 38, >1024: 9. So the batch is
  not all stubs - the ~47 functions over 256 bytes are the ones that deserve
  Ghidra/REA attention; the rest can be named by pattern.
- Note: `afl` columns are `addr blocks size` (not addr/size/blocks).
