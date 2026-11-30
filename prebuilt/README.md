# Ready-built programs

Built for the test TV: 32-bit ARM, hard float, glibc 2.31, Cortex-A73, linked against that TV's own
DirectFB 1.4, ALSA and Mali libraries at run time. They may or may not run on another VIDAA model or
firmware. None of them contains a game or a BIOS; see [../GAMES.md](../GAMES.md) for what to add.

| Folder | Program | Goes on the TV as |
|---|---|---|
| `nes/` | `nesdfb`, `NstDatabase.xml` | `/APPS/nes/nesdfb`, `/APPS/nes/system/NstDatabase.xml` |
| `snes/` | `snesdfb` | `/APPS/snes/snesdfb` |
| `psx/` | `psxlist` (game list) | `/APPS/psx/psxlist` |
| `doom/` | `doomdfb`, `prboom.wad` | `/APPS/doom/` |
| `gzdoom/` | `gzdoom`, five `.pk3` files, `fm_banks/`, `autoexec.cfg` | `/APPS/gzdoom/` (see GAMES.md) |
| `dreamcast/` | `dclist` (game list for discs and Naomi sets), `flycast_libretro.so` | `/APPS/dreamcast/`, both in the same folder |
| `tvcheck/` | `tvbench` (the compatibility probe and on-screen benchmark) | `/APPS/vidaa-retro/tvbench`; see `tvcheck/README.md` |
| `padsetup/` | `padsetup` (controller setup) | `/APPS/vidaa-retro/padsetup`; see `padsetup/README.md` |
| `launcher/` | `vidaa-app-launcher`, `re.vidaa-app-launcher.ipk` (the tile launcher; no token inside) | installed by `installer/install.py`; see `vidaa-app-launcher/README.md` |
| `tests/` | small test and measuring programs | see the folder each is named after (`gpu/`, `video/`, `dfb/`, ...) |

After copying a program to the TV: `chmod 755 <program>`.

What each was built from, and its licence, is in [../THIRD-PARTY.md](../THIRD-PARTY.md). These are GPL
(or, for Snes9x, non-commercial) programs: you may pass them on under those licences, together with
their source as described there.

Shortcuts in the programs that use the shared host (NES, SNES, PlayStation, Doom, Dreamcast), on an
8BitDo M30: Select + Start leaves (or returns to the game list); NES, SNES and PlayStation have
Select + Y to step the screen filter; NES and SNES add
Select + shoulder buttons for save states; NES adds Select + X (cable look), Select + Z (colours), Select + C
(frame blending), Select + A (how much of the picture's edges is hidden; hidden by default, as a
television did) and Select + B (reset looks). The built-in layouts are the M30's; another
controller is taught with `padsetup` (see `CONTROLLERS.md`).

These exact files run on the test TV: the installer puts them there, checks each by checksum and
checks that each starts.
