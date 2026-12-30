# OLP-DungeonSiege

**One Last Patch** for Dungeon Siege. One Last Patch is a project that revives old games.

Runs **Dungeon Siege** (2002) and **Legends of Aranna** (2003) on Direct3D 9 instead of DirectDraw 7 / Direct3D 7, with resolutions up to 4K, big performance gains, a scalable interface and modern graphics options inside the game's own menu.

No game files are modified. The patch is a `ddraw.dll` that sits next to the game, plus one small resource file.

## Screenshots
<img width="1920" height="1080" alt="9738682367681232896_20261230193829_1" src="https://github.com/user-attachments/assets/080526cf-373b-4423-9ee5-86e609240ba4" />
<img width="1920" height="1080" alt="9738682367681232896_20261230193840_1" src="https://github.com/user-attachments/assets/400190a4-efda-40ac-8aa7-2830bdbea14a" />
<img width="1920" height="1080" alt="9738682367681232896_20261230193851_1" src="https://github.com/user-attachments/assets/47be933d-7266-4c94-9196-6bc0e69e019c" />
<img width="1920" height="1080" alt="9738682367681232896_20261230193909_1" src="https://github.com/user-attachments/assets/edc0c755-a589-4ff0-aabb-acf8eaf434c1" />


## Supported versions

| Game | Version | Status |
|---|---|---|
| Dungeon Siege, GOG | 1.11 | works |
| Dungeon Siege, Steam | 1.11 | works |
| Dungeon Siege, retail (Polish release) | 1.11 | works |
| Legends of Aranna, `DSLOA.exe` | 1.50 | works |

With any other exe only the renderer works, without the extra resolutions and options. `OLP.log` then says `unknown game version`.

## Features

**Graphics**
- Direct3D 9 renderer
- 29 resolutions from 640x480 to 3840x2160, both 4:3 (up to 2880x2160) and widescreen; the desktop resolution is added if it is missing
- widescreen shows more at the sides instead of cutting off the top and bottom (can be turned off)
- anisotropic filtering 2x to 16x
- anti-aliasing 2x, 4x, 8x
- character shadow texture from 64 (original) to 1024
- VSync on/off
- separate frame rate limits for the game and for the menus
- three display modes: borderless window, exclusive full screen, normal window; switched in the game without a restart
- gamma correction is applied to the game's picture only, not to the whole desktop

**Interface**
- interface size slider; the automatic setting looks like 1024x768 at every resolution
- sharp 3D picture at full resolution whatever the interface size is
- all new settings are in *Options > Video*
- new options follow the language of the game: English, Polish, German, French, Spanish, Italian, Czech, Russian


## Installation

1. Close the game.
2. Download the zip from **Releases** and extract it into the game folder (the one with `DungeonSiege.exe`), keeping the `DSLOA` and `Resources` folders. GOG already has a `ddraw.dll` there: keep a copy of it if you may want to go back.
3. Start the game as usual and open *Options > Video*.

When updating, skip `OLP.ini` to keep your settings.

To uninstall, delete `ddraw.dll`, `OLP.ini`, `OLP.log`, `OLP.old.log`, `Resources\OLP.dsres` and `DSLOA\OLP.dsres`. On GOG, put its own `ddraw.dll` back.

### Multiplayer

Needs DirectPlay: *Windows Features > Legacy Components > DirectPlay*. Use *Network* or *Internet* (by IP address); the ZoneMatch service no longer exists.

## Settings

Everything can be changed in the game or in `OLP.ini`. If Windows does not let the game write to its folder, the ini and the log are in `%LOCALAPPDATA%\OLP-DungeonSiege`.

| Key | Values | Default |
|---|---|---|
| `InterfaceScale` | percent, `0` = automatic | `0` |
| `WidescreenFOV` | `1` = show more at the sides, `0` = original framing (ini only) | `1` |
| `DisplayMode` | `0` = borderless window, `1` = exclusive full screen, `2` = window | `0` |
| `Direct3DExclusive` | `1` = in exclusive full screen Direct3D 9Ex owns the screen, `0` = the patch switches the monitor itself (ini only) | `1` |
| `PerformanceOptimizations` | `0` = without the changes listed under *Speed* that raise the frame rate, for compatibility; needs a restart (ini only) | `1` |
| `VSync` | `0`, `1` | `1` |
| `FpsLimit`, `MenuFpsLimit` | frames per second, `0` = none | `0` |
| `AntiAliasing` | `0`, `2`, `4`, `8` | `0` |
| `Anisotropy` | `0`, `2`, `4`, `8`, `16` | `0` |
| `ShadowTextureSize` | `0` = original, `128`, `256`, `512`, `1024` | `0` |
| `Language` | `auto`, `en`, `pl`, `de`, `fr`, `es`, `it`, `cs`, `ru` (ini only) | `auto` |
| `Log` | `0`, `1`, `2` = also the frame rate every 5 seconds (ini only) | `1` |

### Display modes

- **Borderless window** covers the whole screen without changing the mode of the monitor. Alt+Tab is instant and the game stays visible behind other windows.
- **Exclusive full screen** switches the monitor to the chosen resolution. If the monitor does not have it, the picture is scaled into the nearest larger mode or the desktop resolution. If the mode fails, the game continues in a borderless window. Direct3D 9Ex owns the screen and keeps the graphics device when you switch to another program. With `Direct3DExclusive=0` the patch switches the monitor itself and Windows still composes the picture, which can be slower.
- **Window** has a title bar and the size of the chosen resolution, or smaller if that does not fit on the desktop. The mouse can leave it freely. The size is changed with the resolution, not by dragging the edge. Starting the game with `fullscreen=false` also gives a window (not in the GOG version).

The game pauses while another program is in front, in every mode.

## Building

The compiler is MinGW-w64 for 32-bit Windows. On Ubuntu, Debian or WSL:

```
sudo apt install g++-mingw-w64-i686 python3
bash build.sh
```

This makes `build/ddraw.dll`. To make the complete release zip as well, pass the folder of an installed game:

```
bash build.sh "/mnt/g/Games/Dungeon Siege"
```

The options page and the bottom bar are generated from the files of your own game, so this repository contains no game files. Visual Studio will not compile the code (it uses GCC inline assembly).

| Path | What it is |
|---|---|
| `src/d3d9back.cpp` | DirectDraw 7 and Direct3D 7 interfaces implemented on Direct3D 9, final picture, frame rate limiter |
| `src/hooks.cpp` | everything that changes the engine: resolutions, interface size, mouse, options page, languages, Steam/GOG fixes |
| `src/main.cpp` | DLL entry, ini and log |
| `src/watchdog.cpp` | notices when the game hangs or missed the focus, and logs it |
| `src/ps_gamma.h` | compiled gamma shader, its source is in `tools/gamma_shader.cpp` |
| `tools/mkoptions.py` | adds the new rows to the game's options page |
| `tools/mkstatusbar.py` | makes the smooth bottom bar |
| `tools/tank.py`, `tools/mktank.py` | read and write Dungeon Siege resource files (`.dsres`) |

## Reporting a problem

Open an issue with your game version (GOG, Steam or retail), graphics card, and `OLP.log` and `OLP.old.log` from the game folder. If the game freezes, wait about 10 seconds before closing it, so the log can record where it is stuck. Try `PerformanceOptimizations=0` and `Direct3DExclusive=0` as well and say whether they change anything.
## Additional Info
For enabling EAX sound option, use https://github.com/ThreeDeeJay/dsoal
For better textures i recommend using https://www.nexusmods.com/dungeonsiege1/mods/44 (used on screenshots)

## Legal

You need your own copy of the game. Dungeon Siege and Legends of Aranna belong to their respective owners; this is an unofficial fan project, not affiliated with or endorsed by them.
