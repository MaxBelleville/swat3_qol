#pragma once
#include "common.h"
#include "symbols.h"

// SWAT3Enhanced features ported to our patch style (phase 4): each file in
// asi/src/enhanced_*.cpp implements one feature behind its INI flag, using
// EnhancedHookEntry (5-byte jmp with expected-bytes check, like gamefix's
// Patch) and the SWAT_* address registry. Originals kept: struct layouts
// and logic from the Enhanced decompile (see notes/re/catalog/enhanced-decomp-findings.md).

// Patch a 5-byte E9 jump to `repl` at `at` iff the first 5 bytes equal
// `expect5` (extracted from swat_original.exe; prologues are identical on
// the Last Resort variant exes). Logs and returns false on mismatch.
bool EnhancedHookEntry(uintptr_t at, const void* expect5, void* repl);

void EnhancedInstallDiagnostics();    // FatalError logging (always first)
void EnhancedInstallDeferred();       // all other phase-4 features, at first present frame
void EnhancedInstallManualMode();     // [Gameplay.ManualMode]
void EnhancedInstallRadio();          // [Gameplay.Radio]
void EnhancedInstallShootDistance();  // [Misc] ShootDistance
void EnhancedInstallRandomMission();  // [Multiplayer] RandomMission
void EnhancedInstallDoors();          // [Gameplay.Doors] Incremental
void EnhancedInstallModCheck();       // [Multiplayer] RequireSameBuild
