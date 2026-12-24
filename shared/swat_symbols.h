// Canonical registry of SWAT 3 (v2.1) absolute addresses: every hard-coded
// hex pointer in the ASI and renderer code resolves to a name here.
//
// Sources: our own reverse-engineering notes (notes/re/catalog/game-facts.md,
// notes/re/renderer/16bit-color-sites.md, renderer-re-notes.md) and the SWAT3Enhanced
// decompile (SWAT3Enhancedv1/source/game.json + src comments - the
// enhanced.h family is theirs, for the phase-4 port).
// Variants (800x600/1366/1920/4GB/no-menu exes) differ only in a few
// immediates/strings, never in these addresses (verified by byte-diff).
//
// Naming: SWAT_FN_* functions, SWAT_G_* globals/data, SWAT_VT_* vtables,
// SWAT_STR_* string literals, SWAT_SITE_* mid-function patch sites
// (expressed as BaseFunction + offset where the containing function is
// known), SWAT_EXE_* image facts.
//
// Add new findings to the family file they belong to (never inline a new
// hex address in code). If a name is later found wrong, fix the VALUE in
// its family file only.
//
// The registry is split by family into shared/symbols/*.h; this file is
// the umbrella that includes them. Include order is dependency order
// (a symbol may be defined in terms of an earlier one), not alphabetical.
#pragma once
#include <stdint.h>
#include "symbols/core.h"
#include "symbols/vtables.h"
#include "symbols/crt.h"
#include "symbols/containers.h"
#include "symbols/gameplay.h"
#include "symbols/ai.h"
#include "symbols/ui.h"
#include "symbols/net.h"
#include "symbols/engine.h"
#include "symbols/render.h"
#include "symbols/audio.h"
#include "symbols/models.h"
#include "symbols/generic.h"
#include "symbols/misc.h"
#include "symbols/sites.h"
#include "symbols/enhanced.h"
