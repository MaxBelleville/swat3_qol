# Menu systems inventory (M6)

Sources: `LastResort/*.res` content scan, registry symbols, `qolmenu.con`.

## .con-driven screens (scripts inside LastResort/*.res)

The `.res` archives carry `con_files/` scripts; each appears in multiple res
files (per language/pack):

| script | purpose |
|---|---|
| `con_files/Both/Options.con` | options screen |
| `con_files/LAN/LanLobby.con` | LAN lobby |
| `con_files/Internet/woncallup.con` | WON connection dialog |
| `con_files/Internet/woncomm.con` | WON comms |
| `con_files/Internet/wonhq.con` | WON HQ |

Plus our own loose `qolmenu.con` (prompt EPrompt qolmenu...), loaded by the
`qolmenu` console command.

## Interpreter

The `.con` interpreter is the PROMPT system: console commands `prompt`
("Load a prompt. format: prompt <promptname>") and `promptctrl` drive
`EPrompt` elements (`SWAT_VT_EPROMPT = 0x663B04`) with widget records
(PARSE_WIDGET_PROPERTY_RECORD_535CC0). Syntax seen in qolmenu.con:
`prompt <elem> <name> <args...>` and `promptctrl "<widget record>"`.

Console table entries (0x698228 block): `prompt` -> 0x424AB0,
`promptctrl` -> 0x424B10, `popprompts` -> 0x424B90.

- `prompt` (0x424AB0): BIG_527140(name); if it returns a screen different
  from the top of the screen stack ([engine+0x73C]: array +0x34, count
  +0x38), pushes it via SCREEN_STACK_OP.
- **BIG_527140 (0x527140, 3,935 B) = the .con interpreter**: 40x
  CRT_STRCMP2 keyword chain, 35x ATOL numeric args, 40x EM_ALLOC, 2x
  CTOR_UI_WIDGET_BASE_534AE0, 2x CTOR_BUTTON_WIDGET_537C10, SetRect layout,
  SPLIT_AT_CHAR / SSCANF / STRNCPY record parsing.
- `promptctrl` (0x424B10) -> PROCESS_526A50 (1,314 B): widget-record
  parser (WIDGET_BASE ctor, BASE_CTOR_536350, CTOR_544160, text/button
  widget setup).

## Hardcoded (native) screens

Everything else is native code, not .con: main menu
(`SCREEN_MAIN_UPDATE` 0x48CE20, `ENSURE_MENU_SCREEN` 0x4081A0), screen stack
(`SCREEN_STACK_OP` 0x406720, `SCREEN_POP` 0x4068F0, `SCREEN_STACK_CLEAR`
0x4069D0, `SCREEN_MODE_SWITCH` 0x4498A0), mission select/briefing
(`BRIEFING_RENDER` 0x438A40, `BUILD_DEBRIEF_SCREEN` 0x409070), the HUD command
menu (`SWAT_VT_MENU_ELEMENT` 0x65FF9C, `CONTROL_MENU_*` family), the command
wheel (`WHEEL_*`), and the mission loadout/menu widgets (`WIDGET_*` dtors).

## Trace confirmation (ASITrace-230516.log, opened Options, keymapping, a few LAN screens)

`qol_trace 0x424AB0,0x424B10,0x527140,0x526A50,0x406720`:
- BIG_527140 x5, SCREEN_STACK_OP x5 - five .con prompts loaded and pushed,
  matching the pages opened.
- PROCESS_526A50 (promptctrl) x127 - widget records, ~25 per screen.
- The prompt/promptctrl handlers sit INSIDE the SWAT_FN_LOOKAT_COMPUTE
  merged blob (interior +0x600 / +0x660) - another merged-region case.
- Keymapping is therefore .con-driven too (was not in the earlier list;
  likely a page of Options.con or its own script inside the res).

## Differential inventory

`LastResort/*.res` are ZIP archives; their `.con` members extract with
zipfile. The per-screen expected-elements list built from them is in
[`menu-con-inventory.md`](menu-con-inventory.md) - the user diffs it
against what is actually on screen to separate .con elements from native
ones.

## Version generations across .res packs

The four res packs carry different editions of the same scripts: 00/01.res
hold the 800x600 versions (comments Jan 2018), 02/03.res the 1920x1080
rewrites (2017-2019 comments). Diffing shows changes are coordinates and
widget art names (e.g. gamestatus_button -> gamestatus_button_new) - the
element set per screen is stable across generations. So the inventory
reflects stock script structure, not mod-invented elements.

Also: sub-scripts referenced by buttons (keymap_move.con, custom_chat1.con,
wonofficer.con, lancreategame.con, ...) exist nowhere in the installation
(full-disk search) - those buttons are dead or lead to native screens.

## Community findings (Last Resort forum, pasted 2026-12-19)

Sources: threads "Fixing the Screens (Work flow)", "Potential upgrade ideas",
"Some .con files ignored in 2D menus" (Slippery Jim / Copy-Cat).

- The FIRST line of a .con (`prompt <elem> <name> <bmp> 0 0 W H 0 0`) is
  ignored by the game: backgrounds are auto-centered by the exe from the
  image dimensions (ScreenRect). Only the promptctrl entries matter.
  Matches our trace: BIG_527140 parses, native screen logic positions.
- Menu.dat is a second layout source (main menu, map-screen dots,
  per-mission .DAT offsets) and has checksum constraints on resolution.
- Save Career screen is hardcoded in the exe (save_background.bmp only
  referenced there; stays top-left). Operations menus suspected
  hardcoded since the 2.0 patch.
- Dead .con files (ignored): LanOpsGear.con, LanOpsGear2.con, LanOpsMap.con,
  MCOpsGear.con, MCOpsGear2.con, MCOpsMap.con. The Internet Operations flow
  is driven by lanopschat.con; LanOpsOps.con sets size for the other LAN
  Operations screens; MCOpsOps.con for custom missions (single player).
- The exe references ~45 .con names (careerdebrief, console, keymap1/2,
  lanlogin, MCLogin, mp_loading, newcareer, restorecareer, woncareer,
  wonchatstatus, ...) but only 5 ship in LastResort/*.res; the rest are
  missing from this install or loaded from elsewhere.
- Wishlist context: 2D menu centering, Map.exe 1024x1024 textures, 32-bit
  colour (the community considered it near-impossible), random-objective
  count cap 30, shoot distance.

## MENU.DAT + MenuStrings.dat (from Swatdata.res)

Both are ZIP members of `Swatdata.res`:
`SWATDATA/Data/Global/MENU.DAT` (1,494,040 B) and `MenuStrings.dat`
(187,622 B). Official FAQ (FAQs/ModHQ/.../menu.html): "contains menu linking
data and coordinates for menu graphics. It should not be necessary to modify
this file."

MENU.DAT is a text layout database:

```
MenuInfo
{
    MainMenu
    {
        Main_Main
        {
            Background { MM_background }
            Buttons
            {
                // Name  Sprite  Frames  X Loc  Y Loc  Sound  Flyby  Down Effect  Extra
                Button1  MM_mission_button  3  278  182  Chirp  None  Main_Mission
```

24 top-level sections (32,013 lines): MainMenu, Mission, Element, Weapon,
Education, Debrief, CoopDebrief, WONCoopDebrief, CareerDebrief,
CareerLoseDebrief, PlayerInfo, PlayerInfoCustomCareer, SquadSelect,
SquadSelectCustomCareer, Confirmation, ConfirmationCustomCareer,
CareerMission, CareerElement, Van, PreBrief, CareerWeapon, CareerWon,
CareerLost, CareerDead.

Consequence: Education and Element/Weapon screens are MENU.DAT-driven, not
necessarily hardcoded - the menu system is layered: .con scripts (5 shipped)
+ MENU.DAT layout + native code (data fill, centering). MenuStrings.dat is
the label -> display string table.

## BIG_527140 prompt-name factory (29 recognized names)

The 40-way strcmp chain matches the SECOND token of `prompt <elem> <name> ...`
(the prompt name), not promptctrl keywords. Recognized names (static, from the
disassembly's strcmp string arguments): EPrompt, Options, LANLobby, OpsPrompt,
ML_Prompt, DebriefPrompt, DeathmatchPrompt, CustomChatPrompt, GameInfoPrompt,
KeyMapPrompt, PasswordPrompt, LANJoinStatus, LanCreateGame,
WONLobbyChatPrompt, WONLobbyGamesPrompt, WONLobbyRoomsPrompt,
WONLobbyCareerPrompt, WONLoginPrompt, WONLoginStatus, WONPickServerPrompt,
WONCreateGame, WONCreateGameStatus, WONCreateRoomPrompt, WONJoinGameStatus,
WONDownloadStatusPrompt, WONChatStatus, WONChgPassPrompt, WONChgPassStatus,
WONRoomPasswordPrompt.

Each name selects a screen builder (widget layout) inside BIG_527140.

## Open questions

- Which screens are mixed (native shell + .con page inside)?
- Does the Options.con page own all option rows, or only some?
- Where is the prompt text file parsed from .con into widget records
  (PARSE_WIDGET_PROPERTY_RECORD is one stage)?
