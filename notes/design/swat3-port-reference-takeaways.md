# Explicit takeaways from `swat3-port`

## Source reviewed

Reviewed the public [`kolim4801/swat3-port`](https://github.com/kolim4801/swat3-port)
repository at its `main` snapshot `961cdaaa35fd1debe1d17efe16648b6895d5cb8f`
(2026-12-16). This is a clean-room native port, not a disassembly project or
symbol map for our executable. Its feature descriptions and implementation
names are therefore leads to check against our own game data, binary, and
observations; they do not establish what any particular SWAT 3 address does.

## Explicit process lessons

- **Record findings as prose, layouts, and behavior descriptions.** The project
  says its executable analysis is notes-only and excludes decompiler output and
  binary snippets from its implementation repository. This fits our existing
  practice of keeping Ghidra output in temporary analysis folders and keeping
  reusable conclusions in `notes/`.
- **Prefer an observation or data source over a plausible explanation.** Its
  parity-gap document states “Unknown beats invented” and requires each claim
  to identify its source and evidence. For our address notes, distinguish
  binary observation (code/data reference), external lead, analyst inference,
  and runtime observation; keep the confidence and unresolved alternatives
  visible.
- **Inspect shipped data as well as code.** The plan calls out AI/configuration,
  mission, command, and navigation data as separate inputs to behavior. When a
  function appears to use a threshold, state code, or location, search for the
  corresponding tables and callers before attributing a meaning to a constant.
- **Design controlled behavior probes for questions static analysis leaves
  open.** The spatial-awareness matrix varies one condition at a time (for
  example, an open portal vs a closed door) and measures observable outcomes.
  Its protocol calls for repeated runs and records when a result is still
  pending on the original game.
- **Separate synthetic consistency from original-game parity.** The project
  explicitly corrected earlier claims: tests on synthetic worlds verified its
  own implementation, but did not count as measurements against the original.
  Apply the same distinction if we later use runtime checks to validate a
  decompilation hypothesis.
- **Keep subsystem boundaries explicit.** The architecture separates squad
  commands, perception, morale/compliance, and spatial propagation. For our
  binary map, this supports tracking command, actor-mode, pathing, and sensory
  state as linked but distinct field/caller groups rather than assuming one
  large “AI state” structure.
- **Use deterministic replay as a repeatability aid where possible.** The
  project uses fixed-tick seeded replays and compares digests across runs and
  platforms. That is useful inspiration for repeatable probes, but it is not
  evidence about the original engine's RNG or timing model.

## Caution recorded by the project itself

The project’s parity audit says some morale/compliance thresholds and scoring
rules had been invented, and calls for deriving them from `config.dat`, notes-only
binary analysis, and measured behavior. Its audit also says several spatial
probes had not yet been measured on the original. Therefore, the port’s code,
variable names, tactical categories, and claimed features are **not** direct
confirmation of our function names, field offsets, or game behavior. We can use
its documents to generate search terms and candidate probe cases, then confirm
each candidate independently.

## Source documents

- [Repository overview](https://github.com/kolim4801/swat3-port)
- [Agent rules / clean-room policy](https://github.com/kolim4801/swat3-port/blob/main/AGENTS.md)
- [Master plan: RE method and subsystem boundaries](https://github.com/kolim4801/swat3-port/blob/main/docs/plan/MASTER-PLAN.md)
- [Parity-gap audit, including corrections to invented assumptions](https://github.com/kolim4801/swat3-port/blob/main/docs/plan/PARITY-GAPS-AGY-20261118.md)
- [Spatial-awareness probe matrix and measurement status](https://github.com/kolim4801/swat3-port/blob/main/docs/plan/SA-PROBES.md)
