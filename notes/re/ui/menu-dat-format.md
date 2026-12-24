# MENU.DAT Format (Phase 1 findings)

## Discovery
`MENU.DAT` (`SWATDATA/Data/Global/MENU.DAT`, 1.49 MB) is a **text-based** hierarchical format, not binary. The "m1nu.dat/m2nu.dat/m3nu.dat" strings in the exe are fallback names; the game uses `menu.dat` (MENU.DAT) with 800×600 base coordinates.

## Format

### Top-level structure
```
MenuInfo
{
    <ScreenName>
    {
        <SubScreenName>
        {
            Background { <sprite_name> }
            Buttons { <button records> }
            Sprites { <sprite records> }
            VariableMovies { <movie records> }
            VariableSprites { <sprite records> }
            VoiceOvers { <voice records> }
            TransparentBoxes { <box records> }
            TextBoxes { <text records> }
        }
    }
}
```

### Screen count
24 top-level screens: MainMenu, Mission, Element, Weapon, Education, Debrief, CoopDebrief, WONCoopDebrief, CareerDebrief, CareerLoseDebrief, PlayerInfo, PlayerInfoCustomCareer, SquadSelect, SquadSelectCustomCareer, Confirmation, ConfirmationCustomCareer, CareerMission, CareerElement, Van, PreBrief, CareerWeapon, CareerWon, CareerLost, CareerDead

### Buttons record format
```
//  Name    Sprite    Frames  X Loc  Y Loc  Sound  Flyby  Down Effect  Extra
    Button1  MM_mission_button  3  278  182  Chirp  None  Main_Mission  (none)
```
Fields are tab-separated. X Loc/Y Loc are in 800×600 base coordinates.

### Other record types
- **Background**: single sprite name
- **Sprites**: name + sprite + frames + x + y
- **VariableMovies**: Name, Who, What, X Loc, Y Loc
- **VariableSprites**: Name, Who, What, X Loc, Y Loc
- **VoiceOvers**: Name, Who, What, Interuptable, Delay
- **TransparentBoxes**: Name, ... coordinates, alpha
- **TextBoxes**: text rendering records

### Coordinate system
All X/Y coordinates are in 800×600 base resolution. The engine scales to the target resolution at runtime (via the resolution immediates at 0x403491/0x403496).

### Sprite names
Sprite names (e.g., `MM_background`, `MM_mission_button`) are resolved from the mounted `.res` archive. Different tiers mount different `.res` files (01.res for 800, 02.res for 1366, 03.res for 1920) which contain tier-specific artwork with the same sprite names.

## Implications for simplification

1. **MENU.DAT is already human-editable** — no binary format reverse engineering needed
2. **Single file for all resolutions** — coordinates are 800×600 base, scaled by engine
3. **No m1nu/m2nu/m3nu.dat files exist** — they're referenced in exe strings but game falls back to `menu.dat`
4. **Tier-specific artwork** is handled by .res mounting, not .dat files

## What still needs work
- [ ] Document all record types and their field counts
- [ ] Identify which coordinates are scaled vs. absolute
- [ ] Test editing MENU.DAT and verifying changes in-game
- [ ] Determine if a resolution-independent format (percentages/anchors) would be better
- [ ] Map the engine's coordinate scaling path (for runtime scaling if needed)