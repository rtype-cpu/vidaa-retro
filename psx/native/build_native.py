"""Builds the headless native speed test (32-bit ARM, hard float, glibc 2.31) with the Zig compiler.

The file list and flags follow the project's own Makefile for a 32-bit ARM Linux libretro build:
the ARM recompiler ("ari64"), NEON assembly graphics and geometry code, and its helper threads.
Usage: python build_native.py
"""
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ZIG = os.path.join(HERE, "..", "..", "tools", "zig", "zig-x86_64-windows-0.17.1", "zig.exe")
SRC = os.path.join(HERE, "..", "vendor", "src", "pcsx_rearmed-0f544ce1d18ac7dd114cb8f5507f01a29d3cd58c")
OBJ = os.path.join(HERE, "obj")
OUT = os.path.join(HERE, "bench")

CHDR = "deps/libchdr"
LZMA = CHDR + "/deps/lzma-26.02"
ZSTD = CHDR + "/deps/zstd-1.5.7"
MINIZ = CHDR + "/deps/miniz-3.1.2"

core = ("cdriso cdrom cdrom-async cheat database decode_xa mdec misc plugins ppf psxbios psxcommon "
        "psxcounters psxdma psxhw psxinterpreter psxmem psxevents r3000a sio spu gpu pad gte gte_nf "
        "gte_divider").split()
files = ["libpcsxcore/%s.c" % n for n in core]
files += ["libpcsxcore/%s.S" % n for n in "gte_arm gte_nf_arm gte_neon gte_nf_neon".split()]
files += ["libpcsxcore/new_dynarec/%s" % n for n in "emu_if.c new_dynarec.c pcsxmem.c linkage_arm.S".split()]
files += ["plugins/dfsound/%s.c" % n for n in "dma freeze registers spu out nullsnd".split()]
files += ["plugins/dfsound/arm_utils.S"]
files += ["plugins/gpulib/%s.c" % n for n in "gpu vout_pl prim gpu_async".split()]
files += ["plugins/gpu_neon/psx_gpu_if.c", "plugins/gpu_neon/psx_gpu/psx_gpu_arm_neon.S"]
files += [CHDR + "/src/libchdr_%s.c" % n for n in
          ("bitstream cdrom chd codec_cdfl codec_cdlz codec_cdzl codec_cdzs codec_flac codec_huff "
           "codec_lzma codec_zlib codec_zstd flac huffman").split()]
files += [LZMA + "/src/LzmaDec.c", ZSTD + "/zstddeclib.c", MINIZ + "/miniz.c",
          "frontend/cspace.c", "frontend/cspace_neon.S", "frontend/libretro.c", "frontend/main.c",
          "frontend/plugin.c", "frontend/pcsxr-threads.c"]
files += ["deps/libretro-common/" + n for n in
          ("compat/compat_strl.c file/file_path.c string/stdstring.c compat/compat_posix_string.c "
           "features/features_cpu.c").split()]
# the program around the emulator: the speed test, or another named on the command line
# "list" builds the shared host (native-host/host.c) with the game list, as psx/native/psxlist
LIST = len(sys.argv) > 1 and sys.argv[1] == "list"
if LIST:
    HOST = os.path.abspath(os.path.join(HERE, "..", "..", "native-host", "host.c"))
    OUT = os.path.join(HERE, "psxlist")
else:
    HOST = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "benchmark.c")
    if len(sys.argv) > 1:
        OUT = os.path.splitext(HOST)[0]
files += [HOST]

target = ["-target", "arm-linux-gnueabihf.2.31", "-mcpu=cortex_a73"]
common = target + [
    "-marm", "-O3", "-ffast-math", "-fno-strict-aliasing", "-fno-sanitize=undefined", "-fomit-frame-pointer", "-w",
    "-D_GNU_SOURCE", "-DNDEBUG", "-DNO_DYLIB", "-DNO_SOCKET", "-DP_HAVE_MMAP=1", "-DP_HAVE_POSIX_MEMALIGN=1",
    "-DDISABLE_MEM_LUTS=0", "-DGPU_NEON", "-DHAVE_CHD", "-DUSE_MINIZ", "-DHAVE_LIBRETRO", "-DNO_FRONTEND",
    "-DNDRC_THREAD", "-DUSE_ASYNC_CDROM", "-DUSE_ASYNC_GPU", "-DUSE_ASYNC_SPU", "-DHAVE_RTHREADS",
    "-I" + os.path.join(HERE, "..", "shim"), "-Iinclude", "-I" + CHDR + "/include", "-I" + MINIZ,
    "-Ideps/libretro-common/include", "-Ifrontend"]

extra = {
    "plugins/gpu_neon/psx_gpu_if.c": ["-DNEON_BUILD", "-DTEXTURE_CACHE_4BPP", "-DTEXTURE_CACHE_8BPP"],
    "frontend/main.c": ["-DBUILTIN_GPU=neon"], "libpcsxcore/misc.c": ["-DBUILTIN_GPU=neon"],
    "frontend/cspace.c": ["-DHAVE_bgr555_to_rgb565", "-DHAVE_bgr888_to_x"],
}


DFB = os.path.join(HERE, "..", "..", "dfb")
if HOST.endswith("psxdfb.c") or LIST:
    D = [os.path.join(DFB, "vendor", "src", d) for d in os.listdir(os.path.join(DFB, "vendor", "src"))][0]
    extra[HOST] = ["-D_REENTRANT", "-I" + os.path.join(DFB, "gen"), "-I" + os.path.join(D, "include"),
                   "-I" + os.path.join(D, "lib")]
    if LIST:
        extra[HOST] += ["-DHOST_LIST", "-I" + os.path.dirname(HOST)]


def compile_one(name):
    rel = os.path.basename(name) if os.path.isabs(name) else name
    obj = os.path.join(OBJ, rel.replace("/", "_").replace("\\", "_") + ".o")
    flags = list(extra.get(name, []))
    if name.startswith(CHDR + "/"):
        flags += ["-I" + LZMA + "/include"]
    if name.endswith("miniz.c"):
        flags += ["-DMINIZ_NO_STDIO", "-DMINIZ_NO_DEFLATE_APIS", "-DMINIZ_NO_ARCHIVE_APIS"]
    r = subprocess.run([ZIG, "cc"] + (flags + common if name == HOST and (LIST or name.endswith("psxdfb.c")) else common + flags) + ["-c", name, "-o", obj], cwd=SRC,
                       capture_output=True, text=True, errors="replace")
    return name, obj, r.returncode, r.stderr


os.makedirs(OBJ, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
    results = list(pool.map(compile_one, files))
failed = [(n, e) for n, _, code, e in results if code]
if failed:
    for n, e in failed:
        print("FAILED", n)
        for line in [l for l in e.splitlines() if "error" in l.lower()][:5]:
            print("   ", line[:260])
    raise SystemExit("%d file(s) failed to compile" % len(failed))

link = [ZIG, "cc"] + target + ["-O3", "-s"] + [o for _, o, _, _ in results] + \
       ["-o", OUT, "-lm", "-lpthread", "-ldl", "-lrt"]
r = subprocess.run(link, capture_output=True, text=True, errors="replace")
if r.returncode:
    print("\n".join(sorted(set(l[:240] for l in r.stderr.splitlines() if "error" in l or "undefined" in l))[:60]))
    raise SystemExit("link failed")
print("built", OUT, os.path.getsize(OUT), "bytes")
