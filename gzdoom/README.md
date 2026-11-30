# GZDoom on a VIDAA TV

GZDoom 4.14.2, the GPU-drawn Doom engine, running as a native program on a rooted Hisense VIDAA TV. It
plays Doom, Doom II and the other games and mods GZDoom supports, from your own game files.

![GZDoom on the test TV, playing Freedoom](pictures/freedoom.png)

*Saved on the test TV by the game's own screenshot command. The game shown is
[Freedoom](https://freedoom.github.io/), © the contributors to the Freedoom project.*

## Highlights

- **A real program, not a web app.** VIDAA apps are normally web pages in the TV's browser. This is
  GZDoom itself, compiled for the TV and started directly, so nothing sits between the game and the
  hardware.
- **Drawn by the TV's GPU**, through GZDoom's OpenGL ES renderer and the Mali driver already on the TV.
- **Fast and responsive.** It can draw 85 to 120 frames a second at 1920x1080 on the test TV, and is
  held to a steady 60 by default.
- **It can use the TV's 4K graphics layer** (3840x2160, one layer pixel per panel pixel). That is an
  option, not the default, because 1080p is much faster for a 3D game on this GPU.
- **Controller and remote.** The game controller plays the game; the TV's remote works in the menus.
- **Sound effects and music.**
- **Built on an SDL2 port anyone can reuse**: [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa).
  GZDoom is the first program built on it.

## What you need

A TV set up as the [main page](../README.md) describes, the program installed
([installer](../installer/README.md)), and **your own game file (a WAD), which GZDoom will not start
without**. It is the same file the other Doom program uses, `/APPS/doom/doom.wad`:
[GAMES.md](../GAMES.md) has the details. The ready-built program is in `prebuilt/gzdoom/`.
The free [Freedoom](https://freedoom.github.io/) game files work as well.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Does |
|---|---|
| Direction pad | Walk and turn |
| A | Fire |
| B | Use |
| C | Run |
| X / Y | Previous / next weapon |
| Z | Map |
| Shoulders | Strafe |
| Start | Menu |
| Select + Start | Quit |

**The TV's remote:** arrows move, OK chooses, Back goes back. While the game runs the remote belongs
to it and the TV does not react to it. **If the game ever stops answering, press Back five times
within 3 seconds:** that always closes it.

## Settings

In the game's own menus (Options, Display Options):

- **Vertical Sync:** on, the default, holds the game to 60 frames a second, which is all the TV shows.
  Off lets it run as fast as it can; the TV still shows 60 of them.
- **Rendering API:** all three choices give the same renderer in this build, the only one the TV's GPU
  can run.

Settings are kept between runs. Screenshots (the `screenshot` console command) are saved under
`.config/gzdoom/screenshots` in the program's folder.

Set before starting the program, for those starting it by hand:

| Setting | Effect |
|---|---|
| `SDL_VIDAA_MODE=2160` | Use the 3840x2160 layer instead of 1920x1080 |
| `TV_GZ_HOME=<folder>` | Where settings and saves are kept (default `/APPS/gzdoom`) |
| `SDL_VIDEODRIVER=dummy` | Start with no screen: loads everything, then stops at "Could not create OpenGL window". A safe first test |
| `SDL_VIDAA_STATS=1` | Print the frame rate and the longest wait between frames every 300 frames |

## Frame rates

On the test TV with Vertical Sync off, on Doom episode 1 map 5, turning on the spot:

| Screen layer | Scene drawn at | Frames a second |
|---|---|---|
| 1920x1080 (default) | 1920x1080 | 82 to 88 |
| 1920x1080 (default) | 1280x720 | 80 to 89 |
| 3840x2160 | 3840x2160 | 31 |
| 3840x2160 | 2560x1440 | 41 to 43 |
| 3840x2160 | 1920x1080 | 46 to 49 |
| 3840x2160 | 1280x720 and 960x540 | 51 to 52 |

Title screen and menus on the 1080p layer: about 118. These were measured early in the port, with
the first screen driver, and have not been repeated; the 4K figures in particular may be lower than
what it does today. [TECH.md](TECH.md) says what limited each.

## Good to know

- **60 frames a second is the most the TV shows.** Programs draw into the TV's graphics layer, which
  is refreshed at 60 whatever the panel can do. No tearing was seen with Vertical Sync on or off.
- **Music uses GZDoom's built-in FM synthesizer**; FluidSynth is left out.
- **No film playback** in games that use VP8 video (it fails cleanly).
- **This is a 32-bit build.** GZDoom's authors support only 64-bit and warn of visual glitches on
  32-bit; none were seen in play.
- GZDoom does not play the original games' recorded demos, so the title screen does not start one.
- Saved games were not tested. Not every controller button has been checked against the table above;
  moving, turning, firing and quitting have.
- Tested on one TV, with Ultimate Doom and Freedoom.

## More

[TECH.md](TECH.md): how it is built, what limits its speed, and details of the port.
