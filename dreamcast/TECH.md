# Dreamcast and Naomi (Flycast): technical notes

For people who want to rebuild the program or change it. To use it, see [README.md](README.md).

## What it is made of

`dclist` is the shared host (`native-host/host.c`) built with `-DHOST_GL -DHOST_LIST` and linked
against `flycast_libretro.so`, which must sit beside it. Unlike the other systems here the emulator
draws with OpenGL ES itself: the host gives it a GPU context and a 640x480 target, and then scales
that to the full height of the 3840x2160 layer at 4:3 (`native-host/gl_part.h`). The game list is in
`list_part.h`.

## Speed on the test TV

Of the emulator alone, measured off screen with `dctest` in a fight in Marvel vs. Capcom 2 (Dreamcast
US disc):

| Rendering resolution | Speed against a real console |
|---|---|
| 640x480 (native), emulator on its own thread | about 190% |
| 640x480, emulator on the calling thread | about 154% |
| 1280x960 | about 122% |
| 1920x1440 | about 45% |

Called 60 times a second, as the real program does, the two-thread mode holds 100.4%.

On screen in 4K, the list program's self-driving test measured 40 frames a second in its first
ten-second block and then 55 to 58, for both the Dreamcast disc and the Naomi set. In play the disc
version held 59.9 with short dips; the arcade version ran between 55 and 59.8 in ten-second blocks.
Raw output is in `results/` and `native-host/results/`.

## What had to be worked out

- **Registers.** Flycast's generated code does not keep the callee-saved registers when the console
  runs on the calling thread, the same as PCSX-ReARMed. The host's `run_frame()` guards against it; in
  the two-thread mode it does not arise.
- **The controller must be announced.** Without `retro_set_controller_port_device` the game sees no
  pad and no memory card.
- **Memory cards.** Flycast only plugs in a memory card when it re-reads its settings, so the host
  reports "settings changed" once after the pad is connected. The card file then appears in
  `system/dc/`.
- **The arcade BIOS.** With the Naomi BIOS files inside the game's own zip, Flycast did not find them
  ("Cannot open epr-21577h.ic27"; the cause was not found). A separate `naomi.zip` in `system/dc/`
  works.
- **Arcade games are known by their file names**, so a set must keep its MAME name.
- **Headers.** `glshim/` holds stand-in `GLES3/gl3.h` and `GLES2/gl2ext.h`, made from Flycast's
  bundled `glad/gl.h` (types and constants only), so that no Khronos headers need installing.

## Building

| File | What |
|---|---|
| `vendor/flycast` | Flycast source, commit `12a7f18b`, cloned with its bundled libraries. Not included |
| `toolchain/` | CMake settings and wrappers that make Zig the cross compiler (32-bit ARM, glibc 2.31) |
| `glshim/` | The stand-in OpenGL ES headers |
| `dctest.c` | Off-screen speed test: an off-screen GPU context, presses Start and A to reach a fight, saves pictures |

The emulator (gives `flycast_libretro.so`, 28 MB):

```
cd dreamcast/build
python -m cmake -G Ninja -DCMAKE_MAKE_PROGRAM=<ninja.exe> -DCMAKE_TOOLCHAIN_FILE=../toolchain/tv.cmake \
  -DCMAKE_BUILD_TYPE=Release -DLIBRETRO=ON -DUSE_GLES=ON -DUSE_VULKAN=OFF -DUSE_OPENMP=OFF \
  -DUSE_HOST_LIBZIP=OFF -DUSE_BREAKPAD=OFF -DUSE_LUA=OFF -DUSE_ALSA=OFF -DUSE_LIBAO=OFF -DUSE_PULSEAUDIO=OFF \
  -DCMAKE_C_FLAGS="-I<TV>/dreamcast/glshim -I<TV>/dreamcast/vendor/flycast/core/deps/glad/include" \
  -DCMAKE_CXX_FLAGS="(the same)" ../vendor/flycast
python -m ninja
```

CMake and Ninja can be installed with `pip install cmake ninja`. The on-screen program with the game
list (leave out `-DHOST_LIST` for a version that starts one fixed game):

```
python native-host/make_host.py
zig cc -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a73 -O2 -s -w -D_GNU_SOURCE -D_REENTRANT -DHOST_GL -DHOST_LIST \
  -Idfb/gen -I<DirectFB>/include -I<DirectFB>/lib -Idreamcast/vendor/flycast/core/deps/libretro-common/include \
  -Inative-host native-host/host.c dreamcast/flycast_libretro.so -o dreamcast/dclist -ldl -lrt -lpthread -Wl,-rpath,$ORIGIN
```

`./dclist /APPS/dreamcast 864000 play` runs it, with the TV's library path (see
[GAMES.md](../GAMES.md)); `dry` in place of `play` presents five invisible frames and leaves, which is
a safe first test.
