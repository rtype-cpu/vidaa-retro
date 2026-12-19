# Doom on a VIDAA TV (PrBoom)

The classic Doom engine PrBoom running as a native program on a rooted Hisense VIDAA TV, from your own
game files. For Doom drawn by the GPU, with mods and modern features, see
[gzdoom/](../gzdoom/README.md).

## Highlights

- **High resolution, classic look.** The game draws its picture at up to 2132x1000 in widescreen, far
  above the original 320x200, and it is shown on the TV's 3840x2160 graphics layer.
- **60 frames a second**, with sound effects and music.
- **Widescreen or 4:3**, from the game's own options menu.
- **Uses all four processor cores** for drawing.
- Plays Doom, Doom II, Final Doom and Freedoom.

## What you need

A TV set up as the [main page](../README.md) describes, the program installed
([installer](../installer/README.md)), and your own game file: [GAMES.md](../GAMES.md) says where it
goes. The ready-built program is `prebuilt/doom/doomdfb`, with `prboom.wad` (PrBoom's own data, which
must sit beside your game file).

On alvidaa's Lane 4 launcher, use the package in [lane4/](../lane4/README.md) instead of the installer. Your
game file and saves are in other folders there.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Does |
|---|---|
| A | Fire |
| B | Use |
| C | Run |
| X / Y | Previous / next weapon |
| Z | Map |
| Shoulders | Strafe |
| Start | Menu |
| Select + Start | Quit |

In menus A, B and Y choose; C and X go back.

## Settings

`game.txt` in the program's folder is optional and has three lines:

| Line | What | Default on the test TV |
|---|---|---|
| 1 | The game file | `doom.wad` |
| 2 | The picture size the game draws | `1600x1000` |
| 3 | Drawing threads: `OFF`, `2` or `4` | `4` |

The picture always fills the screen's height: 4:3, or the full width with the game's own 16:9 option
(Options, aspect). A small picture is enlarged with hard edges; one of 800 lines or more is blended.

**Keep the picture size modest if you use 16:9.** The 16:9 option makes the game draw a third more
pixels: 1600x1000 becomes 2132x1000 and holds 60 frames a second, but 1920x1200 becomes 2560x1200,
which dropped to 52 with stuttering music. At 4:3, 1920x1200 holds 60.

## Good to know

- The scanline and CRT filters of the other systems are not used for Doom.
- One frame of about 30 ms remains at the start of each screen "melt" between scenes.
- Tested on one TV with Ultimate Doom and Doom II.

## More

[TECH.md](TECH.md): speed at each picture size, how it is built, and the two changes that made it
run smoothly.
