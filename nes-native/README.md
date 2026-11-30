# NES on a VIDAA TV

The NES emulator Nestopia running as a native program on a rooted Hisense VIDAA TV, with a game list,
saves and a set of picture options.

## Highlights

- **True 4K output.** The picture is drawn by the TV's GPU on a 3840x2160 graphics layer, one layer
  pixel per panel pixel: every NES pixel is an exact 11x9 block, with no scaling blur from the TV.
- **A steady 60 frames a second**, with sound.
- **A game list** read from one zip of your games, with the last games played at the top.
- **Battery saves and save states.**
- **Picture options you can stack:** composite, S-Video or RGB cable looks, nine colour palettes,
  scanline and CRT filters, frame blending for games that flicker on purpose, and hidden edges as on
  a television of the time.
- **Famicom Disk System games**, with your own BIOS.

## What you need

A TV set up as the [main page](../README.md) describes, the program installed
([installer](../installer/README.md)), and your own games in one zip: [GAMES.md](../GAMES.md) says
where it goes. The ready-built program is `prebuilt/nes/nesdfb`.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Does |
|---|---|
| A | NES B |
| B, C | NES A (C is a second A) |
| X, Y | Turbo B, turbo A |
| Z | The console's Select |
| Start | Start |
| Select + Start | Back to the game list; in the list, quit |
| Select + left / right shoulder | Save a state / load it |

Select is the pad's shortcut button (marked Mode on the M30). The game never sees it, which is why the
console's own Select is on Z.

In the list: up and down move one game, left and right a page, the shoulder buttons jump to the previous
or next letter, and B, C or Start plays.

## Picture options

Each is stepped through with Select and a button, and remembered in `settings.txt` in the program's
folder.

| Shortcut | What it changes |
|---|---|
| Select + X | Cable look: off, composite, S-Video, RGB |
| Select + Y | Screen filter: off, scanlines, CRT, CRT with a slot mask |
| Select + Z | Colour palette, nine to choose from |
| Select + C | Frame blending on or off |
| Select + A | Picture edges: sides, top and bottom hidden (the default), sides only, whole picture |
| Select + B | Everything back to its default |

**Why the edges are hidden by default.** Games that scroll in two directions, such as Super Mario
Bros. 3, show flickering blocks at the edge they scroll towards. That is the console, not the
emulator: televisions of the time hid the picture's outer edges, and the games were made with that in
mind. The outer 8 pixels are painted black, as that overscan did; the picture keeps its size and
place. A sliver can still show in games whose edge faults are wider.

## Good to know

- The top-left corner of Super Mario Bros. 3's status bar flickers. Two unrelated emulators agree on
  it, so it appears to be what the game does; see [TECH.md](TECH.md).
- Battery saves, save states and Disk System games have not been checked since the move to the
  current emulator.
- Tested on one TV with one controller.

## More

[TECH.md](TECH.md): how it is built, how the picture is laid out, and measurements.
