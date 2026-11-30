# Will it run on my TV?

Two small tools to find out, before installing anything else. Everything in this repository was built
on one television, so on any other model start here.

| Step | Tool | Shows on screen? | What it tells you |
|---|---|---|---|
| 1 | `tvcheck.sh` | No | Whether the TV is the right kind of system at all: processor, the kind of programs it runs, C library, screen, GPU and sound libraries, memory, `/APPS`, controllers |
| 2 | `tvbench probe` | No | Whether those libraries really load, whether the sound output opens, and how fast the processor is. Writes the report file |
| 3 | `tvbench` | Yes | A first screen listing what the TV has, then, after a button press, about a minute of tests with scores next to the reference TV and a guess at which systems will run well |

Stop at the first step that says STOP. Each step is only worth running if the one before it passed.

## Running them

The easy way is `python installer/install.py --check-only`: it copies both tools to
`/APPS/vidaa-retro` on the TV, runs the first two steps and shows what they print. By hand, copy
`tvcheck.sh` and `prebuilt/tvcheck/tvbench` to a folder under `/APPS` on the TV, `/APPS/tvcheck` in
this example (the installer's `--put` does that; the TV has no `scp`), then over SSH:

```sh
cd /APPS/tvcheck
sh tvcheck.sh

chmod 755 tvbench
pid=$(grep -l "^SystemUI" /proc/[0-9]*/comm | head -1 | sed 's#/proc/##; s#/comm##')
export LD_LIBRARY_PATH=$(sed 's/\x00/\n/g' /proc/$pid/environ | grep '^LD_LIBRARY_PATH=' | sed 's/^[^=]*=//')
./tvbench probe
./tvbench
```

When `tvbench` ends, the TV's own screen comes back.

## The remote while `tvbench` is on screen

The program takes the TV's remote for itself, so that the TV does not also act on every press behind
it. The first screen says so. Three things to know:

- **OK** (or any controller button) starts the tests. **Back** leaves.
- **Pressing Back five times within 3 seconds always closes it**, even if the program has stopped
  answering: that is done by the screen driver, not by the program. Holding Back for 3 seconds does the
  same on remotes that report a held button (the reference TV's infrared remote does not).
- If the remote ever seems dead, that is the way out. Failing that, end the program over SSH.

## Reading `tvcheck.sh`

It only reads files; it changes nothing. Each line starts with:

- `ok`: the same as on the reference TV.
- `DIFF`: different. It may still work, or it may need a rebuild or a change to the programs.
- `STOP`: the ready-built programs cannot run on this TV as they are. The line says why, for example
  a 64-bit-only system, an older C library, or a screen that is not DirectFB 1.4.

## What `tvbench` shows and measures

| The first screen | The results page |
|---|---|
| ![The first screen on the reference TV](pictures/first-screen.png) | ![The results page on the reference TV](pictures/results.png) |
| ![The first screen with the GPU switched off](pictures/first-screen-no-gpu.png) | ![The results page with the GPU switched off](pictures/results-no-gpu.png) |

Top row: the reference TV. Bottom row: the same TV with its GPU switched off by a test switch, which is
what a TV with an unsupported GPU would show. The pictures were saved by `tvbench shots`; saving them
is what made the "longest wait" in the Steady 60 line longer than the usual 17 to 18 ms.

**First screen, "This TV".** One line for each thing the programs depend on, marked ok, DIFF or STOP:
the chip, processor, memory, system and C library, the screen library, the GPU driver, sound, storage
under `/APPS`, security, whether the Home-tile launcher is installed, the graphics layer, the GPU's
name, its OpenGL ES version and the features the programs use, and the controller. It waits there for a
button (`tvbench auto` does not wait).

| Stage | What happens on screen | Result |
|---|---|---|
| 1 and 2, Processor | A progress bar while one core, then all cores, do arithmetic of the kind emulators do | Work units a second |
| 3, GPU fill rate | The whole screen painted over and over with see-through colour layers | Million pixels a second |
| 4, Sprites | Bouncing balls, more each second, until 60 frames a second is lost | How many were held at 60 |
| 5, Steady 60 | A bar crossing the screen once a second | Frames a second and the longest wait between two frames |
| Results | A page with every score as a percentage of the reference TV, and a line for each system | "should be fine", "borderline" or "probably too slow" |

Scores on the reference TV (Hisense 100U7SAU, firmware V02.09.50U.Q0311, 1920x1080 layer):

| | |
|---|---|
| Processor, one core | about 2530 units a second |
| Processor, four cores | about 8000 units a second |
| GPU fill | about 1300 million pixels a second |
| Sprites held at 60 | about 4750 |
| Steady 60 | 60.1 frames a second, longest wait 17 to 18 ms |

## The report: `tvbench-report.txt`

Every run of `tvbench`, `probe` included, writes this file in the folder it was started from. It is the
thing to send to anyone trying to make these programs work on another TV. It holds:

- the same ok / DIFF / STOP lines as the first screen, and the scores if the tests ran;
- the processor's details, the kernel version, memory;
- sound cards and input devices;
- the device files under `/dev`;
- every graphics and sound library found on the TV's library path (DirectFB, EGL, OpenGL ES, Mali,
  ALSA, DRM, Wayland, Vulkan and a few more), which says what kind of screen and GPU software the TV has;
- the GPU's name, driver version and full list of OpenGL ES extensions, or the exact error if the GPU
  could not be used.

It holds **no network addresses, serial numbers or account details**: the processor's serial line and
the input devices' address lines are left out. Read it before sending it anyway.

## If the TV's GPU cannot be used

`tvbench` then tries to draw without it: the processor draws each screen and the screen driver copies
it into a window. If that works you still get the first screen (with "GPU: NOT USABLE" and the reason)
and the processor tests; the GPU tests are skipped and the results page says so. On the reference TV,
with its GPU switched off by a test switch, this ran at about 44 frames a second.

What it means for the programs:

- GZDoom and Dreamcast/Naomi need the GPU and cannot run without it.
- NES, Super Nintendo, PlayStation and Doom (PrBoom) are marked "no GPU needed, untested". They do not
  depend on the GPU: their host program can draw with the processor instead. That way is rarely
  exercised, and it is slower (showing each frame cost about 10 ms that way
  against under 1 ms through the GPU, and there are no CRT filters), so expect lower speed.
- Processor scores taken this way read low, because the processor is also drawing the screen.

Drawing without the GPU depends on a private detail of one firmware version (see sdl2-vidaa's notes).
On other firmware the driver is expected to refuse it, and then nothing can be shown at all: `tvbench`
prints what it found, gives both errors, and saves the report. Either way the report is where the work
of adding support for that TV's GPU would start.

A safe first run on an unknown TV, which does everything except show the window:

```sh
SDL_VIDAA_NO_GPU=1 SDL_VIDAA_SOFT_HIDDEN=1 ./tvbench auto
```

## How far to trust it

- **The checks are facts; the estimates are guesses.** The lines for each system compare your scores
  with thresholds chosen from one TV's results. Nobody has yet run this on a second model, so there is
  nothing to confirm them against. Treat "should be fine" as "worth trying".
- **The sprite test leans on the processor as well as the GPU**, because the program has to prepare
  every sprite each frame.
- **`tvbench` has only ever been run on the reference TV.** On another model the on-screen test is the
  first time the screen code meets that TV. It uses the 1920x1080 layer as it finds it and does not
  change the layer's size, which is the gentlest thing these programs do, but a freeze or a restart of
  the TV cannot be ruled out. `tvbench 4k` switches the layer to 3840x2160 and is riskier: try it only
  after the plain test has worked. It runs without trouble on the reference TV; its sprite score is
  judged against that TV's own 4K result (950), because four times the pixels are drawn.
- It does not test games, saves or the Home-screen launcher.

## Other ways to start it

| | |
|---|---|
| `tvbench auto` | Does not wait for a button on the first screen (for scripts) |
| `tvbench shots` | Also saves a picture of every screen as `tvbench-shot-N.bmp` in the folder it was started from |
| `tvbench stuck` | A test of the way out: the program ignores every button, so only Back five times closes it |
| `SDL_VIDAA_NO_GPU=1 ./tvbench` | Behaves as on a TV whose GPU cannot be used: drawn by the processor, GPU tests skipped |

## Building

```sh
python build_tvbench.py <sdl2-vidaa folder> <zig executable>
```

`tvbench.c` is an ordinary SDL2 program on [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa)
(build that first); it draws with SDL's 2D renderer and the project's bitmap font.
