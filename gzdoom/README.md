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
- **On the TV's 4K graphics layer** (3840x2160, one layer pixel per panel pixel), with the scene
  drawn at 2560x1440 by default.
- **A steady 60 frames a second** at that setting on the test TV, with room to spare: it can draw
  about 77.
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

On alvidaa's Lane 4 launcher, use the package in [lane4/](../lane4/README.md) instead of the installer. Your
game file and saves are in other folders there.

## Controls

On the 8BitDo M30. For another pad, run [Controller setup](../padsetup/README.md) first.

| Button | Does |
|---|---|
| Direction pad | Walk and turn |
| A | Fire |
| B | Use; in menus, back |
| C | Run |
| X / Y | Previous / next weapon |
| Z | Map |
| Shoulders | Strafe |
| Start | Menu |
| Select + Start | Quit |

**Saving:** choose a slot with A. A name (map, date and time) is filled in, and A again saves. B cancels.

**The TV's remote:** arrows move, OK chooses, Back goes back. While the game runs the remote belongs
to it and the TV does not react to it. **If the game ever stops answering, press Back five times
within 3 seconds:** that always closes it.

## Settings

In the game's own menus (Options, Display Options):

- **Vertical Sync:** on, the default, holds the game to 60 frames a second, which is all the TV shows.
  Off lets it run as fast as it can; the TV still shows 60 of them.
- **Rendering API:** all three choices give the same renderer in this build, the only one the TV's GPU
  can run.
- **Gamma, contrast, brightness and saturation:** left at their defaults they cost nothing. Moved,
  they are worked out for every pixel of the screen, which took the default setting from about 77
  frames a second to 50.

**The scene's size** is GZDoom's Scale Factor (Options, Set video mode; the setting `vid_scalefactor`).
Here it starts at two thirds, which on the 3840x2160 layer is 2560x1440. 1 draws the scene at the
full 3840x2160, which is sharper and did not hold 60 on the test TV (38 to 48 in play). The menu's
slider moves in quarters, so to come back to two thirds type `vid_scalefactor 0.666667` in the
console. A TV that had an earlier build keeps the Scale Factor it saved then, which was 1: set it to
two thirds the same way.

Settings are kept between runs. Screenshots (the `screenshot` console command) are saved under
`.config/gzdoom/screenshots` in the program's folder.

Set before starting the program, for those starting it by hand:

| Setting | Effect |
|---|---|
| `SDL_VIDAA_MODE=1080` | Use the 1920x1080 layer, which the TV scales up, instead of 3840x2160. Set the Scale Factor to 1 with it |
| `TV_GZ_HOME=<folder>` | Where settings and saves are kept (default `/APPS/gzdoom`) |
| `SDL_VIDEODRIVER=dummy` | Start with no screen: loads everything, then stops at "Could not create OpenGL window". A safe first test |
| `SDL_VIDAA_STATS=1` | Print the frame rate and the longest wait between frames every 300 frames |

## Frame rates

On the test TV with Vertical Sync off, standing at the start of Doom episode 1 map 5:

| Screen layer | Scene drawn at | Frames a second |
|---|---|---|
| 3840x2160 (default) | 2560x1440 (default) | 77 |
| 3840x2160 | 3840x2160 | 48 |
| 3840x2160 | 1920x1080 | 98 |
| 3840x2160 | 1280x720 | 112 |
| 1920x1080 | 1920x1080 | about 120 |

In play with Vertical Sync on, the default held 60 (59.6 to 60.0 in every stretch measured), and
the full 3840x2160 scene ran at 38 to 48. Both were short sessions of under a minute. Turning on
the spot costs more than standing still: on the 1080p layer an earlier build measured 82 to 88
that way. [TECH.md](TECH.md) says what limits each, and what was changed to get here.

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
