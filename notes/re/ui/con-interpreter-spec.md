# .con Interpreter Specification (Phase 3)

## Overview
The `.con` interpreter is `BIG_527140` (0x527140, 3,935 bytes). It's invoked by the `prompt` console command (0x424AB0) and parses `.con` text files into screen widgets.

## Entry point
`prompt <promptname>` → `BIG_527140(name)` → loads the `.con` file from the `.res` archive or loose file.

## .con file format

### Line 1: Screen definition
```
prompt <Type> <name> <background_bmp> <x> <y> <w> <h> <flags>
```
- **Type**: Screen type (determines widget container class). Known types:
  - `EPrompt` → FUN_00536350 (0x7c byte container)
  - `LANLobby` → FUN_00544160 (0xac byte container)
  - `LANJoinStatus` → FUN_00545db0 (0xa4)
  - `WONLoginStatus` → FUN_00552580 (0xd8)
  - `WONChgPassStatus` → FUN_00552de0 (0x98)
  - `WONChatStatus` → FUN_00551930 (0xd0)
  - `WONCreateGameStatus` → FUN_00553560 (0xb4)
  - `WONJoinGameStatus` → FUN_00553e80 (0xa8)
  - `WONLoginPrompt` → FUN_00550fb0 (0x7c)
  - `WONChgPassPrompt` → FUN_00551320 (0xa4)
  - `WONLobbyChatPrompt` → FUN_0054e630 (0x88)
  - `WONLobbyCareerPrompt` → FUN_005502d0 (0xa0)
  - `WONPickServerPrompt` → FUN_00554950 (0x88)
  - `WONDownloadStatusPrompt` → FUN_00554bd0 (0x9c)
  - `WONLobbyGamesPrompt` → FUN_0054f670 (0x98)
  - `WONLobbyRoomsPrompt` → (more types follow)
- **name**: Screen identifier (used for screen stack)
- **background_bmp**: Background image name (resolved from .res archive)
- **x, y, w, h**: Screen rectangle in 800×600 base coordinates
- **flags**: Additional flags (usually 0)

### Subsequent lines: Widget records
```
promptctrl "<widget_record>"
```
Each `promptctrl` line defines a widget. The widget record is a quoted string with space-separated fields. The format varies by widget type (text, button, list, etc.).

Example from qolmenu.con:
```
promptctrl "text 6 200 30 600 64 ((qolmenu_title 200 30 600 64 0 0 0 0 1 1 0 1)baz_15pt_white (COMMAND MENU) 0 0 2 0)"
```

### Parsing
- The interpreter uses `SSCANF` with format `"%s %s %s %s %s %s %s %s %s %s %s"` (up to 12 string fields)
- First field determines screen type (dispatched via `FUN_006389e0` string comparison)
- Coordinates (x, y, w, h) parsed via `FUN_0062a6b2` (atoi-like)
- SetRect creates the screen rectangle from parsed coordinates

### Community findings (from notes/re/ui/menu-systems.md)
- First line (background) is ignored by the game — backgrounds are auto-centered by the exe from image dimensions
- Only `promptctrl` entries matter for widget placement
- ~45 .con names are referenced by the exe but only ~5 ship in LastResort/*.res
- Dead .con files (ignored): LanOpsGear.con, LanOpsGear2.con, LanOpsMap.con, MCOpsGear.con, MCOpsGear2.con, MCOpsMap.con
- Sub-scripts referenced by buttons (keymap_move.con, custom_chat1.con, etc.) don't exist in the installation

## Screen types and their container sizes

| Type | Constructor | Size (bytes) | Purpose |
|------|-------------|-------------|---------|
| EPrompt | FUN_00536350 | 0x7c (124) | Generic prompt/dialog |
| LANLobby | FUN_00544160 | 0xac (172) | LAN lobby |
| LANJoinStatus | FUN_00545db0 | 0xa4 (164) | LAN join status |
| WONLoginStatus | FUN_00552580 | 0xd8 (216) | WON login status |
| WONChgPassStatus | FUN_00552de0 | 0x98 (152) | WON change password |
| WONChatStatus | FUN_00551930 | 0xd0 (208) | WON chat status |
| WONCreateGameStatus | FUN_00553560 | 0xb4 (180) | WON create game |
| WONJoinGameStatus | FUN_00553e80 | 0xa8 (168) | WON join game |
| WONLoginPrompt | FUN_00550fb0 | 0x7c (124) | WON login prompt |
| WONChgPassPrompt | FUN_00551320 | 0xa4 (164) | WON change password prompt |
| WONLobbyChatPrompt | FUN_0054e630 | 0x88 (136) | WON lobby chat |
| WONLobbyCareerPrompt | FUN_005502d0 | 0xa0 (160) | WON lobby career |
| WONPickServerPrompt | FUN_00554950 | 0x88 (136) | WON pick server |
| WONDownloadStatusPrompt | FUN_00554bd0 | 0x9c (156) | WON download status |
| WONLobbyGamesPrompt | FUN_0054f670 | 0x98 (152) | WON lobby games |
| WONLobbyRoomsPrompt | FUN_0054... | ... | WON lobby rooms |

## Widget record format (text widgets)

From qolmenu.con, a text widget record:
```
text <id> <x> <y> <w> <h> ((<name> <x> <y> <w> <h> <flags...>) <font> (<text>) <align> <...>)
```

## Usage in QoL mod

The QoL mod uses `qolmenu.con` with the `qolmenu` console command:
```
prompt EPrompt qolmenu op_background 0 0 800 600 0
```

This creates a generic EPrompt screen with a background image and text widgets.

## Practical applications

1. **Creating new screens**: Write a .con file, load it via `prompt` console command
2. **Custom menus**: Use EPrompt type for simple dialog screens
3. **Options pages**: The Options.con in LastResort/*.res is .con-driven

## Limitations

- Only ~15 screen types are supported (all WON/LAN related + EPrompt)
- Main menu is NOT .con-driven (native: SCREEN_MAIN_UPDATE 0x48CE20)
- Mission select/briefing are NOT .con-driven
- HUD is NOT .con-driven (native widgets)
- Coordinates are 800×600 base (scaled by engine)