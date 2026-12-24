# UI Screen Inventory — Editability Classification

## Classification Legend

| Symbol | Meaning |
|--------|---------|
| 📄 MENU.DAT | Layout defined in MENU.DAT (text-based, 800×600 coords) |
| 📝 .con file | Layout defined in a .con script file |
| 🔧 Native | Hardcoded in exe, not editable via data files |
| ⚠️ Mixed | Combination of data-driven and native elements |

---

## 1. Main Menu Screens

### MainMenu
- **Source**: 📄 MENU.DAT (MainMenu section)
- **Buttons**: Main_Mission, Main_Career, Main_Multi, OverAndOut, Options
- **Native overlay**: None significant
- **Editability**: ✅ Full — edit MENU.DAT directly

### Options (Settings)
- **Source**: 📄 MENU.DAT + 📝 Options.con (in LastResort/*.res)
- **Native overlay**: Sound settings, video settings may have native sliders
- **Editability**: ⚠️ Partial — layout in MENU.DAT/.con, but some controls are native

---

## 2. Mission Flow Screens

### Mission (Mission Select)
- **Source**: 📄 MENU.DAT (Mission section)
- **Buttons**: Education, MainReturn, Eagle, Element, Gear, ActiveDuty, MissionA-N (mission dots)
- **Native overlay**: Mission map rendering, mission selection logic
- **Editability**: ⚠️ Partial — layout in MENU.DAT, but mission dots are hardcoded indices

### Element (Squad/Element Select)
- **Source**: 📄 MENU.DAT (Element section)
- **Native overlay**: Officer portrait rendering, equipment display
- **Editability**: ⚠️ Partial — layout editable, portraits/equipment native

### Weapon (Loadout)
- **Source**: 📄 MENU.DAT (Weapon section)
- **Native overlay**: Weapon model rendering, ammo display
- **Editability**: ⚠️ Partial — layout editable, 3D weapon preview native

### Education (Training)
- **Source**: 📄 MENU.DAT (Education section)
- **Native overlay**: None significant
- **Editability**: ✅ Full

### PreBrief (Mission Briefing)
- **Source**: 📄 MENU.DAT (PreBrief section)
- **Native overlay**: Map rendering, objective text
- **Editability**: ⚠️ Partial — layout in MENU.DAT, map/objectives native

### Van (Van Scene)
- **Source**: 📄 MENU.DAT (Van section)
- **Native overlay**: 3D van scene, movie playback
- **Editability**: ⚠️ Partial — layout in MENU.DAT, 3D scene native

---

## 3. Career Mode Screens

### CareerMission
- **Source**: 📄 MENU.DAT (CareerMission section)
- **Native overlay**: Career progression logic, date/time display
- **Editability**: ⚠️ Partial

### CareerElement
- **Source**: 📄 MENU.DAT (CareerElement section)
- **Native overlay**: Same as Element but career-specific
- **Editability**: ⚠️ Partial

### CareerWeapon
- **Source**: 📄 MENU.DAT (CareerWeapon section)
- **Native overlay**: Same as Weapon but career-specific
- **Editability**: ⚠️ Partial

### CareerDebrief / CareerLoseDebrief
- **Source**: 📄 MENU.DAT
- **Native overlay**: Stats calculation, score display
- **Editability**: ⚠️ Partial

---

## 4. Debrief Screens

### Debrief
- **Source**: 📄 MENU.DAT (Debrief section)
- **Native overlay**: Mission stats, score, timeline
- **Editability**: ⚠️ Partial — layout editable, stats native

### CoopDebrief / WONCoopDebrief
- **Source**: 📄 MENU.DAT
- **Native overlay**: Multiplayer stats
- **Editability**: ⚠️ Partial

---

## 5. Player Info Screens

### PlayerInfo / PlayerInfoCustomCareer
- **Source**: 📄 MENU.DAT
- **Native overlay**: Officer stats, career data
- **Editability**: ⚠️ Partial

### SquadSelect / SquadSelectCustomCareer
- **Source**: 📄 MENU.DAT
- **Native overlay**: Officer roster, equipment
- **Editability**: ⚠️ Partial

### Confirmation / ConfirmationCustomCareer
- **Source**: 📄 MENU.DAT
- **Native overlay**: None significant
- **Editability**: ✅ Full

---

## 6. Career Outcome Screens

### CareerWon / CareerLost / CareerDead
- **Source**: 📄 MENU.DAT
- **Native overlay**: None significant (text display)
- **Editability**: ✅ Full

---

## 7. Network/Multiplayer Screens (.con-driven)

### LAN Lobby
- **Source**: 📝 LANLobby.con (in LastResort/*.res)
- **Type**: LANLobby (native .con type)
- **Editability**: ✅ Full — .con text format

### WON Login/Status Screens
- **Source**: 📝 WON*.con files
- **Types**: WONLoginStatus, WONLoginPrompt, WONChgPassStatus, WONChgPassPrompt, etc.
- **Editability**: ✅ Full — .con text format

### Generic Prompts (EPrompt)
- **Source**: 📝 Various .con files (qolmenu.con, Options.con, etc.)
- **Type**: EPrompt (generic dialog)
- **Editability**: ✅ Full — .con text format

---

## 8. Native-Only UI (Not editable via data files)

### Command Menu (in-mission, top-left)
- **Source**: 🔧 Native (FUN_0048a080, UICommandMenuDataTable)
- **Editability**: ❌ Native only
- **Notes**: 20 entries, hardcoded layout

### Pause Window
- **Source**: 🔧 Native
- **Editability**: ❌ Native only

### Console
- **Source**: 🔧 Native renderer + 📝 .con scripts
- **Editability**: ⚠️ Partial — commands extensible, appearance native

### HUD (in-mission)
- **Source**: 🔧 Native
- **Elements**: Health, ammo, compass, officer status, objectives
- **Editability**: ❌ Native only

### Mission Map (in-mission briefing)
- **Source**: 🔧 Native (3D map rendering)
- **Editability**: ❌ Native only

---

## Summary Counts

| Category | Count | Editable? |
|----------|-------|-----------|
| Pure MENU.DAT screens | ~12 | ✅ Full |
| MENU.DAT + native overlay | ~10 | ⚠️ Partial |
| .con-driven screens | ~15 | ✅ Full |
| Native-only UI | ~5 | ❌ No |

## Key Insight

**~22 screens are in MENU.DAT** (all mission flow, career, debrief, player info, confirmation, outcome screens). These are all editable.

**~15 screens are .con-driven** (network/multiplayer screens). These are also editable.

**~5 UI elements are native-only** (command wheel, pause, console renderer, HUD, mission map). These cannot be edited without ASI hooks.

### For simplification purposes
The native-only elements are a **separate concern**. They don't interfere with MENU.DAT/.con simplification because they're completely independent systems. The command wheel, pause, and HUD are rendered by the 3D engine, not the menu system.

### Recommended scope
Focus simplification on:
1. **MENU.DAT** (22 screens) — already text, just needs a generator for resolution-independent editing
2. **.con files** (15 screens) — already text, just needs documentation

Leave native UI (5 elements) as-is unless specifically needed.