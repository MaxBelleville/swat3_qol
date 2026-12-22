# 0003 - Tier vocabulary for function names

Date: 2026-12-19
Status: Accepted

## Context

Thousands of functions have names of very different quality:
address placeholders, body-shape descriptions, family/template names and
fully semantic names. Without explicit tiers, "tons of generic names"
could never be declared acceptable or unacceptable, and batch reports had
no common scale.

## Decision

Adopt the tiers defined in GLOSSARY.md:

- Tier 1: address only - unacceptable.
- Tier 1.5: shape name (`PROCESS_`, `CTOR_`, `DTOR_`, `WRAP_`) - debt for
  game code.
- Tier 2: family/role name - permanently accepted for boilerplate.
- Tier 3: semantic name with an evidence note - required for game logic.

Every batch report states tier movement.

## Consequences

- "Generic names left" becomes a measurable debt class rather than a vague
  complaint.
- Boilerplate families can be closed forever at tier 2.
- Game-logic shape names remain open debt, which is a large but explicit
  backlog.
