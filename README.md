# Super Cat Bros. (Super Cat Tales) for PSP

A native PSP port of the Android game (1.0.13). The game's own ActionScript is decompiled from **your copy of the APK**, translated to C++ by `tools/transpile.py`, and run on a small Flash/Starling runtime written for the PSP. This source contains no game code or assets: `gen/` and `data/` are created at build time. Don't share `dist/`, it contains the game's data.

## Play
You need a PSP with custom firmware (or PPSSPP), a Windows PC, and your own APK of Super Cat Bros. **1.0.13**. Get the ZIP from [Releases](https://github.com/OnionMastori2/supercat-psp/releases), extract it, run `Install Super Cat PSP.exe` and choose the APK. It can copy the game straight to the Memory Stick. Progress is in `PSP/GAME/SuperCat/save.dat`.

Uptodown sometimes hands out its own store app instead of the game; the installer tells you when that happened.

| Button | In a level | Map and menus |
|---|---|---|
| D-pad / nub | walk (double press and hold: run) | D-pad jumps between buttons, nub moves the pointer |
| Square, L / Cross, R | also left / right | Cross selects, L and R scroll the map |
| Triangle | change cat (on a pink spot) | shop (map) |
| Up | helper button | |
| Start | pause | pause |
| Circle | pause | back |
| Select | picture: sharp / smooth / original size | |

## Build
Linux or WSL with [pspdev](https://github.com/pspdev/pspdev), Java, Python 3 with `miniaudio`, unzip and curl:

    PSPDEV=/path/to/pspdev ./build.sh super-cat-bros-1-0-13.apk

`./build.sh game.apk -DDEVLOG=1` writes frame times and errors to `log.txt` next to the EBOOT.

The result is in `dist/`, which contains the game's data: keep it to yourself. For the installer and the release ZIP, run `installer\\build_installer.bat` on Windows afterwards; the ZIP in `release/` contains no graphics, levels or sound.

## Files
* `installer/` - the Windows installer (`gui.py`, `engine.py`) and release packaging
* `tools/as3parse.py, as2cpp.py, emit.py, transpile.py` - ActionScript 3 to C++; `native.stub` lists the classes written by hand
* `tools/psp_patches.py` - script changes for the PSP; `tools/convert.py` - graphics, levels, text, sound
* `src/rt_core.cpp` objects, strings, incremental garbage collector; `src/rt_star.cpp` display list, tweens, touch, atlases
* `src/plat_psp.cpp` GU, audio, files, main loop; `src/plat_pc.cpp` headless PC build for testing; `src/input.cpp` controls and button labels

## Differences from the phone version
No touch arrows or pause icon in levels; button labels under the remaining corner icons. No ads, store purchases, leaderboards or achievements. Languages: English, French, Italian, German, Spanish, Portuguese (follows the PSP setting).

## License and credits
GPL-3.0, see `LICENSE`. The installer is based on the Xbox preparation tool of [RampageRE](https://github.com/GTTeancum/RampageRE) by GTTeancum. The port was inspired by [subway-surf-psp](https://github.com/champi12/subway-surf-psp). Built with [pspdev](https://github.com/pspdev/pspdev), the [JPEXS](https://github.com/jindrapetrik/jpexs-decompiler) decompiler and [miniaudio](https://github.com/irmen/pyminiaudio).

Unofficial fan project, not affiliated with Neutronized or FDG Entertainment. The license covers this repository only, not the game.
