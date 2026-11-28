"""Builds Doom for the TV (32-bit ARM, hard float, glibc 2.31) with Zig.

The game is PrBoom in its libretro form; the file list is read out of its own Makefile.common
(the optional FluidSynth part is left out). The emulator is linked straight into our programs.

Usage: python build_doom.py core     (compiles PrBoom only, to check it builds)
       python build_doom.py bench    (writes doom/doombench, the off-screen speed test)
       python build_doom.py          (writes doom/doomdfb, the on-screen program: ../native-host/host.c
                                      compiled with -DHOST_DOOM)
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
SRC = os.path.join(HERE, "vendor", "prboom")
DFB = glob.glob(os.path.join(TV, "dfb", "vendor", "src", "*"))[0]
HOST = os.path.join(TV, "native-host", "host.c")
OBJ = os.path.join(HERE, "obj")
what = sys.argv[1] if len(sys.argv) > 1 else "host"

dirs = {"CORE_DIR": "src", "LIBRETRO_DIR": "libretro", "LIBRETRO_COMM_DIR": "libretro/libretro-common"}
text = open(os.path.join(SRC, "Makefile.common")).read()
files = []
for d, f in re.findall(r"\$\((CORE_DIR|LIBRETRO_DIR|LIBRETRO_COMM_DIR)\)/(\S+\.c)\b", text):
    name = dirs[d] + "/" + f
    if name not in files:
        files.append(name)

target = ["-target", "arm-linux-gnueabihf.2.31", "-mcpu=cortex_a73"]
flags = target + ["-O3", "-fomit-frame-pointer", "-fno-sanitize=undefined", "-w", "-DNDEBUG", "-std=gnu99",
                  "-D_POSIX_C_SOURCE=199309L", "-D_DEFAULT_SOURCE", "-DHAVE_MMAP", "-DHAVE_THREADS",
                  "-DHAVE_RVORBIS", "-DHAVE_RMP3", "-DHAVE_RMODTRACKER", "-DHAVE_RWAV", "-DHAVE_RPNG", "-DHAVE_RJPEG",
                  "-DINLINE=inline", "-D__LIBRETRO__", "-I.", "-Isrc", "-Ilibretro/libretro-common/include"]


def compile_one(name):
    obj = os.path.join(OBJ, name.replace("/", "_")[:-2] + ".o")
    src = os.path.join(SRC, name)
    if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
        return name, obj, 0, ""
    r = subprocess.run([ZIG, "cc"] + flags + ["-c", name, "-o", obj], cwd=SRC, capture_output=True, text=True,
                       errors="replace")
    return name, obj, r.returncode, r.stderr


def run(cmd, label):
    r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    if r.returncode:
        lines = [l[:260] for l in r.stderr.splitlines() if "error" in l or "undefined" in l]
        print("\n".join(sorted(set(lines))[:60]) or r.stderr[:3000])
        raise SystemExit(label + " failed")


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
print("PrBoom: %d files compiled" % len(files))
if what == "core":
    raise SystemExit(0)

objects = [o for _, o, _, _ in results]
inc = "-I" + os.path.join(SRC, "libretro", "libretro-common", "include")
if what == "bench":
    out = os.path.join(HERE, "doombench")
    run([ZIG, "cc"] + target + ["-O2", "-s", "-w", "-D_GNU_SOURCE", inc, os.path.join(HERE, "doombench.c")] + objects +
        ["-o", out, "-lm", "-lpthread", "-ldl", "-lrt"], "doombench")
else:
    out = os.path.join(HERE, "doomdfb")
    host_obj = os.path.join(OBJ, "host.o")
    run([ZIG, "cc"] + target + ["-O2", "-w", "-D_GNU_SOURCE", "-D_REENTRANT", "-DHOST_DOOM",
        "-I" + os.path.join(TV, "dfb", "gen"), "-I" + os.path.join(DFB, "include"), "-I" + os.path.join(DFB, "lib"),
        inc, "-I" + os.path.join(TV, "native-host"), "-c", HOST, "-o", host_obj], "host.c")
    run([ZIG, "cc"] + target + ["-O3", "-s"] + objects + [host_obj, "-o", out, "-lm", "-lpthread", "-ldl", "-lrt"], "link")
print("built", out, os.path.getsize(out), "bytes")
