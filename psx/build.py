"""Builds vendor/pcsx.wasm from the official libretro/pcsx_rearmed source with the Zig compiler.

The file list and flags follow the project's own Makefile, using its "emscripten" settings:
interpreter (no recompiler exists for WebAssembly) and no threads. The graphics renderer is
"unai", the project's fast one for weak processors: its web build uses the NEON renderer through
SIMD headers that only Emscripten ships.
Usage: python build.py [extra compiler flags]
"""
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ZIG = os.path.join(HERE, "..", "tools", "zig", "zig-x86_64-windows-0.17.1", "zig.exe")
SRC = os.path.join(HERE, "vendor", "src", "pcsx_rearmed-0f544ce1d18ac7dd114cb8f5507f01a29d3cd58c")
OBJ = os.path.join(HERE, "vendor", "obj")
OUT = os.path.join(HERE, "vendor", "pcsx.wasm")

CHDR = "deps/libchdr"
LZMA = CHDR + "/deps/lzma-26.02"
ZSTD = CHDR + "/deps/zstd-1.5.7"
MINIZ = CHDR + "/deps/miniz-3.1.2"

core = ("cdriso cdrom cdrom-async cheat database decode_xa mdec misc plugins ppf psxbios psxcommon "
        "psxcounters psxdma psxhw psxinterpreter psxmem psxevents r3000a sio spu gpu pad gte gte_nf "
        "gte_divider").split()
files = ["libpcsxcore/%s.c" % n for n in core]
files += ["libpcsxcore/new_dynarec/emu_if.c"]
files += ["plugins/dfsound/%s.c" % n for n in "dma freeze registers spu out nullsnd".split()]
files += ["plugins/gpulib/%s.c" % n for n in "gpu vout_pl prim".split()]
files += ["plugins/gpu_unai/gpulib_if.cpp"]
files += [CHDR + "/src/libchdr_%s.c" % n for n in
          ("bitstream cdrom chd codec_cdfl codec_cdlz codec_cdzl codec_cdzs codec_flac codec_huff "
           "codec_lzma codec_zlib codec_zstd flac huffman").split()]
files += [LZMA + "/src/LzmaDec.c", ZSTD + "/zstddeclib.c", MINIZ + "/miniz.c",
          "frontend/cspace.c", "frontend/libretro.c", "frontend/main.c", "frontend/plugin.c",
          "deps/libretro-common/compat/compat_strl.c", "deps/libretro-common/file/file_path.c",
          "deps/libretro-common/string/stdstring.c", "deps/libretro-common/compat/compat_posix_string.c"]
files += [os.path.join(HERE, "wrapper.c")]

common = ["-target", "wasm32-wasi", "-O3", "-ffast-math", "-msimd128", "-ftree-vectorize", "-flto",
          "-fno-strict-aliasing", "-fno-sanitize=undefined", "-w",
          "-DNDEBUG", "-DNO_DYLIB", "-DNO_SOCKET", "-DP_HAVE_MMAP=0", "-DP_HAVE_POSIX_MEMALIGN=0",
          "-DDISABLE_MEM_LUTS=0", "-DDRC_DISABLE", "-DGPU_UNAI", "-DUSE_GPULIB=1", "-DGPU_UNAI_NO_OLD", "-DHAVE_CHD", "-DUSE_MINIZ",
          "-DHAVE_LIBRETRO", "-DNO_FRONTEND",
          "-I" + os.path.join(HERE, "shim"), "-Iinclude", "-I" + CHDR + "/include", "-I" + MINIZ,
          "-Ideps/libretro-common/include", "-Ifrontend"] + sys.argv[1:]

extra = {"plugins/gpu_unai/gpulib_if.cpp": ["-DREARMED", "-fno-exceptions", "-fno-rtti"],
         "frontend/main.c": ["-DBUILTIN_GPU=unai"], "libpcsxcore/misc.c": ["-DBUILTIN_GPU=unai"]}


def compile_one(name):
    stem = os.path.splitext(os.path.relpath(name, HERE) if os.path.isabs(name) else name)[0]
    obj = os.path.join(OBJ, stem.replace("/", "_").replace("\\", "_") + ".o")
    compiler = "c++" if name.endswith(".cpp") else "cc"
    flags = list(extra.get(name, []))
    if name.startswith(CHDR + "/"):
        flags += ["-I" + LZMA + "/include"]
    if name.endswith("miniz.c"):
        flags += ["-DMINIZ_NO_STDIO", "-DMINIZ_NO_DEFLATE_APIS", "-DMINIZ_NO_ARCHIVE_APIS"]
    r = subprocess.run([ZIG, compiler] + common + flags + ["-c", name, "-o", obj], cwd=SRC,
                       capture_output=True, text=True, errors="replace")
    return name, obj, r.returncode, r.stderr


os.makedirs(OBJ, exist_ok=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
    results = list(pool.map(compile_one, files))
failed = [(n, e) for n, _, code, e in results if code]
if failed:
    for n, e in failed:
        lines = [l for l in e.splitlines() if "error" in l.lower()][:4]
        print("FAILED", n)
        for l in lines:
            print("   ", l[:260])
    raise SystemExit("%d file(s) failed to compile" % len(failed))

link = [ZIG, "c++", "-target", "wasm32-wasi", "-mexec-model=reactor", "-O3", "-msimd128", "-flto",
        "-Wl,--export-memory", "-z", "stack-size=4194304", "-Wl,--initial-memory=134217728",
        "-Wl,--max-memory=536870912", "-s"] + [obj for _, obj, _, _ in results] + ["-o", OUT]
r = subprocess.run(link, capture_output=True, text=True, errors="replace")
if r.returncode:
    print("\n".join(sorted(set(l[:240] for l in r.stderr.splitlines() if "error" in l or "undefined" in l))[:60]))
    raise SystemExit("link failed")
print("built", OUT, os.path.getsize(OUT), "bytes")
