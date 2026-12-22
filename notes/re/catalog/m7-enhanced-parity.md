# M7 - Enhanced parity inventory

Reference: `C:\Users\maxbe\Documents\SWAT3Enhancedv1\source` (SWAT3Enhanced v1 for
SWAT 3 2.1). Feature modules: draw_distance, enhanced_mod, incremental_doors,
manual_mode_cover, manual_mode, patch_diagnostics, radio_dialog,
random_mission, shoot_distance, texture_limit (+ patch_support/plugin infra).
`smoke.cpp` is their offline test harness, not a feature.

Feature areas from their INI and hook list, vs ours:

| Enhanced feature | INI key | Ours |
|---|---|---|
| Manual mode / disable auto dynamic | [Game] DisableAutoDynamic | enhanced_manual_mode.cpp |
| Manual cover choice | (same) | enhanced_manual_cover.cpp |
| Shoot distance | [Game] ShootDistance | enhanced_shoot.cpp |
| Max texture size | [Game] MaxTextureSize | gamefix/qol_texture |
| Draw distance | [Game] DrawDistance | qol_drawdist |
| Incremental doors | [Doors] Incremental | enhanced_doors.cpp |
| Require same build | [Multiplayer] RequireSameBuild | enhanced_mod.cpp |
| Random mission | [Multiplayer] RandomMission | enhanced_random.cpp |
| Radio queue reports | [Radio] QueueReports | enhanced_radio.cpp |
| Radio limit compliance | [Radio] LimitCompliance | enhanced_radio.cpp |
| Patch log / crash handler | [Debug] Log | enhanced_diagnostics.cpp + per-launch logs |

Hook-table diff (their 28 hooks vs our sources):
- 25/28 present at the SAME address, attributed: manual_mode 2
  (507680 ReleaseSide, 4DEFB0 ModeWorld::Refresh), manual_cover 1
  (4F45B0 Think), shoot 1 (61AC10 TraceAndFire), doors 8 (405D00/405D70/
  42F2A0/5FD300/5FD5D0/5FCB90/5FE150/41F980), random 3 (452A20/407890/
  53F710), radio 2 (6035C0/6037F0), mod 7 (4277B0/4277D0/42AC60/427810/
  548C40/554810/546210), diagnostics 1 (556E70).
- Follow-up (2026-12-19): the 565F30/5661F0 "gap" is NOT a gap - instead of
  clamping at function entry we patch the 256 immediates INSIDE the same
  two functions (SWAT_SITE_TEX_CREATE_LIMIT_W/H, SWAT_SITE_TEX_LOAD_LIMIT_W/H)
  plus the TGA path (SWAT_SITE_TEX_TGA_*) and the error-message values
  (gamefix.cpp PatchTextureLimit). Equivalent coverage, different mechanism.
- Remaining real difference: 406450 ViewGame::UpdateViewport. We patch the
  far-plane push constant (SWAT_SITE_DRAWDIST_PUSH/VAL/LEA) instead of
  hooking the viewport update - their hook may cover more (near/far and
  projection together). Needs a behavioural diff before deciding.

So no whole feature is missing; M7 is behavioural parity verification:

- [x] Hook table compared (25/28 identical; texture limit covered by
      immediate patches; UpdateViewport decided: keep ours - their hook
      reimplements SetViewport(rect, near 2.0, far, fov 60), ours only
      changes the far constant).
- [x] Defaults/ranges: ShootDistance default 6000, valid 3600-6000, invalid
      -> stock 3600 (matches theirs); MaxTextureSize 256/512/1024/2048/4096
      (matches); DrawDistance 700-6000 (matches; difference: they fall back
      to 1400 on invalid, we ignore and keep current).
- [ ] Behavioural diff in game per feature - checklist for a play session:
      manual mode (Stealth/Dynamic, cover choice), incremental doors
      (scroll open/close), radio queue + compliance limit, random mission
      (Mission > Custom, debrief), mod check (mismatched build refused),
      shoot distance (long corridor first hit), texture limit (hires wad
      loads), draw distance (far plane visible change).
- [x] Per difference decided: texture -> keep immediate patches; draw
      distance -> keep ours; invalid-value fallback documented.
