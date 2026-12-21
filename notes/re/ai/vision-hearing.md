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

- Map the 14 `4E72C0` callers by AI subsystem (done below).
- Hearing: trace `5E2D50` callers or search actor fields written on sound events.
- Door/server aim reconciliation (`TraceAim 619060` client-only finding) is
  still open.

## LOS caller map (2026-12-21)

Callers of `4E72C0` grouped by the subsystem their own callers belong to:

- Officer path/navigation setup and scoring: `4CF300` (called from `511090`,
  the officer route setup), `4CD880` (from `4D17A0`), `4CE0B0` (from
  `4D1E50`), `4CE360` (from `4D1F00`), `4E6B50` (from the 4CC/4CD/4D3 path
  code), `4D32C0` (from `4BB8A0`, `4BC9C0`, `4C35E0`, `4F9720`, `4FA170`,
  `4FD5A0`, `4FF560`, `500000` - broad cover/AI route scoring).
- Command view / path command: `4CEE10`, `4F2CF0`, `4F2D70` (all called from
  `502990`).
- Entity/network factory & server update: `4CFAF0` (from `45C2B0`, `45C9E0`,
  `45CEB0`, `45D210`, `45D720`, `45DA00`, `45E1D0`, `4D3B70`).
- Actor AI internals: `4E9CD0` (from `4EB0B0`, `4EDB40`, `4EE130`,
  `4EE360`), `4FE840` (from `4F8330`, `50F180`, `50F270`).
- Officer behavior layer: `50A710` (from `507F40`, `5098F0`, `509D70`,
  `50B190`, `50B4D0`).
- Unclassified: `4C8240` (bool wrapper, called from `4E6470`).

Takeaway: the AI LOS ray is a general geometric visibility test shared by
navigation/path setup and cover scoring, not just perception.

## Path/route cluster follow-up (2026-12-21)

- `4E6470` (caller of the LOS bool wrapper `4C8240`): resolves the grid cell
  of `param_1` and of `this`, requires the same cell, calls
  `PLAN_FN(this, param_1)`, normalizes the direction (`4D69E0(4)`), compares
  it (`4D6EF0`) and returns 1 only when the direction matches and `4C8240`
  (LOS) passes. A combined same-cell + facing + LOS predicate.
- `502990` (dispatcher of `4CEE10`/`4F2CF0`/`4F2D70`): route build between
  two points. It scores the point distance (over `[0x6A76F4]^2` goes straight
  to `4D43B0` validation), resolves both points to path nodes via `4CEE10`,
  builds a route with `4F1470`/`4F3060`, and walks it with `4F2F60`.
  Endpoint snapping is `4F2CF0` (start) and `4F2D70` (start+end), both of
  which use the LOS test; final validation is `4D43B0` on both endpoints.
  Returns 0xFF (no), 1 (route accepted) or the `4D43B0` result.
