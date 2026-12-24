# Main Menu Native Screen (Phase 5 findings)

## Discovery
`SCREEN_MAIN_UPDATE` (0x48CE20) is actually a **3D scene renderer** (camera, movement, collision) — not the 2D menu layout code. The function name is misleading.

## Main menu layout is data-driven
The main menu button layout comes from **MENU.DAT** (the `MainMenu` section), not hardcoded in the exe. The native code (`ENSURE_MENU_SCREEN` 0x4081A0) loads MENU.DAT via ControlDataTable and creates the screen. The button positions, sprites, and navigation are all defined in MENU.DAT.

### MainMenu section in MENU.DAT
```
MainMenu
{
    Main_Main
    {
        Background { MM_background }
        Buttons
        {
            Button1  MM_mission_button  3  278  182  Chirp  None  Main_Mission
            Button2  MM_career_button   3  256  218  Chirp  None  Main_Career
            Button4  MM_MMPlayer_button 3  179  253  Chirp  None  Main_Multi
            Button5  MM_over&out_button 3  179  289  Chirp  None  None  OverAndOut
            Button6  MM_eagle_button    3   73   71  Chirp  None  None  Options
        }
    }
    ...
}
```

Each button: Name, Sprite, Frames, X Loc, Y Loc, Sound, Flyby, Down Effect, Extra.

## What IS native/hardcoded
1. **Screen management**: `ENSURE_MENU_SCREEN` (0x4081A0), `SCREEN_STACK_OP` (0x406720), `SCREEN_POP` (0x4068F0)
2. **Resolution setting**: vtable+0x84 sets display resolution from menu globals
3. **.con interpreter**: `BIG_527140` (0x527140) — prompt/promptctrl parsing
4. **Screen types**: 15 supported types (EPrompt, LANLobby, WON*, etc.)

## What is NOT native (data-driven)
1. **Button positions** — from MENU.DAT
2. **Button sprites** — from MENU.DAT (resolved from .res archive)
3. **Button navigation** (Down Effect, Extra) — from MENU.DAT
4. **Background images** — from MENU.DAT (but auto-centered by exe)
5. **Screen layout** — from MENU.DAT

## Practical implications
- **Main menu buttons can be edited in MENU.DAT** — move, rename, re-sprite
- **New buttons can be added** to MainMenu section in MENU.DAT
- **No native code modification needed** for basic main menu customization
- **The only hardcoded part** is the screen management infrastructure (stack, resolution, .con parsing)

## Phase 5 conclusion
Phase 5 is effectively **unnecessary for basic menu customization**. The main menu layout is already data-driven through MENU.DAT. The "native screen" (SCREEN_MAIN_UPDATE) is a 3D renderer, not a 2D menu system.

The only reason to do Phase 5 RE would be to:
- Change how screens are pushed/popped (screen stack behavior)
- Add new screen types to the .con interpreter
- Modify the resolution scaling behavior

All of which are lower priority than simply editing MENU.DAT.