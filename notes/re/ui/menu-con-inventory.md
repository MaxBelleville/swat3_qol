# What each .con screen should show (M6 differential inventory)

Built from the scripts extracted out of `LastResort/*.res` (ZIP members under
`con_files/`). Coordinates are the scripts' own 1920x1080 virtual space.
Report anything you SEE that is NOT listed here - that element is native.

## Options (Options.con, prompt "Options")

Rows, each `label text` + `◀` + `▶` buttons:
Graphic Resolution, 3D Adapter, Detail, Sound, Dialog, Music, Difficulty,
Invert Mouse, Blood, Brightness, Mouse Speed, Officer AI, Suspect AI.

Grey icons (sprites) in front of: graphic resolution, 3D adapter, detail.

Bottom buttons: Return, Custom Chat (`run custom_chat1.con`),
Keymap (`run keymap_move.con`), Credits.

Button ids 5000-5026, 5029, 100000. Any other row/button on screen = native.

## LAN Lobby (LanLobby.con, prompt "LanLobby")

- Header row buttons: status, gamename, mission, players, ping, type.
- Game list container: columns status (+padlock), name, scene, players,
  ping, ipaddr, type; scroll up/down buttons.
- Chat log container, chat entry, chat scroll up/down.
- Client list container + scroll up/down.
- Bottom buttons: Cancel, Options (`run options.con`), Join, Create Game
  (`run lancreategame.con`), Career (`run lancareer.con`), Info.

## WON Callup (woncallup.con, prompt "WONLobbyGamesPrompt")

- Header row buttons: status, name, mission, players, ping, type.
- Game list (wongamelist): status (+padlock), name, scene, players, ping,
  ipaddr, type; scroll up/down.
- Bottom buttons: Cancel HQ (`popprompts 1`), Career (`run woncareer.con`),
  Join, Create (`run woncreategame.con`), Officer (`run wonofficer.con`),
  Info, Ping.

## WON Comms (woncomm.con, prompt "WONLobbyRoomsPrompt")

- Room list (wonchatroomlist): status (+padlock), name, desc; scroll up/down.
- Buttons: Join, Create (`run woncreaterm.con`), Cancel (`popprompts 1`).
- Header buttons: status, name, desc.

## WON HQ (wonhq.con, prompt "WONLobbyChatPrompt")

- Chat log container, user list container, 4 scroll buttons, chat entry.
- Bottom buttons: Callup (`run woncallup.con`), Officer (`run wonofficer.con`),
  Comm (`run woncomm.con`), Options (`run options.con`), Logout.
- Text: WONChatRoomName (room name, blue).

## Exe-referenced .con names (44, extracted from swat.exe)

Debrief family exists: careerdebrief.con, careerdebrief_sp.con, coopdebrief.con,
deathmatchdebrief.con, lmsdebrief.con, teamdeathmatchdebrief.con (+ careerlost.con,
careerwon.con). NOT present: education.con, gear.con - the Education screen and the
Element/Gear screen (MISSION/ELEMENT/GEAR/ACTIVEDUTY tabs) are native or Menu.dat.
Other referenced: console.con, _props.con, createcustom.con, edit_*.con, gameinfo.con,
keymap1/2.con, lanconnect/lanlobby/lanlogin/lanpassword.con, LanOpsOps/LanOpschat,
MCLogin/MCOpsOps, mp_loading.con, newcareer.con, options.con, pcontrol.con,
restorecareer.con, won*.con (callup, career, chatstatus, chgpassstatus,
creategamestatus, createrm, download, hq, joingamestatus, login, loginstatus,
pickserver, roompassword), deathmatch.con.

## Referenced scripts not present in the .res set

keymap_move.con, custom_chat1.con, lancreategame.con, lancareer.con,
wonofficer.con, woncareer.con, woncreategame.con, woncreaterm.con - loaded
by `run` at button time (may be generated or embedded elsewhere).

## Validation (first screen walk, 2026-12-19)

- **Options**: correct - all 13 rows match Options.con.
- **LAN Lobby**: roughly correct - header columns, game list, chat log
  ("Enter chat here..."), client list and the six bottom buttons all present.
  Detail: the bottom-left button shows "Main" on screen while the .con names
  it `btnCancelLan` with `cancel_button` art - the visible label comes from the
  artwork/native side, not the script text.
- **WON screens**: not testable (WON servers down).

## How to report

Go screen by screen and say e.g. "Options: I also see a Vsync row and a
Web tab". Any element not listed above is native (or from another script),
and we then locate its code/trace it. Conversely, a listed element that is
missing is also useful.
