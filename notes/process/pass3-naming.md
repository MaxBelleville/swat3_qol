# Pass 3: naming refinement

Pass 3 replaces placeholder names (`SWAT_FN_FN_<ADDR>` and other
address-derived guesses from passes 1-2) with descriptive names, working
**by call-graph centrality**: most-referenced functions first, because naming a
hub makes every caller easier to read.

## Method

### 3A - centrality queue from rizin xrefs (local, no REA)

- Rizin projects do not persist xrefs, and `aa` alone does not create them.
  Working recipe on a disposable copy: `aflj; aaa; axlj` in one session
  (`aaa` includes `aar`, which computes references; `axlj` is the list command
  in Rizin 0.8, not `axj`).
- Score = `2 * CALL in-degree + total in-refs` (CALL xrefs to the entry).
  Vtable-only functions (dtors) score from DATA refs.
- Queue = every `SWAT_FN_FN_<ADDR>` placeholder, sorted by score desc.
  Snapshot: 3,487 placeholders; score>=20: 279; >=10: 584; >=5: 1,217.

### Tooling notes

- **rz-ghidra is present but unusable**: bundled plugin with
  `SLEIGHHOME=C:\Users\maxbe\AppData\Local\ghidra_12.2_PUBLIC` fails with
  "XML error parsing SLEIGH file ... syntax error" (plugin predates Ghidra
  12.2 sleigh format). REA remains the decompiler.
- REA `procedure_callers` corroborates individual hubs when the rizin graph
  is ambiguous.
- **Fast batch pipeline (added at 3B-1):** the bottleneck is rizin project
  loads (~2.2 s load, ~5.9 s load+save of the 40 MB `.rzdb`). Full `--apply`
  reloads per ~500-line chunk (~36 loads + bisect re-runs) and full `record`
  re-hashes all 6,864 functions (~35 more loads). For rename batches against
  a copy of the previous named project, use instead:
  `rizin_import_symbols.py --apply-delta <copy> <exe> <names.json>` (one
  load+save; measured 8.6 s for 25 symbols, names verified identical to the
  full-apply project) and `sweep_plan.py record-names <copy> <exe> <names.json>`
  (one `aflj` + one `pxj` chunk; measured 6.2 s, DB byte-identical). Keep the
  full `--apply`/`record` for new-symbol batches and periodic regeneration.

### 3A naming method (heads, REA)

- For each batch of hubs: REA `procedure_pseudo_code` heads (first page is
  enough when the head shows a Library Function match or a clear pattern;
  fetch more pages for ambiguous ones).
- CRT/library hubs get `SWAT_FN_CRT_*` names (matching the batch-107 style).
  Game-code hubs get `SWAT_FN_<AREA>_<VERB>_<OBJECT>` names.
- Rename **only the confidently identified subset** per batch; ambiguous
  entries stay queued for 3C. Rename in place with `batch_emit.py` "rename"
  mode (JSON functions carry `from` = old name); then verify, regenerate,
  apply to a fresh copy, and re-record hashes (updates names in
  `known_hashes.json`).

### 3B - subsystem clusters (rizin + REA + rz-ghidra)

- Name whole address/vtable families at once (e.g. the `0x417xxx` EH-ctor
  family, the `0x5bxxxx` manager) using rizin disassembly/xrefs, REA heads,
  and rz-ghidra where it works.
- Caveat: the bundled rz-ghidra plugin currently fails on Ghidra 12.2 sleigh
  XML (see Tooling notes), so 3B falls back to rizin `pd`/`pdf` + REA heads
  until a matching Ghidra/sleigh build is available.

### 3C - deep reads for ambiguous hubs (REA + Ghidra)

- For hubs that 3A heads could not identify: full-body REA pseudocode paging
  plus `procedure_callers`/references to identify purpose from call sites.
- This is where deferred ambiguous hubs get full-body reads and caller/reference
  checks. The prior high score for `0x629f61` came from EH thunk/landing-pad
  control-flow references; Ghidra found no incoming data references.

## Batch log

- **3A-1**: ranks 1-40; 8 renamed (CRT strcmp/sprintf/crit-section pair,
  push-ptr, dtor, checked-get, release-ref tentative).
- **3A-2**: ranks 41-80; 10 renamed (timer remaining, TLS block, fclose,
  invalid-string throw, refcount release, append byte/word/dword, ctor/dtor).
- **3A-3**: ranks 81-120; 14 renamed (MD5 F/G/H/I rounds, CRT
  wcslen/strcpy/fgets/TLS+0xc, vec3-near, wide-string compare, two vptr
  ctors, find-by-strcmp, open-file tentative). Deferred 26: `0x5b9xxx`
  serializer, `0x55xxxx` get-or-create map and `0x4e7xxx` spatial families
  to 3B; ambiguous hubs (e.g. `0x5aa060`, `0x5e2d50`) to 3C.
  MD5 names corroborated by the pre-existing `SWAT_FN_MD5_UPDATE` family
  at `0x5b80xx`.
- **3A-4**: ranks 121-160; 13 renamed (find-by-name pair `0x622ab0`/`0x622b00`
  — corroborated by the pass-1 find-by-name family at `0x439440` etc.,
  addref copy/assign pair, list-erase, CRT `_itoa` and time helper,
  vector-grow, multi-vptr dtor, 6-byte compare). Deferred 27: `0x5aa270`
  to the string family and `0x622b80` to the `0x622xxx` find family (3B);
  huge init bodies `0x5ece40`/`0x5dca00` and other ambiguous hubs to 3C.
- **3A-5**: ranks 161-200; 12 renamed (CRT LCMapString/`_strlwr`/`_ftell`/`_fseek`
  locked wrappers + `exception` dtor library match, map-find `0x56b670` used by
  the `0x55xxxx` get-or-create family, string-erase `0x5ab6f0` — second string
  class alongside pass-1 `SWAT_FN_STRING_ERASE` at `0x4659b0` — list pop-front,
  percent-roll). Deferred 28: shared-ptr node family `0x5a9950`/`0x5b7600` and
  `0x5d4xxx` compare family to 3B; spatial-grid bodies to 3C.
- **3A-6**: ranks 201-240; 10 renamed (CRT `_toupper`/`_lseek`/`_fread` locked
  wrapper, dtor `0x666470`, vector-assign, bitset helpers). Deferred 30:
  string family and twin `0x666588` ctors (`0x5b2f70`/`0x5b3680`) to 3B;
  spatial-grid bodies to 3C.
- **3A-7**: ranks 241-280; 17 renamed (CRT `_fwrite` locked wrapper, fd-to-HANDLE,
  `__isctype` bit-4, memmove pair, exception ctor pairing with 3A-5 dtor;
  ctor/dtor pairs `0x665a80`, `0x666820`; BSP lookup — the callee behind
  3A-5's `LOOKUP_BY_ID_560780`). **Score>=20 tier cleared** (rank 280 is the
  first sub-20 entry). Deferred 23 incl. `0x534ae0` (ctor pairing with
  `DTOR_6649C8`) to 3B.
- **3B-1**: serializer/stream cluster `0x5b9b80-0x5b9f20` + adjacent timer pair,
  conversion-string pair and packet users `0x5cea90`/`0x5cead0`; **25 named**
  (6 tentative). Layout recovered once (type byte +4, flag +5, capacity +8,
  cursor +0xc, buffer +0x10), then every sibling read from its head.
- **3B-2**: CRT string parser and exit-registration cluster around `0x62a3xx-
  0x62a7xx`; **5 named** (`atof`, `strtok`, `atoi`, `_onexit`, `atexit`). REA/
  Ghidra 12.2 pseudocode plus Rizin 0.8.1 disassembly established the parser
  behavior and the locked callback-table append/adapter pair. Twelve cluster
  members plus supporting callee `0x62e3f5` read (13 decompiles) -> 5 names,
  **0.38 names/read** (0.42 per cluster member), below the 0.4 fallback bar.
  Deferred exception-frame members `0x629f61`, `0x629f97`, `0x62a010`,
  `0x62a0c6`, `0x62a13b` and wrapper `0x62a7b7` to 3C rather than force names.
- **3C-1**: deep CRT follow-up; named `0x629f61` as the C++ EH frame-handler
  adapter, `0x62a6b2` as a tentative `atol` alias of the existing `atoi` parser,
  and `0x62a7b7` as the string `sscanf` wrapper. Full Ghidra read plus incoming
  references showed 2,208 unconditional-call refs to `0x629f61` from unclassified
  code locations and no data refs; they fall in the excluded EH thunk/landing-pad
  area. `0x62a6b2` has 399 call sites (105 containing functions) and preserves the
  parsed integer in EAX; `0x62a7b7` has 115 call sites (74 functions), forwards to
  the format scanner at `0x62f831`, and preserves its assignment count in EAX.
  Used local Ghidra 12.2 headless pseudocode/references and Rizin 0.8.1 on a
  disposable project copy because the REA Cutter session had unresolved cleanup.
  Three names from thirteen distinct target/helper/caller decompiles (0.23/read);
  keep the `atol` label tentative.
- **3C-2**: full Ghidra pseudocode/reference reads for `0x5dca00`, `0x5ece40`,
  and `0x5e2d50`; named Char and actor constructors plus the actor event-state
  setter. Confirmed one-way constructor chain `Char -> actor`; recorded all 36
  actor and 91 Char reflected descriptors, their raw kind/flag values, metadata
  globals, and the `SuspectFireDelay` global consumed by the event timer in
  `notes/actor-char-init.md`. Three names from three deep reads.
- **3C-3**: spatial follow-up for `0x4e0bf0`, `0x4efdc0`, `0x4f2090`, and
  `0x503d20`, anchored on the `9999999` coordinate sentinel and the
  `0x503d20` 0x20-byte doubly-linked XYZ node. Named all four; `0x4efdc0`
  retains a caveat that its return is not a plain bool. Full fields, globals,
  and call paths are in `notes/spatial-hubs.md`. Used local Ghidra 12.2
  pseudocode/references and Rizin disassembly after the active REA Cutter
  dispatcher reported an unresolved completion receipt.
- **3C-4**: caller-led CRT and UI reads. Named `0x62bd5e` as the locked
  variadic `fscanf` wrapper, `0x62f831` as the shared format scanner core, and
  `0x534ae0` as the common UI widget base constructor. Caller `0x5d0dc0`
  checks two scan assignments for `%d %[^_]`/`%s %[^_]`; UI loader `0x526a50`
  selects the constructor for sprite classes and reaches it through derived
  widget constructors. Compared base vptr/resource cleanup with existing dtor
  `0x54bd10`. Details are in `notes/locked-ui-scan.md`.

Per-function lists are in the matching batch entries in
`notes/swat-exe-functions.md`.

## Queue snapshot source

Recompute anytime with the `aaa; axlj` recipe above on a disposable copy of
the latest named project. Extending the queue: names matching
`^SWAT_FN_FN_[0-9A-F]+$` are the remaining placeholders.

### Remaining 3A estimate (computed at 3A-6)

Queue snapshot: 3,487 entries. Score cutoffs (last rank with that score):

- score>=20 ends rank 279 — **1 more batch** (3A-7 covers to rank 280)
- score>=10 ends rank 584 — **~9 more 40-rank batches** after 3A-6
- score>=5 ends rank 1,217 — **~25 more batches**
- score>=3 bulk ends ~rank 2,366 — ~53 more batches, sharply diminishing
  returns (mostly score-3 vtable-only dtors/EH fragments)
- 925 entries score 0 (no xrefs at all) — not 3A material; 3B/3C or leave

Practical suggestion: run 3A through score>=10 (ranks to ~584), then switch
to 3B clusters; the long score 3-9 tail is better renamed as families.

### 3A vs 3B cost-per-name (measured through 3B-2)

| Method | Decompiles | Names | Names/function |
|---|---|---|---|
| 3A ranks 1-280 (7 batches) | 280 | 84 | 0.30 |
| 3B-1 serializer cluster | 25 (+4 tail pages) | 25 (6 tentative) | 1.00 |
| 3B-2 CRT cluster | 13 | 5 | 0.38 |

Caveats: the cluster was pre-selected dense (3A-2 had already named the
append wrappers, giving anchors), and many members are one-line wrappers
around the core. Opaque families (spatial grid state machines) will yield
far less; conversely 3A's 0.30 includes CRT hubs that are trivially named
from anywhere. Tentative share is comparable (~24% in 3B-1).

### Recommendation (adopted): C) pivot fully to 3B, queue-ordered

Neither A (global 3A to >=10, ~8 more batches) nor B (stop at >=15) as a
global sweep. Instead: process clusters in descending order of their
highest deferred-hub score, so the >=10 and >=15 tier functions get named
when their family is done — at cluster yield where families are coherent.
Fallback rule: if a cluster yields <0.4 names/function, drop back to
head-sweeping its individual hubs (3A-style) or defer the opaque remainder
to 3C. 3C queue = whatever clusters leave ambiguous after both passes.
- **3C-5**: named the UI widget constructor family using class tags dispatched by
  factory `0x526a50`, constructor call chains, and final vptrs. Renamed the
  button, progress, text, edittext, textbutton, container, pulldownmenu, and
  togglebutton construction entries. Corrected `0x534c10` from a mislabeled
  constructor to the shared UI widget base destructor; named progress deleting
  destructor `0x5389a0` and destructor `0x5389c0`. Factory mapping, vptrs,
  initializer relationships, and destructor behavior are in
  `notes/ui-widget-constructor-family.md`.
- **3C-6**: began the `0x4b4360`–`0x4bb000` command/menu slice. Decompilation
  shows a mixed control-menu, menu-sprite, scroll-control, and equipment-state
  area. Renamed 18 handlers/constructors/helpers using direct command strings,
  caller paths, vptrs and field behavior; left menu-control subclasses with
  unresolved class identities queued. Ghidra 12.2 and Rizin were used locally
  because the REA Cutter bridge had no live session and its configured Ghidra
  provider was unavailable. Detailed evidence and next reads are in
  `notes/control-menu-command-family.md`.
