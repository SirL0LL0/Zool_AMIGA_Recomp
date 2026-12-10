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

**No game files are included.** You need your own copy of the game (see [Supported versions](#supported-versions)).
Download the latest build from [Releases](https://github.com/SirL0LL0/Zool_AMIGA_Recomp/releases).

## Supported versions

The launcher and the executable recognise the files by their CRC32. Only these dumps are supported.

### AGA (A1200), two floppy disks, IPF (SPS / CAPS)

Either pair works (same tracks, different IPF releases):

| File | Size | CRC32 | SHA1 |
|---|---|---|---|
| `Zool_Disk1.ipf` (SPS release 81) | 1003013 | `8906A485` | `608d9b3f36e9f2ccd7509baf2516eede584c247d` |
| `Zool_Disk2.ipf` (SPS release 81) | 1002507 | `2163A949` | `5451de0a95a02dce6bea996fd54d198d9588adee` |
| `Zool_AGA_Disk1.ipf` (SPS release 83) | 1003445 | `4F08C516` | `6abe7b67a7923ee129f574be1bb34ab5546c207a` |
| `Zool_AGA_Disk2.ipf` (SPS release 83) | 1002939 | `62341012` | `d5c7ce0b3e3f1991d90afc52afbaad41c7ca0af8` |

### ECS (A500), two floppy disks, ADF

| File | Size | CRC32 | SHA1 |
|---|---|---|---|
| `Zool 1 (Gremlin) A.adf` | 901120 | `89E1A295` | `2c3182fb8482658bbd99c82fef6bdb645182515c` |
| `Zool 1 (Gremlin) B.adf` | 901120 | `ED07F32A` | `2b92571879d02f7e1042444fc50c376e91e20859` |

### CD32, European CD (Redump), CUE + BIN

The CD is recognised from the `.cue` file; a different `.cue` also works if track 1 contains the same game
executable (`zool`, CRC32 `41398958`). The audio tracks hold the music.

| File | Size | CRC32 | SHA1 |
|---|---|---|---|
| `Zool - Ninja of the Nth Dimension (Europe).cue` | 1419 | `CC517093` | `8ab4888a314735ef8bd718f53cfd7f27a979c126` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 01).bin` | 127720656 | `039AEABB` | `858754ab02e4148ed6907a832ff07cb0cfccdaae` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 02).bin` | 40967136 | `C2492899` | `5030fe0ba16b1117ba192e0193736f996faa3d41` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 03).bin` | 37697856 | `9CDFAE8A` | `b5c3ec902753a06d73279695324a69f3a712996c` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 04).bin` | 41275248 | `F9A06B59` | `a7d9ad16d216610b1fb430fd01de4b0ace81fc2e` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 05).bin` | 28372176 | `D0EDEECB` | `3e99ded04ad6852d64b83da7280c38760dd0604d` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 06).bin` | 44212896 | `CC0CDFB5` | `163ac63cb56f22bc7eae900a3b60d5d89b5df289` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 07).bin` | 29945664 | `DC1A8714` | `50ca3b134c7b7f5ad0b82dd7be422bf60414373b` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 08).bin` | 46863600 | `F210CF19` | `eda7697aa1952acc171831dde142dc5769e8f38b` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 09).bin` | 13907376 | `04BA2D33` | `92adaa5b99c44d11ea54e0b6221d107c6bad7c31` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 10).bin` | 42136080 | `461A6954` | `5ad52f3826e7186e0caee6ec200f33486d0467cc` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 11).bin` | 44295216 | `274C6961` | `6a5b26a226de701850a8fe1f52643842de8a99fd` |
| `Zool - Ninja of the Nth Dimension (Europe) (Track 12).bin` | 39127872 | `A74DB884` | `99a420347ce59363641bb5392ac91f4b973a7633` |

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

clang (mingw target), CMake + Ninja, Python 3, the SDL2 development package (`-DZOOL_SDL2_DIR=...` or the
`SDL2_DIR` environment variable). The recompiler needs the game's memory images, made from your own disks:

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
