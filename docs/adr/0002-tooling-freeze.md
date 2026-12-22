# 0002 - Freeze the RE tooling

Date: 2026-12-19
Status: Accepted

## Context

The toolchain grew a lot: per-launch logs, the INT3 tracer with X/Y/Z
container fields and stack hints, the on-screen hit list, crash minidumps,
the dump analyzer, the trace report, MAP/WinDbg symbol export and the Cutter
bridge. Every tool costs maintenance, and building more tools started to
compete with using them.

## Decision

Tooling is frozen after one final extension: the `qol_trace` console
command (arm/disarm/list trace targets live). Any further extension must be
justified by a specific blocked question that the current tooling cannot
answer.

## Consequences

- Questions are answered with what exists; "we need a new tool" must name
  the blocked question first.
- The tracer and analyzer stay as they are; bugs get fixed, features do
  not get added speculatively.
