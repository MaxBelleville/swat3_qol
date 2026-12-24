Ported from upstream main (0.18.0-0.19.1, reworked branch):
  - Controller support (in the ASI): left stick moves, right stick looks, buttons run the
    game's own commands; in menus the highlight jumps from option to option. Command menu:
    D-pad or right stick picks, A or right trigger gives the order, B closes.
  - Options > GRAPHICS / CONTROLLER pages in the game's own menu (buttons at the top of the
    Options screen), with CHANGE BUTTONS for every pad button. Renderer settings written
    there apply next launch; draw distance / field of view apply at once.
  - MISSION LIST on the Call Up (custom mission) screen: every mission on one page.
  - Optional redrawn main menu: put a wide picture named swat3d11_menu.jpg next to swat.exe
    (1920 pixels wide or more) - see ModernMenu in swat3d11.ini. No picture is included.
  - FrameLimit= in swat3d11.ini [Display] caps the frame rate.

SWAT 3 Direct3D 11 renderer 0.17.0
==================================
IMPORTANT (0.17.0 split): the command menu, nametags, quick restrain and the
other QoL/gameplay features no longer live in this DLL. They moved to the
SwatLastResortASI plugin (a separate zip: winmm.dll + plugins\SwatLastResortASI.asi).
Install BOTH zips for the full experience. This DLL alone still runs the game
with the new renderer and the movie fix; without the ASI there are no QoL
features. If an old dsound.dll (pre-ASI ragdoll) is still in the folder,
delete it - ragdoll now lives in the ASI too.

Same as 0.15.1 (command menu, team selection, nametags, quick restrain), with the ambient
occlusion experiment switched off and taken out of the settings file.
Also in this build (not yet in the settings file defaults): an optional sharper flashlight
(FlashlightFix=1 in swat3d11.ini, or the qol_flashlight console command) that re-evaluates
the player's flashlight per pixel instead of at the game's coarse lightmap tiles / vertices,
and suppression of the game's popup message boxes (starting a nonexistent map from the
console used to pop one up and freeze the game; the text now goes to the console and
swat3d11.log instead).

SWAT 3 Direct3D 11 renderer 0.15.1 - REBUILD (stage 2)
(0.15.1: smaller nametags - 12 pixels high at 1080p instead of 16.)
============================================================
The rebuilt renderer (stage 1, tested in 0.14.9) plus the quality-of-life features, rewritten
from scratch after their source code was lost:
  - SWAT 4-style command menu (right mouse button) with team selection (mouse button 4 cycles
    Element / Red / Blue), "All commands", context reports in green, Stack Up in dynamic mode
  - team name shown briefly in the middle of the screen when you switch team
  - nametags above officers (red / blue team colours)
  - quick restrain: look at someone with their hands up, get close, "[key]  Restrain" appears,
    press your interact key. They are restrained on the spot.
Wall blood is gone for good. Quick restrain only does the on-the-spot version now (the old
"Direct=0" mode that took the cuffs out is gone).

All settings are in swat3d11.ini ([Controls], [Nametags], [QuickRestrain]).

Texture mods: loose .tga overrides must be 32-bit uncompressed (type 2) TGAs, and may be
larger than the old 256x256 limit up to MaxTextureSize in swat3d11.ini (the renderer raises
the game's size checks at startup - see "texture size limit" in swat3d11.log). 24-bit TGAs
are rejected by the game's loader at any size.

Install
  1. Back up your current ddraw.dll and swat3d11.ini.
  2. Copy this ddraw.dll and swat3d11.ini into the SWAT 3 folder.
  3. Also install the SwatLastResortASI zip (winmm.dll in the folder,
     SwatLastResortASI.asi + global.ini in plugins\, swat3ragdoll.ini
     next to swat.exe), and delete any old dsound.dll.
  4. To go back, restore your backed-up files and remove winmm.dll +
     the plugins folder.

Optional: transcoded movies (swatavifix.res)
  The game's movies are Indeo 5, which modern Windows can no longer decode: the movie
  screens (Education topics, intro) stay blank. (The "DirectX error DDERR_GENERIC" box
  that used to appear is already suppressed by the renderer.) swatavifix.res has the same
  movies transcoded to MPEG-4: copy it into the SWAT 3 folder, next to swat.exe (do not
  add it to swatdata.res - Steam verification would restore that file). The renderer
  extracts the movie it needs to a swat3_qol_movies folder on first use and plays that
  copy. MovieFix=0 in swat3d11.ini turns this off. Delete swatavifix.res and the
  swat3_qol_movies folder to go back to the original files.

What to test
  In a mission:
  - right-click: the menu opens at the selected team's orders. Move the mouse up/down or use the
    wheel to pick, left-click to give the order. "All commands" goes to the full menu.
  - mouse button 4: team switch (the team name appears). Right-click again: that team's orders.
  - aim at a suspect who shows a report (e.g. down, secured): it should be listed in green.
  - dynamic mode: Stack Up should be on 9 in the team menu.
  - nametags over your officers.
  - quick restrain on someone with their hands up.
  Then send swat3d11.log from the game folder - whatever happened. If something looks wrong,
  press F11 at that moment and also send swat3d11_trace.txt.
