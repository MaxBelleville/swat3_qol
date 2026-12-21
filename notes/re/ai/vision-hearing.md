# AI vision and hearing (started 2026-12-21)

Target swat.exe sha256 038bb1ee (REA/Ghidra 12.2).

## Vision / line of sight

- The AI LOS raycast is `FUN_004E72C0(candidatePos, observerPos, flagA, flagB)`:
  both points are grid ints converted to world as `v*1.5 + 0.2`; it traces via
  `46F550` with mask `0x210094` (A=0,B=0), `0x210080` (A=0,B=1),
  `0x10084` (A=1,B=0) or `0x10080` (A=1,B=1), and returns 1 only when the trace
  is clear (hit distance 1e8).
- `4E6B50` (FIND_VISIBLE_CANDIDATE) walks an array30 candidate list, computes
  the weighted distance to the query point, and returns the first index within
  radius `param_2` whose `4E72C0` check passes; -1 otherwise.
- 14 direct callers of `4E72C0`: `4C8240`, `4CD880`, `4CE0B0`, `4CE360`,
  `4CEE10`, `4CF300`, `4CFAF0`, `4D32C0`, `4E6B50`, `4E9CD0`, `4F2CF0`,
  `4F2D70`, `4FE840`, `50A710`.
- Other trace users in the AI range: `4EFDC0` (cover approach) via
  `TraceRayEx`, `51DEA0` (position interpolator with an optional wall trace,
  mask `0x210088`) and `4C55C0` via the world trace `46F8B0`.
- So "view cone = lookup, LOS = raycast" holds: candidate/cone filtering is
  data-driven, and `4E72C0` is the general LOS ray test.

## Hearing

- Not located yet. The only hearing-named symbol,
  `MODE_LEADER_CAN_HEAR_4BB540`, is actually a plain actor check
  (active && condition == 5), not a hearing test.
- Hearing presumably runs through sound events (the `5E2D50` event dispatch
  family) or an actor "heard" field; unresolved.

## Next

- Map the 14 `4E72C0` callers by AI subsystem (threat/cover/target) and the
  cone/candidate producer feeding `4E6B50`.
- Hearing: trace `5E2D50` callers or search actor fields written on sound events.
- Door/server aim reconciliation (`TraceAim 619060` client-only finding) is
  still open.
