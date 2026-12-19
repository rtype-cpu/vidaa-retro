# Requirements

Everything in this repository was built for, and tested on, **one** television. This page says exactly
what that was, what the programs depend on, and how to check another TV against it. Nothing here has
been tried on any other model.

## The test TV

| | |
|---|---|
| Model | Hisense 100U7 series, 100-inch, sold in Australia as **100U7SAU** |
| System | VIDAA, firmware **V02.09.50U.Q0311** |
| Chip | MediaTek; the TV reports itself as **MT5896**, and its packages are labelled `mtk9655` |
| Processor | 4 x ARM **Cortex-A73** (CPU part 0xd09), fixed at 1.8 GHz, with NEON, AES and CRC32 |
| Graphics | ARM **Mali-G57** (one core), driver r43p0: OpenGL ES 3.2, no Vulkan |
| Memory | 2.5 GB RAM (about 0.85 GB free with the TV idle), 1.5 GB swap |
| Kernel | Linux 5.15.180, **64-bit** (aarch64) |
| Programs | **32-bit ARM, hard float** (`arm-linux-gnueabihf`), **glibc 2.31** |
| Graphics library | DirectFB 1.4 (`libdirectfb-1.4.so.0`), EGL and OpenGL ES from `libmali.so` |
| Sound | ALSA (`libasound.so.2`), shared output `tvavs` |
| Screen | 3840x2160 panel; the graphics layer is 1920x1080 by default, switchable to 3840x2160, and is refreshed at 60 Hz |
| Security | SELinux enforcing: programs only run from under `/APPS` |
| Storage used | `/APPS`, an ext4 partition with about 2 GB free before any games |
| Controller | 8BitDo M30 with its 2.4 GHz USB receiver; the TV's own remote for menus |
| Home screen | alvidaa's own Home in place of the stock one (Lane 3). Doom and GZDoom were also run on alvidaa's native launcher (Lane 4, v4.0) |
| Network | Wi-Fi; root SSH on port 8009 (alvidaa's current notes use 2222) |

## What you need on the TV

1. **Root access over SSH.** The TV must already be rooted. This repository does not do that and does
   not explain how; on the test TV it was done with [alvidaa](https://github.com/carteakey/alvidaa).
2. **The same kind of system as above.** The built programs in `prebuilt/` need a 32-bit ARM hard-float
   userland with glibc 2.31 or newer, DirectFB 1.4, ALSA, and ARM's Mali driver with OpenGL ES 3.
   A different chip family, an older glibc or a different graphics stack means rebuilding at least,
   and quite possibly reworking the screen code in `native-host/` and in [sdl2-vidaa](https://github.com/rtype-cpu/sdl2-vidaa).
3. **A writable place under `/APPS`** for the programs and your games.
4. **A game controller that shows up as a Linux gamepad** (`/dev/input/event*`). The built-in
   layouts are for the 8BitDo M30. Another pad is taught with the controller setup program
   (`padsetup/`), which asks you to press each control; it has only been tried with the M30 itself.
5. **For Home-screen tiles only:** the launcher in `vidaa-app-launcher/`. It needs the kind of root
   set-up the test TV has (the tile list `/APPS/websdk/Appinfo.json`, JavaScript start-up services with
   an `re_sshd` service among them, and the package installer's socket). `installer/install.py` checks
   for those and sets the tiles up; without them every program can still be started over SSH.
6. **A Home screen that sits still.** The programs share the TV's graphics layer with the Home screen.
   The test TV runs alvidaa's Home; on the stock Home screen, which moves and reloads all the time, the
   programs are untested and may flicker.

Rough space needed on the TV, without games: NES 4 MB, SNES 3.5 MB, PlayStation 1.5 MB, Doom 3 MB,
GZDoom 24 MB, Dreamcast/Naomi 28 MB. Games are yours: for scale, a PlayStation CHD is typically
250 to 400 MB and a Dreamcast GDI about 1.2 GB.

Memory: the heaviest program measured, Flycast with a Dreamcast disc, ran within the roughly 0.85 GB the
TV has free; no program here has been seen to run out of memory, but that was not tested to the limit.

## Checking another TV

**Use the tools in [tvcheck/](tvcheck/README.md)**: a script that reads all of this and says ok, DIFF or
STOP for each item, and an on-screen benchmark that scores the TV next to the test one and writes a
report. `installer/install.py` runs both before it installs anything.

By hand, these over SSH show the main things to compare with the table above:

```sh
cat /proc/version                      # kernel
grep -m1 "CPU part" /proc/cpuinfo      # 0xd09 is Cortex-A73
grep MemTotal /proc/meminfo
ls /lib/libc-*.so                      # glibc version
ls /basic/lib | grep -E "libdirectfb|libasound"
ls /vendor/lib | grep -E "libmali|libEGL"
cat /sys/fs/selinux/enforce            # 1 = enforcing
```

`prebuilt/tests/gpu-gpucaps` prints what the GPU driver offers (it needs the TV's library path set as
described in `GAMES.md`); `gpu/README.md` shows its output on the test TV. A safe first test of any
program is its `dry` mode, which shows nothing: see `GAMES.md`.

## What you need on the PC, to install

Python 3, and the SSH tool that goes with your key: `ssh` for an OpenSSH key (it comes with Windows 10
and 11, macOS and Linux) or PuTTY's `plink` for a `.ppk`. Nothing else: see `installer/README.md`.

## What you need on the PC, to build

Only needed if you want to rebuild; the programs in `prebuilt/` are ready to copy.

| Tool | Version used | For |
|---|---|---|
| Windows PC | Windows 11 | The scripts use Windows paths and `.cmd` wrappers; other systems need those adapted |
| Zig | 0.17.1 | The C and C++ cross compiler for everything (`zig cc -target arm-linux-gnueabihf.2.31 -mcpu=cortex_a73`), and for the launcher (`aarch64-linux-musl`) |
| Python | 3.13 | Build scripts; Pillow for the tile icons |
| CMake and Ninja | CMake 4.4, Ninja from `pip install cmake ninja` | GZDoom and its libraries, Flycast |
| Git | any recent | Fetching the emulators' sources at the commits listed in `SOURCES.md` and `THIRD-PARTY.md` |
| DirectFB 1.4.2 source | commit in `SOURCES.md` | Headers only; the generated ones are already in `dfb/gen/` |

No Linux machine, cross toolchain package or TV SDK was used.

## Known limits

- One TV, one firmware version. A firmware update could change any of this.
- The picture is 60 Hz whatever the panel can do: programs draw into the TV's graphics layer, which is
  refreshed at 60 Hz (`video/refresh/README.md`).
- GZDoom draws its scene at 2560x1440 on the 3840x2160 layer. With the scene at the full 3840x2160
  it ran at 38 to 48 frames a second in play.
- While a game runs, anything the TV itself draws (the volume bar, for one) flashes over it for a
  moment. On the stock Home screen that may be constant; it is untested.
- The remote: GZDoom and the benchmark take the TV's remote for themselves while they run, over
  infrared or Bluetooth, and pressing Back five times quickly always closes them. The emulators read
  the remote only when it is connected over Bluetooth, and are made for a game controller.
- Some mistakes in screen handling freeze the picture or panic the kernel until the TV is restarted;
  the ones found are listed in `NATIVE-APP-GUIDE.md` and `video/README.md`.
