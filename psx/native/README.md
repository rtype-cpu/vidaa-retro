# PlayStation on a VIDAA TV

The PlayStation emulator PCSX-ReARMed running as a native program on a rooted Hisense VIDAA TV, with a
game list, memory cards and screen filters.

## Highlights

- **True 4K output.** The picture is drawn by the TV's GPU on a 3840x2160 graphics layer, one layer
  pixel per panel pixel. A 240-line game gets exactly 9 screen lines to each game line, at 4:3, with
  no stretching by the TV.
- **Full speed** with room to spare: measured on the 1080p layer, the whole program used about a
  quarter of one of the TV's four processor cores.
- **Responsive controls.** Each picture is handed to the screen the moment the emulator finishes it,
  before the frame's sound is written, which puts it on screen about 14 ms sooner.
- **A game list** of everything in the games folder.
- **Memory cards**, one file per game.
- **Scanline and CRT filters** drawn by the GPU: a CRT filter with an aperture-grille mask, and one
  with a slot mask.

## What you need

A TV set up as the [main page](../../README.md) describes, the program installed
([installer](../../installer/README.md)), your own PlayStation BIOS and your own disc images:
[GAMES.md](../../GAMES.md) says where they go. The ready-built program is `prebuilt/psx/psxlist`.

Disc images: `.chd` is the format that was tested. `.cue` with its `.bin`, `.pbp` and `.m3u` are
accepted by the emulator but were not tried.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../../padsetup/README.md) first.

| Button | Does |
|---|---|
| A | Square |
| B | Cross |
| C | Circle |
| Y | Triangle |
| X / Z | L2 / R2 |
| Left / right shoulder | L1 / R1 |
| Start | Start |
| Select | Select, and the shortcut button |
| Select + Start | Back to the game list; in the list, quit |
| Select + Y | Screen filter: off, scanlines, CRT, CRT with a slot mask |

In the list: up and down move one game, left and right a page, and A, B or Start plays.

## Good to know

- There are no analogue sticks on the M30, so games that need them were not tried.
- Tested on one TV with one controller.

## For builders

`psxlist` is the shared host (`native-host/host.c`, which grew out of this folder's `psxdfb.c`) built
with the game list and linked with PCSX-ReARMed: `python build_native.py list`. The emulator's ARM
recompiler and NEON GPU are used. Its hand-written assembly overwrites registers that C code relies
on, so the host wraps each emulated frame to protect them. `benchmark.c` is an off-screen speed test.
The emulator's source is not included: see [SOURCES.md](../../SOURCES.md). How the host gets the
screen, sound and controller, and how the picture path was made fast, is in
[NATIVE-APP-GUIDE.md](../../NATIVE-APP-GUIDE.md).
