# Dreamcast and Naomi arcade on a VIDAA TV

The Dreamcast and Naomi emulator Flycast running as a native program on a rooted Hisense VIDAA TV,
drawn by the TV's own GPU.

## Highlights

- **A Dreamcast on the TV itself**, with nothing plugged in but a controller: 3D games drawn by the
  TV's Mali GPU.
- **True 4K output.** The picture goes to the TV's 3840x2160 graphics layer, one layer pixel per panel
  pixel, at 4:3.
- **Naomi arcade games too**, in the same game list as the discs, with a six-button arcade layout.
- **Close to full speed** in the one game measured: Marvel vs. Capcom 2 ran at 55 to 60 frames a
  second, as a Dreamcast disc and as a Naomi arcade set.
- **Memory card saves.**

## What you need

A TV set up as the [main page](../README.md) describes, the program installed
([installer](../installer/README.md)), your own Dreamcast BIOS (and Naomi BIOS for arcade sets) and
your own games: [GAMES.md](../GAMES.md) says where they go. The ready-built program is in
`prebuilt/dreamcast/`.

Arcade sets must keep their original MAME file names (`mvsc2.zip`), because the emulator identifies a
game by its name.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Dreamcast | Naomi arcade |
|---|---|---|
| A, B | A, B | Buttons 4, 5 |
| X, Y | X, Y | Buttons 1, 2 |
| Z, left shoulder | Left trigger | Z is button 3; the shoulder does nothing |
| C, right shoulder | Right trigger | C is button 6; the shoulder does nothing |
| Start | Start | Start |
| Select + Start | Back to the game list; in the list, quit | The same |

Arcade games are set to free play, so there is no coin button.

In the list: up and down move one game, left and right a page, and A, B or Start plays. Arcade sets
are marked `[arcade]`.

## Good to know

- **Do not hold buttons while an arcade game starts.** Presses in the first seconds open the Naomi
  system's test menu, and it then restarts in a loop.
- The game is drawn at 640x480 and scaled smoothly to the full height. Drawing the game itself at a
  higher resolution is too slow on this TV, and there is no scanline or CRT filter for this system.
- Short dips and sound gaps come at what are probably loading screens.
- The M30 has no analogue stick or analogue triggers; games that need them were not tried.
- One Dreamcast disc (GDI) and one Naomi set were tested, on one TV.

## More

[TECH.md](TECH.md): speed measurements, how it is built, and what had to be worked out.
