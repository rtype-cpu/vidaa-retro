# NES: technical notes

For people who want to rebuild the NES program or change it. To use it, see [README.md](README.md).

## What it is made of

The program is the shared host of this repository (`native-host/host.c`) built with `-DHOST_SNES
-DHOST_NES` and linked with Nestopia's libretro core. It is the Super Nintendo program with a
different emulator, games zip and button layout. The host owns the screen, sound, controller, filters
and game list; [NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md) describes how.

What the host does specially for this emulator (behind `HOST_NES` in `native-host/snes_part.h` and
`make_host.py`):

- the games zip is `nes.zip`, and translations are named in the list;
- Nestopia only produces 32-bit pictures, which the host turns into its own 16-bit kind;
- `system/NstDatabase.xml`, from the Nestopia source, helps identify cartridges;
- Famicom Disk System games (`.fds`) need `system/disksys.rom`;
- FCEUmm (the alternative build below) only takes a game from memory through libretro's "extended
  game info" request, so the host answers that.

## Picture

- The NES picture is 256x240. On the 3840x2160 layer every line is 9 screen lines high and the picture
  2816 wide: 11 screen pixels to a game pixel, the nearest whole multiple to a 4:3 shape.
- With a cable look on, Nestopia's NTSC filter makes the picture 602 wide; the host shows it 3010 wide
  (5 screen pixels each), or 2880 wide with a CRT filter on.

| Option | `settings.txt` | Done by |
|---|---|---|
| Cable look | `ntsc=0..3` | Nestopia's NTSC filter (Shay Green's), on the processor |
| Screen filter | `scanlines=0..3` | A GPU program in the host |
| Palette | `palette=0..8`: cxa2025as, royaltea, consumer, canonical, pvm-style-d93-fbx, smoothv2-fbx, composite-direct-fbx, nes-classic-fbx-fs, rgb | Nestopia |
| Frame blending | `blend=` | The host: each frame averaged with the one before |
| Edges | `edges=2..0` | The host: the outer 8 pixels, and the outer 8 lines, painted black |

The slot-mask CRT filter is a second GPU program in the shared host, so the other systems built on the
host have it too. If the GPU cannot build it, the plain CRT filter is used and the log says so.

## Measurements on the test TV

| | |
|---|---|
| Speed | 60.1 frames a second, no sound gaps (Super Mario Bros. 3) |
| Emulator's work per frame | about 3.2 ms; about 4.7 ms with a cable look |
| GPU time per 4K frame | about 7 ms without the CRT filter |
| All picture options on together | still 60.1 a second |

The slot-mask filter's GPU time was not measured. Logs are in `results/`.

## The status bar corner in Super Mario Bros. 3

The top-left corner of the status bar's black box flickers between frames. The host can save the
emulator's own next 12 frames (signal `USR1`), and those show the fault in the emulator's output, not
in the display: on line 194, pixels 8 to 15 change colour from frame to frame. That is where the game
switches from the playfield to the status bar part-way down the screen.

It happens with FCEUmm, which draws a line at a time, and equally with Nestopia, which times the
picture pixel by pixel. Two unrelated emulators agreeing on the place suggests the game itself does
it. It was not compared with a real console. It lies outside the 8 hidden pixels, so the edges option
does not cover it. Captured frames are in `results/`.

## Building

| File | What |
|---|---|
| `build_nes.py` | Builds `nesdfb` with Zig; the file list is read from Nestopia's own `libretro/Makefile.common`. `python build_nes.py core` compiles the emulator only |
| `build_nes_fceumm.py` | An alternative build on FCEUmm. Save states from one emulator do not load in the other |
| `make_games_zip.py` | Makes a games zip from one particular collection archive; see [GAMES.md](../GAMES.md) before using it |

The emulator's source is not included: clone Nestopia's libretro port into `vendor/nestopia` at commit
`349bc90` (see [SOURCES.md](../SOURCES.md) and [THIRD-PARTY.md](../THIRD-PARTY.md)).
