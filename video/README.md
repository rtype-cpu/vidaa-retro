# The 4K graphics layer: how a program gets a true 3840x2160 picture

Apps on this TV normally draw into a 1920x1080 graphics layer, which the TV stretches to its
3840x2160 panel. This page describes how a native program can switch that layer to 3840x2160 and draw
into it with the GPU, one layer pixel per panel pixel, at 60 frames a second. It is what the
emulators in this repository do while a game is on screen.

Everything here was found on one TV (Hisense 100U7SAU, firmware V02.09.50U.Q0311). The wider method
(joining DirectFB, EGL, sound, input) is in [NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md); the GPU
itself is in [gpu/](../gpu/README.md).

## The recipe

1. Join DirectFB and take `GetDisplayLayer(1)`.
2. `SetCooperativeLevel(DLSCL_ADMINISTRATIVE)`.
3. `SetConfiguration` with **only** width 3840 and height 2160.
4. `layer->GetSurface()`, and give that surface to EGL as the native window. Draw, then
   `eglSwapBuffers`. There is no window of your own and no private surface bit to set.
5. On exit, and on a crash: release the GPU surface and context, release the layer's surface,
   `SetConfiguration` back to 1920x1080, `SetCooperativeLevel(DLSCL_SHARED)`.

`gputest4kdirect.c` is the smallest program that does this. `native-host/host.c` is the full one.

## What must never be done

Each of these blanked the screen or crashed the test TV, and needed a restart.

| Do not | What happens |
|---|---|
| Call DirectFB's `TestConfiguration` | On this firmware it is not a question: it applies the size to the hardware and switches the layer off. The Home screen disappears, and asking for the old size does not bring it back |
| Take the layer with `DLSCL_EXCLUSIVE` and set it to 3840x2160 | The kernel panics ("MIUP hit": a hardware block read memory it may not) and the TV restarts itself |
| Ask for a buffer mode in `SetConfiguration` | Refused, and the layer reads "off" for a while |
| `Lock` the layer's own surface and write pixels into it from the processor | The layer's memory is protected: kernel panic on the first touch |

Treat nothing as a harmless probe, give every test a time limit, and have someone watching the
screen. `results/` holds the crash record from the exclusive-mode test.

## How the layers are arranged

The numbering is crossed over between DirectFB and the hardware:

| DirectFB layer | Hardware layer | Role |
|---|---|---|
| 1 | 0 | The visible one, holding every app's window. Runs at 1920x1080, stretched by the hardware; its largest size is 3840x2160 |
| 0 | 1 | Switched off; not used for what is on screen |

- A compositor process (`DFBGPUCompose`) draws every app window with the GPU into the visible layer's
  surface.
- Every app window carries the option `SCALE_WINDOW_AUTOFIT_LAYER`, so windows follow the layer's size.
- When the layer is switched to 3840x2160, its surface is reallocated (triple-buffered, about 97 MB)
  and the hardware shows it unscaled. The Home screen's own picture is still 1080p, so it shrinks to
  the top-left quarter until a program's picture covers it; that is how the switch was confirmed.
- In the kernel, the switch changes the graphics plane's built-in scaler from a ratio of 2 to 1.
- The hardware layer reads "off" for a moment during a change and comes back when the compositor next
  draws. `layershow.c` can switch it on by hand; `miquery.c` only asks the maker's layer interface
  questions and prints the answers.

## Why draw into the layer, and not into a window

A program can also make its own 3840x2160 window on the layer and give that to the GPU. It works, but
the compositor then copies the window into the layer every frame, on the same single-core GPU:

| Route at 3840x2160 | GPU time per frame | Frames a second |
|---|---|---|
| Own window, visible (the compositor copies it) | 25 to 26 ms | 37 to 39 |
| Own window, hidden (nothing to copy) | 9.9 ms | 59 |
| **Straight into the layer's surface** | **7.1 ms** | **59 to 60** |

Measured with a 256x240 texture uploaded every frame and drawn over 2880x2160. In the window route
the shader made no difference (plain scaling cost the same as scanlines): the time follows the number
of pixels, drawn once by the program and once more by the compositor. Drawing straight into the
layer's surface leaves the compositor nothing to copy. With scanlines the PlayStation program measured
8.0 ms of GPU time and 59.9 frames a second this way.

A full-screen pattern with a branch-heavy shader and `glFinish` after each frame, in a 4K window, took
32 ms a frame: a reminder that 8.3 million pixels is a lot for this GPU, and that a 3D program does
well to draw its scene smaller than the layer and to keep its last full-screen step plain (see
[gzdoom/TECH.md](../gzdoom/TECH.md)).

## Living with a shared layer

The surface a program draws into is the same one the TV's interface is composed into.

- Anything the TV itself draws while a program runs, the volume bar for one, flashes over the picture
  for a moment.
- On a Home screen that redraws all the time this may be constant. The test TV's Home sits still.
- A program must empty its picture as it leaves and then set the layer's size again, which makes the
  TV's interface draw itself. Otherwise the last frame, or a black screen, stays until Home is pressed.

## 60 Hz only

The graphics layer is refreshed at 60 Hz whatever the panel can do; see
[refresh/](refresh/README.md). Presenting a frame does not wait for that refresh, so a program paces
itself, by its sound or by the clock.

## The TV's video path: looked at, not used

The panel's higher refresh rates and the TV's picture processing belong to a separate video path, the
one broadcast and HDMI pictures take. Whether a program could hand it raw frames was studied by
reading the TV's libraries only; nothing was called.

- Apps do not show video themselves. A central process, `mediamain`, holds the decoders and the
  maker's libraries and is asked over RPC.
- The maker's display library is `/vendor/lib/utopia/libmi.so`, which talks to kernel devices under
  `/dev/mik/`. It has an entry point for showing a frame (`MI_DISP_Flip`), used by the TV's own
  decoder through `libvsyncbridge.so`.
- Function families in `libmi.so`: `MI_DISP_*` (windows, inputs, `Flip`, output timing),
  `MI_RENDER_*` (including `SetLowLatency`, `GetOutputPathLatency`, `SetForceVrr`), `MI_VIDEO_*` (the
  decoder side) and `MI_CAP_*` (capture). `libmidemo.so` is the maker's demo code for them and shows
  the order of calls for a display window.
- The order the TV's own decoder uses, from the messages inside `libvsyncbridge.so`: initialise;
  connect the window to an input (a decoder instance or an external input); set attributes, stacking
  and window rectangles; a first `MI_DISP_Flip`, then `MI_DISP_ApplySetting` and `MI_DISP_SetUnMute`;
  for each later frame wait for a display buffer and `Flip`; on closing, mute and disconnect. There is
  also a game mode (`E_MI_DISP_PICTURE_PARAM_TYPE_GAME_MODE_ENABLE`).
- `MI_DISP_Flip(handle, frame)` copies a 176-byte frame description and passes it to the display's
  kernel device in one request. The description holds a time stamp, then for each of up to two fields
  a 64-bit address for the brightness plane and one for the colour plane, then frame rate, sizes,
  pitches, crop values and a format number. So a frame is handed over as two memory addresses, not as
  pixels.

What using it would take:

- **The frames are YUV with colour at reduced resolution.** A CRT mask is a pattern of single-pixel
  red, green and blue stripes, which smear when colour is stored at half resolution. Fine masks, the
  very thing wanted from a panel-native path, are what this format handles worst.
- Frame memory the display hardware can read by address, from the maker's own allocator, and the
  picture converted from RGB to YUV for every frame.
- A video window connected to an input first. Whether the display accepts frames that come from
  neither a decoder nor an external input is not known.
- The private structures those functions take; there are no headers.

Every step is in the kernel driver for the path the whole TV picture uses, so a wrong call could blank
video until a restart. It is probably possible with a great deal more work, and risky. With a true 4K
graphics layer available it was not pursued here. `tools/armdis.py` and `tools/mi_map.py` are the
scripts used to read the libraries.

It has since been done elsewhere: the sister project
[vidaa-hdhr](https://github.com/rtype-cpu/vidaa-hdhr) (live TV from an HDHomeRun) hands its own frames
to this path with `MI_DISP_Flip`, from memory it gets from the maker's allocator, with no decoder or
external input behind them. Its source is the working example.

## The test programs in this folder

| File | What it does |
|---|---|
| `miquery.c` | Asks the maker's layer interface about each hardware layer; changes nothing |
| `layer4k.c` | Sets a layer's size for a few seconds and puts it back. Its `test` mode calls `TestConfiguration` and **must not be run** |
| `layershow.c` | Switches a hardware layer on |
| `gputest4k.c` | A 3840x2160 window of its own, drawn by the GPU: single-pixel lines, a checkerboard and colour stripes |
| `gputest4kgame.c` | The game-like speed test in the table above, window route |
| `gputest4kdirect.c` | The same drawing straight into the layer's surface: the working route |
| `gputest4kexcl.c` | The exclusive-mode test. **Do not run it: it crashes the TV** |
