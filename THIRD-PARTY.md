# Third-party software

The programs in `prebuilt/` are built from the software below, which is **not** under this repository's
MIT licence. The exact source is the listed upstream commit plus the changes in this repository
(patches and the host program); the build steps are in each folder's `README.md` and `SOURCES.md`.

| Built program | Made from | Version used | Licence | Changes here |
|---|---|---|---|---|
| `prebuilt/nes/nesdfb` | [Nestopia UE, libretro](https://github.com/libretro/nestopia) | commit `349bc90` (2026-11-27) | GPL-2.0-or-later | none to the emulator; linked with `native-host/host.c` |
| `prebuilt/snes/snesdfb` | [Snes9x, libretro](https://github.com/libretro/snes9x) | commit `204ea1c0` | Snes9x licence (free for non-commercial use; its text is in the Snes9x source) | none to the emulator; linked with `native-host/host.c` and miniz |
| `prebuilt/psx/psxlist` | [PCSX-ReARMed](https://github.com/libretro/pcsx_rearmed) | commit `0f544ce1` | GPL-2.0-or-later | see `psx/native/build_native.py`; linked with `native-host/host.c` |
| `prebuilt/doom/doomdfb`, `prboom.wad` | [PrBoom, libretro](https://github.com/libretro/libretro-prboom) | commit `ab781e6` (2026-11-22) | GPL-2.0-or-later | `doom/patches/0001-faster-melt.patch` |
| `prebuilt/dreamcast/flycast_libretro.so`, `dclist` | [Flycast](https://github.com/flyinghead/flycast) | commit `12a7f18b` (2026-11-23) | GPL-2.0 | none to the emulator; build flags in `dreamcast/README.md` |
| `prebuilt/gzdoom/gzdoom`, `*.pk3`, `fm_banks/` | [GZDoom](https://github.com/ZDoom/gzdoom) | tag `g4.14.2` | GPL-3.0-or-later | `gzdoom/patches/gzdoom-4.14.2-tv.patch` |
| (inside `gzdoom`) | [ZMusic](https://github.com/ZDoom/ZMusic) | tag `1.1.14` | GPL-3.0-or-later, with LGPL parts | `gzdoom/patches/zmusic-1.1.14-tv.patch` (FluidSynth left out) |
| (inside `gzdoom`) | [SDL2](https://github.com/libsdl-org/SDL) | `release-2.32.8` | zlib | screen and sound drivers added from [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa) |
| (inside `gzdoom`) | [OpenAL Soft](https://github.com/kcat/openal-soft) | `1.24.3` | LGPL-2.0-or-later | none |
| `prebuilt/nes/NstDatabase.xml` | Nestopia UE | as above | GPL-2.0-or-later | none |
| `prebuilt/tvcheck/tvbench`, `prebuilt/padsetup/padsetup` | This project's own programs, with [SDL2](https://github.com/libsdl-org/SDL) linked in | `release-2.32.8` | MIT (the programs), zlib (SDL2) | screen and sound drivers from [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa) |
| `prebuilt/launcher/` | This project's own launcher service, linked with the musl C library that comes with Zig | Zig 0.17.1 | MIT (both) | none |

Also used:

- **FCEUmm** (GPL-2.0), the NES emulator used before Nestopia; `nes-native/build_nes_fceumm.py` still builds it.
- **miniz** (MIT), for reading the games zips.
- **DirectFB** 1.4.2 headers in `dfb/gen/` (LGPL-2.1-or-later), needed to compile against the TV's own
  DirectFB library.
- **libretro-common** (MIT), inside each libretro emulator.
- **DejaVu fonts** 2.37 (`fonts/`, free licence in `fonts/DejaVu-LICENSE`): DejaVu Sans Mono Bold is the
  lettering of the game lists (`native-host/font.h`) and DejaVu Sans Bold of the tile icons.
- The browser experiments carry prebuilt third-party emulators with their licence files beside them:
  `nes/vendor/` (binjnes), `snes/vendor/` (snes9x2005), `neogeo/vendor/` (Geolith), `psx/vendor/` (PCSX-ReARMed).
- Programs are compiled with **Zig** and link against the TV's own system libraries at run time
  (glibc, DirectFB, ALSA, ARM's Mali driver); none of those are included.

If you pass the built programs on, the GPL asks you to make the matching source available as well: the
upstream commits above together with this repository are that source.
