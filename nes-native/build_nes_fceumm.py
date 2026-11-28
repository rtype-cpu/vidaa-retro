"""Builds the native NES program for the TV (32-bit ARM, hard float, glibc 2.31) with Zig.

The emulator is FCEUmm in its libretro form; the file list is read from its own Makefile.common
(the NTSC filter and HD texture packs are left out).
The program around it is ../native-host/host.c, shared with the PlayStation program, compiled here
with -DHOST_SNES -DHOST_NES (the NES program is the SNES one with a different emulator, zip name
and button layout). Decompression for the games zip comes from the copy of miniz in the PlayStation
emulator's sources.

Usage: python build_nes.py            (writes nes-native/nesdfb)
       python build_nes.py core       (compiles the emulator only, to check it builds)
"""
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TV = os.path.dirname(HERE)
ZIG = os.path.join(TV, "tools", "zig", "zig-x86_64-windows-0.17.1", "zig.exe")
SRC = os.path.join(HERE, "vendor", "fceumm")
PSX = glob.glob(os.path.join(TV, "psx", "vendor", "src", "pcsx_rearmed-*"))[0]
MINIZ = os.path.join(PSX, "deps", "libchdr", "deps", "miniz-3.1.2")
DFB = glob.glob(os.path.join(TV, "dfb", "vendor", "src", "*"))[0]
HOST = os.path.join(TV, "native-host", "host.c")
OBJ = os.path.join(HERE, "obj")
OUT = os.path.join(HERE, "nesdfb")
core_only = len(sys.argv) > 1 and sys.argv[1] == "core"

text = open(os.path.join(SRC, "Makefile.common")).read()
files = sorted("src/boards/" + f for f in os.listdir(os.path.join(SRC, "src", "boards")) if f.endswith(".c"))
files += sorted("src/input/" + f for f in os.listdir(os.path.join(SRC, "src", "input")) if f.endswith(".c"))
for d, f in re.findall(r"\$\((CORE_DIR|LIBRETRO_COMM_DIR)\)/(\S+\.c)", text):
    name = ("src/" if d == "CORE_DIR" else "src/drivers/libretro/libretro-common/") + f
    if "hdpack" not in name and "/ntsc/" not in name and "/formats/" not in name and "trans_stream" not in name \
            and "encoding_deflate" not in name and name not in files:
        files.append(name)
files = [f for f in files if os.path.exists(os.path.join(SRC, f))]

target = ["-target", "arm-linux-gnueabihf.2.31", "-mcpu=cortex_a73"]
flags = target + ["-O3", "-fno-strict-aliasing", "-fomit-frame-pointer", "-fno-sanitize=undefined", "-w", "-DNDEBUG",
                  "-D__LIBRETRO__", "-DPATH_MAX=1024", "-DFCEU_VERSION_NUMERIC=9900", "-DFRONTEND_SUPPORTS_RGB565",
                  "-DLSB_FIRST", "-D_GNU_SOURCE", "-DHAVE_STRINGS_H", "-DHAVE_STDINT_H",
                  "-Isrc/drivers/libretro", "-Isrc/drivers/libretro/libretro-common/include", "-Isrc", "-Isrc/input",
                  "-Isrc/boards"]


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
r = subprocess.run([ZIG, "cc"] + target + ["-O2", "-w", "-D_GNU_SOURCE", "-D_REENTRANT", "-DHOST_SNES", "-DHOST_NES",
                   "-I" + os.path.join(TV, "dfb", "gen"), "-I" + os.path.join(DFB, "include"), "-I" + os.path.join(DFB, "lib"),
                   "-I" + os.path.join(SRC, "src", "drivers", "libretro"), "-I" + os.path.join(SRC, "src", "drivers", "libretro", "libretro-common", "include"), "-I" + MINIZ, "-I" + os.path.join(TV, "native-host"),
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
r = subprocess.run([ZIG, "cc"] + target + ["-O3", "-s"] + objects + [host_obj, miniz_obj] +
                   ["-o", OUT, "-lm", "-lpthread", "-ldl", "-lrt"], capture_output=True, text=True, errors="replace")
if r.returncode:
    print("\n".join(sorted(set(l[:240] for l in r.stderr.splitlines() if "error" in l or "undefined" in l))[:60]))
    raise SystemExit("link failed")
print("built", OUT, os.path.getsize(OUT), "bytes")
