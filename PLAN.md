# PLAN

Goal: make SWAT 3 easier to extend and understand. Decompilation is a
means - enough understanding to add features safely - not a one-to-one
recreation of the code.

## Drivers (RE priority is derived from these)

1. **Mission map processing** - how swat reads meshes, entities, lightmaps,
   portals etc. from the `.scn`.
2. **Enhanced feature parity** (the SWAT3Enhanced feature set).
3. **AI/officer features** - officer AI, suspect/civilian AI, the UI
   control family, the per-frame hub.
4. **Main menu systems** - hardcoded screens vs `.con`-driven ones.

## Deep subsystems this quarter

- Officer AI / cover-choice.
- The per-frame hub and its subscriber classes.

## Quality target

Tiered (see `GLOSSARY.md`): every function at least tier 2; game-logic
functions at tier 3; boilerplate may stay tier 2 permanently. Shape names
are debt (tier 1.5).

## Working rules

- Feature-driven priority; runtime-hotness as tie-breaker; address order
  only for cleanup.
- **One closed question or one differentiated family per session**,
  recorded in notes and the registry. No session ends with only more names.
- Tooling is frozen: an extension needs a specific blocked question. The
  final agreed extension is the `qol_trace` console command.
- Patch/hook-level understanding for every system touched; deep
  (reimplementable) only for the two subsystems above.

## Milestones

- [x] **M1** - PLAN/GLOSSARY/ADRs in the repo (this document set).
- [x] **M2** - `qol_trace` console command (arm/disarm/list trace targets
      live, no ini edit + relaunch).
- [x] **M3** - Mission map processing pipeline mapped (mesh/entity/
      lightmap/portal loading from `.scn`) with named stages.
      *(2026-12-19: load pipeline mapped end to end in
      `notes/re/mission/mission-loading.md` — open/validate → solids/lumps → entities →
      lights → cells → portals (+graph linking) → lightmap headers/pages.
      Remaining work is render-side consumption, tracked as M3R.)*
- [x] **M3R** - Render-side consumption of the loaded data.
      *(2026-12-20: lightmap pages traced - they join the common texture
      pipeline (page slot 0x30 <- TEXTURE_LOAD_FROM_STREAM), no special
      consumer; the 20,380-byte "gap" resolved as per-vertex shading data
      (runtime read sizes matched exactly); second SCENE_LOAD_SOLIDS pass
      mechanics decompiled (same key, param 1 then 0 - parameter semantics
      open); cell+0x94 writer not statically findable (documented - needs a
      debugger watchpoint). Residual details are in
      notes/re/mission/mission-loading.md.)*
- [x] **M4** - Officer AI cover-choice subsystem deeply mapped.
      *(2026-12-19: full chain mapped in `notes/re/ai/officer-ai-cover-choice.md` -
      wheel selection -> case -> builder -> BIG_4E3A10 ->
      SET_OFFICER_ACTION_STATE (+0x14 action enum, +0x24 command id) -> HUD
      text only; autonomous path Think gated by session mode + actor+0xB1C;
      cases 5/6 = restrain; side marker = soft cover-side preference; no
      timer intervals (per-frame alternating driver). One low-value byte
      (+0x2D tag) left open.)*
- [x] **M5** - Per-frame hub subscriber classes fully enumerated and named.
      *(2026-12-19: hub = one engine container (ENGINE+0x488, vtable 0x65D4E4);
      BROADCAST_VT4C is a generic list method on many containers, so only
      engine-hub-X0-attributed entries count. Engine hub spine = 8 classes:
      text object, console object, 54C-cluster object (always); server,
      world, 660D60 UI object (mission); control menu, subsystem-D object
      (intermittent). All registered as SWAT_VT_* in the registry. Insert /
      remove sites: LIST_INSERT from WORLD_TICK and PROCESS_KEY_D; raw heap
      inserts account for most additions. See notes/re/runtime/vt4c-broadcast-hub.md.)*
- [x] **M6** - Menu systems inventory (hardcoded screens vs `.con` files).
      *(2026-12-19: inventory in `notes/re/ui/menu-systems.md` +
      `notes/re/ui/menu-con-inventory.md` - layered system: 5 shipped .con scripts
      (Options, LAN lobby, WON screens) + MENU.DAT (24 sections, from
      Swatdata.res) + native code. Interpreter = prompt-name factory
      BIG_527140 (29 names). Native centering helper identified:
      SCREEN_BG_LOAD_CENTER_54BA00 uses [FS+0x6C/+0x70] screen dims - the
      future scaling feature is outside the decomp plan.)*
- [x] **M7** - Enhanced parity gaps closed.
      *(2026-12-19: parity inventory in `notes/re/catalog/m7-enhanced-parity.md` -
      25/28 Enhanced hook addresses identical in our code; texture-limit
      hooks replaced by immediate patches in the same functions; draw
      distance keeps our far-plane patch (UpdateViewport decision
      documented); defaults/ranges verified. Remaining: in-game behavioural
      checklist per feature.)*

## Feature backlog + decomp prerequisites (2026-12-19)

- **Texture 32-bit (A) - implemented (default off).** `Texture32Bit` detours
  the five CPU texture converters + class-B mip generation to format-aware
  replacements (frontend registry decides 8888 vs original code); lightmap
  pages stay with `Lightmap32Bit`. `Menu32Bit` does the same for sprite/menu
  bitmaps (gated to menus - mission sprites are also written by font/HUD
  code). Verified in missione + menus 2026-12-20. `Surface32Bit` was removed
  as not viable (display lock writers + asset colour keys; see
  `16bit-color-sites.md`). Bug found and fixed en route: the TEX_CREATE
  size-limit sites pointed at the wrong base function, so
  `PatchTextureLimit` never applied (fatal on 512px textures).
- **AI improvement (B) - best supported after M4.** Have: cover-choice
  machine, action-state enum (+0x14), command id (+0x24), wheel dispatch,
  officer collections (stride 0x688/0x5E8/0x54C). Ideas: integrate
  TeamYield with real officer state instead of raw position writes;
  suspect reaction tuning (the community's `aisuspecttime` is clamped to
  20 - find the clamp). Decomp needed: suspect AI reaction-time clamp,
  officer command builder interiors (0x4E13xx-0x4E30xx), action-state
  consumer beyond the HUD.
- **Ragdoll from real SWAT data (C) - not ready.** Ragdoll is renderer-side
  with joint limits; real skeleton needs the engine bone/joint structures,
  not yet mapped (only ANIMATION_SECTION_LOAD named). Decomp needed:
  officer skeleton/actor animation data layout, joint transforms.
- **Interconnection generally (D)** - the ongoing program; each item above
  feeds it. Review 2026-12-20: `notes/process/interconnection-review.md` -
  rag.cpp is fully standalone (biggest win; skeleton seam known),
  TeamYield writes positions directly (needs builder-interior decomp),
  cells.cpp reimplements the BSP walk the engine already has.

## Current focus

M4 done. Next candidates: M3R (render-side consumption - feeds visual
effects and proper AO), M5 (per-frame hub subscribers) or M6 (menu
systems). See `notes/re/mission/mission-loading.md` and
`notes/re/ai/officer-ai-cover-choice.md` for the state of each.

M4 session plan (from the note's open questions):
1. Runtime shape: trace `0x4F39D0` (state update), `0x4F45B0` (Think) and
   the selectors `0x4F4A60/0x4F4B30/0x4F4CD0/0x4F4E20` during a mission with
   officers issued move/cover orders - counts give selector priority.
2. Scheduling: read the timer registration at `0x4DC8xx` statically, then
   trace the four budgeted passes `0x4DC9B0/0x4DCE00/0x4DCFF0/0x4DD190`.
3. Candidate array: map the `0x30`-byte record family `0x4E65B0-0x4E6E60`
   (fillers `0x4E8600` modes vs readers `0x4E6B50` etc.).
4. Cases 5/6 + Idle: read `0x4F7900`, `0x4F7DF0`, `0x4F8FF0` statically.
5. Close with a feature: pick one officer-AI QoL feature justified by the
   findings.
