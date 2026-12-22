# The vt+0x4c broadcast hub

Findings from the 2026-12-18 trace run + static vtable reconstruction.

## The hub

`SWAT_FN_BROADCAST_VT4C` (0x424f30, 39 bytes) walks a list held by the
calling object and calls one virtual method on every entry:

```
edi = ecx            ; this = list container
eax = [edi+8]        ; count
loop:
  eax = [edi+4]      ; array
  ecx = [eax+esi*4]  ; object
  if (ecx) { edx = [ecx]; call [edx+0x4c]; }   ; vtable slot 0x4c
```

So slot `0x4c` is a per-frame / per-subtick "tick/update" method, and the
objects in the list are heterogeneous: each class implements slot 0x4c.
This is why the tick methods score 0 statically: their only references
live in data vtables, which Rizin xref analysis does not treat as refs.

`SWAT_VT_ENGINE` (0x65d444) is a *subobject* vtable of the engine; the
engine's primary vtable is 0x65d468 (below).

## Class identification (vtable base = static pointer VA - 0x4c)

| slot 0x4c function | vtable | identified as (from neighbouring slots) |
|---|---|---|
| `SWAT_FN_ENGINE_FRAME_UPDATE` 0x4059d0 | 0x65d468 | **the ENGINE class** (ENGINE_MESSAGE, SET_MODE, STOP_GAME, ENGINE_MOUSE_TICK, WHEEL_GAME_*, CAPTURE_GET) |
| `SWAT_FN_ANIMATION_SECTION_LOAD` 0x402610 | 0x65d394 | datatable/collection class (DATATABLE_FIND, VEC8 dtor/set-vptr) |
| `SWAT_FN_WORLD_BLOB_ATTACH` 0x41b950 | 0x65e140 | world/network object (COND_DESTROY, REFCOUNTED_SET_80, PROCESS_41C320/41C400 client net) |
| `PROCESS_HUGE_425AC0` 0x425ac0 | 0x65e410 | console object (CONSOLE_RENDER_LINES, CONSOLE_DTOR, PROCESS_KEY_B_421750) |
| `SWAT_FN_BIG_47CD30` 0x47cd30 | 0x65fa38 | text/timed-entry object (SET_TEXT, PARSE_TWO, VCALL14/18, TIMED_ENTRY_RESET, RELEASE_STRING) |
| `SWAT_FN_ACTOR_STATE_RENDER` 0x487940 | 0x65fd10 | actor/HUD object (SCALAR_DTOR_4876C0, DELAY_LIST_INIT, VIEWPORT_SETUP, BIG_STRING_OP) |
| `SWAT_FN_KEY_SWITCH` 0x48c0f0 | 0x65ffbc | input/UI object (early slots all GATED_CALL; rest not yet listed) |

## Runtime chains (ASITrace-215330)

- ACTOR_STATE_RENDER <- KEY_FILTER_499730+0x234 <- BROADCAST_VT4C+0x1C <- ENGINE_FRAME_UPDATE+0xCA (18,690)
- WORLD_BLOB_ATTACH <- BROADCAST_VT4C+0x1C <- ENGINE_FRAME_UPDATE+0xCA (3,116)
- ENGINE_FRAME_UPDATE <- FRAMEWORK_FRAME+0x12 <- FRAMEWORK_RUN+0x41D <- FRAMEWORK_WNDPROC (3,185)
- KEY_SWITCH <- KEY_FILTER_499730+0x67 <- CHANNEL_SET_FLAG+0x20 <- PROCESS_CMD_423600+0xBF (49)

So the engine's frame update broadcasts slot 0x4c over a list containing
(at least) the console, world/net, actor/HUD, input/UI and datatable objects.

## Follow-ups

- Enumerate the broadcast list at runtime (arm the hub with a trace target
  and log [edi+4]/[edi+8], or break on each slot-0x4c callee).
- Give the seven inferred vtables registry names (e.g. `SWAT_VT_ENGINE_PRIMARY
  = 0x65d468`) so future dumps and traces resolve.
- The same method finds every other vtable-only function: scan data sections
  for dwords equal to the function address, vtable base = pointer - slot*4.

## The subscriber container (ENGINE+0x488)

- Initialized in the engine ctor at `0x403dfa` (`lea edi,[esi+0x488];
  HEAP_INIT(0x14)`) with container vtable `0x65d4e4`; destroyed at
  `0x404944` (sets dtor vtable `0x65d4fc`, `HEAP_CLEAR`).
- The container vtable (`0x65d4e4`) holds only dtors (`0x404610`,
  `0x409930`, `0x409960`, `0x4098b0`, ...); push/find/erase are plain
  HEAP_* helpers (`555bd0` init, `555c80` clear, `555aa0` free,
  `SWAT_FN_HEAP_FIND`, `SWAT_FN_HEAP_FN_5560A0`).
- Engine-side manager methods live at `0x4062f0`-`0x4063xx`:
  `0x4062ea` broadcasts slot `0x48` (`BROADCAST_VT48`), `0x406311` is a
  remove-by-value (`HEAP_FIND(0)` + erase), `0x406350`
  (`SWAT_FN_LIST_REMOVE`) zeroes a slot.
- Per frame `ENGINE_FRAME_UPDATE` broadcasts slot `0x4c` (tick) then
  `BROADCAST_VT60_REV` (reverse order, post-tick), and later `vt48`.
- Still unpinned: the *insert* site. Next approach: search for HEAP push
  calls with `ecx = +0x488`, or trace the count at `[edi+8]` across a run
  to see when subscribers appear.

## Insert/remove sites (2026-12-19, static)

`SWAT_FN_LIST_INSERT` (0x406310) accesses `[this+0x488]` itself, so its
`this` is the ENGINE. Direct callers (only 2):
- `SWAT_FN_WORLD_TICK+0x514` (call at 0x41D324; WORLD_TICK = 0x41CE10).
- `PROCESS_KEY_D_49C5C0+0x76` (call at 0x49C634; `mov ecx,[0x6C0DDC];
  push esi; call` -> subscriber = esi).

`SWAT_FN_LIST_REMOVE` (0x406350) callers: ENGINE_CTOR (clear),
CTOR_661114+0x32, PROCESS_KEY_D_49C5C0+0x125/+0x149.
`SWAT_FN_LIST_REMOVE_RELEASE` (0x406380) callers: WORLD_DTOR+0x3F,
WORLD_TICK+0x33.

So subscription is not done per-class in ctors but centrally from
WORLD_TICK and PROCESS_KEY_D_49C5C0; the subscriber objects passed there
are the classes to enumerate (esi in PROCESS_KEY_D; to read in WORLD_TICK
at 0x41D324 next). Runtime Y/Z dump of BROADCAST_VT4C remains the
cross-check for the full list.

## Full runtime enumeration (ASITrace-221954.log, sample mission)

Traced `0x424F30,0x406310,0x41D324`. BROADCAST_VT4C x7,316 over 39 s;
subscriber count (X2) ranged 2..9 (hist: 4:1020, 5:1108, 9:2922, 7:974,
6:1194, 2:98). Subscriber objects (Y) and vtables (Z) from the first 8
entries:

| vtable | object(s) | seen |
|---|---|---|
| 0x65F4E0 | 1E966234 | 2,216 |
| 0x664A40 | 0DB8CDA4 | 2,216 |
| 0x65E3D0 | 0DB3C504 | 2,216 |
| 0x65EE1C | 1F673FFC | 1,196 |
| 0x65E140 (world) | 1F4B004C | 1,196 |
| 0x660D60 (input UI family) | 2216D9D4 | 1,194 |
| 0x6614C4 | 1E7AC784 | 974 |
| 0x661284 | 4 objects (22103B7C...) | 974 each |
| 0x6612EC | ~10 objects (1F4C630C...) | 974 each |
| 0x65EB24 (BIGLIST) | transient | 46 |

LIST_INSERT fired once (line 5894): A0=2216D9D4 (the 0x660D60 object) -
the input/UI subscriber is added mid-run. WORLD_TICK insert site fired once
at line 5893 immediately before it. So the list grows by rare central
inserts, matching the count changes 2->9 across phases.

Class-identification still needed for 0x65EE1C, 0x661284, 0x6612EC, 0x6614C4,
0x664A40 (vtable mining: neighbouring slots).

Vtable mining results (2026-12-19):
- 0x65EE1C = **server object**: slot 0x4C = SERVER_FRAME+0x260, slots from
  SERVER_CTOR/entity stubs. Registered as `SWAT_VT_SERVER`.
- 0x6614C4 = **control menu object**: slots = CONTROL_MENU_ENSURE_ENTRY /
  ACTIVATE_ENTRY, slot 0x4C = CONTROL_MENU_TICK_4B50D0. Registered as
  `SWAT_VT_CONTROL_MENU`.
- 0x661284 / 0x6612EC = sibling UI objects in the 0x4A00xx-0x4A1Exx cluster
  (same family as BIG_4A1D40); ticks 4A04D0+0xAB0 and 4A1B70+0x80.
- 0x664A40 = object in the 0x54C2xx-0x54C5xx cluster (vtable anchor
  DTOR_664AA8_54C210); class unnamed.

Tick interiors of the three uncertain vtables (2026-12-19):
- 0x661284 tick (0x4A0F80): sets status text "None" via TEXT_SET - a UI
  status/text display object.
- 0x6612EC tick (0x4A1BF0): calls timeGetTime - a timing-driven UI object.
- 0x664A40 tick (0x54C530): `ret` only - no-op tick; the class is a large
  object (slots 3..18 are a merged 0x54C2xx blob) but not tick-relevant.
None of the three could be confidently class-named from their ticks; they
stay unnamed rather than guessed. 0x661284/0x6612EC are UI display objects
(one shows "None" status, one is time-driven); 0x664A40 is a non-ticking
large object.

## Mission cross-check (Mission C, ASITrace-223834.log vs sample 221954)

| metric | sample | Mission C |
|---|---|---|
| broadcasts | 7,316 | 59,550 |
| container (X0) | 0x65D4E4 (engine hub) | 0x65D4E4 (same, only one) |
| subscriber count | 2..9 | 2..107 |
| distinct vtables | 10 | 15 |
| LIST_INSERT | 1 | 1 |

- The hub is ONE list (engine+0x488) in both missions.
- Shared core: 10 vtables present in both (0x6612EC, 0x661284, 0x65F4E0,
  0x664A40, 0x65E3D0, 0x65EE1C server, 0x65E140 world, 0x660D60 input UI,
  0x6614C4 control menu, 0x65EB24 BIGLIST).
- Mission-C-specific: 0x66152C, 0x661664, 0x6616CC, 0x661734, 0x66186C -
  all in the control-menu family range, transient during loading.
- Count reaches 107 during loading despite only one LIST_INSERT: most
  subscriptions go through the raw heap insert (HEAP_FN_5560A0), not the
  LIST_INSERT wrapper. Next trace should include 0x5560A0.

## Corrected attribution (ASITrace-224155/224226, 2026-12-19)

BROADCAST_VT4C is a GENERIC container method: it ran on 39-185 distinct
container objects per session; only CX=02D75F1C (vtable 0x65D4E4) is the
engine hub. Earlier vtable lists mixed containers. Filtered to the engine
hub (842/1,140 broadcasts, count 4..6):

| vtable | class (ctor anchor) | presence |
|---|---|---|
| 0x65F4E0 | text object (TEXT_OBJ_CTOR) = SWAT_VT_TEXT_OBJECT | always |
| 0x664A40 | 0x54C-cluster object (CTOR_65D6CC_54BFA0) = SWAT_VT_54C_OBJECT | always |
| 0x65E3D0 | console object (CONSOLE_CTOR) = SWAT_VT_CONSOLE_OBJECT | always |
| 0x65EE1C | server (SWAT_VT_SERVER) | in mission |
| 0x65E140 | world (SWAT_VT_WORLD_OBJECT) | in mission |
| 0x660D60 | CTOR_660D60 class = SWAT_VT_UI_OBJECT_660D60 | in mission |
| 0x6614C4 | control menu (SWAT_VT_CONTROL_MENU) | menus |
| 0x65EB24 | subsystem-D object (SUBSYS_D_CTOR) = SWAT_VT_SUBSYS_D_OBJECT | intermittent |

So the engine hub is a small stable spine: 3 always-on objects plus a
mission trio, with menu/BIGLIST intermittents. 0x661284/0x6612EC belong to
other broadcast containers, not the engine hub. The engine hub received 5
heap inserts in the window (most via raw heap insert; LIST_INSERT once).

## Runtime observations (user playtests, 2026-12-18)

- Subscriber vtables observed at the hub and their slot-0x4c tick methods:
  `0x661664`/`0x66186C`/`0x65F4E0`/`0x65E3D0` = `SWAT_FN_NOOP_A` (no-op),
  `0x66152C` = `MENU_ADVANCE_ANIMATION_FRAME_4B5650`,
  `0x6612EC` = `GATED_CALL_4A1D40_4A1B70+0x80`, `0x6664A0` = `PROCESS_GATED_5BFC10`.
  The meaningful tick implementations are only a subset of the classes;
  `Z0..Z2` only show the first three list entries, so classes further down
  the list (actor/HUD, world, input, ...) need wider Y/Z coverage to observe.
- Different missions build very different subscriber mixes: MissionA hit most
  traced tick methods, another mission hit only `ENGINE_FRAME_UPDATE` while
  the hub ran 98k times - consistent with menu/loading-phase objects whose
  ticks are no-ops.
- `BROADCAST_VT4C` runs from the very first frame (movie/loading/menu) and
  every frame together with `ENGINE_FRAME_UPDATE`; the other traced targets
  only appear once the mission is actually loaded.
- `BIGLIST_DTOR` (`0x425a90` region) fires exactly once during the mission
  movie and once on the mission loading screen - a teardown of the
  movie/loading resource list, not a per-frame path.
- Subscriber count grows while loading: 4-5 during the movie/loading
  screens, 6 once the mission is live (matches ASITrace-233530).
- Stable subscriber vtables observed: `0x65F4E0`, `0x6664A0`, `0x65E3D0`
  (first three objects); transient boot states use `0x6612EC`, `0x661284`.

## Subscriber class identification (vtable mining)

| Vtable | Identified as (from method neighbours) |
|---|---|
| `0x65F4E0` | text/font object (TEXT_OBJ_CTOR, TEXT_MEASURE, FONT_OBJ_CTOR, TEXT_ASSIGN_FROM) |
| `0x6664A0` | large resource/stream object (NETCLIENT_SCALAR_DTOR, LOAD_DIMS2, RELEASE_SYNC, INIT_SENTINELS, READ_U16_DISPATCH, CALL_SEQ) |
| `0x65E3D0` | network/client-related object (first slot `DELETE_DTOR_421240_4211A0`, in the `0x421xxx` client-net region) |

So the per-frame list is not only UI: it mixes a text renderer, a heavy
resource/stream object and client-network objects - consistent with the
engine ticking subsystems through one uniform slot-0x4c interface.

## BIGLIST class (`BIGLIST_DTOR` owner)

`SWAT_FN_BIGLIST_DTOR` is `0x425900`; no static pointer to it exists (the
vtable references the deleting dtor `0x425860` instead). Its class vtable is
`0x65E454`:

- `[00] DELETE_DTOR_425900_425860`, `[01] BIGLIST_DTOR+0x120`,
  `[02] PROCESS_HUGE_425AC0` (shared across classes), `[03]` thunk,
  `[04] VEC8_DTOR`, then dtors of many subobjects (`65E468`, `65E478`,
  `65E480`, `65E4A0`, `65E4B0`, ...).
- Interpretation: a nested multi-list composite object. Its teardown runs
  once for the mission movie and once for the loading screen (user
  observation), i.e. it owns the movie/loading resource lists.
- Registered as `SWAT_VT_BIGLIST = 0x65e454`.

