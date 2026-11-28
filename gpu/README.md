# The TV's GPU: how a native program draws with it

The test TV has an ARM Mali-G57 with one core. A native program can draw with it directly, with no
vendor SDK and no headers, by loading the driver that is already on the TV. This page says what the
driver offers and how to use it; [NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md) section 4 has the same
steps in the context of a whole program, and [video/](../video/README.md) covers the 4K layer.

## What is there

- The driver is `/vendor/lib/libmali.so`. The same file is also `libEGL.so`, `libGLESv2.so` and
  `libOpenCL.so`.
- It reports EGL 1.5, OpenGL ES 3.2, GLSL ES 3.20, and a largest texture of 16383. There is no Vulkan.
- It has two window systems of the TV maker's own: `EGL_MST_platform_null` (off screen) and
  `EGL_MST_platform_directfb`. On-screen drawing goes through a DirectFB surface.
- The TV's own compositor (`DFBGPUCompose`), its interface and its browser all use the same GPU.

`gpucaps.c` prints everything the driver offers; its output on the test TV is in `results/`. The
ready-built copy is `prebuilt/tests/gpu-gpucaps`.

## The recipe

1. `dlopen("libmali.so")` and declare the few EGL and OpenGL ES functions and constants you use.
2. `eglGetDisplay(NULL)`, `eglInitialize`, `eglBindAPI(EGL_OPENGL_ES_API)`.
3. Choose a config with `EGL_WINDOW_BIT` and 8 bits per colour.
4. `eglCreateWindowSurface(display, config, surface, NULL)`, where `surface` is an
   `IDirectFBSurface *`: the graphics layer's own surface, or the surface of a window you made on it.
   The first config offered (32 bits, 8 of alpha) was accepted.
5. Make an OpenGL ES 2 or 3 context, draw, `eglSwapBuffers`.
6. On exit destroy the GPU surface and context **before** undoing the DirectFB steps.

For a window of your own, the TV only shows it if a private "shared" bit is set in the surface first;
[NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md) describes that step, which is tied to one firmware
version. Drawing into the layer's own surface needs no such step.

## What to expect

| | |
|---|---|
| Presenting a visible frame (`eglSwapBuffers`) | about 0.15 ms |
| The same picture filled by the processor and shown with DirectFB's `Flip` | about 5 ms to fill and 10 ms to show |
| Uploading a 256x240 picture and stretching it to 1536x1080 with scanlines | 2.85 ms a frame, measured off screen while a game was running |
| A full-screen redraw at 3840x2160 into the layer | about 7 ms |

- **Presenting is not held to the screen's refresh.** A test that simply drew and presented ran at
  about 117 frames a second. A program must pace itself, by its sound or by the clock.
- The picture lands the usual OpenGL way up.
- All GPU calls must be made on one thread, the one that made the context.
- In shaders, write `precision highp float; precision highp int;`. Mali treats default ints as
  16-bit, which gives wrong colours in some shaders.
- DirectFB reports loading a GPU drawing driver of its own (`libdirectfb_mstar_gles2.so`), so plain
  DirectFB stretch operations may also be GPU-accelerated. That was not explored.

## The test programs in this folder

| File | What it does |
|---|---|
| `gpucaps.c` | Prints the driver's versions, limits and extensions |
| `gputest.c` | Off screen only: clears, reads back, and times an upload and stretch. Shows nothing |
| `gputest2.c` | A window of its own on the layer: `hidden <seconds>` keeps it invisible, `show <seconds>` draws colour bars, a grid, scanlines and a moving bar |

Build (add the DirectFB include paths for `gputest2.c`):

```
zig cc -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a73 -O2 -s gpu/gputest.c -o gpu/gputest -ldl -lrt
```
