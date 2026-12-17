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

### 3B - decompile and name (REA)

- For each batch of hubs: REA `procedure_pseudo_code` heads (first page is
  enough when the head shows a Library Function match or a clear pattern;
  fetch more pages for ambiguous ones).
- CRT/library hubs get `SWAT_FN_CRT_*` names (matching the batch-107 style).
  Game-code hubs get `SWAT_FN_<AREA>_<VERB>_<OBJECT>` names.
- Rename in place with `batch_emit.py` "rename" mode (JSON functions carry
  `from` = old name); then verify, regenerate, apply to a fresh copy, and
  re-record hashes (updates names in `known_hashes.json`).

## Batch log

### 3A-1 (this section)

Top-40 queue entries decompiled and renamed. See the batch entry in
`notes/swat-exe-functions.md` for the per-function list.

## Queue snapshot source

Recompute anytime with the `aaa; axlj` recipe above on a disposable copy of
the latest named project. Extending the queue: names matching
`^SWAT_FN_FN_[0-9A-F]+$` are the remaining placeholders.
