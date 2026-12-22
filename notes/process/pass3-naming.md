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

### Generic-name elimination (adopted 2026-12-17, user direction)

Prefer a somewhat-inaccurate descriptive name over address-only placeholders
(`SWAT_FN_<ADDR>`, `SWAT_FN_FN_<ADDR>`, `SWAT_FN_CTOR_<ADDR>`,
`SWAT_FN_DTOR_<ADDR>`). **Prefix rule (user decision 2026-12-17):** new
function names carry **no `SWAT_FN_` prefix** — just the descriptive name
(e.g. `CTOR_660FC4`, `ASSIGN_PERSONALITY_4ADFC0`); existing `SWAT_FN_*`
names and source references are untouched. `rizin_import_symbols.py` treats
bare names as function renames; `sweep_plan.py` treats bare uppercase names
as ours. Tiers:

- **Tier 1 (pattern-exact):** existing semantic naming.
- **Tier 2 (pattern-tentative, the new default):** name from the dominant
  operation shape visible in the head — ctor/dtor by first/final vptr
  (`CTOR_<VPTR>_<ADDR>`), wrappers by demonstrated target
  (`WRAP_<TARGET>_<ADDR>`), getters/setters by field offset, loops by
  iterated slot + called slot, math by dominant arithmetic. Keep the
  `_<ADDR>` suffix for traceability; comment carries `(tentative)` plus the
  evidence keywords. A wrong-but-close semantic guess is acceptable; a pure
  address is not.
- **Tier 3 (shape-only, tiny functions):** from rizin size/xref shape alone —
  `STUB_*`, `GET_FIELD<off>`, `SET_FIELD<off>`, `THUNK_<target>`, `RET_CONST`
  style labels (via sweep_plan byte classification where possible).
- `BIG_*` merged-blob and `FRAG_*` markers stay (structural), but their
  registry comments should record the Ghidra-visible identity where known.

Execution order: (1) own-address `CTOR_`/`DTOR_` → vptr names (133+32),
(2) address-only `FN_<ADDR>` (9), (3) `WRAP_<ADDR>` (70) upgraded once their
targets are semantic, (4) `FN_FN_<ADDR>` by address-range sections at Tier-2
threshold (~60–70% named per pass instead of ~30%), (5) tiny-function
shape sweep. Counts at adoption: 3,181 `FN_FN_`, 133 `CTOR_<addr>`,
32 `DTOR_<addr>`, 70 `WRAP_<addr>`, 9 address-only, 150 `BIG_`, 12 `FRAG_`.

### Known unknown areas (need investigation, not just renaming)

- **Merged-blob interiors (150 `BIG_*` markers):** rizin spans multiple
  Ghidra functions; interior identities exist in Ghidra but not as rizin
  functions. Includes giant artifacts `0x4306e0`/`0x4312e0` region and the
  `0x49a7b0`/`0x497390`/`0x4a8790` blobs whose heads are now partially
  understood (ctor chains) but whose interiors are not mapped.
- **Get-or-create map template variants** (`0x55a520`, `0x55a8a0`, `0x55db90`,
  `0x55e060`, `0x55e380`, `0x55ea30`, `0x55ed80`, `0x55d830`, `0x55f8f0`):
  identical heads, differ in alloc size/ctor beyond the head.
- **Ensure-prologue family** (`0x55a0f0`, `0x566520`…`0x566860`,
  `0x5684e0`/`0x568540`, `0x56b9c0`): shared vcall+0xc/+4 prologue whose
  owning class and slot semantics are unresolved; head-identical pairs
  (`0x566580`/`0x566690`) differ past the visible head.
- **Transform/render math pipeline** (`0x56c880`…`0x56d980`, `0x5756d0`,
  `0x5760d0`, `0x576580`, `0x576de0`): vertex/plane float loops needing
  caller/owner context; operand layouts unknown.
- **Stream object `0x56e1f0` area** and **BST map family**
  (`0x5699e0`, `0x569ab0`, `0x56a910`, `0x56a9d0`): field roles and
  find-vs-insert order unresolved from heads.
- **Sum-template collections** (offset-labelled in 3C-16): which engine
  collections sit at `+0x30/+0x60/+0x90/+0xc0/+0xf0/+0x180/+0x1b0` is unknown.
- **UI subclasses with unresolved class identity** (control-menu family
  from 3C-6; password field `0x555390`, prompt node `0x5553d0`,
  YesNoPrompt neighbours) and the `0x53c800` merged marker.
- **EH landing-pad region `>=0x639c60`** (`Unwind@…`, thousands of 11–14-byte
  pads): excluded from naming permanently; adjacent CRT EH frames
  (`0x62e7e8` etc.) only classified.
- **Score-0 unreachable functions** (~925 in the old centrality snapshot):
  no xrefs at all — likely vtable/EH-only reachable; need vtable walks to
  even find callers. Includes the 7 overlap entries whose rizin functions
  could not be created (`0x513570` etc.).
- **Huge init bodies** (`0x5ece40`, `0x5dca00` chains): named as ctors, but
  their internal registration order/descriptors are only partially mapped
  (`notes/re/runtime/actor-char-init.md` covers part).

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
  `notes/re/runtime/actor-char-init.md`. Three names from three deep reads.
- **3C-3**: spatial follow-up for `0x4e0bf0`, `0x4efdc0`, `0x4f2090`, and
  `0x503d20`, anchored on the `9999999` coordinate sentinel and the
  `0x503d20` 0x20-byte doubly-linked XYZ node. Named all four; `0x4efdc0`
  retains a caveat that its return is not a plain bool. Full fields, globals,
  and call paths are in `notes/re/runtime/spatial-hubs.md`. Used local Ghidra 12.2
  pseudocode/references and Rizin disassembly after the active REA Cutter
  dispatcher reported an unresolved completion receipt.
- **3C-4**: caller-led CRT and UI reads. Named `0x62bd5e` as the locked
  variadic `fscanf` wrapper, `0x62f831` as the shared format scanner core, and
  `0x534ae0` as the common UI widget base constructor. Caller `0x5d0dc0`
  checks two scan assignments for `%d %[^_]`/`%s %[^_]`; UI loader `0x526a50`
  selects the constructor for sprite classes and reaches it through derived
  widget constructors. Compared base vptr/resource cleanup with existing dtor
  `0x54bd10`. Details are in `notes/re/ui/locked-ui-scan.md`.

Per-function lists are in the matching batch entries in
`notes/re/catalog/swat-exe-functions.md`.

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
  `notes/re/ui/ui-widget-constructor-family.md`.
- **3C-6**: began the `0x4b4360`–`0x4bb000` command/menu slice. Decompilation
  shows a mixed control-menu, menu-sprite, scroll-control, and equipment-state
  area. Renamed 18 handlers/constructors/helpers using direct command strings,
  caller paths, vptrs and field behavior; left menu-control subclasses with
  unresolved class identities queued. Ghidra 12.2 and Rizin were used locally
  because the REA Cutter bridge had no live session and its configured Ghidra
  provider was unavailable. Detailed evidence and next reads are in
  `notes/re/ui/control-menu-command-family.md`.
- **3C-15**: `0x555xxx` heap/list manager pull-forward (decision above);
  12 renamed. Details in `notes/re/runtime/heap-list-manager-555xxx.md`.
- **3C-16**: `0x557000`–`0x567000` first section; 48 renamed (deleting-dtor
  pattern, indexed/forwarding wrappers, sum-template offset labels,
  BSP lookup object, bitput/stream close pair).
- **3C-17**: `0x567000`–`0x577000` second section; 85 renamed (playback
  state machine, surface getters/lock pair, matrix12 helpers, ctor/dtor
  pairs to `0x665aa4`). Evidence and deferred families in
  `notes/re/runtime/range-557000-577000.md`. Projects `swat-named141/142.rzdb`.
- **3C-18**: better names for `0x49b0d0`/`0x49dcc0`/`0x4adfc0` and generic
  callees `0x476800`/`0x49e860`: `CTOR_660FC4`, `CTOR_66099C` (paired dtors
  already existed), `CTOR_65F998`, `CTOR_WIDGET_BASE_49E860` (twin of
  `CTOR_UI_WIDGET_BASE_534AE0`), `ASSIGN_PERSONALITY_4ADFC0` (tentative;
  slot-0xc meta byte → Personality table → intern/assign). `BIG_49A7B0`
  kept as merged-blob marker with ctor-chain comment. Project
  `swat-named143.rzdb`.
- **3C-19**: generic-elimination tier 1 (new bare-name policy): 35
  own-address `CTOR_` → `CTOR_<vptr>_<addr>` / `CTOR_WIDGET_BASE_*` /
  `INIT_FIELDS_*`, plus all 9 address-only `FN_<ADDR>` → descriptive names
  (bare, no `SWAT_FN_` prefix). Tooling updated (`rizin_import_symbols`
  renames bare names; `sweep_plan._ours`). 5 opaque ctor heads skipped
  (`0x4907f0`, `0x4a6a50`, `0x4d9410`, `0x4d9b80`, `0x4da710`). Project
  `swat-named144.rzdb`.
- **3C-20**: own-address `DTOR_` tier complete (31 → `DTOR_<vptr>_<addr>` /
  `RELEASE_*` / `DELETE_DTOR_*`, bare). Project `swat-named145.rzdb`.
- **3C-21**: `WRAP_<addr>` upgrades (25 → `WRAP_<target-stem>_<addr>`, bare)
  where targets are semantic; 45 remain (39 target-generic, 5 self-suffix,
  1 blob-target). Project `swat-named146.rzdb`.
- **3C-22**: tiny-placeholder first slice (38: deleting-dtor wrappers,
  vcall thunks, field setters, bare). 577 size≤32 placeholders remain.
  Project `swat-named147.rzdb`.
- **3C-23**: remaining own-address `CTOR_` tier complete (98 → bare
  `CTOR_/DTOR_<vptr>_<addr>` pattern names; many pass-1 CTOR_ were actually
  release-heavy dtors). Own-address CTOR_ remaining: 0. Project
  `swat-named148.rzdb`.
- **3C-24..27**: tiny-placeholder sweep complete — all 577 remaining
  size≤32 `FN_FN_` placeholders renamed (462 from rizin `pdj` opcode
  patterns: deleting-dtor delegation, single-call wrappers, gated calls,
  vcall slots; 115 from REA heads incl. CRT fragments and 3 REA-refused
  this-adjust thunks from rizin pd). Bare names, tentative-pattern
  comments. Projects `swat-named149`–`152.rzdb`. `FN_FN_` remaining:
  2,566 (all size >32).
- **3C-28..36**: size 33–64 (358) and 65–128 (601) placeholder sweeps
  complete via pdj classifier + REA residue; EH-ctor names corrected to
  handler immediates (98). Projects `swat-named153`–`161.rzdb`.
  `FN_FN_` remaining: 1,607 (all size >128).
- **3C-28..31**: size 33–64 placeholder sweep complete — all 358 renamed
  (179 from rizin `pdj` patterns incl. vptr-set dtors generalised to any
  register; 179 from REA heads incl. recursive tree-clear templates
  distinguished by cleanup target and CRT helpers). Bare names, tentative
  pattern comments. Projects `swat-named153`–`156.rzdb`. `FN_FN_` remaining:
  2,208 (all size >64).
- **3C-37**: WRAP upgrades round 2 (19 → bare `WRAP_<target>_<addr>`),
  incl. 5 self-suffix resolutions by decompile. Project `swat-named162.rzdb`.
- **3C-38**: `0x577000`–`0x587000` section sweep (70 placeholders, Tier-2
  REA-head names: surface-lock pixel processors, packet builders by opcode,
  BMP header reader, state helpers). Project `swat-named163.rzdb`.
  `FN_FN_` remaining: 1,537.
- **3C-39**: `0x587000`–`0x5a7000` sections (587 tail 3 large + 597 section
  90; embedded zlib inflate identified: `CRC32_59B530`, `INFLATE_CORE_59CEF0`,
  `INFLATE_FIXED_59D3C0`; critsec walk/clear templates). Project
  `swat-named163.rzdb` (note: 163 = 162 + 3C-38 + 3C-39 deltas after a
  copy-overwrite recovery; verified all three batches present).
  `FN_FN_` remaining: 1,444.
- **3C-40**: `0x5a7000`–`0x5b7000` section sweep (153 placeholders). Project
  `swat-named164.rzdb` (rebuilt: 163 + 3C-41 + 3C-40 deltas after a
  copy-base mistake; verified all batches present in 164).
- **3C-41**: `0x5b7000`–`0x5c7000` section sweep (129 placeholders):
  string family, tree-clear/iterator templates, socket layer cont.,
  critsec walks, URL/HTTP parsers. Overlap addrs `0x5c5040`/`0x5c56c0`
  flagged only. `FN_FN_` remaining: 1,162.
- **3C-42**: `0x5c7000`–`0x5d7000` section sweep (135 placeholders):
  packet senders, `HANDLE_OP17_5CD5E0` (+ interior `PROCESS_OP_5CD61E`
  flag-only), `RELEASE_STRING_*` twin run by field offset,
  `CREATE_OBJ_*` via `EH_CTOR_654FE8_5CEA10`, rb-tree erase/insert
  templates by iterator+color byte, bigint/bitset tail
  `0x5d48f0`–`0x5d6f40`. Project `swat-named165.rzdb` (based on 164).
  `FN_FN_` remaining: 1,027.
- **3C-43**: `0x5d7000`–`0x5e7000` section sweep (64 placeholders): crypto/
  bitstream library — AES-style T-table init/round/encrypt twins,
  `MD5_TRANSFORM_5DAF40`, `BIT_WRITE_5DAC20`, byte-stream
  `NEXT_5DA370`/`PEEK_5DA420`/`GET_AT_5DA530` + `DECODE_VALUE_5DA6C0`,
  `STR_RESIZE_5DBF60`/`STR_APPEND_5DC040`, bigint wrappers
  `WRAP_5D6460_5D70D0`/`WRAP_5D67A0_5D7440`, then the big game-object
  block `0x5dc1c0`–`0x5e6310` (huge ctor/process bodies, state setters,
  `EVAC_DONE_5E56B0`, event registration, `CMD_HIDE_5E4A70`).
  Project `swat-named166.rzdb`. `FN_FN_` remaining: 963.
- **3C-44**: `0x5e7000`–`0x5f0000` section sweep (33 placeholders): rest of
  the big game-object block — angle setters + trig vector math,
  `SET_SLOT_5EE4F0`, big ctor chains `CTOR_BIG_5EB370`/`CTOR_BIG_5EC350`,
  `CTOR_667FE4_5EB8E0`, `DTOR_5EAD90`, huge shape-named process bodies
  (`PROCESS_HUGE_5EDA60`). Project `swat-named167.rzdb`.
  `FN_FN_` remaining: 930.
- **3C-45**: `0x5f0000` block sweep (62 placeholders): dense object-model
  block — ctor/dtor pairs for many game classes (`CTOR_BIG_*` via
  `434140`/`5ece40` bases + `65d56c` subobjects, `DTOR_<vptr>_*`), angle/
  vector/float math, state machines (`SET_STATE_*`, `SET_MODE_*`,
  `PROCESS_MODE_*` on `[0x129]`), param loaders (`LOAD_PARAMS_5F0B60`),
  huge shape-named bodies (`PROCESS_HUGE_5FB8D0`). Project
  `swat-named168.rzdb`. `FN_FN_` remaining: 868.
- **3C-46**: `0x600000` block sweep (74 placeholders): dense game-object
  block again — ctor/dtor pairs (`5fff70`/`608d90`/`60a280` bases),
  `SET_PARAMS_*` loaders (`42d300` keys gravity/fuserand),
  `PROCESS_EVENT_606660`, `CMD_6031F0`, `REG_CLASS_601260`, huge bodies
  `PROCESS_HUGE_607010` (22.9k units) and `PROCESS_HUGE_60F820`.
  Interior-only `0x6065d2`/`0x606740` named flag-only. Project
  `swat-named169.rzdb`. `FN_FN_` remaining: 794.
- **3C-47**: `0x610000` block sweep (54 placeholders): AI/actor behavior
  block — huge bodies (`PROCESS_HUGE_610330`, `PROCESS_HUGE_614580`,
  `PROCESS_HUGE_61E150`), float/vector math, `ANGLE_DIFF_615130`/
  `GET_DIST_615FE0`, trigger/entity processing (Item/BGeneric trigger +
  semtex messages), sound command parser `PROCESS_61A990`, ctor/dtor
  pairs, `SET_BITS_6189E0`. Project `swat-named170.rzdb`.
  `FN_FN_` remaining: 740.
- **3C-48**: `0x620000` block sweep (104 placeholders): first half is the
  weapon/actor state machine (`0x620xxx`–`0x628xxx`) around the `[0xb0]`
  weapon-state byte with READY/TAKING_OUT/PUTTING_AWAY/RELOADING/USING/
  CANCELLING string tables, ctor/dtor pairs, angle/vec helpers; second
  half is CRT (`0x62axxx`–`0x62fxxx`): FindFirstFileA/FindNextFileA/
  SetCurrentDirectoryA wrappers, fread/fwrite/fseek, `MEMMOVE_62B510`
  (merged Rizin function: 821 bytes, memmove body 379), locale
  `TOUPPER_62C09D`/`TOLOWER_62D9AB`/`STRUPR_62C583`, `QSORT_CORE_62C169`,
  float10 helpers, EH internals (`EH_*`), TLS/atexit, float formatting
  (`FMT_*`). Project `swat-named171.rzdb`. `FN_FN_` remaining: 636.
- **3C-49**: `0x630000` block sweep (72 placeholders): entirely CRT
  internals — heap manager (`HEAP_ALLOC_630850`/`HEAP_FREE_630527`/
  `HEAP_REALLOC_630D05`/`HEAP_GROW_630FFB` around `DAT_7424b8` and
  0x204-byte buckets), stdio FILE table (`FILE_TABLE_INIT_6339C7`,
  `FOPEN_633E1D`, `CLOSE_FD_633CB8`, `FILE_FILLBUF_6334BD`,
  `FLUSH_STREAMS_633D66`), `PRINTF_CORE_63189A` +
  `FMT_FLOAT_CORE_63639A`, locale/multibyte (`INIT_CTYPE_635407`,
  `MB_TO_WC_636D09`, `LCMAP_63686B`), time (`TIME_ENCODE_635825`,
  `TZ_INIT_6359B3`, `DST_CHECK_635C5B`, `DOW_CALC_635E07`,
  `MKTIME_6333FB`), 80-bit float helpers (`ADD_10B_637E5D`,
  `DIV_10B_637F24`, `FP_EXCEPT_638453`), environment, path and
  `STAT_639509`. Project `swat-named172.rzdb`. `FN_FN_` remaining: 564.
- **3C-50**: `0x400000`–`0x4e0000` straggler sweep (89 placeholders across
  14 sparse blocks): factory CREATORS, big process bodies, string-edit
  key handlers, client/server networking processes (`0x41c3xx`–`0x41f4xx`)
  with log format strings, texture creation, critsec-locked append/clear,
  format-string parsers (`0x4a6xxx`–`0x4a82xx`, 5-11 fields of 300 bytes
  via `62a7b7`), sentinel-field INITS (9999999) and DTORs releasing
  `555aa0` fields. Project `swat-named173.rzdb`.
  Also removed 8 redundant `FN_FN_` placeholders that duplicated already-
  named overlap addresses (`0x4211c0`, `0x42def0`, `0x431160`, `0x43d9c0`,
  `0x43f7d0`, `0x46bd10`, `0x473020`, `0x4f1470`) after the import pipeline
  rejected duplicate-address entries; original descriptive names kept.
  Process note: a stale 95-row batch JSON was emitted twice before the
  duplicate handling settled, briefly overwriting six descriptive names in
  the registry; all six were restored and `verify_hooks`/import pass again.
  `FN_FN_` remaining: 467.
- **3C-51**: `0x4e0000` block sweep (54 placeholders): spatial/UI region
  start — coordinate-sentinel code (9999999 / `DAT_006c995c`), entity
  position helpers (`4dda30`, `4727b0`), big multi-param processes
  (`PROCESS_BIG_4E9CD0`, `PROCESS_BIG_4EC950`), static one-time init
  `INIT_STATIC_4E7050` (`DAT_6c98e0` flags), and the 11-13 param
  dispatcher chain `0x4ef7e0`–`0x4efbd0`. Project `swat-named174.rzdb`.
  `FN_FN_` remaining: 413.
- **3C-52**: `0x4f0000` block sweep (38 placeholders): officer
  command-state machinery (`[0x594]` state id + `[0x590]` officer, with
  "Officer %d changed to command state" logs), spatial processes with the
  9999999 sentinel, big float/param processes (`PROCESS_BIG_4F9720`,
  `PROCESS_BIG_4FC4D0`), init/dtor pairs, `4d6680`/`4d6a60` list helpers.
  Project `swat-named175.rzdb`. `FN_FN_` remaining: 375.
- **3C-53**: `0x500000` block sweep (65 placeholders): officer AI/command
  logic around the `DAT_006c9888` officer array (`[0x164]` slot × `0x688`
  stride), `[0x594]` command states, `512ed0` event dispatch codes,
  `4de4b0`/`4e8fd0` action helpers; plus position/sentinel processes, big
  bodies (`PROCESS_BIG_509D70`, `PROCESS_BIG_50B4D0`), one-time init
  `INIT_STATIC_502560`, and `4e65b0`-backed EH inits. Project
  `swat-named176.rzdb`. `FN_FN_` remaining: 310.
- **3C-54**: `0x510000` block sweep (46 placeholders): officer-squad list
  processing on `DAT_006c9888` entries (`[0x1d]` count, `[0x19+i]` slots),
  `512ed0` event codes, `5126e0` core, sentinel checks
  (9999999/`DAT_006c9f14`), object factory ctors (`663120` vtable), dtors
  via `477370`/`474410`/`472a70`, UI-point process with `PtInRect`.
  Interior-only `0x513570` named flag-only. Project `swat-named177.rzdb`.
  `FN_FN_` remaining: 264.
- **3C-55**: `0x520000` block sweep (31 placeholders): UI/debrief/menu
  code — debrief screen loading (`teamdeathmatchdebrief.con`),
  `406580` text rendering with font setup, `PtInRect` hit-testing,
  `timeGetTime`-gated draws, 3000-char text buffers, double-precision
  coordinate math; big bodies `PROCESS_HUGE_523C40` (20k units),
  `PROCESS_BIG_523510`, `PROCESS_BIG_524BB0`. Project `swat-named178.rzdb`.
  `FN_FN_` remaining: 233.
- **3C-56**: `0x530000` block sweep (34 placeholders): control/menu UI
  family — string-managing controls (`460fa0`), `46dfb0` message dispatch
  with `(0x28,0x29)` ids, edit-field handling (`62b9d0 edit:`),
  `timeGetTime`-gated updates, global active-control pointers
  (`DAT_6ca510`/`DAT_6ca374`), shared base ctor `BASE_CTOR_536350`, and
  the 7205-unit `PROCESS_536D30` with 128/1024/260-byte buffers. Project
  `swat-named179.rzdb`. `FN_FN_` remaining: 199.
- **3C-57**: `0x540000` block sweep (57 placeholders): briefing/menu UI
  classes on the shared `536350` base (`6642d0`/`6644d8` vtables), prompt
  handling with the `Prompt %d` counter, weapon-preview selection,
  `DAT_006c0ddc` interface gates, 2048-char text buffers, and huge
  shape-named bodies (`PROCESS_HUGE_544560` 23.7k units,
  `PROCESS_HUGE_54F840` 14k). Project `swat-named180.rzdb`.
  `FN_FN_` remaining: 142.
- **3C-58**: `0x550000` block sweep (52 placeholders): DirectDraw/UI
  infrastructure — `INIT_DDRAW_55B4B0` (`DirectDrawEnumerateA` surface
  setup), window RECT helpers (`GetWindowRect`/`GetSystemMetrics`
  clamping), `SYS_INFO_5595E0` (`GetComputerNameA`/OSVERSIONINFO/
  MEMORYSTATUS), display-mode and surface management around
  `PTR_DAT_006b0448`/`DAT_006c9268`, and the **get-or-create map template
  family** (`GET_OR_CREATE_55A520` head + 8 twins via `56b670` lookups;
  tails still undifferentiated). Project `swat-named181.rzdb`.
  `FN_FN_` remaining: 90.
- **3C-59**: `0x560000` block sweep (62 placeholders): 3D renderer/stream
  layer — float matrix and vertex transforms
  (`TRANSFORM_POINTS_56C880`, `VEC_DOT_56FF50`, 800-float stack buffers),
  HDC text output (`TEXT_OUT_56B470`), surface/size management around
  `PTR_DAT_006b0448`, the bitmap map family (`MAP_INSERT_5699E0`,
  `MAP_FIND_56A910` — the documented BST map unknowns now family-named),
  the stream object area (`STREAM_*` at `0x56e1f0`–`0x56e5e0`, field
  roles still tentative), and big bodies (`PROCESS_BIG_564910`,
  `PROCESS_BIG_568CA0`, `PROCESS_BIG_56C2B0`). Project
  `swat-named182.rzdb`. `FN_FN_` remaining: 28.
- **3C-60**: `0x570000` block sweep (28 placeholders) - **final FN_FN block**:
  transform matrix init/copy (`INIT_TRANSFORM_570270`/`_570410`),
  distance and hit-test helpers (`DIST_570DA0`, `HIT_TEST_5712D0`),
  object factories and dtors (`665a2c`/`6659fc` families), array
  copy/free via `62a4c7`, and render pipeline bodies including the
  documented unknowns `0x5756d0` (`PROCESS_BIG_5756D0`) and `0x576580`
  (`PROCESS_576580`), now shape-named. Interior-only `0x571c70` named
  flag-only. Project `swat-named183.rzdb`.
  **`FN_FN_` remaining: 0 - the placeholder sweep is complete.**
- **3C-61**: WRAP upgrades round 3 (77 → bare `WRAP_<target-stem>_<addr>`):
  the hex target in `WRAP_<targetADDR>_<addr>` replaced by the target's
  registry name stem for every wrap whose target is now descriptively
  named. Skipped: self-wraps, chained wraps (target still `WRAP_`),
  shape-named targets, and names referenced by aliases. Project
  `swat-named184.rzdb`.
- **3C-40**: `0x5a7000`–`0x5b7000` section sweep (153 placeholders, Tier-2
  REA-head names: string family incl. `STR_INSERT_5AA060`, recursive
  tree-clear/iterator templates by cleanup target, socket layer
  `0x5afxxx`–`0x5b06xx`, critsec-locked walks). Project
  `swat-named164.rzdb`. `FN_FN_` remaining: 1,291.

## Next planned sections after Batch 3C-11

The last global centrality snapshot is stale: it predates the recent 3C naming passes. Refresh it on a disposable copy of the latest named Rizin project before selecting any non-adjacent cluster. The header currently contains about 3,363 plain `SWAT_FN_FN_<ADDR>` placeholders; this excludes generic ctor/dtor and wrapper names. Treat that as a scope estimate, not a current priority ranking. Recompute call and data references, then manually discount EH landing-pad references, merged blobs, library thunks, and low-information wrappers before comparing clusters.

### First: 3C-12, `0x517000`–`0x527000` — class and method family

Continue from the just-finished `0x516c20` endpoint. Batch 89 already identified roughly 25 EH constructors, several small destructors, and the larger methods in this range. Start by grouping constructors and destructors by final vptr and base-call chain; pair them before assigning class names. Then read the large methods in caller-to-callee groups, especially `0x518080`, `0x518350`, `0x51aab0`, `0x51ace0`, `0x51caa0`, and `0x51e9d0`. Use the existing `0x526a50` factory evidence where calls reach it, without repeating its resolved constructor dispatch. Compare the small vector operations (`0x51ce50`, `0x51f590`, `0x51fd50`) after the owning class layout is clearer.

### Second: 3C-13, `0x527000`–`0x537000` — widget base and indexed array

Separate the widget/vtable methods from the `0x0c`-stride array. Map the array count, bounds, lookup, and reset helpers together, then use their callers to name the array’s role. For the widget class, use LPRECT/window accessors and matching vtable slots as anchors; compare the repeated `[*+0x80]` and `[*+0x68]` wrappers before naming them. The common widget constructor/destructor already resolved at `0x534ae0`/`0x534c10` are anchors, not work to repeat. Read the larger callbacks only after their class and caller are identified.

### Third: 3C-14, `0x537000`–`0x547000` — widget continuation

Completed in `notes/re/ui/widget-continuation-537000.md` and Batch 3C-14. The callbacks, scrolling/layout logic, prompt/network paths, and destructor chains are mapped; `0x5403b0` remains generic pending owner context, and `0x53c800` remains a merged-body marker.

### High-value shared cluster to pull forward: `0x555xxx` custom heap/list manager

Before spending a full sweep on `0x547000`–`0x557000`, compare its shared manager members against the current reference counts. If it remains a high-fan-out cluster, read `0x555bd0` (init), `0x555c50` (destruction), `0x555ce0` (reset), and the allocation/reserve/find members as one family. Many earlier dynamic-list classes call this allocator, so resolving its ownership, node size, and allocation rules can make their remaining generic members easier to name. Then finish the adjacent UI class methods in the range.

**Decision (2026-12-17, refreshed on `swat-named139`): pulled forward, narrowly — Batch 3C-15.** Fan-out is extreme (`EM_FREE` 3,401 calls/1,220 distinct callers; generic-named `0x555c80` 522 calls/370 distinct callers), but the core was already named, so the pull-forward was bounded to the generic members: 12 renamed (clear/append-N/insert-at/remove-at/resize, alloc-bytes getter, heap scalar dtor, `0x665580` and `0x665618` ctor/dtor pairs; `0x555770` corrected CTOR→DTOR). Layout, allocation rules (size-header +4, global byte total), and the 3 deferred non-manager members are in `notes/re/runtime/heap-list-manager-555xxx.md`. Also restored 5 cover-choice hook aliases broken by the earlier rename (`verify_hooks` 5 failures → OK).

### Later sections

- `0x557000`–`0x567000`: **done — Batch 3C-16** (48 names). Wrapper targets verified first (deleting-dtor pattern, indexed dispatch, arg-forwarding); sum-template and idle-tick families named by offset (tentative); get-or-create map variants deferred for tail comparison. See `notes/re/runtime/range-557000-577000.md`.
- `0x567000`–`0x577000`: **done — Batch 3C-17** (85 names). Notification/playback state machine, DirectDraw surface wrapper getters + refcounted lock pair, matrix12 init/compare, and ctor/dtor pairs (`0x66589c`…`0x665aa4`). Transform pipeline and ensure-prologue family deferred. Merged `0x56a000` marker retained.
- Next range after `0x577000` is unplanned; the centrality snapshot is still stale — refresh before choosing a non-adjacent cluster (see the note at the top of this section).

### Per-section processing rule

For each section, plan the range first, identify duplicates/thunks/stubs from bytes and existing function hashes, and collect exact callers/callees for the remaining dense candidates. Read one class/list/state family as a unit rather than renaming each generic function independently. Record observed fields and branches before names; use offset-based labels when ownership is known but field meaning is not. Compare near-identical siblings and document the differing arguments or branches. Name only the supported subset, preserve unresolved entries as generic, apply names to a new `.rzdb` copy, and update the name hashes. Do not count merged-blob markers as unfinished ordinary functions.
