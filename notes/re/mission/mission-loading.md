# Mission / map loading pipeline (M3)

Evidence: trace waves 1–4 + SP/LAN comparison, logs
`ASITrace-134934/135310/135621/140026/140208/140636/141029/141321/141607/141852.log`.
Fn-dump sampler is only a breadcrumb source (stack-resident, 10 Hz); presence in
fn_dump repeatedly proved *not* called (e.g. `ENTITY_CREATE_PARAMS` 0x45DCE0
never fired in 4 traced loads).

## Confirmed order (single mission click, boot timestamps vary)

1. `ENGINE_COMMAND` (0x407D10) →
   `START_SINGLE_PLAYER` (0x406A00) — formats `<name>.scn` (suffix global
   0x6B02A4), resolves via engine FS object (`*(*(0x6B0448)+4)`, vtable slot 3,
   260-byte buffer), hash fallback `RM_MODS_REGISTERED` (0x42ABC0) on
   engine+0x7F8 (game-facts.md:546).
   - `WORLD_INIT` (0x406FF0) is its first traced callee (`SSP+0x13B`, DX=10).
2. `SCREEN_MODE_SWITCH` (0x4498A0) ×3 from `STOP_AND_RESTART` (0x44A780,
   args 1/2/3); the third entry calls onward.
   - `SERVER_START` (0x45F140) ← `SMS+0x70` (X1=0x31F, X2=6, A3=3 every run);
     `FORWARD_449A90` (0x407410) ← `SERVER_START+0x52` — shared early-init step,
     also called from `MISSION_START_SEQUENCE+0x3A`.
3. **`.scn`/world build window** — inside `SERVER_START` between `+0x52`
   FORWARD and `+0x8B0` (wide trace gap: `CAMPAIGN_OBJ_DTOR_B` ×489–588 bursts).
   Determined order inside the window:
   a. `TEXTURE_LOAD_FROM_STREAM` (0x5661F0) ×494 ← `TEXTURE_CREATE+0x285`;
      first stream named `default`. Textures load *before* entities/grid.
   b. Entity registration loop ×201 (SP MissionA): blob at 0x6067A0 interior
      offsets `+0x7E9/+0x831` → `ENTITY_REGISTER_OR_UNLINK_4347F0`
      (formerly `COND_DESTROY`) → `ADD_ENTITY_IF_ABSENT` (0x460A60) at `+0x1A`.
      The same blob interior (`+0x125B` etc.) resolves the 8 equipment names
      (`1911`, `Flashbang`, `CSGas`, `Semtex`, `Handcuffs`, `Chemlite`,
      `Toolkit`, `Optiwand`) via `FIND_BY_NAME_622B00` ×40 (8×5).
   c. `INIT_OFFICER_AI_SPATIAL_DATA_4D7540` (caller `RANGE_GET+0xC4E`) →
      `LOAD_CUBE_CELL_MAP_4D08D0` at `+0x46` (DI/A2 = 93 = grid size).
      Grid build (deterministic for a given mission):
      `CALC_CELL_GRID_DIMS` ×9 from `LOAD_CUBE+0x1C7`, then `BUILD_CELL_GRID`
      (0x4C8C20) ×9 from `LOAD_CUBE+0x39B`; each build = `CALC` (`+0x60`) →
      `GRID_INIT_TABLE` (0x4C9020) burst from `+0x91` (2016, then
      32/35/64/40/180/135/432/210) → `ASSIGN_POINTS_TO_CELLS` at `+0x281`.
      Total `GRID_INIT_TABLE` = 3,144 (MissionA SP).
4. `BIG_INIT_453230` (0x453230) ← `SERVER_START+0x8B0` →
   `FILE_LOAD_ENTRIES` (0x44C920) loads `objectives.dat` (A0/Y string),
   → `OBJECTIVE_CHECK` (0x44D4D0) at `FILE_LOAD+0x18D`, pairs (4,2)×2.
   Datatables reload in the same window: `DATATABLE_FIND` (0x401350) ×92 at
   boot and ×92 again pre-mission (A3 = `guns.dat` ptr / entry indices 0–44;
   table head `ammodefs.dat`), caller `AMMO_FORMAT_PARSE+0xD5`.
   Preceded by `TABLE_UNLOAD → NULLSUB_56B8F0` ×1.
5. `MISSION_START_SEQUENCE` (0x41B780) ← `SCREEN_MODE_SWITCH+0x85` — same SMS
   invocation as step 2, on return from `SERVER_START` (explains the missing
   adjacent SMS hit). `FORWARD_449A90` ← `MSS+0x3A`.
   - `BIG_LOAD_TABLES` (0x453A20) ← `WORLD_BLOB_ATTACH+0xD4` →
     `FILE_LOAD_ENTRIES` (`objectives.dat` again) — objectives loading
     brackets MSS.
   - `ENTITY_REGISTER_OR_UNLINK` ← `MSS+0xC2`: MSS re-registers the same
     entity set the blob registered in 3b (counts always equal: 195=195 SP,
     30=30 LAN). Plus `CTOR_HEAP_5EB350+0x160F` callers (97 SP / 35 LAN).
6. Mission live boundary: `WORLD_TICK+0x4E3 → BIG_497390` ×1, then
   `TICK_PRIMARY_OFFICER_AI → UPDATE_OFFICER_AI_STATE` loop.
   Set-bit burst `SET_BIT_5E0DB0` ×482–578 (data-dependent) sits in the
   pre-MSS load window from `BULLET_HIT_HANDLER+0x3DE9` blob offsets.
7. Mission tail/exit: `SUM_VCALL1C_30_55F700` fired once in Wave 3 creating
   64×64 textures via `TEXTURE_CREATE` ×12 — unconfirmed phase (debrief?);
   never fired in SP+LAN session with direct quits. `ENTITY_FACTORY_CTOR`
   ×1 at log end (← `ENGINE_DTOR_BODY`) looks like a teardown artifact.
   `SCREEN_STACK_OP` ← `POST_MISSION_DISPATCH+0x136` marks exit to menu.

## Negative results (armed, never fired in traced loads)

`STREAM_READ_ENTRIES`/`STREAM_READ_ENTRY` (0x44CD50/0x44D420),
`CAMPAIGN_LOAD_BY_INDEX`, `ENTITY_CREATE_PARAMS`, `START_FROM_PARAMS`,
`PARSE_WIDGET_PROPERTY_RECORD`, `SCREEN_MAIN_UPDATE`, `MISSION_CLEANUP`,
`BIG_WHEEL_MODE_SWITCH`, `JOIN_RESULT_APPLY_LAN`, `AI_SELECT_WEIGHTED_STATE`,
`SET_MEMBER_1C`, `SET_FIELD_F8`, `WRAP_627840`, `STREAM_DETACH_5B9F20`,
`BIG_STRINGTABLE_BUILD`, `GET_ARG0`, `CTOR_668FE0`, `FIND_520270`,
`CRIT_DELETE_WRAPPER_B`.

## Mid-blob entry finding

`DTOR_669208` (0x6067A0) entry byte never executed in SP or LAN loads
(arm verified installed) while its interior offsets `+0x7E9/+0x831/+0x852`
called `ENTITY_REGISTER_OR_UNLINK` 242 times. Execution enters the merged
blob past its entry (shared chunk). Entry-point tracing cannot see it;
arm interior offsets instead. The registry name is kept — the entry byte's
own role (comment claims dtor for vptr 0x669208) is unverified either way.

## M3R start - render-side (2026-12-20)

- `DISPATCH_57E410` (0x57E410, 501 B, caller `WRAP_57E410_55E690+0x2B`): scene
  state dispatcher. Mode checks `[+0x240]==4`, `[+0x244]==3`; clears
  `[edx+0x418]`, `[esi+0x1FEBC]/[+0x1FEB8]`; calls TEXTURE_CONVERT,
  PROCESS_56BCA0, PROCESS_BIG_56C2B0, SET_STATE3_57A2D0, BUILD_SHORTS_57A870,
  SUM_LOOP_57EAF0, VCALL_GLOBAL8_57A310.
- Lightmap page object vtable = `0x665D48` (ctor `CTOR_665D48_584F70`, base
  `CTOR_665968_56AF70`): slot 0x2C = `0x585020` (page init, called with
  128,128,1), slot 0x30 = `0x585150`, slot 2 = `INIT_STATE_5854A0`, slot 5 =
  `0x586C30`. These slots are the candidates for page upload/bind at draw.
- Next trace candidate: `0x585020,0x585150,0x5854A0,0x57E410` during a
  mission (render) to see which slots run per frame.

Traced (ASITrace-002427.log): DISPATCH_57E410 x1,597 always from
WRAP_57E410_55E690+0x2B; page slot 0x2C (0x585020) x1,070 (733 from
NULLSUB_585560+0xEE, 296 from 584FB0+0x22D, 29 from
CELL_LIGHTMAP_PAGES_INIT+0x17A); page slot 0x30 (0x585150) x296 ALL from
TEXTURE_LOAD_FROM_STREAM+0x4E. Conclusion: lightmap pages have no special
draw consumer - they join the common texture pipeline (page = texture with
a lightmap-specific producer).

## Still unknown (M3 remainder)

- Portal graph construction inside `BUILD_CELL_GRID` interior.
- `SUM_VCALL1C_30` phase (debrief hypothesis).
- Why texture bulk-load (494) precedes entity/grid phases — surface builder
  identity (`TEXTURE_CREATE` callers beyond the stream loader).

## Static finds (2026-12-19, rizin headless on swat-named186 copy)

The `.scn` lump reader chain is found:

- `START_SINGLE_PLAYER` (0x406A00): builds `<name>.scn` via CRT_SPRINTF
  (`%s%s`, suffix `[0x6B02A4]` = ptr to `.scn` at 0x6B02E0), resolves via
  `[[0x6B0448]+4]` subobject vtable **slot 3** (`call [eax+0xC]` at 0x406A65,
  args path/out260/260), hash fallback `RM_MODS_REGISTERED` on engine+0x7F8.
  FS global `[0x6B0448]` statically points to object 0x6CAD10 (BSS).
- `REGISTER_MISSION_SCENE_4280A0` (formerly `PROCESS_BIG_4280A0`): parses
  `missioninfo.dat` section, calls `OPEN_SCENE`, registers stream into the
  maps BST (`RM_APP_GET_MAPS`, `BST_INSERT2`). Registered as callback
  (pushed at 0x42754B next to `REGISTER_SEARCH_DIRS`); no direct E8 callers.
- `OPEN_SCENE` (0x428540, 189 B): FS open (slot +4), reads 0x98 header via
  stream vtable **slot +0x14**, checks magic `0x4D53434E` ("NCSM") and
  version `0x10D` (269), rewinds (slot 0, arg 1). Error strings
  "Couldn't find mission scene %s in %s", "Invalid magic/version…".
- `SCENE_LOAD_SOLIDS_57D760` (new; vtable 0x665C28 slot 8): independent
  header validation (same 0x98/NCSM/269), then solids loop —
  idx0: alloc 0x140 `wsolid` (`CTOR_665820_560410`), else alloc 0x168
  `dsolid` (`CTOR_6659B0`); each: seek via FS vtable +0x80, call
  **vtable +0x30 load(stream)**, push into vec at this+0x30.
  - `WSOLID_LOAD_57F010` (formerly `PROCESS_C_57F010`): wsolid vtable
    0x665C5C slot 12. **The world-solid lump reader.**
  - `DSOLID_LOAD_56EAC0` (new): dsolid vtable 0x6659B0 slot 12.
    **The dynamic-solid lump reader.**

Trace-confirmed on sample.scn (ASITrace-143917.log, armed live at 6.45 s):
`SCENE_LOAD_SOLIDS` ×2 (same "Sample.s…" loader object; second call +0.80 s,
A1=100, no solid loads after it in capture), `WSOLID_LOAD` ×24,
`DSOLID_LOAD` ×23 — exactly sample's 24 solids. Sequence per solid:
wsolid idx0 called directly; each dsolid (idx1–23) called from
`SCENE_LOAD_SOLIDS` (return at 0x57D9DB, the `[eax+0x30]` site) and in turn
calls `WSOLID_LOAD` at +0x17 — i.e. 57F010 is the shared base lump reader,
56EAC0 the dsolid override. Object name strings decode in X fields
("wsolid"/"dsolid"/"Sample.s…"). All 24 solids loaded within ~50 ms.
`0x42754B` and `REGISTER_MISSION_SCENE` never fired — both are boot-time
(searched-dir registration at app init, before the 6.45 s arming); arm via
ini from boot to catch them. `0x6B02A4` is a data address (suffix ptr) —
INT3 there never fires and corrupts the pointer byte while armed; do not
trace data addresses.

Boot registration (ASITrace-144402.log, ini-armed from start): at app init
`FILEMGR_BUILD` pushes the `REGISTER_MISSION_SCENE` callback (site
0x42754B, ×1), then `FILEMGR_OPEN` invokes it ×11 in the first 0.41 s —
11 installed mission scenes registered, each via `OPEN_SCENE` validation.
This is startup scene enumeration, not mission load.

Live wave on sample (ASITrace-144313.log): `WSOLID_LOAD` ×24 /
`PROCESS_57F3E0` ×24 (all from `WSOLID_LOAD+0x259`), `SCENE_LOAD_SOLIDS` ×2
(caller `GET_OR_CREATE_F_55E380+0x1F9`). `PROCESS_57F3E0` internally loops
get-or-create/get-table pairs (`GET_OR_CREATE_I_55F8F0` /
`GET_TABLE_55FC00`): 5,221 pairs total — ~4,982 for world solid0, ~39–41
for three dsolids, 6 each for the other twenty. Consistent with
per-surface texture-name resolution (SCNEdit `calcUniqueTexturesNames`
stage); argument strings are heap-resident (no .rdata decodes).

## WSOLID_LOAD interior (static, vs SCNEdit CSolidLoader)

`WSOLID_LOAD_57F010` is monolithic; `DSOLID_LOAD_56EAC0` is a pure wrapper
(call base, ret). Stage order inside the base loader:

1. Read 0x28 header (10 u32 counts) via stream slot +0x14.
2. `ARRAY_CONSTRUCT` 84-byte elements (in-memory surf array; file surf = 72 B).
3. Heap resize/init on solid+0xDC secondary heap, zero-fill, `[solid+0xD8]=1`.
4. `PROCESS_57F3E0` (= SCNEdit `loadSurfs`): per surf — read 72 B surf
   record, get-or-create texture by name (`GET_OR_CREATE_I` + `GET_TABLE`
   on FS global), if hasVertexColors alloc `4*faceidxlen` shading and read
   it, store via `HEAP_FN_5560A0`. Trace: 5,221 texture resolutions
   (world solid ~4,982 surfs).
5. Bulk reads via slot +0x14 in SCNEdit order, element sizes ×16 (nodes),
   ×16 (planes), ×12 (verts vec3), ×8 (uv vec2), ×4 (vertidx), ×4 (uvidx),
   ×36 (projection basis). Function ends — **no cells/names stage here**.

`SCENE_LOAD_SOLIDS` post-loop (after all solids): `GET_OR_CREATE_F`,
stream read, `HEAP_INIT`, `FRAG_56ADF0`, vec push, then a
`FIND_BY_STRCMP_56AF20` + `STRNICMP` loop (entity classname matching —
SCNEdit `loadEntities` special classnames), `PROCESS_5706E0`, vtable
+0x88/+0x80 calls, heap clear/dtor at end. Cells/portals and lightmaps
must live in this post-loop (candidates: `PROCESS_5706E0`, `FRAG_56ADF0`)
or in the second `SCENE_LOAD_SOLIDS` invocation (+0.8 s, A1=100).
No runtime "lightmap" strings exist (editor/UI only: `blmaps`,
`Create lightmaps` at 0x6B16CB area).

Next trace (sample): `0x57F3E0,0x5706E0,0x56ADF0,0x56AF20,0x57D760` —
counts fingerprint the stages (24 = per-solid/cells?, 311 = per-entity,
~4,982 = per-surface texture resolution already confirmed for 57F3E0).

Trace-confirmed on sample (ASITrace-151346.log):
- `PROCESS_57F3E0` ×24 (loadSurfs, all solids in first 50 ms).
- `FRAG_56ADF0` ×1,916, all from `SCENE_LOAD_SOLIDS+0x372` — per-field
  entity reads (~6.2 fields/ent × 311 ents; SCNEdit `loadEntities` inner loop).
- `FIND_BY_STRCMP_56AF20` from `SLS+0x3B0` ×**311** = n_ents exactly —
  one classname lookup per entity (strings: `classname`, `TargetName`,
  `Origin`, `Target`, `Enabled`, `sprite`…).
- `PROCESS_5706E0` ×**58** = n_lights exactly, all from `SLS+0x3FB`;
  inside it, two `FIND_BY_STRCMP` calls per light (`+0xA3`, `+0xE2` ×58
  each). Static interior (1,463 B): **light-entity constructor, not the
  lightmap loader** — parses string fields `origin`/`color` (default
  1.0f)/`startrange`/`endrange`/`hotspot` via FIND_BY_STRCMP + SSCANF/ATOL/
  STRTOK branches per classname; no stream reads. Renamed
  `LIGHT_ENTITY_SETUP_5706E0`.
- Lightmap lump loading remains unlocated: the only zlib-inflate blob
  reader (`INFLATE_BLOB_READ_5696F0`, via `INFLATE_STATE_59B100`) is called
  solely from the texture cluster `PROCESS_BIG_568CA0` (×2). Candidates
  left: `SCENE_LOAD_SOLIDS` post-loop vtable +0x88 calls, and the second
  `SCENE_LOAD_SOLIDS` invocation (+0.8 s) — its interior differs by args
  (A0=0/A1=100 vs 1/4), possibly the lightmap pass.
- Second boot run (ASITrace-151321.log) reproduces registration ×11.
  Shared solid-base slots include `C_TEXTURE_MARK_LOADED` 0x56B630,
  `CLEAR_U16_26_56B650`. These two load functions are where SCNEdit's
  loadSurfs/loadNodes/loadPlanes/loadVerts/loadUV/loadCells stages live in
  the real binary — next trace targets on sample.scn (expect per-solid
  calls: 1× wsolid + 23× dsolid for sample's 24 solids).

## SCNEdit stage mapping (2026-12-19, sample.scn fn_dump)

Clean-room reference: `Samples/SCNEdit/src/io/CScnLoader.cpp` —
`loadHeader` (magic `NCSM`, v269) → `loadSolids` (`base_solid_offset` 0x98,
per-solid: surfs 72B (+shading if hasVertexColors), BSP nodes, planes, verts,
uvpos, vertidx, uvidx, projection, cells+portals+celldata tree, names;
advance by solid `length`) → `loadEntities` (`ents_offset2`; per ent:
n_fields/srefidx u32, then keylen/vallen u16 + strings; special classnames
`Cell`, `light_ambient`, `func_solidref`, `swt_start`) → `loadLightmap`
(`lmaps_offset`; switchable headers, per-solid `lMapHeader_t`[],
per-cell lumps size/type/data) → collect local lightmaps into faces.

`sample.scn` header: n_solids=24, n_ents=311, n_lights=58,
base_solid_offset=0x98, lmaps_offset=1231210.

`fn_dump all` on sample mission (48 entries, `sample_mission.txt`) —
candidates per stage (unconfirmed, trace next):
- Pivot (known): `FORWARD_449A90`, `SERVER_START`, `MSS`, `SMS`,
  `STOP_AND_RESTART`, `ENTRY_FIELD_SET`, `BIG_COMMAND_DISPATCH`.
- Surfaces/textures: `PROCESS_56B1F0` (adjacent `SURFACE_UNLOCK_56B1C0`),
  `PROCESS_55ACD0`, `PROCESS_55FE70`, `RELEASE_ALL_B_57D680` (unload path?).
- Entity fields/registration: `STRINGTABLE_FIND` (0x44FEA0),
  `JOINENTRY_COPY` (0x435EE0), `GET_OR_CREATE_D_55DB90` (the 0.57-similarity
  get-or-create outlier — texture-by-name or entity-by-name?).
- Unclassified PROCESS (tier 1.5): `PROCESS_547EA0`, `PROCESS_BIG_4FA170`,
  `LOOKUP_5EAF00`, `KEYMAP_APPLY` (0x4401E0), `INIT_STATE_B_586770`,
  `INIT_SOCKET_FIELDS_5B3160`.

Loop-count fingerprints for the next trace on sample.scn: a function called
311× = entity loop, 24× = solid loop, 58× = light/lump loop. Texture bulk
count for sample = unique texture names across its solids (SCNEdit
`calcUniqueTexturesNames`).

## Wave 5 results (sample.scn, ASITrace-143203.log, 36,936 hits)

Armed live from menu (9/9 confirmed in ASI log), `SERVER_START` phase marker
at line 1489.

- `0x56B1F0` (`PROCESS_56B1F0`): ×31,577 from `TEXT_DRAW_CORE2+0x1EB` (24,375),
  `TEXT_DRAW_CORE+0x115` — per-frame text-draw helper (×8/frame at menu,
  ×65/frame in mission), **not** surface loading. Candidate misclassification.
- `0x55FE70` (`PROCESS_55FE70`): ×673, all from `FRAMEWORK_FRAME+0x31` —
  once-per-frame push/registration, not load-specific.
- `0x55DB90` (`GET_OR_CREATE_D_55DB90`): ×53, strings `Flyby_Sound`,
  `estab_text_sound`, `estab_voice_sound` (from `BIG_4A1250` blob +
  `ACTOR_TOUCH`) — sound-entry get-or-create by name, first fired pre-mission
  (line 1079). Rename candidate: `SOUND_GET_OR_CREATE_55DB90` (needs decomp
  confirmation).
- `0x55ACD0` (`PROCESS_55ACD0`): ×264, mostly `BIG_49E270+0x42D` — video-state
  blob path, spread across the whole session; not a load loop (no 24/311/58
  fingerprint).
- `0x5EAF00` (`LOOKUP_5EAF00`): ×4,368, all from `SET_STANCE_BY_NAME_5E70E0`
  interior — animation stance lookup in mission, post-`SERVER_START` only.
- **Never fired:** `0x547EA0`, `0x4FA170`, `0x44FEA0 STRINGTABLE_FIND` —
  fn_dump false positives for this load path (again).

Conclusion: none of the sample-dump PROCESS candidates is the `.scn` lump
reader. The reader still hides inside `SERVER_START` (+0x52..+0x8B0) callees;
next approach is static (`.scn`/`NCSM` string xrefs, FS-resolve slot-3 target
from `START_SINGLE_PLAYER`) rather than fn_dump-derived trace lists.

## blmaps builder (static + fn_dump, 2026-12-19)

`qol_scrapelightmaps` truncated sample.scn at lmaps_offset (1,231,210);
`blmaps` rebuilt a byte-size-identical file (2,518,274 B), 9 s.
Console table entry (name 0x698804) handler = `PROCESS_422380` (401 B):
"Scene_not_loaded" / "…does not contain any lights" guards, `fast` arg,
timeGetTime timing, calls builder core `PROCESS_5645F0` (797 B) +
`NULLSUB_5645E0`, prints "Lightmaps built successfully".
`PROCESS_5645F0` callees: `PROCESS_BIG_564910` ×2, `PROCESS_5655A0`,
`PROCESS_565730`, `PROCESS_B_57F650`, `PROCESS_BIG_B_57DF30`,
`SET_FLAG_571040` ×2, stream reads/seek, MessageBoxA cancel.
fn_dump during the 9 s build shows the 564xxx–565xxx cluster plus grid
raycast sampling (`GRID_FN_4CB2B0/4D3620/4D6110/4D4D60`, `HIT_TEST_5712D0`,
`COLLISION_RESOLVE`) and `PROGRESS_UPDATE_565360`.
Suggested traced rerun: `0x422380,0x5645F0,0x564910,0x5655A0,0x565730,
0x57F650,0x57DF30` — then the same list during a normal mission load to
find which builder functions double as the runtime lightmap loader.

Traced comparison (ASITrace-153059.log scrape+blmaps vs ASITrace-152900.log
normal load, same 7 targets armed):
- **Normal load: ZERO hits on all 7** (session confirmed mission-live:
  manual-mode teams/doorways/nametags). Builder functions are blmaps-only;
  the runtime lightmap loader is elsewhere.
- blmaps run (100k hit cap reached, disarmed mid-build):
  handler ×1 → core ×1 → `PROCESS_5655A0` ×1 setup; then
  `PROCESS_BIG_564910` ×4,982 solo (= world-solid surf count — per-surf
  lightmap compute), then alternating `PROCESS_B_57F650`/`564910` pairs
  (×10,755 / rest), `564910` total ×89,242.
- `PROCESS_565730` and `PROCESS_BIG_B_57DF30`: zero hits even in blmaps
  (dead/conditional core callees).

Static pass after blmaps (2026-12-19):
- `PROCESS_BIG_564910` (2,027 B): per-surf lightmap sample math
  (ftol ×5, MATH_565100/565260, PROCESS_565460, PROGRESS_UPDATE).
- `PROCESS_B_57F650` (696 B): only `LOOKUP_BY_ID_560780` ×5 — per-surf
  name/id resolution in the alternating phase.
- `PROCESS_5655A0` (388 B): setup ×1, calls `PROCESS_565950` ×2 +
  PROGRESS_UPDATE ×2. `PROCESS_565950` (862 B): 13 stream reads +
  alloc/push — table reader, candidate lightmap-header loader.
- SLS post-loop vtable +0x88 (slot 34) targets: wsolid 0x584680 (167 B
  wrapper: [reg+0x74] + DX_ERROR_HANDLER), dsolid = purecall stub.
  Receiver/args (local struct + value) look like registration, not lump IO.
- Runtime lightmap data may load lazily at surface upload (game-facts:
  runtime packs (cellidx, light_styles) pages into 128×128 textures);
  lump *headers* may be the only load-time read.

Next loader-hunt trace (normal sample load, leave armed while playing):
`0x565950,0x584680,0x584670,0x564910,0x57F650` — the last two are
builder-only controls (expect zero); 565950/584680 firing at load would
mark shared loader functions.

## Cells + lightmaps (2026-12-19, static; qol_cells as reference)

sample.scn offline parse (SCNEdit layout, matches qol_cells notes: 5 cells,
19 portals, 733 leaves): cells at 0x10A41C.. with names `bed`(443 nodes,
8 portals) `bath`(472,4) `office`(707,2) `out-alley`(699,3) `space`(78,2);
solid0 header n_surfs=4982, n_cells=5, n_names=143, length=1135454.
Cell record in binary confirmed as name[32], n_nodes, n_portals,
n_occluders, sky[32], node-idx u16[], portals, celldata BVH.
**Unread gap**: after WSOLID_LOAD's last read (projection) the stream is at
0x105480, but cell0 starts at 0x10A41C - 20,380 bytes that WSOLID_LOAD never
reads and SCNEdit never explains (content: float planes/windings). Not
shading (48 surfs have hasVertexColors but flen=0).

Gap follow-up (2026-12-20, Ghidra pseudocode of WSOLID_LOAD via REA):
- Confirmed read sequence: header 0x28 -> nodes (16*n_nodes) -> planes
  (16*n_planes) -> verts (12*n_verts) -> uvpos (8*n_uvpos) -> faceidx
  (4*n_faceidx) -> faceidx again -> projection (36*n_surfs). Surf array in
  memory is 84 B (0x54) per surf at solid+0x90; an allocation of
  n_surfs*8 at solid+0x98 is never read (possible lightmap header space).
- Cells at 0x10A41C parse exactly to names_start (5 cells, 19 portals,
  733 leaves), so the gap is real and sits between projection and cells.
- Wsolid::load (around 0x5605E0) calls WSOLID_LOAD then CELLS_LOAD on the
  same stream without a visible seek; CELL_LOAD (Ghidra) starts by reading
  the 0x4C cell header. So either a seek exists inside a callee we have not
  read, or the per-surf shading read in PROCESS_57F3E0 is larger than the
  flen model. Model position after reads: 0x1057A4 (+ shading).
- Remaining discrepancy: 19,576 bytes (0x4C78).

RESOLVED (ASITrace-004027.log, arming the read call sites): the shading read
(0x57F51B) totals exactly 20,380 bytes for solid0, and 0x105480 + 20,380 =
0x10A41C = cell0. So the gap IS the per-vertex shading data that
PROCESS_57F3E0 reads for hasVertexColors surfaces (48 surfs, 5,095 u16
entries total, ~106/surf). The shading length is computed, not a single u8/u16
surf field (no offset brute-force matched 5,095) - formula still open.
Other read counts at runtime matched the header exactly (nodes 16*6719,
planes 16*1855, verts 12*7386, uv 8*12579, idx 4*25689 x2, proj 36*4982).

Runtime solid layout (from BSP_LOOKUP_57F5D0 + BSP_LOOKUP_OBJ_560820 +
PROCESS_BIG_56C2B0):
- solid +0x74 = BSP root node index, +0x94 = node array, +0x9c = plane array,
  **+0x110 = cell pointer table** (u32[cell]).
- node 16B: plane(u16, 0xffff=leaf), area, material, node1(+4), node2(+6),
  nodep(+8), **cell(+0xa)**, specialGeom(+0xc), visframe(+0xe).
- plane: 4 floats; walk dot >= 0 → node1 else node2.
- BSP_LOOKUP_OBJ: cell index → [solid+0x110][cell] cell object; 0xffff → null.
- whereami (0x4240A0) is a stub in this build ("maze of twisty passages").

**Cell object layout** (from PROCESS_BIG_56C2B0 and the lazy init):
- +0x7c initialized flag, +0x80 source/scene object (its +0xc0 = stream),
  +0x88 page pointer array, +0x8c page count, +0x90 lump data buffer,
  +0x94 lump size, +0x9c set from [ecx+0x4c] at cell access.
- Lazy init `STREAM_PROCESS_56E1F0` (renamed
  `CELL_LIGHTMAP_PAGES_INIT_56E1F0`): reads the cell's lump (stream vtable
  +0x14) into +0x90/+0x94, then for each of +0x8c entries allocates a page
  object (CTOR_665CD0_583F30, or CTOR_665D48_584F70 when engine+0x388 is
  set) and calls its vtable+0x2c with (128,128,1) — **128x128 lightmap
  pages per cell**. The two ctors match the 16/32-bit lightmap page split
  (engine+0x388 setting).
So lightmaps ARE packed with cells: the per-cell lightmap lump is loaded
lazily through the cell object, and pages are 128x128. The lump header
(size/compression per cell at lmaps_offset) presumably fills +0x94 before
this runs.

Cell parse chain (static, continued):
- `CELLS_LOAD_560640(solid, n)` (was PROCESS_560640): per cell alloc 0xA4
  (CELL_CTOR_56DB90), CELL_LOAD_56DE30, vec push at solid+0x10C; then
  CELL_MAP_IDS_56E0D0 on each [solid+0x110][i].
- `CELL_CTOR_56DB90`: zeroes +0x7c/+0x88/+0x8c/+0x90/+0x94/+0x9c, sets
  +0x80 owner, installs vtables 0x6659A8/0x6659A0/0x665998 subobjects.
- `CELL_LOAD_56DE30`: stream reads, EM_COPY, QSORT, STREAM_READ_B_56E5E0,
  GET_OR_CREATE_57E840, BUILD_LIST_583B80.
- `CELL_SET_LUMP_56E3A0(cell, data, size)`: the +0x94 writer; sole caller
  PROCESS_565730+0x1F2 (blmaps-only in traces so far).
- `LMAP_SECTION_PARSE_560E00` (was MATH_560E00, tentative): calls
  LMAP_HEADERS_READ_5811F0 (+0x28B), VCALL14_56E3F0 (+0x2B5),
  CELL_LIGHTMAP_PAGES_INIT (+0x2D8) - the lightmap section reader.
- `LMAP_HEADERS_READ_5811F0` (was COLLECT2_B_5811F0): reads n 28-byte
  lMapHeader_t records into 84-byte surf records at this+0x90:
  pos->+0x4e, b->+0x50, offset->+0xc, cellidx/light_styles->+0x10,
  uv_mults->+0x14/+0x18.

Open: whether CELL_SET_LUMP is reached at normal mission load (PROCESS_565730
had zero hits in a normal load trace) or only by tools/blmaps; where the
lightmap lumps are consumed during rendering.

Traced at normal sample load (ASITrace-160403.log,
`qol_trace 0x560640,0x560E00,0x5811F0,0x56E1F0`):
- `CELLS_LOAD_560640` ×1 ← solid base code (`DTOR_6657D0_5604F0+0x11F`),
  A1=5 = n_cells: all cell objects created at solid load.
- `LMAP_SECTION_PARSE_560E00` ×18 ← `FWD_560E00+0x22` wrapper
  (+0.34..0.55 s).
- `LMAP_HEADERS_READ_5811F0` ×24 total = n_solids: ×1 from
  LMAP_SECTION_PARSE+0x290 (solid0) and ×23 from SCENE_LOAD_SOLIDS+0x6D2
  (the other solids) - per-solid lightmap header arrays all read.
- `CELL_LIGHTMAP_PAGES_INIT_56E1F0` ×5 = n_cells, all from
  LMAP_SECTION_PARSE+0x2DD: lightmap pages are built for every cell during
  mission load, so the lump data path runs inside LMAP_SECTION_PARSE.
- `cell+0x94` writer still unlocated by byte scan (no mov/lea forms in the
  cluster) - likely an indirect store through a computed pointer inside
  LMAP_SECTION_PARSE.

Follow-up trace `0x560E00,0x56E3A0` (ASITrace-160859.log): LMAP_SECTION_PARSE
×18 (identical args A0=0x1AF3AC A1=0x1AF3D4 A2=0x1AF398, all from
FWD_560E00+0x22 at t=0) and **CELL_SET_LUMP never fired** - the +0x94
writer is not SET_LUMP at mission load; the pages init must consume fields
set by another (indirect) path inside LMAP_SECTION_PARSE.

## Portals (ASITrace-161210.log, `0x560640,0x56DE30,0x56E0D0,0x56E5E0,0x57E840,0x583B80`)

Per-cell portal counts from STREAM_READ_B_56E5E0 match the file exactly:
bed 8, bath 4, office 2, out-alley 3, space 2 (19 total) - it is the
**portal reader** (renamed `PORTAL_READ_56E5E0`): reads the 84-byte portal
header (name32, nextcell s16, flags, plane 16, winding f32, n_verts, bbox
24), allocs n_verts*12 verts, fills runtime portal at +0x24..+0x58 (the
runtime layout reorders the file fields; n_verts read lands at +0x24).
- `CELL_LOAD_56DE30` ×5 reads portals per cell; after all cells
  `CELL_MAP_IDS_56E0D0` ×5 runs (id linking pass).
- `BUILD_LIST_583B80` ×814 total (5 top-level from CELL_LOAD + 809
  recursive) = celldata BVH build (renamed `CELL_BVH_BUILD_583B80`).
- `GET_OR_CREATE_57E840` ×2 (cells out-alley + space - the two with
  SkyboxName; possibly skybox lookup, unverified).
So portals: file layout ✅ (qol_cells), runtime reader ✅ (PORTAL_READ),
portal graph linking candidates: CELL_MAP_IDS / GET_OR_CREATE_57E840.

## Remaining M3 items pass (2026-12-19)

- **Portal graph linking**: SOLVED statically. `CELL_MAP_IDS_56E0D0`
  (59 B): for i in 0..[cell+0x28]: portal = [cell+0x24][i];
  id = [portal+0x28]; if id != 0xffff: [portal+0x28] = [scene+4][id]
  (cell object ptr), else 0. Cell layout: **+0x24 portal array,
  +0x28 portal count**; portal +0x28 = next-cell (id at read, ptr after).
- **20,380-byte unread gap**: shading hypothesis ELIMINATED (hasVC surfs
  sum flen(+58)=225 u16 = 900 bytes, not 20,380). Content float
  planes/windings. Still open. It is skipped by seeking between
  WSOLID_LOAD end and cell0, so it is a section neither loader reads.
- **Second SCENE_LOAD_SOLIDS pass**: called via vtable slot +0x20 on the
  same scene object ("Sample.scn") from GET_OR_CREATE_F_55E380+0x1F9;
  args A0=1/A1=4 first, A0=0/A1=100 second, 0.8 s apart. Function identity
  of the second pass still open.
- **cell+0x94 indirect writer**: still unlocated (no mov/lea form; likely a
  struct copy or computed-pointer store).
  *(Closing pass 2026-12-20: scalar store scan -> only CELL_SET_LUMP_56E3A0
  (blmaps-only at load); SSE store scan with disp 0x90 -> 0 hits; lea
  destination scan in the scene cluster -> hits belong to other classes
  (offset collision: GET_OR_CREATE_57E840's +0x8C is an embedded map while
  CELL_LIGHTMAP_PAGES_INIT's +0x8C is a count). No static writer found;
  settling it needs a debugger field watchpoint. M3R closed with this
  residual documented.)*
- **Lightmap page consumption at render**: open; pages are created at load
  (CELL_LIGHTMAP_PAGES_INIT x5), consumer not yet identified.
- **Render traversal**: open. Portal next-cell pointers now exist on the
  cell graph, so a trace of renderer portal use is feasible next.

Three-trace follow-up (A=ASITrace-162134, B=162209, C=162257; oldest..newest):
- **A** (`0x57D760,0x57F910,0x56E1F0,0x583F30,0x584F70,0x57E410`):
  - `TEXTURE_CONVERT` x5,305 <- `SCENE_LOAD_SOLIDS+0x77C` x5,221 +
    `PROCESS_561A50+0x11C` x84. 5,221 = the same count as PROCESS_57F3E0's
    texture resolutions: lightmap page conversion runs per surf inside SLS
    during mission load -> lightmap consumption at load largely answered.
  - `CELL_LIGHTMAP_PAGES_INIT` x5 (cells) creates 29 page objects via
    `CTOR_665D48_584F70` (+0x14F x29). Page ctors are generic
    texture-bitmap ctors (also x1,262 from CREATE_TEX_BITMAP).
  - `DISPATCH_57E410` x362 until +9 s <- `WRAP_57E410_55E690+0x2B`
    (render-side dispatch).
- **B** (`0x57D760,0x57E410,0x55E380`): SLS x2; `GET_OR_CREATE_F` x5 (4 from
  BIG_COMMAND_DISPATCH, 1 from SLS+0x2DC on the second pass at +0.78 s);
  DISPATCH_57E410 x129 after.
- **C** (`0x56E0D0,0x56E5E0`): PORTAL_READ x19 + CELL_MAP_IDS x5, repeatable.
Net: lightmap pages = 29 for sample across 5 cells; per-surf conversion in
SLS is the load-time consumer; render-side dispatch candidate is
WRAP_57E410_55E690 -> DISPATCH_57E410.

## Light entity layout (REA, 2026-12-21)

`LIGHT_ENTITY_SETUP_5706E0(this, ownerEntity, entStringBlob)` fills the light
object from the .scn entity key/value string (`FIND_BY_STRCMP_56AF20` per key,
`62A7B7` = sscanf). Vtables: main 0x6659FC, sub +0x68 0x665A00, +0x80 0x65E944.

- +0x04 owner entity pointer
- +0x08 mode: 0 = omni, 1 = spot (hotspot or falloff present), 2 = ambient
  ("light_ambient" classname, also forces endrange 100000)
- +0x0C flags: bit 0 enabled (default 1; "enabled" 0 clears), bit 0x8000
  style > 0
- +0x10/+0x14/+0x18 origin floats ("origin")
- +0x1C/+0x20/+0x24 direction triple from hangle/vangle through a rotation
  matrix (only when spot)
- +0x28/+0x2C/+0x30 color RGB (default 1,1,1)
- +0x38/+0x3C/+0x40 AABB min; +0x44/+0x48/+0x4C AABB max (origin +/- range)
- +0x50 hotspot radians, +0x54 falloff radians
- +0x58 startrange, +0x5C endrange (swapped if needed, min 1.0)
- +0x60 endrange^2, +0x64 1/endrange^2
- +0x34/+0x35/+0x36 quantized bytes (ftol >> 2)

The "cells" key matches names against [owner+0x60]+0x110 (count +0x114), then
555D10(cell) + 56E580(this) per match. Without an explicit list it walks the
same cell array and marks every cell whose bounds contain the light box. This
is the static .scn setup; dynamic per-frame light processing is still
unlocated (render-side dispatch candidate above).

## Light render path (REA, 2026-12-21)

- `55E690` is a one-line wrapper (sole caller `41D5D0`) forwarding to
  `57E410` scene dispatch. `57E410`: when `[renderer+0x418]` is dirty and
  `[renderer+0x240] == 4`, walks solid-group entries (0x54 stride, count at
  entry+0x8C, array at +0x90) calling `57F910` on each; then `57A2D0` scene
  update, camera matrix from `[[renderer+0xC]+0x7C]+0x2C`, draw-list build
  `56BCA0` (max 100 entries at +0x1E5B8, 0x40 stride), scene vcall +0x20/+0x2C,
  per-param vcall +0x2C, `57A870`, `57A310` when `[renderer+0x244] == 3`, final
  vcall +0x20, `57EAF0` every 64 frames, frame counter +0x54++.
- `57F910` = per-solid surface blit. It first touches the cell's lightmap
  pages (`56E1F0`), copies per-surface texture pixels (3 x w x h), sums the
  per-surface colors plus the global ambient `[renderer+0x414]` (clamped to
  0xFF), converts to the renderer pixel format (`[renderer+0x388]` selects the
  branch), and writes through the surface lock/unlock (`56B160`/`56B1C0`).
- `56E1F0` = per-cell init: `cell+0x7C` init flag; `cell+0x88` array of
  0x1C-byte lightmap page objects (count `+0x8C`), each created by `584F70` or
  `583F30` depending on `[renderer+0x388]`; a second array `+0x90` with count
  `+0x94` is allocated through the vtable of `[[cell+0x80]+0xC0]` (+0x10/+0x14).
- `56E580` appends a pointer to cell-side vectors at cell+0x38 and cell+0x54
  (second only when the light's flags at +0xC have bit 2), then sets
  cell+0x84 = 1; `555D10` is the growable pointer-array append. Assembly at
  the 5706E0 call sites: `LEA ECX,[ESI+0x80]; CALL 555D10` (ESI = light, so
  the light keeps its cell list at +0x80) and `MOV ECX,cell; CALL 56E580`
  (56E580's `this` is the cell).
- Light class vtable `0x6659FC`: 5706C0, 571A20, 57ECC0 (undecoded address,
  no listing entry), 572600, 4468A0, 572020, 5720A0, 572100, 406DE0,
  572690/6A0/6B0/660, then 629EC7 defaults. All real entries have zero
  direct callers - the class is dispatched only through the vtable, so static
  call edges cannot identify the render consumer.
- `57A2D0` (scene update from 57E410) is only a render-mode reset
  ([+0x240] 4 -> 3) plus an indirect vtable call on `[renderer+0xC]`.

Remaining unknown: where the cell light lists are walked to shade surfaces.
Static xrefs stop at the vtable boundary, so the next step is runtime:
watchpoint on 56E580's append (cell+0x38/+0x54) or on `[renderer+0x414]`
consumers, or arm the light vtable entries in a trace.

Trace plan kept for the next in-game run (user hypothesis, 2026-12-21): the
light entity is assumed to feed only blmaps / the per-surface colors some
meshes carry, while most of the game's lighting is baked into the .scn
lightmaps. If so, the vtable consumer should turn out to be the lightmap page
path (56E1F0/57F910), not a per-frame dynamic light pass. Plan: arm the light
vtable entries (5706C0, 571A20, 572600, 4468A0, 572020, 5720A0, 572100,
406DE0, 572690/6A0/6B0/660) and 56E580 in an ASI trace run; whichever entry
fires per frame during rendering is the plug-in point if dynamic lights are
wanted later.

## Entity classes in the .scn (2026-12-23)

Entity key/value strings are stored as [keylen u16][vallen u16][key][value]
(lengths include the NUL). missionl.scn contains: func_solidref 284,
char_start 195, infodecal 97, waypointnode 62, light 34, spriteent 30,
func_portal 28, Rat 16, cell 13, light_spot 8, target 8, Door 6, actor 5,
Trigger 5, swt_start 5, light_ambient 2, fan 2, soundent 2, plus
worldspawn, Trigger_Switch and gun.

- `swt_start`: officer spawn slots - only `angle`, `Position` (slot index)
  and `origin`. The officers themselves come from the roster
  (officers.dat), which is why they never appear in char_start.
- `char_start`: mission-placed actors (suspects, civilians/hostages).
  Fields: TargetName, Skin, Type, Health, Weapon2, origin, StartingMode.
  Parsed runtime struct (read by PROCESS_607BD0 at 0x607BD0): +0x44 Skin
  string ptr, +0x5C Type byte (3 = suspect, 4 = civilian/hostage observed;
  matches the runtime tables keying suspects on kind 3 and civilians on
  kinds 2/4), +0xEC Health byte, +0x1C/+0x20/+0x24 origin floats; the name
  comes from SUBOBJ_NAME_PTR (0x434750). QoL logs these per spawn
  (`char_start: name '...' skin '...' type N health H at x y z`).
- `PROCESS_606D60` (mission setup) seeds the RNG from the mission seed,
  groups duplicate TargetName entries and picks one at random per group,
  then calls PROCESS_607BD0(entity) to create the Char.
- Population caps: 50 suspects (mission+0x151A0, stride 0x5E8, counter
  +0x278F0) and 50 hostages/civilians (mission+0x48C4, stride 0x54C,
  counter +0x1519C), both `cmp al, 0x32` with matching fixed arrays.
- `SWAT_FN_CHAR_START_SPAWN` is `__thiscall(mission, ent, int* counter)`
  with `ret 8`: `ecx=mission`, `[esp+4]=ent`, `[esp+8]=counter`. Its success
  path increments `*counter`; the original caller increments it again after
  the call returns.
- At `SWAT_FN_CHAR_START_PICK`, three `RAND_RANGE` args remain. The normal
  path cleans two before pushing `ent`; spawn's `ret 8` cleans the rest.
  Suppression must therefore discard all 12 bytes before resuming at the
  caller's post-spawn increment.
- At `SWAT_FN_CHAR_START_PROCESS_FINISH`, `[esp]` holds the mission pointer
  and `[esp+4]` holds the counter address. The count finalize cave passes
  both to its helper, which reproduces the original spawn call and counter
  update for each deferred selection.
