# Refresh rate: why programs on this TV are limited to 60 Hz

The test TV's panel can do 120 and 144 Hz and variable refresh, but a program drawing into the
graphics layer gets 60 Hz. The reason is in how the TV describes its own outputs.

The firmware's hardware description (`/sys/firmware/devicetree/base`) lists two separate outputs:

| Output | Timing | Works out to |
|---|---|---|
| `graphic_out` ("GFX output"): menus, apps, everything a program draws | 3840x2160, 596.64 MHz, 4400 x 2260 total; lines per frame may vary 2150 to 2350 | 60.0 Hz (57.7 to 63.1) |
| `video_out/panel_info`: TV picture and HDMI inputs | 3840x2160, 1188 MHz, 4400 x 2250; lines per frame up to 5800 | 120 Hz, down to about 46 Hz |
| `video_out/panel_info_vby1_3840x2160_144` | 1373.76 MHz, 4240 x 2250; up to 6800 lines | 144 Hz, down to about 48 Hz |

Other video modes are listed at 96 and 100 Hz, and 7680x4320 at 48 and 50. Nothing above 144 Hz is
listed. The video modes carry variable-refresh settings (`vrr_en`, `min_vrr_framerate`,
`max_vrr_framerate`); the graphics output has none.

So graphics are a fixed 60 Hz stream mixed into the picture, and the high and variable refresh rates
belong to the video path. This is read from the TV's description of itself, not measured on the panel.

`vsyncprobe.c` tries to time vertical syncs through `/dev/fb0` and `/dev/fb1`. On this TV the wait
call returns at once (0.003 ms), so it measures nothing, and the framebuffers report 1920x1080 with
timing figures that do not correspond to a real mode. A program therefore cannot wait for the
screen's refresh this way, and paces itself by its sound or by the clock.

Whether a program could hand frames to the video path instead is discussed in
[../README.md](../README.md). It was not tried in this project; the sister project
[vidaa-hdhr](https://github.com/rtype-cpu/vidaa-hdhr) does it for live TV.
