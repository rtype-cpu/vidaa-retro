# Super Nintendo on a VIDAA TV

The Super Nintendo emulator Snes9x running as a native program on a rooted Hisense VIDAA TV, with a
game list, saves and screen filters.

## Highlights

- **True 4K output.** The picture is drawn by the TV's GPU on a 3840x2160 graphics layer, one layer
  pixel per panel pixel, with every game line an exact number of screen lines high.
- **A steady 60 frames a second**, with sound.
- **A game list** read from one zip of your games, with the last eight games played at the top.
- **Battery saves**, written when they change, and **one save state per game**.
- **Scanline and CRT filters** drawn by the GPU.

## What you need

A TV set up as the [main page](../README.md) describes, the program installed
([installer](../installer/README.md)), and your own games in one zip: [GAMES.md](../GAMES.md) says
where it goes. The ready-built program is `prebuilt/snes/snesdfb`.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Does |
|---|---|
| A | SNES Y |
| B | SNES B |
| C | SNES A |
| X | SNES L |
| Y | SNES X |
| Z | The console's Select |
| Left / right shoulder | SNES L / R |
| Start | Start |
| Select + Start | Back to the game list; in the list, quit |
| Select + Y | Screen filter: off, scanlines, CRT, CRT with a slot mask |
| Select + left / right shoulder | Save a state / load it |

Select is the pad's shortcut button (marked Mode on the M30). The game never sees it: when it was also
the console's Select, leaving a game sent Select and Start to the game, which in Super Mario World
leaves the level. So the console's own Select is on Z.

In the list: up and down move one game, left and right a page, the shoulder buttons jump to the previous
or next letter, and B, C or Start plays.

## Good to know

- Tested on one TV with one controller.

## For builders

The program is the shared host (`native-host/host.c`) built with `-DHOST_SNES` and linked with
Snes9x's libretro core; `build_snes.py` builds it with Zig (`python build_snes.py core` compiles the
emulator only). Games are read from the zip into memory when chosen, with miniz. On the test TV Super
Mario World ran at 60.1 frames a second with 2.9 ms of emulator work a frame. The emulator's source is
not included: see [SOURCES.md](../SOURCES.md). How the host gets the screen, sound and controller is
in [NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md).
