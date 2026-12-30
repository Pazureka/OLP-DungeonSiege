OLP-DungeonSiege 1.9.4 - One Last Patch
=======================================

For Dungeon Siege 1.11 (Steam, GOG and the Polish retail release) and Legends of Aranna 1.50 (DSLOA.exe).
No game files are modified.

INSTALL
  1. Close the game.
  2. Extract everything into the game folder (the one with DungeonSiege.exe),
     keeping the DSLOA and Resources folders.
  3. Start the game as usual and open Options > Video (Opcje > Grafika).

  Updating from an older version: skip OLP.ini if you want to keep your settings.

WHAT IT DOES
  - Direct3D 9 renderer instead of DirectDraw 7 / Direct3D 7
  - resolutions from 640x480 to 3840x2160, 4:3 and widescreen; wide screens show more at the sides
  - display mode: borderless window, exclusive full screen or a normal window
  - interface size slider
  - shadow texture size (64-1024), anisotropic filtering up to 16x, anti-aliasing up to 8x, VSync
  - separate frame rate limits for the game and for the menus
  - smooth status bar at high resolutions
  - faster loading and saving
  - higher frame rate: fewer and larger draw calls, faster animation and object look-ups
    (PerformanceOptimizations=0 in OLP.ini turns this off if it causes trouble)
  - Steam/GOG: the multiplayer menu works again, GOG: no fixed 60 fps

  The added options follow the language of the game: English, Polish, German, French, Spanish,
  Italian, Czech or Russian, otherwise English. Language= in OLP.ini overrides it.
  All settings are also in OLP.ini, both games share it.

MULTIPLAYER
  Needs DirectPlay: Windows Features > Legacy Components > DirectPlay.
  Use Network or Internet (by IP address). The ZoneMatch service no longer exists.

FILES
  ddraw.dll             the patch
  OLP.ini               settings
  Resources\OLP.dsres   options page for Dungeon Siege
  DSLOA\OLP.dsres       options page for Legends of Aranna
  OLP.log               written by the game; useful when something goes wrong
  OLP.old.log           the same from the run before
  If Windows does not let the game write to its folder, the settings and the log are in
  %LOCALAPPDATA%\OLP-DungeonSiege instead.

UNINSTALL
  Delete the files listed above. GOG has its own ddraw.dll:
  keep a copy of it before installing and put it back.

NOT TESTED
  Playing a network game to the end, long sessions, localized releases other than English and Polish.
  With another version of the exe only the renderer works, without the extra resolutions and
  options; OLP.log then says "unknown game version".


Po polsku
=========
Instalacja: zamknij gre, wypakuj wszystko do folderu gry (tam, gdzie jest DungeonSiege.exe),
zachowujac foldery DSLOA i Resources. Ustawienia sa w grze: Opcje > Grafika.
Przy aktualizacji pomin OLP.ini, jesli chcesz zachowac swoje ustawienia.
Odinstalowanie: usun pliki z listy FILES.
GOG ma wlasny ddraw.dll: przed instalacja zrob jego kopie.
