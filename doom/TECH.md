# Doom (PrBoom): technical notes

For people who want to rebuild the program or change it. To use it, see [README.md](README.md).

## What it is made of

The shared host of this repository (`native-host/host.c`) built with `-DHOST_DOOM` and linked with
PrBoom's libretro core. The game draws its picture with the processor; the host uploads it as a
texture and the GPU places it on the 3840x2160 layer. [NATIVE-APP-GUIDE.md](../NATIVE-APP-GUIDE.md)
describes the host.

**Widescreen.** Doom's pixels are taller than wide, so the host shows the picture at width:height
times 5/6. With the game's 16:9 option a base size of 1600x1000 is drawn as 2132x1000 and shown at
3837x2160.

## How fast the game can go

Measured off screen on the test TV with `doombench`: Ultimate Doom's own first demo, 1800 frames, with
sound mixing, not held to any speed. Figures are frames a second; the game needs 60. "Late" is the
number of frames that took over 16.7 ms.

| Picture | 1 thread | 2 threads | 4 threads | Late with 4 |
|---|---|---|---|---|
| 320x200 | 871 | | | 0 |
| 640x400 | 360 | 394 | 396 | 1 |
| 1280x800 | 124 | 184 | 209 | 1 |
| 1920x1200 | 62 | 97 | 117 | 7 |
| 2240x1400 | | | 93 | 12 |
| 2560x1600 | 38 | 59 | 75 | 128 |

- 24-bit colour costs about a fifth: 93 at 1920x1200 with 4 threads, 59 at 2560x1600.
- Doom II's first demo at 1920x1200 with 4 threads: 99.
- These are for the game alone. On screen the picture is also copied and handed to the GPU each frame
  on another thread: about 5 ms there, plus about 8.5 ms of GPU time, at 1920x1200.
- On screen at 2132x1000 (16:9), 190 seconds of play held 59.2 to 60.0 frames a second, the game's own
  work 5 to 13 ms a frame, with 3 sound gaps. At 2560x1200 the game's work rose to 17.6 ms a frame.
- Raw output is in `results/`. The "auto" runs in the benchmark file are not valid: the test does not
  report a display size, so they ran at 320x200.

## Two changes that made it run smoothly

**The screen "melt" between scenes stalled the game.** Unpatched, the game dropped to 53 to 57 frames
a second for ten seconds at a time, with sound gaps, at the same moments in every run whatever the
picture size. The off-screen test showed about 27 frames in a row of up to 41 ms at each change of
scene: Doom's melt effect, which PrBoom copied with one `memcpy` call per pixel.
`patches/0001-faster-melt.patch` replaces that with a plain loop shared between four threads. The
picture is unchanged (the test's fingerprint of it is the same). With it a 92-second run held 60
throughout with 1 sound gap, against 14 before.

**The game sometimes ran too fast.** In play it could run for about a minute at 62 to 95 frames a
second with sound gaps: writing sound, which normally sets the pace, had stopped holding it back. The
cause was not found (PrBoom may hand over less than a full frame of sound at times). The Doom build of
the host therefore has its own limit of 61.5 frames a second, and logs how much sound it was handed.

## Building

| File | What |
|---|---|
| `build_doom.py` | Builds with Zig; the file list is read from PrBoom's `Makefile.common`. Arguments: `core`, `bench`, or nothing for the on-screen program |
| `doombench.c` | The off-screen speed test: runs the game unpaced, times every frame, can save pictures |
| `patches/0001-faster-melt.patch` | The change to PrBoom; `git apply` it inside the source after a fresh clone |
| `results/` | The measurements and logs |

The game's source is not included: clone PrBoom's libretro port into `vendor/prboom` at commit
`ab781e6` (see [SOURCES.md](../SOURCES.md) and [THIRD-PARTY.md](../THIRD-PARTY.md)).
