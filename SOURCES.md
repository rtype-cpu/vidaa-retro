# Sources and tools to fetch before building

The emulators' and libraries' own source is not in this repository. To rebuild, fetch the versions
below into the places named. Licences, and the changes made here, are in
[THIRD-PARTY.md](THIRD-PARTY.md).

## For the programs in `prebuilt/`

| What | Version | Place | Used for |
|---|---|---|---|
| Zig compiler | 0.17.1, Windows x86_64 | `tools/zig/zig-x86_64-windows-0.17.1/` | Every build |
| Nestopia (libretro) | commit `349bc90` | `nes-native/vendor/nestopia/` | NES |
| Snes9x (libretro) | commit `204ea1c0b851f960cbf223075eb1c25641cb483c` | `snes-native/vendor/src/` | Super Nintendo |
| PCSX-ReARMed | commit `0f544ce1d18ac7dd114cb8f5507f01a29d3cd58c` | `psx/vendor/src/` | PlayStation, and the earlier browser version |
| PrBoom (libretro) | commit `ab781e6` | `doom/vendor/prboom/` | Doom |
| Flycast | commit `12a7f18b`, with its bundled libraries | `dreamcast/vendor/flycast/` | Dreamcast and Naomi |
| GZDoom, ZMusic, SDL2, OpenAL Soft | tags `g4.14.2`, `1.1.14`, `release-2.32.8`, `1.24.3` | `gzdoom/vendor/` | GZDoom; see `gzdoom/README.md` |
| sdl2-vidaa | its current main branch | anywhere; its folder is given to the build scripts | GZDoom, the benchmark, controller setup |
| DirectFB | commit `1c43021d7f7664dfd5d5cc979ae5079a22d0f646` (1.4.2) | `dfb/vendor/src/` | Headers only; the generated ones are already in `dfb/gen/` |

Each system's `README.md` has its build steps.

## For the earlier browser experiments

| What | Version | Place |
|---|---|---|
| binjnes (NES) | see `nes/binjnes-version.txt` | `nes/vendor/` (ready-built, included) |
| snes9x2005 | commit `a79dfe9047e7fec58808aefe48ad2bf499c7af11` | `snes/vendor/src/` |
| Geolith (Neo Geo) | commit `f91bfdee1e821c4078cea68187f72d7ee0f59d1b` | `neogeo/vendor/src/` |

## Also needed, and never included

- Games and BIOS files: yours. See [GAMES.md](GAMES.md).
- A copy of the TV's own graphics library (`/basic/lib/libdirectfb-1.4.so.0` on the TV), only if you
  want to run `dfb/check_table.py`, which checks the patched headers against it.
- The `capstone` Python package (5.0.7 was used), only for `tools/armdis.py`, which reads ARM machine
  code in copies of the TV's libraries.
