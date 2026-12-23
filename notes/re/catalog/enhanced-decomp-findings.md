# SWAT3Enhanced decompile — findings mined into our notes (2026-12-15)

Source: `C:\Users\maxbe\Documents\SWAT3Enhancedv1\source` (game.json +
src/*.cpp, another developer's decompile of the original 2.1 exe).
Addresses/symbols themselves live in `shared/swat_symbols.h` (Enhanced
section); this file records the *semantics*: struct layouts, calling
conventions, protocols, and behaviours our own notes didn't have.
Extends `game-facts.md` (engine/display/characters/console basics there).

## Team modes: Stealth/Dynamic authority (manual_mode.cpp, manual_mode_cover.cpp)

- `ModeSelectable()` @0x42e340 is a predicate on *game kind* (single-player
  kinds 0 and 2), not network status — modes with a Stealth choice exist
  only there. Same address is also `OfcCoverChoiceMultiplayer` (alias).
- `g_modeDelay` @0x6a76c0: alert→Dynamic timer delay.
- `ModePanel` (manager object): `order[2][3]` ModeSlots at +0x324,
  `teams[2]` ModePairs at +0x51c. ModeSlot = {link +4, pad, value u8 +0x10};
  `Set(v)` unlinks via 0x471250 then stores. ModePair = {selected, effective}.
  Order values 28..31 are pending-Stealth orders (converted to Dynamic by
  `ReleaseSide`).
- `ModeWorld` (AiLinkWorld): panel ptr +0x0c, `dynamic[2]` +0x10,
  `alertTime[2]` +0x14, `now` (f32) at +0x278f4, side `index[2]` (+0x278fa).
  `Refresh()` @0x4defb0 re-derives effective mode every tick: normally the
  timer reasserts Dynamic after `g_modeDelay` even if the leader picked
  Stealth — Enhanced blocks that (selected mode stays authoritative).
  `ReleaseSide(side)` @0x507680 publishes Dynamic immediately on an alert
  event (called from cover-choice `Scared` too — same address).
- Team-leader validation inside Refresh: `ModeWorldPos(side)` 0x4e5a20 →
  leader wrapper; checks actor alive + actor team byte (+0xdf0), then
  `LiveTeam1()` 0x4dd3e0 / `Allowed()` 0x4df200 (team 0) and `CanHear()`
  0x4bb500 / `Allowed()` (team 1, only if `index[1] != -1`); falls back to
  `Pick(side, alt)` 0x4df290.
- Cover-choice AI (`OfcCoverChoice::Think` @0x4f45b0) can also flip the
  mode directly via manager `SetFlag(1, team)` 0x506d40 — the "bypass" the
  manual-mode port guards.
- Cover structs: Actor `m_voice` +0xaf4, `m_team` +0xb1c (team index =
  team>=5 ? 1 : 0 — raw team ids 0..4 = blue/red1.., >=5 = second team),
  `m_friendly` +0xd6c. Target: `m_cell` s16 +0x50 (-1 → cell 0), `m_inactive`
  +0x484. Element (0x138 bytes): order s32 +0x14 (8 = cover-move order),
  count s8 +0x1d; `HasOrder` 0x512e40. Manager: blueFlag +0x52c, redFlag
  +0x554 (NOTE: manager ptr is also ModePanel* at world+0xc — ModePanel and
  OfcCoverChoiceManager are two views of the same object).
  World (= ModeWorld object): manager +0x0c, fired[2] +0x10, firedAt[2]
  +0x14, elements[6] at +0x20 (element 2 = team 0, element 5 = team 1),
  now +0x278f4. Mission: enabled[2] s32 at +0xc8. Game: mission ptr +0x4dc
  (in the SWAT_G_ENGINE object). Room: calm +0x114, alert +0x128.
  Cell: firstRoom ptr +0x30. Timer: count s16 at +0x16, `Set` 0x4e9480.
  Choice object: actor +4, timer at +0x3ec (count field at timer+0x16),
  action +0x598, first/second targets +0x678/+0x67c,
  lastThink +0x680.
  Think flow: element from actor team; idle if no element/count/order-8;
  throttle by interval global 0x661258 (double); MP branch via
  OfcCoverChoiceMultiplayer/Campaign (0x42e290 = also M71_IsNetClient —
  same predicate reused); on (re)acquiring a target it checks the room's
  calm/alert flag by friendly-ness; inactivity flag clears target.
  Random duration: fn 0x42e5a0(a,b,c,voice,d,e,team,friendly)->double with
  tune strings @0x69ff00/08/18 plus delay double @0x661260.
  Actions: 1 ClearCover, 2 HoldRoom, 3 TakeRoom, 4 FindCover,
  5 second-target (kind 2), 6 first-target (kind 1) → Act1..Act6
  0x4f51d0/0x4f54d0/0x4f5810/0x4f5a60/0x4f7900/0x4f7df0.

## Ballistics (shoot_distance.cpp — full TraceAndFire decompile)

- `M71HitEntity`: health s16 +0xa54, `m_AF4` u8 +0xaf4 (actor id-ish),
  `m_B08` shooter id s8 (+0xb08, -1 → FX id 10), `m_B30` +0xb30 (3 = exempt
  from friendly-fire block), `m_BA4` f32 +0xba4, `m_D6C` +0xd6c (group:
  1 = group one), `m_FB4` f32 +0xfb4, `m_704` yaw +0x704. OnBulletHit is
  vtable slot +0x7c. IsKindOf @0x434780 (we use it too).
- `M71RayHit` (0x30): pos +0, flag +0xc, dist² +0x10, normal +0x1c,
  ent +0x28, colour/hitloc +0x2c.
- `M71BulletProj` (0x48): curPos +0, startPos +0xc, dir +0x18,
  energy m_24 +0x24, threshold m_28 +0x28, ammoId +0x2c, shooter +0x34.
- `M71CharHitRecord` (8 bytes): charId u8, closeRange u8, dx/dy/dz s16
  (relative pos ×10); max 3 hits recorded (`numHits < 3` guard, array of 4).
- TraceAndFire @0x61ac10: traces `dir*7200 + curPos` via TraceRayEx
  0x46f710 flags 0x31009a; energy decays `1 - sqrt(dist²)/7200` per contact;
  below cutoff (`m_24 < m_28*0.5`) stops after first contact — stock
  first-hit range ≈3600 units. Penetrate 0x61b170 for world hits.
  Friendly-fire block: same group (m_D6C) + shooter m_AF4 < 10 + victim
  m_B30 != 3 + kid-class exclusion (g_m71KidClass @0x699614, char class
  @0x697a30) + client grace (`IsNetClient` 0x42e290 && m_BA4 + m_FB4 >
  gameTime @0x6b044c) turns hits into world hits instead.
  FX notify 0x42f1e0(start, dir, ammo, shooterId, a, numHits, hits),
  char-hit notify 0x42f6e0, world-hit notify 0x42f710.
  Paintball fn 0x42e270 suppresses closeRange flag (<60 units from start).
  Fn_42E1A0 (0x42e1a0) gates the friendly-fire block.
- Vec3: ctor 0x4201b0, Length 0x420b90 (Enhanced's RotateY is their own
  sin/cos, engine RotatePitch/Yaw are 0x4c5f20/0x4c5f60 — see doors).

## Doors / wheel network input (incremental_doors.cpp)

- WheelGame (SWAT_G_ENGINE object): client ptr +0x4d4, paused +0x530,
  dialogs +0x73c. WheelVector: RotatePitch 0x4c5f20, RotateYaw 0x4c5f60.
- WheelClient::Send(kind, data, size, extra, len, reliable) 0x41c880.
  Incremental-door packet kind = 0x59; scroll steps ride the `wheel` byte
  as 0x80+steps (steps -12..12, encoded at send time in WheelSendInput
  0x42f2a0 replacement — item byte preserved in `wheel` high nibble bits).
- `WheelInput` packet is 31 bytes packed: position(12), actions s32,
  pitch f32, heading f32, item u8, wheel u8, strength u8, index u16,
  generation u16.
- WheelDoor (regular door vtable 0x668914): angle f32 +0x110, velocity
  +0x13c, net flags field +0x3f4 (WheelNetField: value u32 at +0x3f4+8;
  Dirty() 0x471250 — same fn as ModeSlot::Unlink), limit +0x408,
  state u8 +0x4a4 (1 closed, 2 open, 3 opening?, 5 incremental, 7 client
  predicted), locked +0x530, pair-name ptr +0x5f4, prev-state byte +0x4b8,
  sound obj +0x610. Physics 0x5ee5f0, SetAngle 0x5fcaf0, SetState 0x5fdd70.
- Incremental state packing: stock flags low byte only; upper 3 bytes =
  goal<<16 | actual<<8, tag byte 0x6d000000 ('m'). Angle units: 240 per
  full swing; 12 steps. AI/Use can finish a state-5 door (stock-open path).
- Server/client split: TraceAim (0x619060) only queries the *client* entity
  list, so door targeting on the server needs its own short ray vs the
  server list (same TraceRayEx 0x46f710, mask 0x210088, mode 2) — the
  client's Use target (index/generation handle) must agree with the ray hit.
- Handles: FromEntity 0x472640 (index u16 + generation u16), ResolveServer
  0x4727b0. Actor: health +0xa54, clientId +0xa7c, GetEye 0x5e9de0,
  Input 0x5e8ac0. Iterator: Init 0x472530, Next("SWT") 0x4307e0.
  Peer: id at +0x84; Receive drops packets whose sender != peer id.
- WheelUp/Down (0x405d00/0x405d70) are called with ECX=WheelGame; their
  bodies past the entry jump expect the first instructions replayed
  (gateways jump to entry+7 with a tweaked stack — see port).

## Radio dialogues / M68 (radio_dialog.cpp)

- `M68DialogPlayerOps` (this = ?): conv array at +0x0c (M68ConvPtrArrayOps:
  items +4, count +8, capacity +0xc, growBy +0x10, owns +0x14; Add
  0x555d10, Remove 0x555f30), LT queue at +0x24, HG queue at +0x84
  (0x60 bytes each: queue items at +0, count at +8).
- Speaker routing in Update: speakerId 1001 → LT queue, 1002 → HG queue,
  else actor's voice host (actor+0x484 → GetVoiceQueue 0x61ab70).
- `M68ConvState` (0x1c): convId +0, lineIdx +4, startTime +8, endTime +0xc,
  defaultSpeaker +0x10, speakerId +0x14, priority u8 +0x18 (+3 pad).
  Allocator is the
  game's own: new/delete via 0x555a50/0x555aa0 (same block as EMAlloc).
- `M68ConvEntry`: loaded flag, key const char* ("noun.verb.case" from
  DialogDataTable54::FindEntry), lines array (items/count).
  GetConv 0x42db60. Line: speaker string; GetDuration 0x426c10.
- QueueLine(line, prio) 0x602b00 returns the line's end time; the caller
  stores it as conv endTime. UpdateSpeaker 0x602c60.
- Report detection: ≥2 lines, line[1].speaker == "LT", line[0].speaker in
  {PLAYER, BLU_TEAM, BLUE_TEAM, RED_TEAM, ELEMENT} (case-insensitive,
  token = whole word or word+'.'). Compliance tokens (the verb part after
  the first '.'): DEFAULT_COMPLY, SUS_COMPLY_n, CIVI_COMPLY_n,
  HOST_COMPLY_n, HOST_C_COMPLY (n = one digit). Responses COMPLY_1..3 /
  NO_COMPLY are NOT limited.
- Our own speech hook @0x603320 sits in the same subsystem upstream of
  Update/AddConversation — the radio port must be tested together with
  speech occlusion (mute factor feeds the wrapper; queueing happens here).

## Map picker / random mission (random_mission.cpp)

- RMApp == SWAT_G_ENGINE object: roster +0x4dc, options +0x774, maps
  +0x7e4, mods +0x7f8. RMOptions: mission RMText +0x10 (value const char*),
  Select 0x452a50, SetMap 0x452a20 (thiscall, resolves name→row via
  RMFindMap 0x42d950 returning row + index out-param, then Select(index)).
- RMTable: file RMText +4 (Assign 0x460fa0), root u16 +0x0c, nodes ptr
  +0x14, entries RMMap** +0x24, count +0x28. RMNode = {index,parent,left,
  right} u16×4 (0xffff = nil). RMMap: name +0, playable +0x64, label +0x68,
  preview +0x6c.
- Lazy init (GetMapTable 0x407890): if !maps: RMCreate 0x459a30(1,
  "MapDataTable", 0) → file.Assign("Maps.dat") → loader vtable: OpenFile(1)
  then Load(stream). Maps.dat lives inside Swatdata.res.
- The picker screens call GetMaps from ~24 distinct return addresses
  (listed in their PickerTable switch: Custom 0x530907/0x530a1d/0x530abf,
  LAN 0x520755.., lobby 0x523338.., Debrief Ops read at 0x5242c1,
  GameSetupPrompt::Fill 0x525515/0x525544, Index/Find sites 0x5232b9,
  0x524dba, 0x524f43, 0x43a50e). Only specific callers may see the extra
  "Random" slot; the picker distinguishes by return address + caller
  registers (ebx/ebp contents at the call).
- Base missions: exactly "MissionA" with letter from ABCDFGILMNOPRSXY
  (16) in maps.dat base rows; expansion/training/user maps excluded via
  playable flag + RMMods::Registered(name) 0x42abc0 check.
- Case-insensitive lookups preserve a hidden selection: tag the name as
  "mIsSiOnX" (mixed case survives 32-byte preview/map-change/join fields).
- Debrief Ops reads the normalized slot at 0x5242c1 BEFORE broadcasting
  the map (NewRandomMission) — Replay branches elsewhere and keeps the
  same mission. Briefing fields are live # bindings resolved by
  RMField::Apply 0x53f710 (HudForwarder53f710::Call): text vtable
  0x663d88, image vtable 0x663aec; known keys gameinfo.missionname /
  .missiondesc / .objectives / .missionestab (image) / opsprompt.entry{,2};
  stock resolver RMResolve 0x5280a0. Ops placeholder image is
  "Estab_MissionMod" (244×179, roomier than the 127×95 create thumbnail);
  LoadImageResource 0x55f110, ImageName 0x55f620 (handle→name, 127 buf).

## Multiplayer join protocol (enhanced_mod.cpp)

- EnhancedSources (in SWAT_G_ENGINE object region): names array +0x20,
  mods array +0x30 (EnhancedMod {enabled s32, name, checksum +0x18}).
  EnabledCount/EnabledAt/Find/WriteNames enumerations feed LAN browser,
  WON and join replies.
- Join request = 80-byte header + 32-byte name entries (from WriteNames
  caller side). The Enhanced tag appends {protocol 'S3E1' (0x31453353),
  checksum} after the stock names. Host check is in
  NetFourthRosterPrompt::Forward @0x548c40: dispatcher guarantees ≥80
  bytes at +0x54-ish path, length at [esp+0x34] on entry to the 0x540b74
  call site (return-address checked).
- Host reply: mod list entries are WireMod {name[32], checksum} (36 B);
  marker is LAST entry; count field at packet+76, data at +80; packets
  ≥0x42e bytes. JoinResultPrompt::ApplyOnline @0x554810 (packet length
  inherited in caller frame at [esp+0x1f4]) and ApplyLan @0x546210
  (length kept in ebp). NetJoinReply: playerId, status, mission[0x422],
  modCount, modData[1].
- JoinApp = SWAT_G_ENGINE (roster +0x4dc), JoinRoster hosting +0x84,
  joined +0x88; ReadMission 0x436fc0, ApplyModList 0x437510,
  ActivateServerMods 0x437720, Find player 0x439340, SetLocal 0x435540.
- Game allocator trio also used by M68: EMAlloc 0x555a50, EMFree 0x555aa0,
  EMCpy 0x559200 (string copy into fixed buffer). GetLoc 0x42d830 (localized
  string by key), ResolveNetHost 0x462350, GetLocalNetHostName 0x4623b0.
- Checksum in their build = FNV-1a over exe file ++ asi file (ours: same
  idea over exe + SwatLastResortASI.asi). Rebuilds change it — document
  "same file on every PC".

## Textures / view (texture_limit.cpp, draw_distance.cpp)

- CTexture: name char[0x20] at +4, mips[4] +0x30, mipCount +0x40.
  CBitmap: surf ptr +4, width +0x10, height +0x12, flags +0x16 (bit 2 =
  has-alpha-ish gate), vtable: Create(w,h,flag) +0x2c, LoadBmp, LoadTga.
  CreateTexBitmap(halfAlpha) 0x5669b0. IsPowerOfTwo 0x563c90.
  Engine (TexApp = SWAT_G_PENGINE object): renderMode +0x244 (3 = software
  path forces numMips=1), forceSquareTex +0x38c, halfSizeTex +0x398.
  Validation messages: power-of-two and
  "Texture %s is an invalid size.  Must be between 8 and %d" via the
  FatalError fn 0x556e70. Half-size drop: after mip build, if halfSizeTex
  and (w>=128 && h>=128 || either >128), first mip is deleted/shifted.
  (Our port keeps the immediate-patch approach instead — see plan §7.)
- ViewApp (= SWAT_G_PENGINE): engine ptr +0, width +0x70, height +0x74.
  ViewGame: console ptr +0x4bc (console visible flag at console+0x24),
  percent u32 +0x778. UpdateViewport computes the centred rect at
  percent of app size, clamps bottom to height-200 when the console is
  open, then SetViewport(rect, near=2.0, far=drawDistance,
  vertical=1.04719758 rad ≈ 60°).

## Diagnostics (patch_diagnostics.cpp)

- 0x556e70 is one function with many aliases: FatalError (error-context
  thiscall, vtable slot +0x10 = OnFatalError), _JoinLog (join code calls
  it as (logHandle, fmt, ...)). Signature: (ctx, fmt, ...) cdecl variadic;
  formats via game vsprintf 0x62bb60 into a 3000-byte buffer, then calls
  ctx->vtable[4]. Early-boot calls happen before the engine head exists —
  Enhanced's replacement silently returns when *SWAT_G_PENGINE head0 == 0.
- Their crash filter labels addresses by module+offset and PE section —
  ours (in plugin.cpp) is the superset; nothing more to port from there.

## Cross-cutting

- The decompile confirms our variant analysis: their hooks' first-8-bytes
  are identical across original + Last Resort variant exes (differences
  are the ~86 immediate/string bytes we diffed ourselves).
- Enhanced build discipline worth keeping: every hook site gets a
  `// PATCH: SWAT3 0x…` comment and a manifest entry (ours:
  shared/swat_symbols.h + runtime byte checks — see symbols commit).
  Prologue first-8-bytes for all 28 hooks were extracted from
  swat_original.exe during the port (in each ported file's install fn).
- Our own findings NOT in Enhanced: our HUD hook site, speech wrapper,
  lightmap32 converter caves, chord machinery, movie proxy - their
  decompile neither confirms nor contradicts those; ours stand.

## Bullet damage path (REA, 2026-12-21)

Chain found by following the char-hit notify and the health writer:

- `42F6E0` `_M71_NotifyCharHit` is a thin forwarder: if the AI world manager
  (`DAT_006C9888`) exists it calls `4DF520`.
- `4DF520` is the reaction/AI side, not the health math. It resolves
  shooter/victim entities (`4DDA30`), runs the proximity contact scan
  `4E0BF0(shooter+0xC, shooter, kind, sVar5, kind==3, 1)` and stamps the
  per-group contact (`507680(group)`, `world+0x14/+0x18`, `world+0x10/+0x11`).
  It branches by victim kind: officers get pain voice + `4A0` timer (505140
  +/-0x14, 507DB0, 4C1020); suspects/civilians get group/respect handling
  (`+0xD80` discipline, OFF_HIM/NO_RESPECT/RESPECT/SHOT_OFFICER messages,
  `4F94C0`); deathmatch kills go through "DeathmatchPlayer"/"Death"/
  "NamedDeath" and the `4606D0` server message. It reads health (+0xA54) but
  never writes it.
- The only health writer is `61B300` (`MOV word [EBP+0xA54], SI` at 0x61B7DC):
  - hit-location id at hitEntity+0x2C maps to bone names (l_foot, l_thigh,
    abdomen, chest, r_elbow, ..., pelvis, l_hand);
  - hit distance to the entity position sets a scale (1.0 when >= 60 units);
  - health `+0xA54`, `+0xAB8` and `+0xAE0` are reduced and clamped at 0;
  - deathmatch/LMS scoring hooks, downed (health forced to 0xF) and killed
    transitions, `vcall+0x30(&text,1,0)` action, a blood/spray trace via
    `vcall+0xA8(..., 0x100000, ...)`, and the debug line
    "Shot in %s, health = %d, skill = %d...".
- `61B300`'s only caller is `5E2460`, which is vtable-dispatched (no direct
  callers): the bullet code calls the character's virtual damage method.

So: bullet trace (61AC10) -> char vtable -> 5E2460 -> 61B300 (health, downed,
killed, FX), and 42F6E0 -> 4DF520 (AI reaction + contact record).

## Use/door aim and hit-event notes (REA, 2026-12-21)

- `TraceAim 619060` (not a Ghidra function; on-the-fly decompile): builds a
  ray from the actor eye (`5E9DE0`) along pitch `param_1` / yaw `param_2`
  scaled by `_DAT_006bc864`, world-traces with `(param_3 | 0x210088)` mode 2,
  ignores `[this+0x2C]`, and returns the hit entity when distance < 1e8, else
  0. It has no direct callers (indirect dispatch).
- `42F4F0(event, actor, actor2)` packs `event | role(actor)<<8 |
  role(actor2)<<16` and sends it to `606660`; the 2/4/6 values from `5E2460`
  are event ids.
- `+0xFA8` (killer/attacker handle) consumers in the AI range: `4E4F00` (22
  accesses, 16,485 units - the main one) and `4DF520` (3). `+0xDD8` is read
  only by `5126E0`. TODO: decompile `4E4F00` in a later pass (big, but it is
  the killer-handle consumer).

### 4E4F00 - deathmatch/LMS death handler (first pass, 2026-12-21)

- Entry: `43ACD0` role/team resolve (nonzero -> return), then `42E290`
  net/deathmatch check (0 -> single-player path at `LAB_004E574C`).
- Killer handle `+0xFA8`: when set, logs `DeathmatchKilled`; for kinds 2/4
  (civilian/suspect) it resolves the killer (`407C10`) and adds to the
  killer's `+0xBC0` kill counter.
- Strings used: `DeathmatchKilled`, `DeathmatchKilledFriend`, `Armed`,
  `Unarmed`, `Named`, `Deathmatch{Suspect,Civilian}Evac[LMS]`.
- Callees: `4606D0` (server message), `460FA0`/`461010` (event text),
  `4CFAF0` (another LOS caller), `4D3B70`, `4DDA30` (handle resolve),
  `4DF440`, `4E4C40`, `4FBDA0`, `5E0EB0`, `5E25B0`, `5E56B0`, `471250`.
- Role: death scoring/evacuation for deathmatch and LMS (armed/unarmed,
  friendly kill, named), not the single-player death path.
- Only the first ~1.7k of 16.5k units were read; the rest is the per-mode
  branches.
- Server/client reconciliation: `TraceAim` has no direct callers and the use
  target is an index/generation handle resolved through the generic `4727B0`
  (64 callers), so static xrefs cannot isolate the server-side validation.
  Needs a trace of the WheelInput (kind 0x59) handler and the index/generation
  resolve.

## Projectile fire loop (REA, 2026-12-21)

Bullets are hitscan: the per-shot routine computes the ray and calls
TraceAndFire immediately, so there is no per-frame bullet flight update.

- `61E150` (vtable-dispatched, no direct callers; this = shooter's weapon
  state, +0x2C = character, +0x220 = weapon config, +0x218 = last shot time):
  - aim: when char+0xF54/+0xF58 are both set, direction = normalize(+0xF58 -
    +0xF54); otherwise from eye yaw +0x704 / pitch +0x734 with AI spread
    jitter.
  - spread/recoil: radius from [char+0x488]+0xFC/+0x100/+0x104, weapon
    +0x74, char+0xAF4 (<10 = officer), +0xA68; skill from char+0x2B4 and
    weapon+0x68 caps the recoil; halved for officers, x1.5 in 42E270 mode.
  - random spread cone (rand(-r,r) pitch, rand(0,360) yaw degrees), then a
    0.2 s rate gate on +0x218 (`local_104` = can-fire).
  - single projectile: 61AB90(origin, dir, dist, weapon fields, shooter,
    canFire), then TraceAndFire 61AC10.
  - when the resolved target field +0x2BC != 0: a 9-iteration pellet loop
    (shotgun-style), each iteration with its own jittered direction,
    61AB90 + TraceAndFire.
  - impact effects afterwards (42D7F0 impact type, 42F330, 460FA0/461010
    event strings).
- `61AB90` (BulletProj init): origin -> startPos +0xC and curPos +0; dir ->
  +0x18; range -> energy +0x24 AND threshold +0x28 (the half-energy cutoff is
  what yields the ~3600-unit first-contact range); ammo id -> +0x2C; weapon
  field -> +0x30; shooter -> +0x34; +0x38 = 0; can-fire flag -> +0x3C;
  +0x40/+0x44 from the remaining args.
- Impact-effect branch (61E150 when target+0x2BC != 0): a visual effect
  entity is spawned at the origin; the effect name is resolved by 42D7F0
  (407AA0 + 42B260 name -> count) and spawned by 42F330, which forwards to
  5F9C00 only when the session effects object (+0x1408C) exists.
- `5F9C00` (effect spawn; this = effects manager): resolves the effect name to
  a count via 42D7F0, bumps the serial DAT_006BAC74, and fills the next
  0x50-byte slot of a 64-entry ring at [this+0x10] (index [this+0x40], wraps
  at 0x40): slot+0x10 = count+1, +0x14/+0x18/+0x1C = position triple (zeros
  when none), direction via 4201B0/41D360, +0x2C = serial byte. It releases
  the old slot fields and the parallel 0x18-stride record at
  [this+0x1C+index*0x18+4], and passes the name to 460FA0.

### Character hit dispatch and penetration

- `5E2460` is the character's virtual hit method (vtable-dispatched, no direct
  callers), called with the hit position and the BulletProj:
  - calls `61B300(hitPos, char)` (damage), stamps char+0xFAC = now unless
    42E2C0, sets bVar2 when kind == 3 and the last hit was < 6 s ago,
    resolves param_2+0x2C via 42DAA0, fires AI events `42F4F0(2 - bVar2)`
    when the resolved object has no +0x2A8,
  - on death (health 0, kind != 1) `42F4F0(6 - bVar2)` and stores the killer
    handle (+0x34) into +0xFA8; on downed (health < 0x10 <= old)
    `42F4F0(4 - bVar2)` and stores it too; then stores it into +0xE38,
  - for an officer already at health <= 0xF it returns; otherwise when the
    victim was already downed/dead it zeroes the bullet's energy
    (param_2+0x24), stopping the bullet.
- `61B170` Penetrate (this = BulletProj): traces ahead from curPos + dir*12
  (48 when 42E170(2)); no hit -> energy = 0; hit -> distance to the surface,
  quartered in that mode; `energy *= 1 - distance * ammoTable[hitType*0x14]`;
  if energy >= threshold/2 the bullet continues from hitpoint + dir*2.
  There is no direction reflection - bullets penetrate or stop, they do not
  ricochet (the bouncing particle 51CAA0 is a separate visual effect).
- Multi-pellet: in 61E150, when target+0x2BC != 0 the fire routine repeats
  9 times, each pellet with origin jitter +/-0.25 and yaw/pitch jitter
  +/-12.74 degrees (doubled when +0x2BC != 0), each calling 61AB90 +
  TraceAndFire. Consistent with a shotgun spread.

## Radio queue/limit - real conversation shapes (2026-12-22)

Runtime dump of M68 conversations shows the command net is NOT the
"line 2 = LT" report shape the Enhanced port assumed:
- Officer/TOC calls are 1-2 line convs spoken by ELEMENT (logged 'ELEMENT!'),
  HIGHGRND or LT: ELEMENT.SUSPECT_DOWN.DYNAMIC, ELEMENT.STK_INT_DONE.STEALTH,
  HIGHGROUND.ALL.START_MISSION (HIGHGRND then ELEMENT), ELEMENT.SUS_COMPLY_1.ARMED.
- Suspect chatter uses the actor's own name: BG1.SHOT.RANDOM_3, OSMAN_S.FLEE.RANDOM_1.
- No conversation with line[1] speaker LT occurred in the sample.
QoL fix: Report() matches the command-net speakers above (Token accepts the
'ELEMENT!' urgency suffix); overlap of two command-net convs is prevented by
checking other still-playing convs, since different speakers have different
voice queues and the per-queue checks cannot see cross-speaker overlap.
