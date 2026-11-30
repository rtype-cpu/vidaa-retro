# GZDoom: technical notes

For people who want to rebuild GZDoom for the TV or port another SDL2 program. To use it, see
[README.md](README.md).

## How it reaches the hardware

GZDoom sits on SDL2, which had no support for this TV. The screen and sound drivers written to change
that are a project of their own, [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa): the screen
driver gives the GPU the TV's graphics layer to draw into, paces frames, and passes the controller and
the remote on as keyboard keys. Its README is the place to start for another SDL2 program.

GZDoom's OpenGL ES renderer draws through ARM's Mali driver (OpenGL ES 3.2; the TV has no Vulkan).

## What limits the speed

Figures are in the [README](README.md). They were taken with the first version of the TV's SDL2
drivers. The 4K ones were taken again after the move to sdl2-vidaa, with a fixed view of the same
map, and came out the same; raw output is in `results/`.

- **On the 3840x2160 layer, GZDoom's last step.** However small the scene was drawn, the rate
  stopped at about 52: the step that puts the finished scene on the screen fills all 8.3 million
  pixels every frame, and it came to about 440 million pixels a second. Mapped buffers, turning
  dynamic lights off and plain texture filtering made no difference. That is not the GPU's own
  limit: the benchmark in [tvcheck/](../tvcheck/README.md) fills about 1300 million pixels a
  second, and the emulators redraw the whole 3840x2160 layer in about 7 ms. Nor is it the screen
  driver: measured again with the current one, the rates were 31, 41, 47 and 50 at the four scene
  sizes, as before. The cost is in what GZDoom's own last step does for every pixel of the screen.
- **On the 1920x1080 layer, the processor**, at about 85. One GZDoom thread uses about 80% of a core,
  a second 25%, and sound 8%.

So the default is the 1080p layer, and the TV scales it up to the panel.

**Pacing.** Presenting a frame does not wait for the screen on this TV. With Vertical Sync on, the
SDL2 driver paces frames by the clock at 60 a second; its own test program measured 60.0 that way.
GZDoom itself was not measured with it on.

## Controls

The controller is passed to GZDoom as keyboard keys by the SDL2 driver (`SDL_VIDAA_PAD_KEYS=1`, set by
the patch); the bindings are in `tv-files/autoexec.cfg`.

| 8BitDo M30 | Key sent | Bound to |
|---|---|---|
| Direction pad | Arrow keys | Walk and turn |
| A | Enter | Fire |
| B | Space | Use |
| C | Shift | Run |
| X / Y | Q / E | Previous / next weapon |
| Z | Tab | Map |
| Shoulders | , and . | Strafe |
| Start | Escape | Menu |
| Select + Start | (none) | The driver asks the program to quit |

A controller taught with `padsetup` is turned into the M30's buttons first, so the same table applies.
From the remote: arrows, OK as Enter, Back as Escape, Home as a quit request.

## Where it keeps things

- Settings and saves are under the program's home folder (`/APPS/gzdoom`, or `TV_GZ_HOME`), in
  `.config/gzdoom/`.
- Started from a Home tile it runs from the launcher's folder and looks for its data files in
  `.config/gzdoom/` there, so the installer hard-links the `.pk3` files and `fm_banks/` into it.
- What the program prints goes to `last-run.log` in its home folder.
- When the program quits or crashes, the screen driver puts the graphics layer back as it found it,
  empties its picture so that the last frame does not stay on screen, and makes the TV draw its own
  screen again.

## Things worth knowing

- The log line "Resolution: 640 x 480" (or another small size) is GZDoom's first guess before it asks
  the window; the real size is the layer's.
- **The TV blends its graphics layer over the video picture using the layer's alpha**, and GZDoom
  leaves its sky with alpha 0. The screen driver makes the whole picture opaque before showing it;
  without that the sky is black on the TV although screenshots look right.
- "(null): line N: syntax error ... Give up read (null)" in the log when music starts is harmless: a
  music set-up file that is not there.
- Opening every input device again and again stalls a program on this TV, which shows as a pause every
  few seconds. The SDL2 driver remembers devices it has ruled out and looks for new ones every
  2 seconds.

## What is in this folder

| Path | What |
|---|---|
| `build_sdl.py` | Builds SDL2 with the TV's drivers from sdl2-vidaa and puts it into `prefix/` |
| `patches/` | The changes to GZDoom and ZMusic; apply with `git apply` inside each after a fresh clone |
| `vpx-stub/` | Stand-in headers for libvpx |
| `tools-native/`, `toolchain/` | GZDoom's helper tools (lemon, re2c, zipdir), built for the PC; a cross build needs them |
| `tv-files/autoexec.cfg` | Controller bindings |
| `results/` | Frame-rate measurements |

Sources are not included; clone them into `vendor/`: `gzdoom` (tag `g4.14.2`), `SDL2`
(`release-2.32.8`), `openal-soft` (`1.24.3`) and `ZMusic` (`1.1.14`).

## Building

Everything is built with Zig through CMake and Ninja, using the toolchain file
`dreamcast/toolchain/tv.cmake`. Libraries are installed into `prefix/`.

1. **SDL2.** Clone [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa) somewhere, then
   `python build_sdl.py <sdl2-vidaa folder> <zig executable>`. It applies the TV drivers to
   `vendor/SDL2`, builds a static SDL2 and copies it into `gzdoom/prefix`.
2. **OpenAL Soft.** `-DLIBTYPE=STATIC`, SDL2 backend ON and required, all other backends, utilities and
   examples OFF, `-DCMAKE_CXX_FLAGS="-include cstdlib"`.
3. **ZMusic.** `-DBUILD_SHARED_LIBS=OFF`, `-DCMAKE_CXX_FLAGS="-include cstdlib -DFModule=ZMusicFModule
   -DFModule_SetProgDir=ZMusicFModule_SetProgDir -DFModule_GetProgDir=ZMusicFModule_GetProgDir"`.
4. **Tools.** Configure `build-tools` from `tools-native` with `toolchain/native.cmake`.
5. **GZDoom.** `-DIMPORT_EXECUTABLES=<build-tools>/ImportExecutables.cmake -DHAVE_VULKAN=OFF -DHAVE_GLES2=ON
   -DNO_GTK=ON -DNO_OPENMP=ON -DDYN_OPENAL=OFF -DSEND_ANON_STATS=OFF -DFORCE_INTERNAL_BZIP2=ON
   -DNO_STRIP=ON -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON -DZMUSIC_INCLUDE_DIR=<prefix>/include
   -DZMUSIC_LIBRARIES=<prefix>/lib/libzmusic.a -DCMAKE_EXE_LINKER_FLAGS="-Wl,--no-gc-sections -s"
   -DCMAKE_CXX_FLAGS="-include cstdlib -I<prefix>/include -I<gzdoom>/vpx-stub -Wno-date-time"`.

Why the unusual flags:

- `-include cstdlib`: the bundled fmt library needs it with Zig's C++ library.
- The `FModule` renames: GZDoom and ZMusic each carry the same helper class, and linking both
  statically needs different names.
- No precompiled headers: Zig cannot build them.
- `--no-gc-sections`: otherwise the linker drops the sections GZDoom registers its classes in.

What the GZDoom patch does: relaxes the 64-bit check, skips a shell-only step after linking, reads
screenshots back in the format OpenGL ES requires, sends every Rendering API choice to the OpenGL ES
renderer, and sets the SDL2 driver's options for this TV. The ZMusic patch leaves FluidSynth out,
because it needs a library this build does not have.
