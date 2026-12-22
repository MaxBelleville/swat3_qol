# 0001 - Feature-driven reverse engineering

Date: 2026-12-19
Status: Accepted

## Context

The named sweep finished (0 address placeholders), yet progress felt
unordered: batches were chosen by address order or whatever looked
interesting, with no way to say whether a week of work mattered. The
project exists to support features and understanding, not to name every
byte for its own sake.

## Decision

RE priority is derived from the project's feature drivers (mission map
processing, Enhanced parity, AI/officer features, menu systems - see
PLAN.md). Runtime hotness is the tie-breaker; strict address order is used
only for cleanup. Each session must close one question or differentiate
one family, recorded in notes and the registry.

## Consequences

- Some generic families stay unnamed for a long time by design; that is
  acceptable as long as the drivers are moving.
- Every batch must state which driver it serves.
- Address-order sweeps are a maintenance tool, not the default.
