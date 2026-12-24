# Menu Simplification Plan

## Goal
Eliminate the need for tier-specific `.dat` files (m1nu/m2nu/m3nu.dat) by either:
1. Making menus `.con`-driven (text-based, resolution-independent), or
2. Using a single master `.dat` with runtime coordinate scaling, or
3. A hybrid: `.con` for new/custom screens, scaled `.dat` for stock screens.

## Current State

### How menus work today
- **Main menu** (`SCREEN_MAIN_UPDATE` 0x48CE20, `ENSURE_MENU_SCREEN` 0x4081A0): native/hardcoded
- **Screen stack** (`SCREEN_STACK_OP` 0x406720, `SCREEN_POP` 0x4068F0): native
- **Options/LAN/WON screens**: `.con`-driven via `prompt` (0x424AB0) → `BIG_527140` (0x527140, the .con interpreter)
- **Menu layout data**: `.dat` files (m1nu/m2nu/m3nu.dat) — binary, 986 screens, absolute coordinates
- **Menu strings**: `MenuStrings.dat` (text layout database)
- **Resolution selection**: exe variant swaps (marker byte at offset 721) + tier-specific `.res` mount + `.dat` name globals at 0x695560/0x696468

### What's documented
- `.con` interpreter: `notes/re/ui/menu-systems.md` (keyword chain, widget records, screen stack)
- Menu `.dat` reference: `notes/re/renderer/renderer-re-notes.md` (line 78, 986 screens)
- Menu resolution globals: `notes/re/catalog/game-facts.md` (lines 418-440)
- `.con` inventory: `notes/re/ui/menu-con-inventory.md`
- UI widget base: `notes/re/ui/ui-widget-base-and-property-records.md`

### What's NOT documented (gaps)
1. **`.dat` binary format** — no spec for screen records, coordinate encoding, or widget references
2. **Screen loading pipeline** — how `ENSURE_MENU_SCREEN` / `SCREEN_STACK_OP` consume `.dat` data
3. **Menu coordinate transform** — how 800×600 base coordinates become 1920×1080 on screen
4. **Widget record format** — `promptctrl` widget records (PARSE_WIDGET_PROPERTY_RECORD_535CC0)
5. **Main menu native screen** — `SCREEN_MAIN_UPDATE` internals, button layout, navigation
6. **Resolution scaling** — whether the engine scales or uses tier-specific layouts

## Reverse Engineering Plan

### Phase 1: `.dat` format (highest value)
**Target:** `m1nu.dat` / `m2nu.dat` / `m3nu.dat` (from `Swatdata.res` or loose files)

**Tasks:**
1. Extract `.dat` files from `Swatdata.res` (ZIP member: `SWATDATA/Data/Global/MENU.DAT` or `m1nu.dat`)
2. Hex-dump and identify header structure (magic, version, screen count, offsets)
3. Identify screen record format (ID, coordinates, widget references, art names)
4. Compare m1nu/m2nu/m3nu to find which fields differ (coordinates only? art names too?)
5. Document format in `notes/re/ui/menu-dat-format.md`

**Tools:** REA (binary analysis), hex editor, Python (struct parsing)

**Estimated effort:** 2-3 sessions

### Phase 2: Screen loading pipeline
**Target:** `ENSURE_MENU_SCREEN` (0x4081A0), `SCREEN_STACK_OP` (0x406720)

**Tasks:**
1. Decompile both functions with REA
2. Identify how `.dat` records are read (file I/O, parsing, caching)
3. Find the screen lookup table (screen ID → record offset)
4. Identify the coordinate transform path (raw .dat coords → screen pixels)
5. Document in `notes/re/ui/menu-screen-loading.md`

**Tools:** REA (decompile + assembly), trace logging

**Estimated effort:** 2-3 sessions

### Phase 3: `.con` interpreter deep-dive
**Target:** `BIG_527140` (0x527140, 3,935 bytes), `PROCESS_526A50` (0x526A50, 1,314 bytes)

**Tasks:**
1. Full decompile of BIG_527140 (keyword chain, widget record parsing)
2. Identify all supported keywords and their argument formats
3. Identify how widget records reference screen positions
4. Test extending `.con` to cover main menu screens
5. Document in `notes/re/ui/con-interpreter-spec.md`

**Tools:** REA, qolmenu.con experimentation

**Estimated effort:** 2-3 sessions

### Phase 4: Resolution scaling proof-of-concept
**Target:** Hook `ENSURE_MENU_SCREEN` or the `.dat` loader

**Tasks:**
1. Find the point where `.dat` coordinates are consumed (screen pixel positions)
2. Hook it to scale coordinates from a master resolution (e.g., 1920×1080) to target
3. Test with m3nu.dat at 800×600 and 1366×768
4. Handle art asset name resolution (tier-specific BMP names)
5. Implement in ASI as a config option (`MenuScale=1`)

**Tools:** ASI code, REA for hook points

**Estimated effort:** 3-4 sessions

### Phase 5: Main menu native screen — COMPLETE

**Finding:** `SCREEN_MAIN_UPDATE` (0x48CE20) is actually a 3D scene renderer, not the 2D menu layout code. The main menu button layout comes from MENU.DAT (MainMenu section), not hardcoded in the exe.

**Conclusion:** Phase 5 is effectively unnecessary for basic menu customization. The main menu is already data-driven through MENU.DAT. The only hardcoded parts are screen management (stack, resolution, .con parsing) which don't need modification for menu editing.

**Documented in:** `notes/re/ui/main-menu-native-screen.md`

## Recommended Starting Point

**Phase 1 (`.dat` format)** is the highest-value first step because:
- It's a pure data format — no code hooks needed initially
- Understanding it unlocks both Option B (scaling) and Option D (generation)
- The `.dat` files are available in `Swatdata.res` (ZIP-extractable)
- It's the blocker for everything else

## Files to create
- `notes/re/ui/menu-dat-format.md` — `.dat` binary spec
- `notes/re/ui/menu-screen-loading.md` — screen loading pipeline
- `notes/re/ui/con-interpreter-spec.md` — full `.con` keyword reference
- `shared/symbols/menu.h` — menu system symbols (functions, globals, structs)

## Quick wins already available
- `.con` files work today for custom screens (qolmenu.con pattern)
- The community has documented which `.con` files are dead vs. live
- Resolution scaling at the exe level already works (tier-specific exes)
- **MENU.DAT is already text-based** — no binary format to crack (Phase 1 complete)

## Phase 1 Results (COMPLETE)

### Discovery: MENU.DAT is text, not binary
`MENU.DAT` (`SWATDATA/Data/Global/MENU.DAT`, 1.49 MB) is a hierarchical text format with 24 screens. Format documented in `notes/re/ui/menu-dat-format.md`.

### No m1nu/m2nu/m3nu.dat files exist
The exe references these names but falls back to `menu.dat`. The "tier-specific .dat" problem doesn't actually exist — there's one MENU.DAT with 800×600 base coordinates, scaled by the engine.

### .con interpreter (BIG_527140)
Large keyword-dispatch function (3,935 bytes). Parses .con strings via SSCANF into up to 12 fields, dispatches by screen type name (EPrompt, LANLobby, WONLoginStatus, etc.). Each type creates a widget container with specific dimensions. Uses 800×600 base coordinates (local_604 rect).

### Coordinate scaling
Menu resolution globals at 0x6c0d68/0x6c0d6c (800×600 default, varies by exe variant). Set via `(*in_ECX + 0x84)(DAT_006c0d68, DAT_006c0d6c, 0, 0)` in ENSURE_MENU_SCREEN. The engine scales 800×600 base coords to this resolution.

### Updated effort estimates
- Phase 2 (screen loading): REDUCED — coordinate scaling already understood (800×600 → menu resolution)
- Phase 3 (.con interpreter): Still valuable but less critical — .con already works
- Phase 4 (runtime scaling): MAY NOT BE NEEDED — engine already scales
- Phase 5 (main menu native): Still needed for main menu modification

### Practical path forward
1. **Edit MENU.DAT directly** — it's already text, coordinates are 800×600
2. **Use .con files** for new screens (qolmenu.con pattern)
3. **Tier-specific artwork** via .res mounting (already works)
4. **Main menu** is the only hardcoded part (SCREEN_MAIN_UPDATE 0x48CE20) — needs Phase 5 if modification desired