# Building native programs for a VIDAA TV: what works and how

The method that came out of getting emulators and games running natively on one Hisense VIDAA TV (a
100U7SAU, firmware V02.09.50U.Q0311), written so that the next native program can start from it and
not rediscover it. Everything here was proven on that TV unless marked otherwise, and nothing has been
tried on another.

The working example for nearly all of it is the shared host program, `native-host/host.c` (generated
by `native-host/make_host.py` from `psx/native/psxdfb.c`, the PlayStation program it grew out of). For a
program that can be written against SDL2, start from [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa)
instead: it wraps the screen, sound and input described here.

Related pages: `video/README.md` (the 4K layer and what must never be done), `gpu/README.md` (the GPU
in detail), `CONTROLLERS.md` (controller codes and button layouts), `vidaa-app-launcher/README.md` and
`VIDAA-APP-LAUNCHER-README.md` (Home tiles), and the `TECH.md` page in each system's folder.

## 1. What was achieved

| | |
|---|---|
| A native program runs on the TV | A 32-bit ARM program cross-compiled on a PC with Zig |
| Picture | Drawn by the GPU into the TV's graphics layer, at 1920x1080 or 3840x2160 |
| Sound | Through the TV's shared mixer; it also paces the program at 60 frames a second |
| Input | A USB game controller, read directly; the TV's remote |
| Starting | From a Home tile with one press, through `vidaa-app-launcher` |
| Systems | NES, Super Nintendo, PlayStation, Dreamcast and Naomi, Doom twice over, each with its own tile |
| Speed, PlayStation at 1080p | Game 60 a second, picture 60 a second, none skipped; 25% of one core; the TV 23% busy |

How the cost of the picture fell, per frame, for a 1080p whole-number-scaled picture with scanlines:

| Stage | Draw | Present | Notes |
|---|---|---|---|
| Processor fill, in line with the game | 5.2 ms | 10.3 ms | Over one frame: the game fell to 56 a second and the sound stuttered |
| Processor fill on its own thread, one core | 6.4 ms | 10.5 ms | Sound fixed; picture only about 31 a second when zoomed |
| Processor fill on two cores, with a frame queue | 5.6 ms | 10.5 ms | 60 a second, margin under 1 ms |
| **GPU** | **0.8 ms in total** | | 60 a second, about 16 ms of every frame idle |

## 2. The platform in one page

- Processor: MediaTek (the TV reports MT5896; its packages are labelled mtk9655), 4 Cortex-A73 cores at
  1.8 GHz, NEON. GPU: Mali-G57, one core. 2.5 GB of memory, about 0.85 GB free.
- A 64-bit kernel (5.15) with a **32-bit ARM hard-float userland**, glibc 2.31. Static 64-bit programs
  also run (the launcher is one).
- SELinux is enforcing and stays on. Programs run from `/APPS`, not from `/var/local`. The root SSH
  shell and anything the launcher starts are unconfined root.
- Writable storage: `/APPS` (programs and games) and `/var/local` (tile pages).
- The graphics layer starts at **1920x1080** and is scaled up by the TV. It can be switched to
  3840x2160 while a program runs (section 4).
- The graphics layer is refreshed at 60 Hz whatever the panel can do.
- The TV's shell is minimal: no `df`, `tail`, `wc`, `od`, `cut`, `tr`, `cmp`, `strings`, `timeout`,
  `id`, `uname`, `rmdir`, and no `scp` or `sftp`. It has `awk`, `sed`, `grep`, `find`, `md5sum`, `dd`,
  `tar`, `ln`, `chown`.

`tvcheck/` has a script and a benchmark that check another TV against all of this.

## 3. Build

Zig 0.17.1 is the cross compiler (`tools/zig`); it carries its own glibc headers.

```
zig cc -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a73 -O2 -s program.c -o program -ldl -lrt
```

- The TV's own libraries (graphics, sound, GPU) are **loaded at run time with `dlopen`** and their
  functions found with `dlsym`. Nothing is linked against them, so no vendor SDK is needed.
- A program needs the TV's library path. Copy `LD_LIBRARY_PATH` from the running `SystemUI` process
  (`/proc/<pid>/environ`); the launcher does this for what it starts.
- For DirectFB, compile against the patched headers in `dfb/gen/` (the maker changed the layout of the
  interfaces). Only call methods that were verified offline (`dfb/check_table.py`).
- `psx/native/build_native.py` shows a large build: many files compiled in parallel, then linked.

## 4. Picture

There are two ways onto the screen. Both draw with the GPU.

### A. Straight into the layer (what the programs here use when playing)

1. `dlopen("libdirectfb-1.4.so.0")`, `DirectFBInit`, `DirectFBCreate`.
2. `GetDisplayLayer(1)`. This is the visible graphics layer.
3. `SetCooperativeLevel(DLSCL_ADMINISTRATIVE)`. Never exclusive.
4. Optionally `SetConfiguration` to 3840x2160 (width and height only).
5. `layer->GetSurface()`, and give that surface to EGL as the window (below). There is no window of
   your own, so the TV's compositor has nothing to copy.
6. On exit: put the layer back to 1920x1080 and the level back to shared. Do this on a crash too.

At 3840x2160 a full-screen redraw took about 7 ms of GPU time and ran at 59 to 60 frames a second. A
4K *window* (method B at that size) ran at about 37, because the compositor copies it every frame.

**Never do these.** Each froze the picture or panicked the kernel on the test TV, and needed a restart:

- call DirectFB's `TestConfiguration` (on this firmware it is not a test: it applied the mode and
  switched the layer off);
- take the layer exclusively (`DLSCL_EXCLUSIVE`) at 3840x2160;
- ask for a buffer mode in `SetConfiguration`;
- `Lock` the layer's own surface and write pixels into it from the processor. The layer's memory is
  protected: the first touch gave "Kernel panic: MIUP hit".

`video/README.md` has the measurements and the story behind each.

### B. A window of your own (1080p; the fallback, and the only safe way to draw with the processor)

1. As above to step 2.
2. `CreateWindow` at the layer's size, double-buffered, pixel format taken from the layer;
   `GetSurface`; `SetStackingClass(DWSC_UPPER)`; `MoveTo(0, 0)`.
3. Set bit `0x20000` in the surface's internal capabilities word (`*(char **)surface` + 104, then
   + 216), after checking that the word holds an expected value (`0x18` or `0x08` were seen), and
   **put it back on exit**. Without it every present is refused. By the public headers this bit is
   "shared surface" (`DSCAPS_SHARED`). How the TV's own apps get it is not known. **This step is tied
   to this firmware.**
4. Keep the window at opacity 0 until the first frame has been presented, then `SetOpacity(0xff)` and
   `RaiseToTop`.

### Drawing with the GPU

1. `dlopen("libmali.so")`. It is also `libEGL` and `libGLESv2`. Declare the few EGL and OpenGL ES
   functions and constants yourself; no headers are needed.
2. `eglGetDisplay(NULL)`, `eglInitialize`, `eglBindAPI(EGL_OPENGL_ES_API)`.
3. `eglChooseConfig` asking for `EGL_WINDOW_BIT`, OpenGL ES 2 and 8 bits per colour; try each config
   with `eglCreateWindowSurface(display, config, surface, NULL)`, where `surface` is the
   **`IDirectFBSurface *`** of the layer (A) or of your window (B). The first one offered was accepted.
4. `eglCreateContext` with client version 2 (or 3), `eglMakeCurrent`.
5. Upload the picture as a texture (`GL_RGB`, `GL_UNSIGNED_SHORT_5_6_5` for a 16-bit picture; set
   `GL_UNPACK_ALIGNMENT` to 2), draw one rectangle, `eglSwapBuffers`.
6. On exit: `eglMakeCurrent(none)`, destroy the context and surface, `eglTerminate`, **then** undo the
   DirectFB steps.

Facts worth knowing:

- All GPU calls must be on one thread, the one that made the context.
- The picture lands the usual OpenGL way up. Checked by reading a window back.
- `eglSwapBuffers` returns in about 0.15 ms and is **not held to the screen's refresh**. A program
  must pace itself (section 6).
- **The layer is blended by its alpha.** The TV mixes the graphics layer over the video picture, so
  anything a program leaves with alpha 0 shows black on the TV, though a screenshot of it looks right.
  Make the picture opaque before presenting (GZDoom's sky was the case that showed this).
- **With method A, clear the picture before leaving.** The last frame otherwise stays on the screen
  until the TV's interface redraws.
- Shaders: write `precision highp float; precision highp int;`. Mali treats default ints as 16-bit,
  which gave wrong colours in the browser experiments.
- The driver offers OpenGL ES 3.2 and no Vulkan. `prebuilt/tests/gpu-gpucaps` lists what it has.

### Drawing with the processor

Only into a window's surface (method B), never the layer's: `Lock` the surface, write 32-bit pixels
(on the test TV the layer's format is ABGR, so blue is in the high byte and red in the low), `Unlock`,
`Flip(NULL, DSFLIP_NONE)`. Two costs to plan for:

- The surface is slow to write, about 1 GB a second, so a full 1080p fill is about 8 ms on one core.
  Two cores help only a little.
- A visible `Flip` takes about **10 ms whatever the size**. Hidden, it takes 0.1 ms, so an invisible
  test does not show this cost.

The host keeps this as a fallback (`gpu=0` in a program's `settings.txt` forces it), and sdl2-vidaa
uses it for SDL programs that do not use OpenGL.

### Layout used for the emulators

- On the 4K layer a 240-line picture gets 9 screen lines to each game line, all 240 shown.
- On the 1080p window it gets 5: the middle 216 lines (12 to 227) fill the screen. The view is fixed;
  a version that followed what the game drew was distracting.
- Across, the nearest whole multiple to a 4:3 shape is used when it is within a tenth of it.
- Other heights are shown whole at the largest whole multiple.
- Scanlines darken part of each game line. The CRT filters are GPU programs: soft edges between game
  pixels across, each line a beam brightest in its centre and wider where the picture is bright, and
  a mask (aperture grille or slot). Written with an exact exponential, linear light and high
  precision, the filter took 19 ms of GPU time at 4K and showed 51 frames a second; with medium
  precision, a polynomial beam and a step-function mask it takes 13.7 ms and shows 59.9.

## 5. Sound

- `dlopen("libasound.so.2")`, device `tvavs` (the TV's shared mixer, 48 kHz; ALSA resamples), so the
  TV's own sounds keep working.
- `snd_pcm_set_params(pcm, 2 /* S16 */, 3 /* interleaved */, 2, 44100, 1, 70000)`: about 70 ms of
  buffer.
- Writing blocks until there is room. That wait is what holds a program at 60 frames a second.

## 6. Threads and pacing: the lessons

1. **Pace by sound, not by the screen.** Presenting does not wait for the screen, and the screen's
   clock is not the sound's clock. The game thread writes sound and is held to 60 by it. (A program
   with no steady sound to write needs a clock: sdl2-vidaa paces by the clock when vertical sync is
   asked for, and the Doom build has its own limit for when the game's sound stops pacing it.)
2. **The picture goes on its own thread.** The game thread copies each finished frame (a small copy)
   and carries on. If the picture thread is still busy, the newest waiting frame replaces the older
   one: a picture frame may be skipped, the sound never starves.
3. **Hand the frame over before the sound wait.** An emulator gives the picture, then the sound.
   Offering the picture from the video callback, not after the whole frame returns, put it on screen
   about 14 ms sooner, and the difference could be felt at once.
4. **Protect registers around foreign hand-written code.** The PlayStation emulator's assembly
   overwrote registers the C code relied on; `run_frame()` wraps it.
5. **Log a line every ten seconds** with the game's rate, frames shown, frames skipped, time per stage
   and sound gaps, to a file next to the game. Almost every problem here was found from that line.

## 7. Input

- Read `/dev/input/event*` directly. Find devices by name and capabilities each time; the numbers
  change between restarts.
- Look for newly plugged devices every couple of seconds, **remembering which nodes to skip**. The
  TV's motion sensors are slow to open, and a program that reopened every device each time stalled
  for a moment every few seconds.
- Take over (`EVIOCGRAB`) the devices the program uses, so that the TV's menus do not also react.
- The M30's receiver sends plain numbered buttons `0x120` to `0x129` and a direction pad on `ABS_X` /
  `ABS_Y` (0, 127, 255). The full table is in `CONTROLLERS.md`.
- Other controllers: `padsetup/` asks the player to press each control and saves what the pad sends
  in `/APPS/vidaa-retro/pad.txt`; the host and sdl2-vidaa turn that controller's events into the
  M30's codes before any layout is applied, so each program still has one layout to maintain.
- Give every program its own way out on the controller. Here: Select and Start held together.
- **The remote.** Over Bluetooth it is a device with "Hisense" in its name; over infrared it arrives
  through `MTK Smart TV IR Receiver`. The host leaves the infrared receiver to the TV. sdl2-vidaa
  takes it while a program runs, and because a hung program would then leave the remote dead, it has
  a way out that does not depend on the program: Back pressed five times within 3 seconds. A held
  button on the infrared remote arrives as one short press, so "hold to quit" cannot work.

## 8. Starting from a tile, and installing

- `vidaa-app-launcher` starts programs from a fixed list when a tile's page asks. A request can only
  name a key; the program and its arguments come from the list on the TV. Read its README before
  adding anything.
- `installer/install.py` installs the programs, the launcher and the tiles from a PC.
- One program can serve several tiles, with a different line in the list for each.
- A game list is the same program started twice: the list restarts the program with the chosen game,
  and leaving the game restarts it as the list. `HOST_LIST_PICK=<row>` makes the list choose a row by
  itself after 2.5 seconds, for tests. In a list where Start also means "play", check for a leave
  request straight after reading the controls, or Select + Start starts the highlighted game.
- **Tile icons must be embedded** in the tile entry as `data:image/png;base64,...` (or be an
  `https://` address). Home shows a blank tile for an icon file in `/var/local`.
- A tile's page can close itself with `window.close()` when its program ends, returning the TV to Home.
- **A tile starts its own copy of a program**, `/APPS/launcher/bin/Launcher-<name>`. When you install
  a new build, replace that copy too, or you will be testing the old one.
- Copying files: one file per SSH call, into a `.new` name, check the checksum on the TV, then `mv`
  into place. Replacing a program while it is running is safe; the next start uses the new one.
- A program started by the launcher has nowhere to print. The host redirects its output to
  `last-run.log` in its folder when its output is not a terminal or a file.
- Check arguments generously, and say so when one is replaced. A play-time limit silently cut to
  three minutes ends every game after three minutes.
- A program that draws straight into the layer must do two things as it leaves: empty its picture, or
  the last frame stays on screen; and then set the layer's size again (even to the size it already
  has), which makes the TV's interface draw itself. Without the second, a program started over SSH
  left a black screen until Home was pressed. Putting a 4K layer back to 1080 does it as a side effect.

## 9. How to test without disturbing the TV

| Method | What it proves | Touches the screen system? |
|---|---|---|
| Run in a scratch folder with `LD_LIBRARY_PATH` unset | It loads, reads its files, and the emulation runs; it stops before sound and graphics | No. Safe while a game is running |
| `dry` mode | Devices found, window made, 5 invisible frames presented | Yes, invisibly |
| `quiet <seconds>` mode | Speed over time with the window at opacity 0 | Yes, invisibly |
| Off-screen GPU test (`gpu/gputest.c`) | The GPU works for a program of your own | No |
| A hidden window read back through DirectFB | Which way up, which colours | Yes, invisibly |
| Saving the program's own frames (the host does it on signal USR1; GZDoom and `tvbench` can save screenshots) | Whether a picture fault is in the program's output or in the display | No more than the program already does |
| A visible test | What only eyes can judge | Yes. Have someone watching |

Rules that held up:

- Do not run invisible window tests while a game is on screen.
- Give every test a time limit in the program (`alarm`) and a kill timer in the shell.
- After each run check that `SystemUI`, `DFBGPUCompose` and `systemserver` are still running.
- An invisible test cannot show costs that only exist when visible (the 10 ms `Flip`, the compositor's
  copy), and it only exercises the screens it reaches.
- A screenshot shows what the program drew, not what the TV shows. The black sky was right in every
  screenshot.
- Read input events by copying the device's raw output to the PC and decoding its 16-byte records.

## 10. Finding out how a vendor library works

Used for both DirectFB and the GPU library:

1. Copy the library to the PC and read its strings: extension names, error messages and function
   names say what it expects. The GPU library's messages about `IDirectFBSurface::GetSize` and `Flip`
   showed that it wanted a DirectFB surface as its window.
2. See which processes have it loaded (`/proc/<pid>/maps`) to learn who uses it and how.
3. Check exported functions before calling; verify by what a function calls where the layout is in
   doubt (`tools/elf_calls.py`).
4. Test in stages, least risky first, and stop at the first unexpected result.
5. Treat nothing as a harmless probe. `TestConfiguration` was the lesson.

## 11. Known limits and open items

- The `0x20000` step, the patched DirectFB headers and the layer recipe are specific to this firmware.
  Re-verify after any firmware update before running anything.
- The picture is not synchronised to the screen's refresh. No tearing has been reported.
- While a program draws into the layer, anything the TV itself draws (the volume bar, for one) flashes
  over it for a moment. On a Home screen that moves all the time this may be constant; untested.
- DirectFB reported loading its own GPU drawing driver (`libdirectfb_mstar_gles2.so`). Unexplored.
- The panel can do more than 60 Hz, but only through the TV's video path, which takes decoded video
  frames, not a program's picture (`video/refresh/README.md`).
- Saves exist only on the TV.
