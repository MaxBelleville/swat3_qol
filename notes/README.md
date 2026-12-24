# Notes

Reverse-engineering notes, grouped by purpose.

| Folder | What |
|---|---|
| `re/` | Findings about swat.exe, by subsystem: `ai/`, `ui/`, `runtime/`, `mission/`, `renderer/`, `audio/`, `models/`, and `catalog/` for cross-cutting catalogs (`game-facts`, `swat-exe-functions`, `unknown-systems-map`, `enhanced-decomp-findings`, `m7-enhanced-parity`). |
| `process/` | Method and planning: handover, naming passes, gap lists, the ASI rework plan, the interconnection review, and sweep candidate lists. |
| `design/` | Clean-room feature designs: the tactical team AI spec and modern architecture, plus takeaways from the `swat3-port` project. |
| `reference/` | External artifacts from earlier releases (readmes, ini references, renderer function/string dumps). |

Rules of thumb:

- One system per note; name the file after the system.
- Record evidence and open questions, not just names.
- `re/catalog/swat-exe-functions.md` is the chronological batch log - search it
  by address. Per-system notes are written when a batch closes a question.
- Addresses themselves always live in `shared/symbols/`, never in a note.
