# SWAT 3 internals used by the mods

Addresses are for the GOG 1.x `swat.exe`. The Last Resort exe (`swat.exe` in Marvin's folder at one
point) and the original exe (`swat_original.exe`, what Marvin plays) are the same build: 86 bytes differ,
none at any hook site below. Image base 0x400000, MSVC 6, no packer. See also `renderer-re-notes.md`.

## Engine lineage & external references (interviews/postmortem, 2026-12)
Sources: Game Developer postmortem "Postmortem: Sierra's SWAT3 Close Quarters Battle"
(Jim Napier, lead programmer - graphics engine + networking) and the SWAT3 developer
interviews (Tammy Dargan design, Cyrus Kanga art, Evan Buehler sound, John Anderson
programming, Rod Fung producing; via swatlastresort.site / Toc Code 4).
- **Descended from Gabriel Knight 3's engine.** Anderson: "The core of the engine was
  initially developed for Gabriel Knight 3. It was worked over quite a bit and had a lot
  of additional features added to make the 'g' engine that we used for SWAT3."
  Napier: most code from scratch over 18 months (animation, art import, client/server,
  AI, most of graphics); a Quake-based prototype was evaluated and discarded.
- **Unofficial GK3 engine remake (closest RE reference):**
  https://github.com/kromenak/gengine - clean-room reimplementation that parses/runs
  GK3 data (BRN bundles), incl. the "Sheep" scripting language (developer console `~`,
  Sheep API in its wiki). SWAT3's `.con` prompt/config/script layer (promptctrl elements,
  `btn +<action>` buckets, `popprompts`/`run *.con`) is the evolved descendant of that
  GK3 prompt/script system - start there for promptctrl class/state naming when stuck.
- **Levels were built in Worldcraft** (the Half-Life editor of the era; modified entity
  system for lights/doors/characters) and imported by Sierra tools into the game's own
  **cells & portals** renderer format (`.scn`). GoldSrc wiki
  (https://developer.valvesoftware.com/wiki/GoldSrc - currently bot-walled) documents
  the Worldcraft/BSP side only; the shipped renderer/client-server/AI are Sierra's own,
  not GoldSrc. id's Quake source (https://github.com/id-Software/Quake) is likewise only
  a period FPS-architecture reference (BSP leaves, client/server ideas), not code lineage -
  the discarded prototype is the only Quake connection.
- **Animation:** custom skeletal system (Max/Character Studio exporters, mocap, frame
  events, blend-transition table). Napier notes RAD's Granny looks very similar;
  if animation formats ever matter, https://github.com/arves100/opengr2 is an open-source
  Granny2 (.gr2) parser (low/high-level API) - a format reference, not SWAT3's own format.
- **AI (Anderson):** "Cube Celled Map" spatial representation + helper nodes for cover/
  pathing (not pure waypoint graphs); officers are order/role-based with override
  reactions (comply/shoot/cover), suspects/hostages use a fuzzy FSM (aggression/stress/
  situation selects state); pathfinder is re-entrant/time-sliced per frame. Explains why
  TeamYield sideways nudges are absorbed by replanning and why direct secure-routine calls
  (quick restrain) work cleanly.
- **Scripting posture:** shipped SWAT3 scripting is the limited `.con` prompt + `mapkey`
  bucket system over a hardcoded core (an open scripting system was future work).
  Dargan: ~90% of schedule went to the engine; Elite Edition rewrote code to be more
  mod-friendly - consistent with the small CQB-vs-TGE exe differences catalogued below.
- **Process artefacts worth remembering:** rushed hardcoded UI (single-code binds,
  first-keydown capture) is a schedule product, not a design; concurrent engine/art
  development caused repeated level rework (valid door angles, hall widths, path nodes
  finalized late) - expect odd constraints baked into `.scn` entity data.

## Last Resort exe vs original exe (the 86 bytes)
| Address | Original | Last Resort |
|---|---|---|
| 0x403491 (menu / fallback resolution) | 800x600 | 1920x1080 |
| 0x522ece (debrief SetMode) | 800x600 | 1920x1080 |
| 0x4064f5 (far plane push) | 1400.0 | 2800.0 |
| 0x565f80, 0x565f88, 0x566276, 0x56627e (texture limit) | 0x100 | 0x400 |
| 0x5844b1, 0x5844c2 (texture limit, imm16) | 0x100 | 0x400 |
| strings | `menu.dat`, master servers sierra.com | `m3nu.dat`, nuwon.net |
The texture-size error message's "256" is a separate push at 0x565f96 and 0x56628b (LR left it at 256).

## Engine / display
- PE Characteristics = 0x010f: LARGE_ADDRESS_AWARE (0x20) NOT set, so the 32-bit process is
  capped at 2GB user VA on 64-bit Windows. `swat_4gb.exe` in Marvin's game folder is a copy of
  his patched swat.exe with only that bit set (0x012f, ntcore 4gb-patch style) - raising the
  cap toward 4GB for big texture packs / custom mega-maps (our renderer allocations share
  the same VA). Original exe untouched; launcher normally swaps exe variants into swat.exe.
- engine = `*(0x6c0ddc)`; globals = `0x6cad10` (`*(0x6b0448)`); renderer = `*(globals+0xc)`.
- SetMode = `FUN_00407c30`, thiscall(engine, w, h, is3D, flag); its vtable slot is at `0x65d4c8`.
- Fallback / menu resolution globals `0x6c0d68` / `0x6c0d6c`. Mission resolution = engine[0x14d], [0x14e]
  (swat.cfg `res=`).
- Mode list: engine+0x3d0, count engine+0x3d4; entries 0x34 bytes ([0] w, [1] h, [2] bpp, [3] 3D flag,
  [4] render type). Enum callback `FUN_0055cfa0` keeps only 640x480, 800x600, 1024x768, 1280x1024,
  1600x1200 (16-bit, <= 2048). Patch at 0x55cff1: `81 f9 80 02 00 00 75 07` -> `eb 51` lets every mode in.
- swat.cfg `display_mode=W H type flag`.
- Movie player (intro, Education, mission-end clips): object vtable `0x665bc4`, open method
  `0x57bde0`. It CoCreates `CLSID_AMMultiMediaStream`, calls `Initialize(0,0,NULL)`,
  `AddMediaStream(engine's IDirectDraw4, MSPID_PrimaryVideo)` and (unless flag bit2 is set)
  `AddMediaStream(NULL, MSPID_PrimaryAudio, 1)`, then `OpenFile`, `GetMediaStream`, QI
  `IDirectDrawMediaStream` and `CreateSample(NULL,NULL,1)`. The DDStream object behind that
  creates its default sample surface through the *v1* IDirectDraw face (100x100, caps
  `DDSCAPS_OFFSCREENPLAIN|SYSTEMMEMORY` = 0x840), so movies are the one place the old
  interfaces are used. All the .avi files are Indeo 5 (IV50, 240x180; intro/sierra 640x480).
  The last step, `IMediaSeeking::SetTimeFormat` on the graph at `0x57c0ec`
  (MEDIA_TIME if flag bit4 at +0x50, else FRAME), fails with E_FAIL on modern Windows
  because the IV50 codec is gone and DirectShow cannot build a decoding graph; the game's
  error handler turned that into the "DirectX error DDERR_GENERIC" box over the Education
  screen. `gamefix.cpp` redirects that one error-report call (0x57c0f0) to a plain `ret`.
  Transcoded MPEG-4 copies of the movies (tools/transcode_movies.py, FFmpeg: FMP4 video +
  MP3 audio, frame-exact passthrough - the same combination Last Resort ships) play through
  the stock pipeline - Video 1/Cinepak (the VfW path) never connect on modern Windows, and
  the earlier VLC MPEG-1 pass dropped frames - and
  `movieproxy.cpp` redirects the player's OpenFile to a transcoded copy extracted from
  swatavifix.res (a plain zip in a .res file next to swat.exe; putting the movies inside
  swatdata.res would not survive Steam verification) into the swat3_qol_movies\ cache
  folder, gated only by the MovieFix ini switch (the one CoCreateInstance in the game is
  at 0x57bef7). Lifecycle (from proxy
  logging): the splash/intro movies get SetState(RUN) then SetState(STOP)+Release promptly;
  the Education dialog creates all 12 topic players up front, stops the unselected ones in
  bulk on selection and plays the selected one with repeated SetState(RUN); everything is
  released when the dialog is destroyed. One run right after installing the transcoded
  movies crawled at ~407 ms/frame in Education with the intro enabled; not reproduced since
  (likely first-run decoder/file-cache warm-up) - with SkipIntro=1 (the shipped default)
  playback is smooth throughout. The exe variants differ only in the immediates at
  0x403490 (fallback globals 0x6c0d68/0x6c0d6c) and 0x522ecd (debrief pushes), the menu
  dat strings at 0x695560/0x696468, and the marker word at file offset 720-721;
  PatchMenuResolution rewrites all of those plus swat.cfg `res=` and the Swat.ini
  paths res order at DLL load, so one exe + MenuResolution=ini replaces the variant
  swap (the menu art itself comes from the Last Resort core mod mounted via Mods=).
- Developer console: registry table at `0x698060` (44 entries x 12 bytes
  `{name, func, help}`, zero-terminated at `0x698270`; `help`/`?` entries point at the
  no-op stub `0x4711d0`), execute at `0x4218d0` (thiscall, console object in ecx;
  static table first, then the macro list at console+0x1038), print at `0x421e50`
  (console, fmt, ...) and log-only print at `0x403300`. `showconsole` (handler
  `0x421f80`) only toggles when `engine+0x78c` is set - the `-console` command-line
  flag sets it, mission init sets it later, so menus have no console without help.
  Cheats (14, checked in the not-found path at `0x421c40`) toggle bits at
  `engine+0x66c` and are gated on `[engine+0x4dc]+0x88` (multiplayer flag).
  `gameconsole.cpp` registers `qol_*` commands by relocating the table and
  repointing execute's three base immediates, and guards mission-only commands
  (unchecked session dereferences) when no session exists.
- `-nointro` clears the flag at 0x69525c (string "-nointro" at 0x695d70); writing 0 there skips the intro.
- Mirrors are drawn only at detail level 2 (engine+0x394).
- swat.ini: section name is at globals+0x74 (a runtime string); key `Mods` (string at 0x69975c) lists
  active mods, comma separated; mods live in the `Mods\` folder (folders, .res, .zip; `modinfo.dat`).
  `Paths` key in the same section.

## How the game draws (Direct3D 6)
- DirectX 6: IDirectDraw4, IDirectDrawSurface4, IDirect3D3, IDirect3DDevice3, IDirect3DViewport3,
  IDirect3DTexture2. ddraw.dll imports: DirectDrawCreate, DirectDrawEnumerateA.
- Usual state: stage0 colorop MODULATE (TEXTURE, DIFFUSE), alphaop MODULATE (TEXTURE, DIFFUSE); stage1
  alphaop MODULATE (TEXTURE, CURRENT); alpha test on, func GREATEREQUAL, ref 4; fog on, mode 0; each frame
  clears only Z (colour is not cleared).
- Some mirror geometry has z > 1 and negative rhw: the renderer must use w = 1/abs(rhw) and turn depth
  clipping off.
- Mirrors: reflected room drawn as far geometry clipped to the mirror outline, then an untextured glass
  quad (colour 0x08ff0000) with z-write, then the wall (rejected by depth), then the frame (4444 texture,
  transparent centre). Wall mirrors use the main far plane (DrawDistance patch applies).
- Officer mirror tool / Optiwand view distance is short (LR forum thread 659, unanswered):
  separate camera pass (Optiwand UI element ctor FUN_004966c0, vtable 0x660900); its far
  constant not yet located - FUN_004fe160 is only the action-status text. `-nomirrors`
  clears engine+0x3a4. Next step if pursued: F11 frame trace during Optiwand use (rhw
  ranges show the pass's far plane) or trace the optiwand device vtable render slot.
- Untextured stage rule: a missing texture reads as opaque white. Only when alphaop is SELECTARG1/2
  selecting TEXTURE is it replaced by DIFFUSE. (Replacing every TEXTURE arg squares the glass alpha
  8 -> below the alpha-test ref 4 -> no depth write -> wall drawn over the reflection: the framed-mirror bug.)

## Lighting (static lightmaps + dynamic per-vertex lights)
- Static: baked at build time (editor `blmaps` console command, builder around 0x564xxx).
  Per surface, the .scn lightmap section holds a header (`lMapHeader_t` in
  SCNEdit's scntypes.h) and RGB samples in per-cell lumps; the runtime packs each
  (cellidx, light_styles) page into a 128x128 texture (`pos` = flat index,
  `uv_mults` maps surface UV to page UV - stage 1 texture, texcoord 1, seen in
  traces). Sample counts are tiny: MissionV solid0 averages ~10x9 samples/surface
  (lmsize_h/v), so static pools are soft by construction; the part we render is
  already bilinear per-pixel, nothing to gain there. `light_styles = -1` = unlit
  surface; switchable-light headers (`n_extralmaps`) cover lights that can be
  toggled per light style. ~15% of surfaces also carry per-vertex `shading`
  colours in the .scn (surf_t.hasVertexColors).
- Geometry density is the dynamic-light bottleneck: MissionV solid0 outline
  edges median 8 units but p90 86, max ~1850 (units ~inches). A flashlight pool
  ~2 m across therefore spans only a few vertices on big walls/floors.
- Dynamic: light objects (152 bytes, vtable 0x6659fc) with pos +0x10, dir/target
  +0x1c (== pos for point lights), colour +0x28 (bytes at +0x34), flags +0x0c,
  range +0x5c (+0x60 range^2, +0x64 1/range^2), referenced-surface array +0x6c/+0x70.
  Set via wrapper 0x472f70 -> 0x571560(pos, colour, range, dir); enable via
  0x473120 -> 0x571040, which marks referenced surfaces dirty (word +0x1c |= 4):
  surface vertex colours are cached and recomputed when their lights change.
  So dynamic light (flashlight, muzzle - colour 1,1,0.35 range 48 at 0x6203d9 -
  chemlights, explosions) is evaluated per-vertex into the diffuse colour;
  interpolation across big triangles is what makes the flashlight pool blurry.
- Light entity setup (LIGHT_ENTITY_SETUP_5706E0) parses the .scn entity keys into
  the same 152-byte Light object: +0x08 type (0 point, 1 spot, 2 ambient), +0x0c
  flags (bit0 enabled, bit15 styled), +0x10 origin, +0x1c spot dir (from the
  hangle/vangle matrix), +0x28 Color floats (bytes +0x34), +0x38/+0x44 AABB
  min/max (pos +/- range), +0x50 HotSpot, +0x54 Falloff (degrees*pi/180),
  +0x58 StartRange, +0x5c EndRange (swapped if start>end, clamped >= 1),
  +0x60 range^2, +0x64 1/range^2. `HotSpot`/`Falloff` keys set type 1 (spot);
  `light_ambient` forces type 2 and range 100000; `Enabled 0` clears bit0;
  `Style > 0` sets bit15. The `Cells` key (or AABB overlap when absent) fills the
  cell-vector subobject at +0x80 via CELL_ADD_LIGHT_56E580. The .scn classname
  `light_spot` itself is not special-cased - spot-ness comes from the keys (the
  `Target` key is linked to +0x1c in a later pass; "Spotlight target '%s' not
  found" is its message).
- QoL SSAO (renderer, depth-reconstructed from the lin distance buffer):
  phase 1 (Dec 2026) reworked distance-buffer classification by draw state
  (depth-tested gate; opaque-class = replace-blend or alpha-tested/colour-keyed,
  depth-write not required; transparent-class gated by AOTransparentDepth);
  phase 2 added horizon-elevation weighting in the kernel (contact hardening,
  below-plane samples rejected). Phase 3 DEFERRED (2026-12-23, user decision):
  portal/cell-visibility gating of AO samples (stop occlusion bleeding through
  doorways) - revisit only if that artifact is actually observed; the cell graph
  is parsed ASI-side (cells.cpp) and would need passing to the renderer.
- LitActor (vtable 0x668518) carries mLight/mLightEnabled/mLightColor/mLightRange
  (updater slot 17 = 0x5f6840, point light at actor pos). NOTE: the similar
  updater at 0x60e0a0 (light wrapper +0x5c8, mLightOn byte +0x644) belongs to
  the *chemlite* throwable class (registration at 0x60d9ad), not Char - runtime
  dumps (2026-12-12) showed a player's char+0x5c8 fields all zero and no char
  field changing for the viewpoint player (dist ~9) across a flashlight toggle,
  while the four AI officers changed identically (+0x508 0->2, +0x694/+0x6ac
  ~24->~40 - internal Char fields: elapsed-time timers, not flashlight).
  Player flashlight (Ghidra+runtime verified 2026-12-12):
  - Updater FUN_00624170 (two trace-placed lights in a loop; trace masks
    0x210080 / 0x131009c). It traces the aim (origin from FUN_005e9de0 on the
    owner Char = pos + rotated offset + eye height) and places a white
    STYLE-0 POINT light at hit-6*aimDir with
    range = (rangeMax-rangeMin)*clamp(dist^2,2700,1555200)*6.418897e-07 + rangeMin
    (defaults 20..40 from weapon model fields +0x94/+0x98; observed
    20.0-20.16 at close range, matching runtime dumps exactly), colour white
    (1,1,1) default (model +0x88). Light +0x1c (dir) = the origin point
    (arg4), so runtime dir = ownerCharPos + (0,24,0) - a handy fingerprint.
    Setter FUN_00571560: +0x10=pos(arg1), +0x1c=dir(arg4 or arg1),
    +0x28=colour(arg2), +0x5c=range(arg3), +0x64=1/range^2; created lazily by
    FUN_00472f70 via FUN_0055e6c0 when wrapper+0x10==0; flags+0xc bit0 =
    enabled (0x8003 when on for dynamic lights). Colour bytes at +0x34 =
    int(colour*255)>>2 (63 for 1.0). The setter never writes +0x58, so the
    flashlight's inner radius stays 0.
  - Light evaluator (Ghidra 2026-12-12, REA): FUN_005712d0(light, point, *out)
    returns an intensity scalar: 0 if disabled (flags+0xc bit0), 1 for type 2
    (ambient/directional, type field +8), 0 outside the pos+/-range box
    (+0x38..+0x4c), 0 if d>range (+0x5c); att=1 for d<=inner (+0x58,
    "startrange" from the constructor FUN_005706e0, which also reads
    "endrange" +0x5c, "hotspot" +0x50, "falloff" +0x54, type 1 = spot);
    else att=1-((d-inner)/(range-inner))^2 with span clamped to >=1 in the
    fallback, and att<0.01 also returns 0. Type 1 adds an angular falloff
    (FUN_0062c6c0 vs +0x50/+0x54). Wrapper FUN_00565260 (only called by the
    lightmap builder FUN_00564910) then blends a clamped normal dot:
    out = att*(w*clamp(ndl,0,1)+(1-w)), builder w = 0.25 (or 0 when the
    surface flag at surface+0x1c bit 0x10 is set). For the flashlight
    inner=0, so att = 1-(d/range)^2 exactly.
    RUNTIME dynamic lightmap update is SIMPLER (FUN_0057fd50, driven by
    FUN_0057f910 per surface): per sample it adds
    colour*255*(1-d^2*invRange2) to the texel bytes, only when d^2<range^2 -
    NO normal term, NO inner radius (those exist only in the builder path).
    Samples are written 1:1 as page texels (sample buffer copied into the
    565 page texture at the surface's page rect; lmsize at surface+0x24/+0x25,
    page pos +0x26), so the pool smear is bilinear filtering between texels
    spaced surfaceSize/lmsize apart. The renderer fix uses the att-only term
    for both the sharp replacement and the texel-grid reconstruction on
    lightmap draws; using the builder's ndl blend there under-subtracts by
    ~1/ndl at the pool edge and leaves the halo (sweep tests identical).
  - Runtime dynamic term by surface type (renderer debug views, 2026-12-12):
    BSP surfaces have diffuse=white (1,1,1) and specular=black; the flashlight
    term is baked into the stage-1 lightmap texels at runtime (qol_flview 7
    shows the pool in the lightmap texture; blmaps-style per-sample
    evaluation, texel spacing ~30-40in on big walls, bilinear smear makes the
    broad halo). Props/actors carry the dynamic term per-vertex in diffuse
    instead (the i.ft path). Per-pixel fix: for lightmap draws, recompute the
    term at texel centres (UV Jacobian) and replace its bilinear blend with
    the per-pixel term inside the lightmap values; near-wall test showed a
    tighter edge and brighter peak with no dark ring.
  - View matrix (renderer+0x7c)+0x2c is NOT orthonormal: rows are scaled
    camera axes (lengths 0.458/1.000/0.577 at 1920x1080 with proj
    kx=960, ky=440, cx=960, cy=440 - true focal 762 both axes). Screen->
    world must use the general 3x3 inverse, not the transpose (the
    transpose bug made the per-pixel flashlight find no vertex in range;
    qol_flview 1/2/3 all black, log basis lengths 0.458/1/0.577).
  - Owner chain (the tricky part, several false leads burned):
    * Char method FUN_005ea1f0 calls the updater with this = embedded
      subobject at sessionChar+0x8f8 (asm 0x5ea348) - BUT that subobject's
      light array (+0x78, wrappers val10) and inline wrapper (+0x8c) stay
      EMPTY at runtime; it is not the active path for the player's pool.
    * The active path is weapon-side: FUN_00623fe0 (weapon update) calls
      FUN_00624170(yaw,pitch from owner Char +0x704/+0x734) with this = the
      WEAPON entity - a standalone instance of the same component class
      (vtable 0x66ae5c, same as the char subobject). Weapon layout:
      +0x78 light wrapper array ptr (2 x 0x14; wrapper+0x10 = light;
      asm 0x6244f6 `mov edx,[edi+0x78]`), +0x5c enable flag, +0x48 owner
      Char*, +0x04 model table, +0x1c model index byte, +0x84 model wrapper
      array (FUN_00477460 model instances - NOT lights).
    * Session Char (the one tags/QoL find via session wrappers, vtable
      0x669d04) links to the weapon's owner Char via sessionChar+0xfa0 ->
      ownerChar (also vtable 0x669d04, different allocation, same pos;
      weapon+0x48 = ownerChar). Neither Char was found to point directly at
      the weapon in scanned ranges - last link (likely ownerChar+0x8f8
      subobject == the weapon instance, or a Char field past 0x4000) still
      to confirm with one more dump. Backend fallback if needed: find the
      white dynamic light by its dir==ownerCharPos+(0,24,0) fingerprint.
  - False leads (do not revisit): chemlite updater 0x60e0a0 (mLightOn+0x634);
    securitycam spotlight FUN_00612250 (trace-place trick, class
    "securitycam", similar fields +0x388/+0x4dc/+0x58c - different layout);
    LitActor slot17 0x5f6840 (generic point light); scene light list
    (engine+0x4f4/+0x4c, count+0x50) contains ONLY static editor lights
    (401 in test mission: 219 point / 168 spot style1 / 13 ambient style2);
    char+0x694/+0x6ac are elapsed-time timers, +0x508 an AI state enum.
  - The flashlight-hunt diagnostic commands (qol_lightdump / qol_flashscan /
    qol_flashsnap / qol_lightheap / qol_flashowner) were removed 2026-12-12
    once the updater/owner chain and evaluator above were established; their
    findings live in the bullets above. REA/Ghidra via CLI:
    set GHIDRA_INSTALL_DIR=C:\Users\maxbe\AppData\Local\ghidra_12.2_PUBLIC
    per-invocation, `rea decompile swat.exe <addr> --snapshot <snap>` works
    (~2.5 min first analysis, snapshot reuses); MCP server picks it up only
    after client restart. Decompile dump scripts in Temp\opencode\rea_dec*.py.
    Cutter (Tools\Cutter-2.4.1) + REA bridge plugin
    (%APPDATA%\rizin\cutter\plugins\python\rea_bridge.py) also works live:
    open Cutter with swat.exe, keep it running, then list_cutter_sessions /
    cutter_command (pdg = rz-ghidra decompile in that session).
- Editor light entities in .scn string ents: `light` (Color, EndRange), `light_spot`
  (Color, EndRange, HotSpot, Falloff, Target as direction, e.g. "0 -1 0"),
  `light_ambient` (per map, added to lightmap samples). These are bake inputs;
  runtime dynamic spots (securitycam FUN_00612250) pass a target point as
  the dir argument; the player flashlight (FUN_00624170) is a point light.
- Player-flashlight fix as implemented (FlashlightFix ini / qol_flashlight,
  debug views qol_flview 0-7): replace only the player's term per-pixel in the
  D3D11 backend. World reconstruction needs the GENERAL inverse of the view
  matrix (above). Two carrier paths: (1) diffuse path (props/actors): subtract
  the CPU per-vertex term (i.ft, att-with-inner x ndl, face normals) and add
  the per-pixel term scaled by texture*lightmap; (2) lightmap path (BSP,
  backend flags stage-1-modulate draws): the game term is the att-only
  (no ndl, no inner) texel-grid bilinear, recomputed in-shader at texel
  centres via the UV Jacobian and replaced inside the lightmap values with
  the per-pixel att-only term. Occlusion leaks through walls are the main
  risk (light origin is near the camera/wall hit, which limits the damage).
  Alternative route not taken: scale up lmsize in each .scn and re-bake
  (blmaps) - sharper for ALL dynamic lights but per-map, page-packing limits,
  multiplayer mismatch risk; samples are page texels 1:1 (SCNEdit
  CLightmap::createBitmaps confirms pos/uv_mults packing), spacing =
  surfaceSize/lmsize.

## Characters and entities
- Entity table: single player / host: session = engine+0x4d4, count +0x809c, wrappers +0x409c[i];
  multiplayer client: session = engine+0x4d8, count +0x8040, wrappers +0x4040[i].
- Wrapper: +0x12 char[32] name (officers spawn with their roster name), +0x34 game object.
- Entity base ctor `0x471330` (vptr 0x65F5F0, after 0x4711E0 id/member init from an
  interned string): +0x08 word 0xFFFF, +0x0A word 0xFFF, +0x0C 0xFFF,
  +0x10..+0x3C four triples of +/-1e8 AABB sentinels. Entity lists/iterators and
  family ctors are in `notes/re/catalog/swat-exe-functions.md` Batch 51.
- Session Char (via wrapper+0x34) +0xfa0 -> a second Char allocation ("owner
  Char", same vtable 0x669d04, same position) that owns the player's weapon
  entity (weapon+0x48 back-pointer). Found empirically 2026-12-12 via the
  since-removed qol_flashowner diagnostic; only needed for
  flashlight/weapon internals so far.
- Class test `FUN_00434780(obj, "Char")` (thiscall).
- Character: +0x1c/+0x20/+0x24 position (y up, units ~inches), +0x278 active, +0x2dc body model object,
  +0x9d4 eye height, +0xb08 role (1-2, 6-7 red; 3-4, 8-9 blue), +0xb30 kind (1 SWAT officer, 3 suspect),
  +0xdf0 condition: 0 standing/crouching, 1 complying, 2 secured, 3 down, 4 dead, 5 hiding.
- Projection (as the HUD target markers, FUN_00493080): view matrix = *(renderer+0x7c) + 0x2c (3x4,
  FUN_0046a8b0 layout: cam = p.x*m[0..2] + p.y*m[3..5] + p.z*m[6..8] + m[9..11]);
  sx = x*r[0x4c]/z + r[0x44], sy = r[0x48] - y*r[0x50]/z.
- Secure (restrain) `0x5e5580`; notify `0x42f7e0`.
- World trace `FUN_0046f8b0` cdecl(result, from, to, ignore, mask, 1): result +0 hit point, +0x10
  distance (1e8 = nothing), +0x1c normal, +0x28 entity hit. Masks used: 0x10088 (line of sight),
  0x21009a (ragdoll vs level).
- Decal spawn `FUN_00517120("decal", pos, into, params)` cdecl (forwards to
  `FUN_0041d400(name, pos, into, params)` when a mission session is active
  (`*(engine+0x4d4) != 0`); params is a key=value string, e.g.
  `"sprite=splatter_sm, depth=24"`; `into` near-zero falls back to a default.
  The bullet-hit handler's wall-splatter block traces along the shot
  (`FUN_0046f8b0`, mask `0x21009a`) and spawns at the hit with `into = -normal`,
  but only when the victim is **not** an officer (`(char)kind != 1`). QoL's
  officer wall splatter (`PatchBloodSplatter` in gamefix.cpp, `[Misc.Blood]`
  ini) entry-caves the hit handler and replicates that trace+spawn for kind 1.
- Bullet hit handler `FUN_0061cbb0`: thiscall(bullet record in ecx: +0 from xyz, +0xc to xyz), stack:
  character, flag, wound offset x, y, z (relative to the character position). Entry bytes `6a ff 68 ..`
  (push -1 / push imm). Blood hook was at the call 0x61c74f.

## Command-line arguments (RE 2026-12-15, Ghidra via REA)
Parsed in two loops inside the engine ctor `FUN_00403dd0` (argv at engine+0x4ec/argc+0x4f0 in
the second loop; first loop uses engine fields 0x13b/0x13c). Flag strings cluster at
0x695d4c-0x6960xx (.data). String compare is `FUN_006389e0` (loop 2) / `FUN_005591e0` (loop 1).
- Loop 1 (adapter + basics): `-secondary`/`-primary`/`-software` -> adapter global
  `DAT_006c0de4` = 1/2/3 (default 0); `-nomultitex` -> `eng+0x390 = 0`;
  `-nointro` and `-map` -> `DAT_0069525c = 0` (skip-intro global QoL patches);
  `-console` -> `eng+0x78c = 1`; `-noai` -> `eng+0x790 = 0` (1 = AI enabled; QoL's
  `qol_noai` toggles the same field).
- Loop 2 (extended, same ctor): `-map <m>` execs `start_single <m>` + skip-intro;
  `-script <f>` execs `run <f>`; `-ptfile <f>` arg stored for later;
  `-lowrestex` -> `eng+0x39c = 1`, `-hirestex` -> `eng+0x39c = 0` (texture-res mode);
  `-lineskip` only if adapter==3 (software): `*(engineHolder+0x68) = 1`;
  `-nomirrors` -> `eng+0x394 = 0`; `-monolmaps` -> `eng+0x388 = 1` (+log line);
  `-deathmatch` -> `eng+0x794 = 1`; `-paintball` -> paintball flag (checked next to it);
  `-seed <n>` -> `*(rngObj+0xa8) = atoi(n)` where rngObj = `eng+0x137`; at ctor end the
  field seeds via `FUN_0062ac9d` (srand wrapper, MSVC LCG `rand` at 0x62acaa) with
  `timeGetTime() & 0x7fff` when unset (-1 sentinel... actually field == 0xffffffff check);
  `-verifyanims` -> `DAT_006c0de0 = 1`; `-editprompts` -> `DAT_006ca380 = 1`
  (consumers at 0x52369c/0x53677c/0x536c45/0x537434 in prompt code).
- `-verifyanims` global 0x6c0de0 has **no consumers** (only the parser writes it) - dead flag.
- `-resolution` does not exist in the 1.7 exe (no string, no parse) - furrycat docs are from
  another build. QoL honors `[Arguments] Resolution` as mission resolution instead.
- `-secondary` is the **display adapter selector** (boolean, adapter 1), not a weapon -
  furrycat's "secondary weapon" entry is wrong; no value is consumed.
- `-officername`/`-skinname`/`-camoname`/`-primarygun`: value stored via the generic string
  setter `FUN_00460fa0(ecx=&global, value)` into globals 0x6c3888/0x6c388c/0x6c3884/0x6c3890.
  Those globals are **write-only**: the only other references are their static-init/destroy
  stubs (0x43a590 block, atexit via FUN_0062a776). Nothing in the exe reads them (the Ops
  profile in swat.cfg wins via separate fields) - hence "broken" in practice. QoL implements
  OfficerName by renaming the player wrapper directly; skin/camo/gun have no QoL equivalent.
- QoL `[Arguments]` ini mapping (all verified against the parser): Console, NoIntro, HandsUp
  (exec), Paintball (exec), Modem (eng+0x7a0 decal limit, = qol_modem), Window/Fullscreen,
  HiResTex/LowResTex (MaxTextureSize 2048/256; engine field eng+0x39c is 0=hi/1=low),
  NoAI (eng+0x790), BlMaps (exec), WonUnreliable (0x6c9260, = qol_wonunreliable),
  Script/Map/PtFile (exec), Seed (reseed via FUN_0062ac9d at first present - native switch
  seeds at ctor end), EditPrompts (0x6ca380), MonoLMaps (QoL shader bit, engine field unused
  by our frontend), NoMultitex (QoL GamePipe stage-1 disable), OfficerName (wrapper rename).
- Native `-screensize <w> <h>` is itself broken: the parser `atoi`s both ints, validates
  `> 0`, sets a bool, then post-loop copies globals `0x6c0d60/0x6c0d64` (never written by
  the parse - still their `.data` zeros, or the immediates seeded at ctor start) into
  `eng+0x534/0x538`. The parsed values are discarded. QoL's `ScreenSize` (ini `[Display]`
  since 2026-12-15 evening, moved from `[Arguments]` with a legacy fallback read; it also
  drives the menu tier + tier-res mount, so it outgrew the arguments link) therefore writes
  those two globals + engine fields directly at first device creation (`GameFixInstall`),
  which is the timing the engine's own write would have had. (`OutputWidth/OutputHeight`
  stay in `[Display]` alongside it: they set the final present/swapchain size in fullscreen,
  a different job from ScreenSize's engine display size.)
- Audit vs furrycat's pages (2026-12-15): the exe's flags are exactly the union above **plus**
  `-screensize <w> <h>` (two int args; sets the display size - the working resolution switch
  furrycat missed while documenting the nonexistent `-resolution`) and `-nop2p` (sets global
  `0x6c0dd8`, same as QoL's `qol_nop2p`). Conversely `-noads` is **absent from this exe
  entirely** (no string) despite furrycat listing it as working. Console audit: the native
  command table at `0x698060` (12-byte entries {name, func, help}, 44 entries) vs
  console.html - present but unlisted there: `start` (`startgame <single|host|join> <map>`),
  `ai` ("Start the AI processor"), `popprompts`, and `+` (alias of `single`). Listed there
  but **not** table commands: `disable` (no entry; likely a `sound` subcommand or removed),
  `build`, `observerview`, `playerview`, `3rdpersonview`, `debugon`/`debugoff`,
  `testinterface`, and the cheat names (string-activated checks elsewhere, guarded by QoL's
  cheat guard, not dispatch-table commands). QoL `[Arguments]` additionally links
  ScreenSize (missionRes), NoP2P (0x6c0dd8), Host (`start host` exec) and Deathmatch
  (eng+0x794 at mission entry).
- Last Resort launcher model (Other Projects/swat-launcher, Rust/Slint): menu resolution is
  chosen by **swapping the exe binary** (`swat_800x600.exe`/`swat_1366x768.exe`/
  `swat_1920x1080.exe` renamed to `swat.exe`; marker byte at file offset 721: 1/2/3 =
  hacked variants, 15 = no-menu/original exe, 0 = plain original) plus mounting **only the
  tier's res** (`00.res` original, `01.res` 800, `02.res` 1366, `03.res` 1920) right after
  `./` in Swat.ini paths, core mod first in `Mods=`, and rewriting swat.cfg with
  `res=<dim_3d>` + rebuilt `display_mode=` lines (canonical = dim_3d). QoL mirrors this:
  single-tier-res mount (tier from explicit QoL setting -> exe marker -> immediates),
  cfg-res restore only for known menu sizes (never fights launcher dim_3d values), and
  LR-forcing/adopt only on the original/no-menu exe (never on a hacked variant).
- Variant exe byte diffs (2026-12-15, vs swat_800x600.exe): the three hacked variants differ
  in the fallback immediates at 0x403491 (w) / 0x403496 (h), the debrief immediates at
  0x522ece/d3, **and the menu name strings themselves**. (Correction 2026-12-15 evening:
  an earlier pass wrongly claimed all variants load `m3nu.dat` and the engine scales its
  1920-design layout to the immediates size. Verified in the 1366 variant exe: the name
  globals at 0x695560/0x696468 hold `m2nu.dat`/`M2nu.dat`, and there are no m1nu/m3nu
  strings in that exe at all. Each variant loads its own tier's dat - m1/m2/m3nu - and
  the layouts are **literal** for that tier: e.g. the Metro briefing photo sprite is at
  711,136 in M2NU.dat, exactly the monitor slot in 02.res's MMap_background.bmp, while
  M3NU.dat puts it at 988,292 for the 1920 artwork. QoL briefly forced m3nu.dat at every
  tier (`7aed55c`, mirroring the wrong claim); the result was offset/duplicated-looking
  menus at 800/1366 with coherent 1920 - fixed by selecting the dat per tier.)
  `swat_no_menu.exe` additionally differs by: name `menu.dat`, draw-distance float at
  0x4064f6 = 2800 vs hacked 1400, texture-limit immediates 1024 vs 256, WON server URLs,
  and the offset-721 marker. So one original exe + QoL immediates/name/cfg patches fully
  emulates every variant (QoL forced path: tier dat name + tier immediates + tier res).

## HUD / input hooks (QoL)
- HUD element draw hook 0x4999da; FOV 0x55aca7; speech mute 0x603320.
- Command menu list builder `FUN_0048a740`: slots in table order of first appearance per button, last
  valid row wins, trailing unavailable buttons trimmed. Dynamic "Stack up": swap contents (bytes 6..0x3f)
  of the interior Stack row and the last team-menu row (Optiwand, button 9) in dynamic mode, set the
  Stack row mode 2 / loc 3, the displaced Optiwand row mode 1 and its +0x30 flag 1; restore in stealth.
  (Moving Stack rows to button 9 instead made the game trim Restrain - bug fixed in 0.11.2.)
- The command menu object is freed at mission end: anything drawn from a render callback must check that
  the game drew its menu this frame (the `g_fresh` flag), or the debrief crashes (fixed in 0.12.4).
- Mission loading screens: drawn by the generic blit helper FUN_0056b1f0
  (dest size = image size, e.g. 800x600 Last Resort / 640x480 original) at the
  top-left, so at 1920x1080 they sit small in the corner (Last Resort forum
  "Mission Loading Screen" thread hacks exact 800x600 blits in the exe to one
  hardcoded size via a code cave at 0x56b2bc). The renderer instead stretches
  whole-texture 1:1 origin blits >=640x400 to the full virtual screen in
  DoBltImpl (frontend.cpp, LoadingScreens ini, default on) - resolution
  independent, no exe patch; loading text drawn separately stays put.
- Fullscreen is a borderless WS_POPUP window over a *windowed* swapchain (never
  exclusive). Two capture/UX fixes: swapchain prefers FLIP_SEQUENTIAL over
  FLIP_DISCARD (flip-discard frames capture black via Windows Graphics Capture,
  e.g. Snipping Tool). BorderlessWorkArea (rcWork instead of rcMonitor) was
  tried default-on 2026-12-13 and reverted to default-off after feedback:
  window behind taskbar and mouse escapes onto it while focused. Instead,
  in-mission escape is handled inside h_GetCursorPos (hooks.cpp): clamp the
  coordinates the game sees and warp the physical cursor back to the centre
  anchor (ClipCursor re-clipping rubber-bands visibly at the edge). Menus
  and alt-tabbed apps (Snipping Tool) keep a free mouse - the point of
  borderless. The game itself NEVER calls ClipCursor (no import): its view
  elements (FUN_00496ff0, FUN_00495870) read GetCursorPos, delta from centre,
  warp back to centre every frame, gated by element-active flags (+0x24)
  and by element 0x17's +0x150 byte (FUN_00499b80(0x17) lookup, checked at
  0x495870). Our hook therefore: bypasses the anchor transform entirely
  while console/element-0x17 gate is active (ConsoleVisible OR el17+0x150,
  the latter replicated read-only over the HUD root's element array - the
  function is __thiscall, calling it with a guessed ECX crashes), and does
  NO clipping/clamping/warping of its own - the game's warp is the only
  confinement, and menu/console/second-monitor mouse stays free. With no
  session (menus) the anchor transform is bypassed too (absolute coords).
  The `~` key in a mission must reach the game's own WndProc (native toggle
  switches element focus); our direct-toggle shortcut is menu-only, gated
  on session existence - gating it on HudSeenRecently was wrong (that only
  ticks when the QoL menu element draws) and left the view element active
  with the console open (camera rotating, no console mouse). If a look
  element is nonetheless still polling while the console gate is active, its
  known GetCursorPos call sites (return addrs 0x4958cc, 0x49701a, 0x49bc77)
  are fed centre coords (zero delta); SetCursorPos warps are skipped in
  menus/console so menu warps can't trap the borderless cursor at the edge.
  The centre must be the game's own: FUN_0055ac00 reads viewport rect fields
  +0x220/+0x224/+0x228/+0x22c on *(*(0x6b0448)) and returns (x+w/2, y+h/2)
  (cy=440 here, not vh/2 - feeding vh/2 saturated pitch down; feeding the
  recorded SetCursorPos anchor also failed, the warp target evidently is
  not the delta centre in all paths). Compute it from those fields directly.
  Console line editing is QoL-side (hooks.cpp): the game handler
  (FUN_00421750) is append-only - buffer at console+0x48 ('>' prompt),
  length at +0x82c (cap 1000), Backspace truncates, no cursor exists. QoL
  shadows the editable text with cursor/selection (synced from the buffer
  on each edit key, rewritten on edit): Left/Right/Home/End/Delete,
  Shift+arrows selection, Ctrl+V/Shift+Insert paste, Ctrl+C copy (selection
  or whole line), Ctrl+X cut. While an edit session is active, printable
  chars/Backspace apply to the shadow. The game's own caret is just its
  end-of-line draw (no cursor concept), so QoL rewrites insert a '|'
  marker character at the shadow cursor (stripped on sync/Enter/close) -
  that marker is the visible caret and tracks Left/Right/Home/End.
  Key chords (modifier+key binds): engine binds are a single VK code per
  action (keymap object at engine+0x534, codes[65] at +0x2c; swat.cfg
  `code=action` lines, atoi-parsed at 0x441210 load - codes >= 0x100 are
  SKIPPED and capture (0x441ef9 / set-bind FUN_0043fe30) only accepts < 256,
  so the engine never holds or dispatches an encoded code). QoL owns encoded
  binds as the single storage format in swat.cfg: `modIndex*256+keyVk`
  (1=Shift 2=Ctrl 3=Alt) REPLACING the action's plain line (e.g.
  325=usegeneric). Runtime bridge (hooks.cpp): at first poll QoL patches
  codes[actionIdx] to a spare proxy VK (pool: VK_SCROLL/VK_NUMLOCK/VK_PAUSE/
  VK_CAPITAL/VK_INSERT/... then 240-255, skipping bound/QoL-used codes) and
  calls apply FUN_004401e0 (codes[] -> config buckets, bucket1[proxy] =
  "btn +<action>"); HookProc computes modIndex*256+keyVk from the physical
  press, looks it up in the chord table, and synthesizes the proxy key
  down/up - plain keyVk presses pass through untouched, so chords are
  exclusive. Capture: the in-game screen completes on the first keydown, so
  Shift+E stores VK_SHIFT alone in codes[]; QoL snapshots codes[] and the
  per-frame/message poll turns a change-to-modifier-code plus a fresh
  modifier+key candidate into a chord (patching codes[] to the proxy),
  while a plain-key capture uncords. Persistence hazard: the engine saves
  swat.cfg FROM codes[] (FUN_004420e0), clobbering encoded lines with
  plain/proxy codes - a cave post-hook on the save re-writes encoded lines
  after every engine save (QoLAfterCfgSave). Legacy [Chords] ini entries
  (Shift+E=action) merge into the same table at parse (cfg-encoded wins per
  action) and migrate to cfg on rewrite; the launcher Keys tab writes
  encoded lines directly (plain capture removes them). Display: a cave on
  FUN_00460fa0 substitutes the combo for keymap_btn_key_<action> elements.
  Quick Restrain follows a chord-bound usegeneric via the proxy press
  (offered to callbacks before synthesis). Bucket-command chords:
  `[Chords]` ini entries `Shift+F1=cmd:<command>` allocate a proxy like action
  chords but hold no codes[] entry - QoL writes the literal command into
  bucket1[proxy] via FUN_00422a20 (config setter, __thiscall(cfgObj, code,
  bucket, str)) and re-asserts it each poll (dispatch executes bucket strings
  as script commands, so `;` sequences and QoL console commands work; bucket0
  release = ""). Grey/green keymap fill
  (root-caused by bisect + runtime trace): the display cave's elem+8
  match substituted the background element's texture name
  ("keymap_default") with the combo, breaking texture lookup (missing-
  texture placeholder quad); fixed by restricting the primary match to
  the txt element (+4). Capture victim restore: the game's set-bind
  conflict-clears other actions bound to the captured code (e.g.
  halfthrow=Shift when capturing Shift+E); reconcile restores victims
  from the pre-capture codes[] snapshot. REA/Ghidra established: screen-open setup
  (FUN_005280a0 keymap_btn_key_ branch) only sets text; set-bind
  FUN_0043fe30 treats proxy codes (19/145) via the normal valid path;
  element structs/descriptors/codes[] are identical plain-vs-proxy at
  setup. The fill is a draw-time prompt-state tint (not in the
  keymap_default texture strip; no saturated green in shell art textures)
  set from the bound code at element creation/reopen - exact selection
  logic in the promptctrl draw state machine not yet isolated. Function
  is unaffected (exclusivity verified in mission). Superseded design (did nothing
  in practice): ini chords synthesizing the action's plain key + encoded
  lines alongside the plain line - the eaten-modifier capture left
  codes[]=VK_SHIFT, the engine save overwrote QoL's file repair, and
  synthesis targeted the wrong/no-op key.
  The game's own caret is a "|" literal at 0x698a28 memcpy'd to the buffer end
  each draw (FUN_004213d0); QoL blanks its first byte while its marker is
  shown (restored on Enter/close) so only one caret renders.
- Game message boxes are suppressed by an IAT hook on user32 MessageBoxA/W
  (hooks.cpp): the game's generic error box is FUN_00557040 (vtable method,
  MessageBoxA at 0x557063, caption global at 0x6c0d28). The hook logs the
  text to swat3d11.log, prints it into the game console when one was used
  recently (ConsoleNotice), returns the safe button for the style
  (OK/Cancel/No/Ignore as appropriate), and is rate-limited (30 per 5s, then
  real dialogs again) so a message loop can't spin silently.
- Starting a nonexistent map from the console (`single`/`start`) froze the
  game with or without that dialog: start function FUN_00406a00 formats
  "<name>.scn" (suffix global 0x6b02a4), resolves it via the engine
  filesystem object (*(*(0x6b0448)+4), vtable slot 3, 260-byte out buffer),
  falls back to the name hash FUN_0042abc0 on *(*(0x6c0ddc)+0x7f8), and on
  failure shows "Map '%s' not found" (0x696238) via FUN_00556ec0 and returns
  BEFORE session setup - but the caller has already switched to in-mission
  state, so the loop presents cursor/HUD with 0 scene draws (frozen frame,
  cursor trails). Fix: the console execute hook replicates both checks
  (MapProbe in gameconsole.cpp) and refuses bad map names with a console
  line before dispatch; no-arg starts (current map at engine+0x4e0) pass
  through untouched.
- 32-bit surfaces experiment (Surface32Bit ini, default off): frontend default
  format 8888 instead of 565 (display-mode reporting, primary/back creation,
  screen lock/readback generalized). Verified flow in DISPLAYMODE_CHECK
  (0x55bc80, caller PROCESS_55B890+0xB9 which DOES check the return):
  SetCooperativeLevel(0x17) -> SetDisplayMode([FS+0x6C],[FS+0x70],0x10,0,0)
  (push 0x10 at 0x55BCC1) -> create primary surface -> verify surface bpp at
  SWAT_SITE_16BIT_CHECK (0x55BD55, cmp eax,0x10 / JZ 0x55BD58) ->
  FATAL_ERROR("Sorry, this program requires %d-bit color mode.", 0x10)
  (string 0x6B1390). With the message box suppressed by our hook the fatal
  continues into a null-object heap insert (c0000005 at 0x5560A8 =
  HEAP_FN_5560A0+8).
  Patch16BitCheck (gamefix.cpp, only with Surface32Bit on) turns the JZ at
  0x55bd58 into an unconditional JMP over the error call.

  Full 32-bit roadmap (future feature; targets from this RE pass):
  1. 0x55BCC1 push 0x10 (SetDisplayMode bpp) -> 0x20.
  2. SWAT_SITE_16BIT_CHECK cmp 0x10 -> 0x20 (or keep the JZ patch).
  3. Primary/back DDSURFACEDESC setup (0x55BD16..): pixel format masks must
     describe 32-bit (existing Surface32Bit experiment generalizes part).
  4. Every 565-assuming upload/convert path: TEXTURE_CONVERT 0x57F910 and
     its LM32 caves, the 16bit-color sites (see 16bit-color-sites.md), the
     TGA loader 0x584480, and CTexture::Create/LoadFromStream size paths.
  5. Lightmap pages: CELL_LIGHTMAP_PAGES_INIT builds 128x128 pages in mono or
   colour form by engine+0x388 (the `-monolmaps` switch): CTOR_665CD0_583F30
   (ARGB4444 class A) vs CTOR_665D48_584F70 (565 class B) - neither is 32-bit
   (verified 2026-12-20; see 16bit-color-sites.md). A second use of
  the same string at 0x55d6ee (FUN_0055d690) is a null-DD-object check, not
  a bitcount check - left alone. The game still calls SetDisplayMode with
  bpp=16 (from its video config); our frontend ignores the bpp argument.
  TEST RESULT (2026-12-13): with the check bypassed the game boots but menus
  render purple, squeezed to half width, cursor colour-key box visible and
  buttons duplicated - i.e. its blit/lock/texture paths write 565-packed
  pixels (2-byte stride, 565 colour-key values) into the 8888 surfaces. The
  mask-programmable lightmap conversion was the exception, not the rule.
  Internal 32-bit surfaces are not viable without patching many hardcoded
  16-bit sites in the exe; option left in code default-off as a documented
  dead end.
- Texture-only 32-bit (Texture32Bit ini, experimental, default off): display
  surfaces stay 565 (mode check passes) but EnumTextureFormats reports 8888
  first and texture surfaces are forced to 8888. TEST RESULT 2026-12-13:
  broken - all textures garbled purple/green. The game's texture loader
  copies 565-packed rows (2-byte stride) into the 8888 buffers, ignoring the
  reported pitch/masks (the mask-programmable conversion in FUN_0057f910 is
  only for the lightmap page *contents* it builds itself, and even there it
  writes ushorts). 2026-12-20: implemented properly (default off) - the five
  CPU converters (0x584200/0x584320/0x584530/0x585240/0x585360) and class-B mip
  generation (0x5855f0) are detoured to format-aware replacements
  (`PatchTexture32` in gamefix.cpp) that dword-write into frontend-forced 8888
  surfaces (g_tex32Bases registry) and fall back to the original code otherwise.
  128x128 surfaces stay 16-bit (lightmap pages are Lightmap32Bit's job, below);
  mipmapped surfaces and lowres/mip mode (eng+0x39c) also stay 16-bit. Class
  formats: B = 565 (display globals), A = ARGB4444 (texture globals +0x2c:
  f000/0f00/00f0/000f) - live values dumped 2026-12-20. Verified working in
  missione + main menu (screenshots + soak). Full census of 16-bit sites:
  `16bit-color-sites.md` (mask-immediate clustering + decompiles, SCNEdit
  cross-check; software-rasterizer span blocks at 0x5892c0+ are the largest
  concentration, dead under our frontend).
  Lightmap32Bit (separate experiment, default off): 128x128 textures bound to
  stage 1 (lightmap pages only - ordinary diffuse textures are stage 0) are
  flipped to 8888 at first bind in the frontend, converting existing 565 data
  and registering the new base in g_lm32Bases; FUN_0057f910's main loop is
  cave-patched per-surface (cave2 searches the registry for the lock base -
  nested wrapper locks bypass Surface::Lock, so publishing from Lock went
  stale and flipped pages got 565 fallback writes, visible as growing
  bad-alpha counts - and sets g_lm32DstOn; cave1 dword-writes only then, else
  replicates the overwritten
  `movzx dx,byte[esi+1]` and jumps to 0x57fcd6 (only the loop-top instruction
  at 0x57fcd1 is patched, so the loop back-edge re-enters the cave safely);
  row stride by doubling ebp so the
  original lea advances x4; dst lea conditional in cave2, originals untouched).
  Live globals (logged once): masks +14/+18/+1c = f800/001f/07e0, shifts
  +20/+24/+28 = 8/3/3, inner+388 = 0 (loop B) - so sample order is
  s0->R (shl8&f800), s1->G (shl3&07e0), s2->B (shr3&001f), as the cave packs.
  Dead ends: flip-at-bind + unconditional loop garbled (dst lea *2 overflow);
  flip-by-size at lock garbled ordinary 128x128 diffuse textures (loader writes
  565 rows into 8888 buffers = static noise) and a global flag dword-wrote
  still-565 pages; v4's row-end lea SIB made edi=ebp*5 (crash after row 1,
  caught by objdump disassembly of the cave bytes). Verified working
  2026-12-13 (office test: bad-alpha census stays 0 across dynamic updates,
  flview 7 clean, no purple patches); diagnostics removed. Still default-off
  in the shipped ini pending broader playtesting. `blmaps` is auto-wrapped in
  the console hook: lightmap32 suspends around the rebuild (cave patches
  removed, flipped pages unflipped back to 565) and resumes after (pages
  re-flip at next stage-1 bind) - the builder's own 1:1 packing writer must
  never see 8888 pages. blmaps also refuses maps whose surfaces already carry
  lightmaps; `qol_scrapelightmaps <file.scn>` strips a loose .scn's lightmap
  section (truncate at header+0x40 lmaps_offset, header untouched, .bak made -
  SCNEdit `scrape_lightmaps` semantics) so blmaps will rebuild. Stock missions
  are packed in Scenes.res - scrape only applies to loose editor/custom .scn.
  Dither ini (default on): 8x8 Bayer ordered dither (+/-4/255) on the final
  present quad and on overlay quads (movies) only (misc.z==2 in PSMain),
  breaking up 565 quantization bands in dark gradients perceptually - it
  cannot restore shades the 565 conversions already discarded.
- RenderScale ini (percent, default 100 = native): the 3D+HUD render target is
  sized fit-scale x RenderScale% (fit mapping for input/present rect stays
  output-based) and the final present upscales it with an edge-clamped
  Catmull-Rom bicubic + RCAS-lite sharpen (PSMain misc.z 3 = upscale+dither,
  4 = upscale only; QoL overlays/menus draw after at output res, no upscale).
  FSR1-style spatial only - no temporal accumulation (TAA/FSR2 rejected:
  depth-derived motion ghosts on thin geometry, HUD must bypass). Game UI
  stays readable under RenderScale: depth-off draws (HUD primitives) and all
  frontend blits/fills route to a separate fit-resolution UI target
  (created only when RenderScale<100), composited in Present after the
  upscale and before QoL overlays; 3D draws keep the scaled RT. UI alpha is
  last-draw-wins (shared blend alpha ONE/ZERO), so overlapping translucent
  HUD layers composite approximately - opaque HUD (the common case) is exact.
  Present finishing (default off): misc.z bits 8/16/32 = native CAS-lite
  sharpen (neighbourhood-clamped unsharp, RenderScale=100 only), colour
  grade (sat 1.15/contrast 1.06), vignette - scene picture only (QoL
  overlays use bit 2 dither alone; GamePipe specular keeps misc.z 0/1).
  Tier 2 scene passes run in Present before the present quad (scene only,
  UI composite after): FXAA-style single-pass AA (native scale only;
  full SMAA needs its precomputed area/search lookup tables - deferred)
  and bloom (smoothstep bright pass 0.72-0.92 + separable half-res gaussian
  blur, added at 0.55 strength via misc.z bit 64 sampling t1). Both need
  runtime-compiled shaders (BuiltInShaders=0); targets created in
  CreateTargets only when enabled. TeamYield (shipped on): per-BeginScene
  sideways position nudges (Char+0x1c/+0x24, XZ only) for active officers in
  front of a moving player within 56 units - engine collision still resolves
  the nudged positions next frame. No radius field was found (not a float
  constant in the Char region); radius scaling remains unimplemented.
  NPC-vs-NPC yield (`[Gameplay.TeamYield] Npcs`, console `qol_yieldnpcs`):
  per-officer velocities from position deltas (pointer-keyed prev-pos map,
  >400 u/s spikes discarded); an officer moving ≥8 u/s clears
  near-stationary (<20 u/s) officers out of its path (same 56u geometry) and
  out of doorways it approaches (130u heading gate dot>0.2, same 30u radial
  clear, gated by Doorways too). Moving officers are never bystanders (no
  column shoving) and the player is never pushed; one push per bystander
  per frame. Player blocks run first and are unchanged.
  Tier1/2 effects are mission-only
  (backend g_fxActive set per BeginScene from the session pointers);
  menus use the plain present path (dither/upscale unaffected).
- Quick restrain: player = nearest officer within 150 units of the camera (kept between frames);
  candidate = complying non-officer within Reach whose body line (knees to head) passes within 14 units
  of the crosshair axis, plus line of sight via the trace (mask 0x10088). Direct restrain needs no cuffs.
  Prompt (quickcuff.cpp): the game's own grayed handcuff reticle
  (SWATDATA/UI/ui_Hcuff_redical_dim.bmp from Swatdata.res - .res files are ZIP archives;
  extracted, magenta-keyed, embedded premultiplied in handcuff_icon.h, bilinearly
  resampled) drawn left of the "[key] Restrain" overlay text. The [key] is the
  usegeneric interact key (what quick restrain actually triggers on); the F1-F9
  equipment keys only equip the cuffs for manual restraining.

## Skeleton / animation (ragdoll)
- 3ds Max Biped skeleton, 37 bones: 0 Pelvis, 1 Spine, 2 Spine1, 3 Spine2, 4 Neck, 5 Head,
  6-8 Ponytail1/11/12, 9 L Clavicle, 10 L UpperArm, 11 L Forearm, 12 L Hand, 13-18 L fingers,
  19 R Clavicle, 20 R UpperArm, 21 R Forearm, 22 R Hand, 23-28 R fingers, 29 L Thigh, 30 L Calf,
  31 L Foot, 32 L Toe0, 33 R Thigh, 34 R Calf, 35 R Foot, 36 R Toe0. Parent indices in the bone record.
  Local offsets (from the log): pelvis (0.7, 38.4, -1.1); spine segments 2.8 / 5.0 / 6.2; neck 8.1;
  head 4.2; clavicle +-1.5 z; upper arm 5.7; forearm 12.5; hand 10.8; thigh +-3.6 z; calf 19.1;
  foot 15.2; toe (4.5, 3.4).
- Animations `.GSA` (version 0x401/0x402, 0x2c-byte key records), models `.GSM`.
- Body model wrapper (vtable 0x65f91c, ctor FUN_00474a00): +0x20 skeleton handle, +0x2c model id (-1 none).
- Skeleton = `*( *(engine+0x1b0) + handle*4 )` (handle & 0xffff): +0x50 bones, +0x54 bone count,
  +0x58 root matrix, +0x88 "changed" flag.
- Bone record 0x94 bytes: +0x00 name, +0x14 parent (ushort, 0xffff none), +0x16 body region,
  +0x18 world matrix, +0x48 local matrix. Matrices are 12 floats: 3x3 rotation with the axes as ROWS,
  then translation; p' = p * M + t. Bone x axis points along the bone.
- `FUN_00573bb0` thiscall(skeleton): world = local * parent world; pelvis: local * B * root (B mirrors x).
- Skin instance: +0x78 skeleton, +0xb4 "settled" flag (mesh not updated when set).
- `FUN_005744c0` thiscall(skin instance, force): rebuilds world matrices if changed, moves the mesh.
  Entry bytes `83 ec 34 56 8b 74 24 3c`. Hooked at entry to override a dead body's pose.
- Knees and elbows bend towards -y of the upper bone (seen in the game's poses).

## RTX Remix (assessed 2026-12-13, not pursued)
- Remix remasters DX8/DX9 fixed-function games: its runtime (dxvk-remix, a D3D9->Vulkan
  wrapper) intercepts D3D9 draw calls with world transforms and reassembles scenes.
  SWAT 3 is DX6: pre-transformed XYZRHW vertices, no world matrix API, no normals in FVF.
  LR forum experiment (dxwrapper Dd7to9 + Remix dlls): menus worked, froze on map load
  (the 3D switch) - there is no world geometry for Remix to capture through a generic
  translation layer. Our frontend *can* reconstruct world positions (view-matrix inverse,
  used by the flashlight fix), so a custom capture feed from our draw stream is
  theoretically conceivable, but: Remix runtime requires an NVIDIA RTX GPU to run at
  all (Marvin's GTX 1650 has no RT cores), it would replace our ddraw.dll (all QoL
  features live there), and per-mission capture + relight + texture remastering in the
  Omniverse toolkit is months of artist work. Not viable for this project.

## Menu screens: .con promptctrl vs MENU.DAT (2026-12-13)
- Two layout systems. (1) `.con` text files (Swatdata.res `SWATDATA/ConFiles/`, 86 files):
  `prompt <Class> <name> <bgTexture> <x> <y> <w> <h> <flags...>` + `promptctrl "<type> ..."`
  element lines with absolute rects authored in an **800x600 design space** (popup headers like
  `200 200 600 400` tile exactly into 800x600; debriefs header `0 0 640 480` yet elements reach
  752x588). Element types seen in `edit_*_props.con` (the stock UI editor's property screens -
  best grammar reference): button, text, edittext, container, sprite, progress, pulldownmenu,
  togglebutton, semaphorebutton.
- (2) `SWATDATA/Data/Global/MENU.DAT` (text, 32k lines): declarative MenuInfo tree
  (Background/Buttons with X Loc/Y Loc) driving main menu / briefing / gear / education screens.
- Runtime behaviour at MenuResolution=1920 (user screenshots): promptctrl elements are **scaled
  from design space to fit the frame** (Options arrows at ~60% width, not the literal 31%) -
  anchored top-left, height-fit scale. MENU.DAT screens render at **literal 800x600 size
  centered** in the frame (Education panel spans ~28-71% width at 1920). Last Resort's 1920
  packages exploit exactly this: `Options.con` differs from stock by one line (header
  800x600 -> 1920x1080) plus 1920x1080 textures; layouts not re-authored.
- Implication for native QoL `.con` screens (item 5): author once in 800x600 design space;
  engine scales to any frame. MENU.DAT-style QoL screens would stay 1:1 centered (small).
- Launch path note: screens are popped via prompt scripts (`popprompts`/`run *.con` bucket
  commands, cf. Console.con `run pcontrol.con`) - a QoL bucket-command chord or console command
  should be able to pop a QoL prompt without exe patches.
- promptctrl grammar (from stock files; `edit_*_props.con` are the editor's own EPrompt screens
  and the best reference): `promptctrl "<type> <layer> <x> <y> (...)"`. button:
  `button L X Y ((name x1 y1 x2 y2 r g b texture 1 3 0 1)ID 0 0 (clickScript) (rollScript) () (sound) (rolloverScript))`
  - click slot is SCRIPT TEXT (`(run keymap_move.con)`, `(popprompts 1)`); `(0)` = none (C++
  screen class handles by numeric ID). text: `text L X Y ((name rect r g b 1 1 0 1)Font CONTENT ...)`
  - CONTENT is `(#MenuStringRef)`, `($scriptVar)`, or a parenthesised literal `(Font:)`. Fonts are
  texture names (`baz_15pt_white`, `Hel_11pt_blue`, `Baz_15pt_Lt_BLUE_Prompt`). sprite:
  `sprite L X Y (name rect 0 0 0 texture 0 1 0 1)`. textbutton composites button+text with
  trailing `Font Font Font`. edittext binds `#inVar`/`#outVar` (maxlen). semaphorebutton binds a
  `#var` toggle. Script mini-language in slots: `console(cmd)`, `controls(all commit)`,
  `popprompts N`, `run file.con`, `;` sequences. Close idiom: `(popprompts 1)`.
- Class token in the prompt header (`Options`, `DebriefPrompt`, `EPrompt`, ...) selects the C++
  screen handler; `EPrompt` is the generic popup class (stock popups + editor screens). A QoL
  screen on EPrompt with script-driven buttons needs no exe handler.
- Prototype `qoltest.con` (800x600 EPrompt, baz_15pt_white literals, textbuttons running
  `console(qol_teamyield)`, `console(screenshot)`, `(popprompts 1)`) rendered correctly in mission
  and menu contexts, proving the `.con` grammar and scaling. **Parked**: native `.con` screens are
  a long-term polish option (biggest lift; the overlay command menu already works), so neither
  `qoltest.con` nor the later `qolpanel.con` is shipped; their launcher commands were removed.
  The click-synthesis primitive stays in `hooks.cpp` for future prototypes.
- Native-screen experiments (facts only): a settings panel named its rows `qolcmd_<command>` /
  `qolval_<command>` to drive clicks through element names and ON/OFF labels through the generic
  set-text `0x460fa0`. Buttons did not dispatch reliably (element-name offset for button elements
  was not verified) and a console-popped prompt layered over the stock Options screen instead of
  replacing it - both need work before any native screen ships.
  `run <file>` resolves from the **game root** (a copy only in `SWATDATA\ConFiles` gives
  "file not found"); a deployed `.con` must sit next to swat.exe.
- Current working prototype `qolmenu` (mission only): a native EPrompt (op_background, title +
  hint promptctrls) plus QoL-drawn row labels and QoL-dispatched input.
  - Row rects are derived from the title element's runtime origin (`origin = title fx,fy -
    design 200,30`) + design constants (rows at x 100..700, y 100 + i*40, h 37), so they follow
    whatever offset the engine chose for the 800x600 design.
  - Row labels are overlay text (`OverlayText`), never native text mutation.
  - Up/Down/Enter/Esc are intercepted in HookProc while the prompt is stack top and forwarded
    to the command-menu state (NativeMove/NativeChoose/Close); manual input cancels the
    automated report walk. Clicks are hit-tested against the row rects.
  - Verified runtime: labels track selection/submenus, clicks and keys both activate rows,
    Esc closes, repeated opens stable. The game's own command menu provides the keyboard
    semantics; the prompt is a display layer.
- Launch/parse mechanics (RE): console `run <file>` executes the file **line-by-line as console
  commands** (`FUN_00422aa0` -> execute per line, `#` comments skipped). `prompt <line>` calls the
  factory `FUN_00527140`: sscanf 10x`%s` (needs >=8 tokens), rect = `SetRect(tok3,tok4,tok5,tok6)`
  i.e. header fields are **corners** (x1 y1 x2 y2), then a ~30-class strcmp chain on token0
  (EPrompt first) constructing the class object; unmatched -> NULL -> "invalid parameter".
  `promptctrl "..."` calls element factory `FUN_00526a50`: splits the first parenthesised group,
  sscanf `"%s %d %d %d"` (type/layer/x/y), per-type ctor, then vtable+0x98 parse-body on the
  interior. **Button-core parse (`FUN_00538500`) branches on layer**: the post-rect segment is
  truncated at the first `(` to `ID 0` (2 tokens), so layer **>=6 or <2 fails** (needs 3);
  **layer 2..5 passes** (2-token branch) - stock textbuttons use layer 4, plain Options buttons use
  6 via a different path. Text rects carry **4** color values (`0 0 0 0`) before flags (3 fails);
  button rects carry 3 + texture. Textbutton inner-text content is a **bare token** in stock files
  (parenthesised literals render the parens as text there; standalone text elements accept both).
  Probe method that cracked this: gated logging inside QoL's existing set-text cave
  (`QoLKeybindDisplay`) during `qoltest` - every setter call (dest/old/src) visible.
- **Console-launched prompts are never input-active** (verified: plain `button` and `textbutton`
  both draw/hover but clicks do nothing; ESC/TAB+ENTER dead in mission and menu). Stock screens
  are opened by the menu driver, which does the input-activation step the console `run` path skips.
  The prompt IS pushed and marked active for draw: `qoltest` EPrompt (vtable `0x663b04`) sits at
  prompt-manager top (`eng+0x73c` -> stack array `+0x34`, count `+0x38`, name `+0x68`).
- Prompt element storage (probe v4): element array descriptor at prompt `+0x34` (array ptr) and
  `+0x38` (count); entries are elements with frame origin `+0x28/+0x2c`, design rect
  `+0x60..+0x6c`. Runtime rects are **design + frame offset** `((vw-800)/2, (vh-600)/2)` -
  e.g. design 300,200 at 1920x880 reads back 860,440.
- Prompt design space comes from the **background texture's dimensions**, not the header
  corner tokens: `FUN_0054ba00` looks the background up, reads its size and centres it
  (`origin = (frame - texSize) / 2`); the header rect only matters if the lookup fails (and a
  failed lookup leaves the fallback size uninitialized - black plate, scattered rows).
  `op_background` resolves in mission at 800x600; `Chat_background` (1920x1080 in Last
  Resort's 03.res) does not resolve in mission.
- Element name string for `promptctrl`-created elements is at element `+0x8c` (probe-verified:
- set-text `FUN_00460fa0` frees `element+0` before copying the new string. Promptctrl-created elements keep their VTABLE at +0, so calling it on the array element corrupts the heap (crash in the D3D11 driver on the next draw). The parse body only calls it on an inner text object. Safe way to show dynamic labels: draw them with QoL overlay text at the element frame rects.
  `elem+8c -> 'qolcmd_slot_0'`); keymap `txt` elements carry theirs at `+4` (with a leading
  `#`). Frame-space geometry for a design (100,140)-(700,177) row at 1920x1080: origin
  660,380, rect 660,380,1260,417.
- Workaround implemented in QoL (`hooks.cpp`, commit afde487 + offset fix): while our prompt is
  stack top, `HookProc` hit-tests `WM_LBUTTONDOWN` in frame space against the mapped design rects,
  executes the button command through the console execute trampoline (`ConsoleExecCmd`), and
  swallows the click (modal). `ESC` pops via `popprompts 1`. Verified working (log
  `qolprompt: click -> qol_teamyield`; screen popped).

## Notes from testing in the real game
- Ragdoll: wounded suspects lie still and may die later; physics must not start on a body that is
  already lying still (unless shot). Bodies froze in propped poses with sticky friction; joint limits
  (hips, shoulders, neck, waist) were added in 0.4.

## Speech / sound (2026-12-13)
- All dialogue funnels through `FUN_00603320` (x87 float return = gain, `__thiscall`, 9 stack
  args, callee-cleaned `ret $0x24`): arg0 = talker name string, arg1 = line noun, arg2 = mode
  (STEALTH/DYNAMIC/ARMED/...), arg3 = small int, arg4 sometimes a Char*, rest flags/pointers.
  It selects a line via `FUN_0042db30` and returns an attenuation from the session handler
  (`FUN_0042e520` dispatches script msg 0x17). No position/volume args - positional falloff and
  pan are applied downstream by the caller/sound layer, so the returned gain is the clean
  choke point for QoL scaling.
- Talker identification (runtime probe, missiona): suspect/hostage lines carry the talker's
  own name string allocated inside their Char object (name field at Char+0xb44, so
  Char = arg0-0xb44); team/radio lines use static strings (RED_TEAM, ELEMENT, PLAYER, REPORT)
  with arg0 in .rdata or a reused heap buffer. QoL matches arg0-0xb44 against the scanned
  session char list (falls back to entity-name string match) - radio never matches, so radio
  stays unoccluded.
- QoL occlusion (954787c): the speech-mute cave now wraps 0x603320 - muted (menu navigation)
  returns 0 without calling the game; otherwise the game gain is multiplied by
  `[Audio] OcclusionPercent` (default 35) when the world trace player->talker
  (`FUN_0046f8b0`, hit dist in res[4], 1e8 = clear) is blocked. Trace-only, no portal/cell
  graph needed; a full portal-graph attenuation (cells + func_portal links from the .scn)
  remains possible later but the trace already answers "is there a wall".
- Trampoline bug found by disassembly (REA/Ghidra, swat.exe SHA 09eec2c9...): 0x603320 is
  SUB ESP,0xa8, body continues at 0x603326, and the tail is ADD ESP,0xa8; RET 0x24.
  The occluded branch jumped to 0x603320 (the hook that redirects back into the stub)
  instead of 0x603326, so it re-entered the stub instead of running the game body. Fixed:
  set [S]=QoLSpeechCont, emulate sub esp,0xa8, jump to 0x603326; the game epilogue returns
  to the continuation with esp=S+40 and ST0 scaled in place. Added LogV(2)
  "speech prep: occluded factor ... depth=..." verification line.
- Door runtime layout (for TeamYield doorway clearing): Door-class session entities carry the
  doorway centre at Char+0x1c (duplicated at +0x44), matching .scn origin/origin2 midpoints;
  no orientation/width fields exist on the door object or its linked solid (+0xd8) - QoL uses
  radial push from the centre and lets engine collision slide officers along jambs.

## Modder/QA tools (item 4)
- `qol_entities [class] [radius]`: mission entity dump. Entity wrapper from the session list
  (same as nametags): name at wrapper+0x12, object at +0x34, origin at object+0x1c. Class chain
  via the metadata virtual isClass uses (`vtable+4` -> descriptor `{name, ?, base}`, base at +8).
- `qol_cells <file.scn>`: bounds-checked cells/portals parse of a loose .scn following the
  SCNEdit reference layout (header `datalen,n_ents,n_solids,base_solid_offset`, per-solid
  section order, cell record, portal record, recursive cell BVH). Validated by reproducing the
  parser offline on the game sample.scn: 24 solids consumed exactly to the entity offset,
  5 cells, 19 portals, 733 leaf boxes.
- Live overlay: portal bounding boxes projected with the game camera matrix and projection
  (same as nametags) into a virtual-resolution ARGB buffer, stretched over the output
  (`OverlayImageTo`). Green = linked portal, orange = terminal; sky portals have an empty
  sentinel box and are skipped. Raster/upload is cached against the camera matrix, projection
  and sizes, so a still view costs one draw. Verified in-game: boxes line up with doorway and
  window openings. The game's own `screenshot` does NOT include QoL overlays (they are
  composited at Present, after the back buffer is grabbed) - use an external capture.
- No-arg mission identification: the scene image is NOT retained in memory (128 MB scanned, no NCSM), and the startup mission-info pass does not open the running mission, so candidates are scanned per frame through the engine file manager (one scene per frame, stop at the first with >=3 matching entity origins; wrong scenes score 0). The file manager crashes on a rapid second open of the same member - never reopen a candidate, keep the accepted one loaded. Solid-count sanity caps must be generous: stock scenes have up to 66+ solids.

## Lightmap look (sampling side, no file changes)
- Lightmaps are stage 1 of lit draws (modulate-op test, same as the flashlight). Force
  linear/aniso filtering with clamp addressing: point filtering shows the luxel grid and
  wrapping bleeds across page borders.
- `LightmapSmooth` (clamped Catmull-Rom) and `LightmapBlur` (5x5 gaussian mixed by percent,
  bilateral against strong neighbour differences) are sample-time only. The bilateral weight
  matters: lightmap pages are atlases, so an unguarded blur pulls dark patches across the
  seams between packed lightmaps (visible as dark spots through doorways).
- `LightmapTonemap` mixes an ACES curve into the lightmap itself (dark areas lift while the
  diffuse texture keeps its contrast).
- A page-level blur at upload was rejected: without per-lightmap rects it smears across the
  whole atlas.
- Sharp-bilinear for stage 0 only applies when stage 1 is a lightmap (otherwise stage 0 can be
  the lightmap itself and its shadow gradients turn blocky).
