"""Builds padsetup for the TV.

    python build_padsetup.py <sdl2-vidaa folder> <zig executable>

Needs SDL2 already built in the sdl2-vidaa folder (its build.py makes prefix/).
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) < 3:
    raise SystemExit(__doc__)
prefix = os.path.join(os.path.abspath(sys.argv[1]), "prefix")
out = os.path.join(HERE, "padsetup")
cmd = [sys.argv[2], "cc", "-target", "arm-linux-gnueabihf.2.31", "-mcpu=cortex_a73", "-O2", "-s", "-w", "-D_REENTRANT", "-D_GNU_SOURCE",
       "-ffile-prefix-map=%s=padsetup" % HERE.replace("\\", "/"),
       "-I" + os.path.join(prefix, "include", "SDL2"), os.path.join(HERE, "padsetup.c"),
       os.path.join(prefix, "lib", "libSDL2.a"), "-o", out, "-lm", "-ldl", "-lpthread", "-lrt"]
r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
if r.returncode:
    print((r.stdout + r.stderr)[-3000:])
    raise SystemExit("build failed")
print("built", out, os.path.getsize(out), "bytes")
