# Zool_AMIGA_Recomp

Static recompilation of **Zool** (Amiga, Gremlin Graphics 1992) to a native Windows program, with the Amiga
custom chips reimplemented in C and a **real 16:9 mode**: the level is wider at the sides, with real enemies and
scenery there, not stretched pixels.

One executable runs all three Amiga versions of the game, recognised from the file you give it:

| Version | Files | Notes |
|---|---|---|
| **AGA** (A1200) | the two floppy disks as `.ipf` | the main target |
| **ECS** (A500) | the two floppy disks as `.adf` | |
| **CD32** | the European CD as `.cue` + `.bin` tracks | music from the CD audio tracks, CDXL intro |

**No game files are included.** You need your own copy of the game.
Download the latest build from [Releases](https://github.com/SirL0LL0/Zool_AMIGA_Recomp/releases).

## Features

- **Native PC program**: the 68000 code of the game is recompiled to C; Agnus/Alice, Denise/Lisa (bitplanes,
  dual playfield, AGA palette, sprites), copper, blitter, Paula and the CIAs are reimplemented in the runner.
  For the CD32 version a small AmigaOS (exec, dos, lowlevel, graphics, nonvolatile, cd.device) is provided.
- **The disks are read directly**: IPF (AGA), ADF (ECS) and CUE/BIN (CD32), with no conversion step.
- **Widescreen 16:9** (416 pixels instead of 320) in all three versions, switchable in the launcher or in the
  in-game menu while playing: 4:3, 16:9 or **adaptive** (16:9 on a wide monitor, 4:3 on a 4:3 one).
- **50 fps enemies**: the game scrolls at 50 frames per second but draws the enemies at 25; they can be drawn
  at 50 too (option, on by default).
- **Jump button**: jump on a gamepad button instead of up, with the original jump heights; up on the d-pad
  then only climbs and aims (in the bonus level it still moves the ship).
- **Music and sound effects together** (AGA and ECS): the original game plays either music or effects; here the
  chosen tune plays alongside the effects.
- **High scores saved** (AGA and ECS; the CD32 version saves them itself).
- **Save states** (F5 / F9, slots 1-9) during play.
- **Cheats** (launcher Mods section and in-game menu): infinite energy, lives and time, start from any world,
  skip to the next area.
- **Launcher** (recomp-ui): version choice, screen format, screen model (sharp pixels, Commodore 1084S, CRT,
  scanlines, Lola Retro 1084S), pixel shape, window scale, vsync, key and gamepad remapping.

## Controls

Keyboard and gamepad, remappable in the launcher. Esc, Pause or the gamepad Start/Guide button open the in-game
menu. Space or the gamepad Select button open the options on the title screen.

## Requirements

64-bit Windows 10/11 with OpenGL 3.3.

## Building

clang (mingw target), CMake + Ninja, Python 3, SDL2. The recompiler needs the game's memory images, made from
your own disks:

```
git clone --recursive https://github.com/SirL0LL0/Zool_AMIGA_Recomp
python tools/zool_disco.py Dischi_Originali build/dischi
python game/prepara_immagine.py
cmake -S . -B build/cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake
```

`Dischi_Originali/` holds your disk images (never committed). When the ADF and the CUE are there too, CMake
builds the ECS and CD32 images itself (`tools/ecs_immagine`, `tools/cd32_immagine`); without them the executable
contains only the versions it could build.

Submodules: `external/m68k-recomp-core`, `external/recomp-ui` (branch `amiga`), `external/musashi`.

## Notes

The developer notes (`CLAUDE.md`, `documentazione/analisi.md`) and the source comments are in Italian.

## Credits

Zool is © Gremlin Graphics 1992. This project contains no game data.
Built with m68k-recomp-core, recomp-ui and Musashi (Karl Stenerud); Lola Retro 1084S shader by Zoki (MIT).
