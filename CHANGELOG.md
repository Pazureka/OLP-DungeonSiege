# Changelog

Earlier versions were called "Dungeon Siege DX9 patch" and their files `DSLOA_DX9`.

## 1.9.4
- The patch is now called OLP-DungeonSiege and is part of the One Last Patch project. Its files in the game folder have the new name too: `OLP.ini`, `.log` and `.dsres`. When updating from an older version, delete the `DSLOA_DX9` files in the game folder, `Resources` and `DSLOA`
- `Direct3DExclusive=1` (Direct3D 9Ex) is the default now
- New setting `PerformanceOptimizations`. `0` turns off everything that version 1.9 added for a higher frame rate: the shared vertex buffer, dropped and merged draw calls, the faster animation blending and the faster lock

## 1.9.3
- `Direct3DExclusive=1` uses Direct3D 9Ex: the graphics device and the textures survive Alt+Tab, so they are no longer rebuilt every time. The rebuild could hang in the graphics driver with a black screen
- Fixed: character shadows disappeared after switching from exclusive full screen (`Direct3DExclusive=1`) to a borderless window
- The log shows changes of focus in exclusive mode and everything that takes the graphics card longer than a second

## 1.9.2
- Exclusive full screen no longer hands the screen over to Direct3D. The patch switches the monitor and covers it with the window, so Alt+Tab does not take the graphics device away. `Direct3DExclusive=1` brings the old way back
- Changes of focus that arrive while the graphics device is being rebuilt are handled afterwards
- A watchdog wakes the game when it missed that it has the focus again, and writes to the log where every thread is when the game stops answering
- The log of the previous run is kept as `DSLOA_DX9.old.log`

## 1.9.1
- Fixed: the game could freeze with a black screen after Alt+Tab in exclusive full screen
- The game no longer installs a system-wide keyboard hook, which made typing in other programs stutter
- Other programs get priority on the graphics card
- Switching away while loading no longer slows the loading down

## 1.9
- Higher frame rate, mostly where the processor is the limit:
  - one shared vertex buffer instead of discarding a buffer for every draw
  - redundant state changes no longer reach Direct3D, draws with equal state are merged
  - faster animation blending (SSE) and a faster read/write lock for object look-ups
- `Log=2` writes the frame rate to the log

## 1.8
- Display mode in *Options > Video*: borderless window, exclusive full screen or a normal window, switched without a restart
- Borderless: Alt+Tab no longer minimizes the game, and it no longer stays on top of other programs
- Windowed: the mouse is free, the interface size and all resolutions work as in full screen

## 1.7.1
- First public source code
- Internal: the full screen setting is read from the right address in Dungeon Siege without the expansion (no visible change)

## 1.7
- GOG: removed the fixed 60 fps
- GOG and Steam: the multiplayer menu works again; a message explains when DirectPlay is missing
- Saving settings retries when the file is in use, clears a read-only flag and falls back to `%LOCALAPPDATA%\DSLOA_DX9`
- The log shows where the settings are and every saved value

## 1.6
- Support for the Steam version (a different build of the same 1.11)
- New options follow the language of the game: English, Polish, German, French, Spanish, Italian, Czech, Russian

## 1.5
- Support for the original `DungeonSiege.exe` without Legends of Aranna

## 1.4
- Smooth bottom bar, without visible layers at high resolutions
- Fixed the mouse drifting to the left at 4K
- The bottom bar stays in place when a save made at another resolution is loaded
- Faster loading with anti-aliasing

## 1.3
- Frame rate limit for the game and a separate one for the menus
- Saving is no longer slowed down by VSync or the limit

## 1.2
- Anisotropic filtering, anti-aliasing, VSync and shadow texture size in *Options > Video*
- Fixed: the shadow texture size had no effect

## 1.0 - 1.1
- Direct3D 9 renderer for Legends of Aranna
- Resolutions up to 3840x2160 including 4:3, wider view on wide screens
- Interface size slider
