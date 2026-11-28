"""Builds the native SNES program for the TV (32-bit ARM, hard float, glibc 2.31) with Zig.

The emulator is Snes9x in its libretro form; the file list follows its own libretro/Makefile.common.
The program around it is ../native-host/host.c, shared with the PlayStation program, compiled here
with -DHOST_SNES. Decompression for the games zip comes from the copy of miniz in the PlayStation
emulator's sources.

Usage: python build_snes.py            (writes snes-native/snesdfb)
       python build_snes.py core       (compiles the emulator only, to check it builds)
"""
import concurrent.futures
import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TV = os.path.dirname(HERE)
ZIG = os.path.join(TV, "tools", "zig", "zig-x86_64-windows-0.17.1", "zig.exe")
SRC = glob.glob(os.path.join(HERE, "vendor", "src", "snes9x-*"))[0]
PSX = glob.glob(os.path.join(TV, "psx", "vendor", "src", "pcsx_rearmed-*"))[0]
MINIZ = os.path.join(PSX, "deps", "libchdr", "deps", "miniz-3.1.2")
DFB = glob.glob(os.path.join(TV, "dfb", "vendor", "src", "*"))[0]
HOST = os.path.join(TV, "native-host", "host.c")
OBJ = os.path.join(HERE, "obj")
OUT = os.path.join(HERE, "snesdfb")
core_only = len(sys.argv) > 1 and sys.argv[1] == "core"

c = "c4emu msu1 zipfile srtc obc1 bsflash tile bsx spc7110 fxemu sdd1 seta sa1hw dsp filter/snes_ntsc".split()
cxx = ("apu/apu apu/bapu/dsp/sdsp apu/bapu/smp/smp apu/bapu/smp/smp_state cheats2 clip controls cpu cpuexec cpuops "
       "crosshairs dma gfx globals loadzip memmap ppu sa1 sa1cpu snapshot sha256 bml fscompat libretro/libretro").split()
common = ("compat/compat_posix_string compat/compat_strcasestr compat/compat_snprintf compat/compat_strl "
          "compat/fopen_utf8 encodings/encoding_utf encodings/encoding_crc32 encodings/encoding_deflate "
          "features/features_cpu file/file_path file/file_path_io streams/file_stream "
          "streams/file_stream_transforms string/rstrtod string/stdstring time/rtime vfs/vfs_implementation "
          "vfs/vfs_hybrid file/retro_dirent").split()
files = [n + ".c" for n in c] + [n + ".cpp" for n in cxx] + ["libretro/libretro-common/" + n + ".c" for n in common]
files = [f for f in files if os.path.exists(os.path.join(SRC, f))]

target = ["-target", "arm-linux-gnueabihf.2.31", "-mcpu=cortex_a73"]
flags = target + ["-O3", "-fno-strict-aliasing", "-fomit-frame-pointer", "-fno-sanitize=undefined", "-w", "-DNDEBUG",
                  "-D__LIBRETRO__", "-DALLOW_CPU_OVERCLOCK", "-DSKIP_STDIO_REDEFINES", "-DHAVE_STRINGS_H",
                  "-DHAVE_STDINT_H", "-DRIGHTSHIFT_IS_SAR", "-D_GNU_SOURCE",
                  "-Ilibretro", "-Ilibretro/libretro-common/include", "-I.", "-Iapu", "-Iapu/bapu"]


def compile_one(name):
    obj = os.path.join(OBJ, name.replace("/", "_") + ".o")
    tool = "c++" if name.endswith(".cpp") else "cc"
    extra = ["-std=gnu++17", "-fno-rtti", "-fno-exceptions"] if tool == "c++" else []
    r = subprocess.run([ZIG, tool] + flags + extra + ["-c", name, "-o", obj], cwd=SRC, capture_output=True, text=True,
                       errors="replace")
    return name, obj, r.returncode, r.stderr


os.makedirs(OBJ, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
    results = list(pool.map(compile_one, files))
failed = [(n, e) for n, _, code, e in results if code]
for n, e in failed:
    print("FAILED", n)
    for line in [l for l in e.splitlines() if "error" in l.lower()][:6]:
        print("   ", line[:260])
if failed:
    raise SystemExit("%d of %d file(s) failed to compile" % (len(failed), len(files)))
print("emulator: %d files compiled" % len(files))
if core_only:
    raise SystemExit(0)

objects = [o for _, o, _, _ in results]
host_obj = os.path.join(OBJ, "host.o")
r = subprocess.run([ZIG, "cc"] + target + ["-O2", "-w", "-D_GNU_SOURCE", "-D_REENTRANT", "-DHOST_SNES",
                   "-I" + os.path.join(TV, "dfb", "gen"), "-I" + os.path.join(DFB, "include"), "-I" + os.path.join(DFB, "lib"),
                   "-I" + os.path.join(SRC, "libretro"), "-I" + MINIZ, "-I" + os.path.join(TV, "native-host"),
                   "-c", HOST, "-o", host_obj], capture_output=True, text=True, errors="replace")
if r.returncode:
    print("\n".join(l[:240] for l in r.stderr.splitlines() if "error" in l)[:4000])
    raise SystemExit("host.c failed to compile")
miniz_obj = os.path.join(OBJ, "miniz.o")
r = subprocess.run([ZIG, "cc"] + target + ["-O2", "-w", "-DMINIZ_NO_STDIO", "-DMINIZ_NO_ARCHIVE_APIS", "-DMINIZ_NO_TIME",
                   "-I" + MINIZ, "-c", os.path.join(MINIZ, "miniz.c"), "-o", miniz_obj], capture_output=True, text=True,
                   errors="replace")
if r.returncode:
    print(r.stderr[:2000])
    raise SystemExit("miniz failed to compile")
r = subprocess.run([ZIG, "c++"] + target + ["-O3", "-s"] + objects + [host_obj, miniz_obj] +
                   ["-o", OUT, "-lm", "-lpthread", "-ldl", "-lrt"], capture_output=True, text=True, errors="replace")
if r.returncode:
    print("\n".join(sorted(set(l[:240] for l in r.stderr.splitlines() if "error" in l or "undefined" in l))[:60]))
    raise SystemExit("link failed")
print("built", OUT, os.path.getsize(OUT), "bytes")
