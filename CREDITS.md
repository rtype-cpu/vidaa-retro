# Credits and thanks

This project is a thin layer on top of a great deal of other people's work. The emulators, the game
engines and the libraries below are what actually make the games run; what was written here is the glue
that puts them on one television. Thank you to everyone listed, and to the many contributors behind each
name who are not listed individually.

Where a project keeps its own list of authors, that list is the authority. The names here were checked
against each project's own source files (its authors file, licence or file headers) where those were at
hand; a few, such as the palette authors and the tool makers, come from the projects' pages. If you are
credited wrongly or missing, please open an issue.

## The TV side

- **[alvidaa](https://github.com/carteakey/alvidaa)**, by carteakey and its contributors (MIT licence): the root path and home-screen launcher
  project for Hisense VIDAA TVs. Its work made root access to the test TV possible, and its documentation
  of the TV's services, package installer and Home-screen tiles is what the launcher here relies on. The
  launcher's package and service names follow its conventions. Nothing in this repository is part of
  alvidaa or endorsed by it, and no alvidaa code is included.

## Emulators and game engines

| Used for | Project | Thanks to |
|---|---|---|
| NES | [Nestopia](https://github.com/libretro/nestopia) (libretro port of Nestopia JG / Nestopia UE) | Martin Freij, who wrote Nestopia; the Nestopia UE and Nestopia JG maintainers; the libretro port's contributors |
| NES, cable look | NES NTSC filter, inside Nestopia | Shay Green (blargg) |
| NES, colour sets | Palettes shipped with Nestopia | Their authors, including FirebrandX for the FBX palettes |
| NES, earlier build | [FCEUmm](https://github.com/libretro/libretro-fceumm) | BERO (FCE), Xodnizel (FCE Ultra), CaH4e3 (the mm branch) and everyone in its `Authors` file |
| Super Nintendo | [Snes9x](https://github.com/snes9xgit/snes9x) ([libretro port](https://github.com/libretro/snes9x)) | Gary Henderson, Jerremy Koot and the whole Snes9x team as listed in its licence, through to BearOso and OV2 |
| PlayStation | [PCSX-ReARMed](https://github.com/notaz/pcsx_rearmed) | notaz; Ari64 for the ARM recompiler; Exophase for the NEON GPU; the PCSX, PCSX-df and PCSX-Reloaded teams; the P.E.Op.S. sound plugin's authors |
| PlayStation discs | libchdr and the CHD format | The libchdr contributors and the MAME team |
| Doom | [PrBoom](https://github.com/libretro/libretro-prboom) | id Software for Doom and for releasing its source; TeamTNT (Lee Killough, Jim Flynn, Rand Phares, Ty Halderman) for Boom; Florian Schulze, Colin Phipps and the PrBoom team; the libretro port's contributors |
| Doom, GPU version | [GZDoom](https://github.com/ZDoom/gzdoom) and [ZMusic](https://github.com/ZDoom/ZMusic) | Marisa Heit for ZDoom; Christoph Oelckers for GZDoom; the ZDoom team and contributors, including the authors of its OpenGL ES renderer |
| GZDoom music | libADLMIDI and libOPNMIDI inside ZMusic; the bundled FM banks | Vitaly Novichkov (Wohlstand) and contributors; Papiezak and Sneakernets for the GS bank |
| Dreamcast and Naomi | [Flycast](https://github.com/flyinghead/flycast) | flyinghead; the reicast team it derives from; nullDC before that |

## Libraries and tools

| Used for | Project | Thanks to |
|---|---|---|
| The common interface every emulator here is driven through | [libretro](https://www.libretro.com) and libretro-common | The libretro team |
| GZDoom's window, input and sound layer | [SDL2](https://github.com/libsdl-org/SDL) | Sam Lantinga and the SDL contributors |
| GZDoom's sound effects | [OpenAL Soft](https://github.com/kcat/openal-soft) | Chris Robinson (kcat) and contributors |
| Reading the games zips | [miniz](https://github.com/richgel999/miniz) | Rich Geldreich and contributors |
| CHD decompression | LZMA SDK, zlib/miniz | Igor Pavlov, and the zlib authors |
| The TV's graphics library, and its headers in `dfb/gen/` | [DirectFB](https://github.com/deniskropp/DirectFB) | Denis Oliver Kropp and the DirectFB developers |
| Compiling everything | [Zig](https://ziglang.org) | Andrew Kelley and the Zig contributors |
| Building GZDoom and Flycast | CMake, Ninja | Kitware and the CMake contributors; Evan Martin and the Ninja contributors |
| Scripts and icons | Python, Pillow | The Python and Pillow developers |
| Lettering in the game lists and on the tile icons | [DejaVu fonts](https://dejavu-fonts.github.io) (`fonts/`) | Bitstream for Bitstream Vera, the DejaVu fonts team, and Tavmjong Bah for the Arev glyphs |

## The earlier browser experiments

| Folder | Project | Thanks to |
|---|---|---|
| `nes/` | [binjnes](https://github.com/binji/binjnes) | Ben Smith (binji) |
| `snes/` | snes9x2005, a libretro core from Snes9x 1.43 | The Snes9x team and the libretro contributors |
| `neogeo/` | Geolith | Rupert Carmichael and contributors |
| `psx/` (browser part) | PCSX-ReARMed | As above |

## Also

- **The MAME team**, for `chdman` and for the arcade set names Flycast uses.
- **The Freedoom project**, whose free game files are a legal way to try the Doom programs. The
  picture of GZDoom on the main page shows Freedoom: Phase 1, © 2001-2024 the contributors to the
  Freedoom project, under its BSD 3-clause licence.

## The games

Nothing here would be worth running without the games themselves. No game, BIOS or other copyrighted
game data is included; the names of games in the notes are there only to say what was tested.

## This repository

The host program, the SDL2 drivers for the TV (now kept in
[sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa)), the launcher, the build scripts and the notes were
written for this project largely by an AI assistant, Anthropic's Claude, directed by the TV's owner,
who tested them on one Hisense 100U7 (see "How this was made" on the main page). Licences for everything above are listed in [THIRD-PARTY.md](THIRD-PARTY.md).
