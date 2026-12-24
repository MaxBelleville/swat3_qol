# Mission UI Systems (Command Wheel, Pause, Console)

## Command Menu (top-left corner in missions)

### Overview
The command menu (top-left corner during missions) is a **native UI element**, not data-driven from MENU.DAT.

### Implementation
- **Constructor**: `FUN_0048a080` (0x48a080) — creates 20 command menu entries (0x14)
- **Data table**: `UICommandMenuDataTable` (string at 0x69febc) — loaded via ControlDataTable pattern
- **Entry format**: `UICommandMenuEntry_%d` (string at 0x69fea4) — 20 entries (indices 0-19)
- **Container size**: ~0x17b bytes (0x5ec bytes) — large native struct

### Editability
- **Not in MENU.DAT** — the command menu is entirely native
- **Not in .con files** — no .con type for command menu
- To customize: would need to hook FUN_0048a080 or the data table loader
- The data table (UICommandMenuDataTable) may be loadable from a file — need to check if it's a .dat or hardcoded

### Key strings
- `UICommandMenuDataTable` at 0x69febc
- `UICommandMenuEntry_%d` at 0x69fea4
- `CommandMenu` at 0x6a1b9c
- `uicommand0` through `uicommand9` at 0x69c264-0x69c2d0 (console commands)

## Pause Window

### Overview
Pause is referenced by "Paused" string at 0x6ba81c and "PAUSE" at 0x69c1e4.

### Implementation
- Likely a native overlay, not MENU.DAT-driven
- The "PAUSE" string suggests a native pause screen
- Need to find the pause handler function (search for xrefs to 0x69c1e4)

### Editability
- **Probably not editable** via MENU.DAT or .con
- Would need native code hooking to modify

## Console (~ key)

### Overview
The console is a **text-based command system**, driven by console commands.

### Key commands
- `showconsole` — "Show the console" (0x6985ec)
- `clear console text` (0x6988c4)
- `savecon <filename>` — save console text (0x698984)
- `-console` — launch flag (0x695d5c)
- `run console.con` — run a console script (0x696138)
- `consolecmd` — console command handler (0x695cd8)

### Implementation
- The console is a native text rendering system
- Console scripts (`.con` files) can be run via `run console.con`
- The console itself is not MENU.DAT-driven

### Editability
- **Console commands are extensible** — the QoL mod already adds custom console commands
- **Console appearance** (font, colors, size) is likely hardcoded in the renderer
- **Console scripts** (.con files) are text-based and editable

## Summary: What's editable vs. native

| UI Element | Editable via MENU.DAT | Editable via .con | Native only |
|-----------|---------------------|-------------------|-------------|
| Main menu buttons | ✅ Yes | ❌ No | — |
| Mission select screen | ✅ Yes | ❌ No | — |
| Mission briefing (Element/Weapon) | ✅ Yes | ❌ No | — |
| Debrief screens | ✅ Yes | ❌ No | — |
| Custom dialogs | ❌ No | ✅ Yes (EPrompt) | — |
| Command wheel (top-left) | ❌ No | ❌ No | ✅ Native |
| Pause window | ❌ No | ❌ No | ✅ Native |
| Console | ❌ No | Partial (.con scripts) | ✅ Native renderer |
| HUD (health, ammo, etc.) | ❌ No | ❌ No | ✅ Native |

## Implications for simplification

The native-only UI (command wheel, pause, console, HUD) would **not** benefit from MENU.DAT or .con simplification. These would need:
- ASI hooks to modify rendering/positioning
- Or acceptance that they remain as-is

The data-driven UI (main menu, mission select, briefing, debrief) **can** be simplified via MENU.DAT editing or a generator tool.

### Recommendation
Focus simplification efforts on the **data-driven UI** (MENU.DAT + .con). The native UI (command wheel, pause, console, HUD) is a separate concern that would require ASI hooks if customization is desired.