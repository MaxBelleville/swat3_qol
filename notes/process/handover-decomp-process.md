# Handover: swat.exe reverse-engineering / symbol sweep

Document for the next agent picking this work up. Companion reference:
`notes/process/swat-gaps.md` (what is left), `notes/re/catalog/swat-exe-functions.md` (the full
per-batch findings log - long; search it by address).

## Objective

Build a complete, named function map of `swat.exe` (SWAT 3: Tactical Game of the
Year Edition) to support the QoL/ASI patches in this repo. Every function gets an
`SWAT_FN_*` symbol in `shared/swat_symbols.h`; the registry drives a rizin import
script applied to named copies of the Cutter project.

## Current state (end of pass 1)

- Address-order sweep of the whole `.text` (`0x401000-0x65d000`, 2.36 MB) is
  **complete**: batches 1-110, plus a catch-up batch (101) and a repair batch
  (111). Every function rizin knows is named - see `notes/process/swat-gaps.md`.
- Latest named project: `swat-named113.rzdb` in the game folder.
- Registry: ~5834 symbols, ~5675 of them `SWAT_FN_*` definitions.
- Hash DB (`tools/known_hashes.json`): ~5600 function byte-hashes, used to skip
  REA for byte-identical repeats.
- `tools/verify_hooks.py` passes after every batch (266 SWAT_* names used,
  0 stray literals).

## Environment

| Thing | Path / notes |
|---|---|
| Repo | `C:\Users\maxbe\Documents\swat3_qol` |
| Game folder | `C:\Games\Steam\steamapps\common\SWAT 3 Tactical Game of the Year Edition` |
| Patched exe | `swat.exe` (what the hooks verifier checks) |
| Analysis target | `swat_original.exe` (what REA opens - always the original) |
| Bundled rizin | `C:\Users\maxbe\Tools\Cutter-2.4.1\rizin.exe` (Rizin 0.8.1) |
| REA | MCP server in `execute` (`tools.rea.*`): Ghidra-backed decompiler |
| Temp work dir | `C:\Users\maxbe\AppData\Local\Temp\opencode\rztest` |
| Notebook | `notes/re/catalog/swat-exe-functions.md` |
| Registry | `shared/swat_symbols.h` |

## The per-sweep loop

1. **Plan** (fast pass, no REA):
   `python3 tools/sweep_plan.py plan <namedNN.rzdb> <swat.exe> <start> <end>`
   - lists functions via `aflj`, buckets them into named / library / trivial
     (byte-classified thunks, getters, setters, ret-only, ret-const) /
     dup (byte hash already in `known_hashes.json`) / rea.
2. **Decompile** only the `rea` list with REA, in parallel chunks:
   `open_binary(swat_original.exe)` once per chunk, then
   `procedure_pseudo_code(addr)` and, for long bodies,
   `inspect_analysis_view` paging over the returned evidence id; `close_binary`
   at the end. Keep chunks of <= ~92 addresses per call; run the requests with
   a Promise pool (concurrency 6).
3. **Register**: write a names JSON
   `{batch, title, plan: <plan.json>, auto: "SWAT_FN_FN_", skip: [...], functions: [{addr,name,comment}], notes}`
   and run `python3 tools/batch_emit.py <names.json> --write`. It appends the
   notes section and inserts the aligned registry block, auto-filling
   `SWAT_FN_FN_<ADDR>` for anything not overridden.
4. **Verify**: `python3 tools/verify_hooks.py --exe-dir "<game folder>"`.
5. **Regenerate**: `python3 tools/rizin_import_symbols.py`.
6. **Apply** to a COPY (never the Cutter-open file):
   copy `swat-namedNN.rzdb` to temp as `swat-namedNN+1.rzdb`, run
   `python3 tools/rizin_import_symbols.py --apply <copy> <swat.exe>`, then copy
   the result into the game folder as `swat-namedNN+1.rzdb`.
7. **Record hashes**: `python3 tools/sweep_plan.py record <new project> <swat.exe> <start> <end>`.
8. **Commit + push** registry, import script, notes, hash DB.

## Conventions and hard-won pitfalls

- **REA target is always `swat_original.exe`**, never the patched exe.
- **Never apply to the project Cutter has open.** Work on a copy, then move it.
- **One REA session at a time** (open -> queries -> close). Do not run two REA
  owners concurrently.
- **Naming**: address-derived names `SWAT_FN_FN_<ADDR>` are placeholders for the
  naming pass; use descriptive names only when the pseudocode is clear, and mark
  guesses `(tentative)` in the comment.
- **Merged blobs**: a rizin "function" that spans many real functions returns
  10k-65k+ pseudocode units. Register it as a marker (`SWAT_FN_BIG_*`) - do not
  try to name its internals from the merged body.
- **REA-refused addresses**: some rizin functions are "mapped analysis
  address, not a function entry" for Ghidra. Register them as
  `SWAT_FN_FRAG_<ADDR>` and resolve later by opening the containing function.
- **Duplicate symbol names silently break renames**: `afr` refuses an address
  when the flag name already exists elsewhere, and C++ redefinition follows.
  `rizin_import_symbols.py` now aborts on duplicates - keep it that way; suffix
  later duplicates with `_<ADDR>`.
- **`aflj` size can lie** for odd entries (e.g. a 49-byte fn reported as 12k) -
  trust the decompiled body.
- Windows command lines are capped (~32k chars): chunk rizin command lists;
  `sweep_plan.py` and `rizin_import_symbols.py` already do.
- Library code (`flirt.*`, `sym.imp.*`) is intentionally left with rizin names.

## Next steps

1. **Pass 2** - see `notes/process/swat-gaps.md`: 12 fragments, 23 merged blobs. No
   true gaps remain.
2. **Pass 3 (naming)** - replace placeholder names. Suggestion from the
   discussion: prioritise by call-graph centrality (functions with the highest
   in-degree first), then leaves. Keep the old address name in the notes.
3. **Subsystem split** - only after naming: keep `swat_symbols.h` canonical and
   generate per-subsystem views rather than hand-maintaining several headers.
