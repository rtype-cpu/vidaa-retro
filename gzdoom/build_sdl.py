"""Builds SDL2 for the TV (static library into gzdoom/prefix) with the VIDAA screen and sound drivers.

The drivers live in their own repository, sdl2-vidaa (https://github.com/rtype-cpu/sdl2-vidaa).
This script runs its build.py on vendor/SDL2 and copies the result into prefix/.

Usage: python build_sdl.py <sdl2-vidaa folder> [zig executable]
       (needs vendor/SDL2 at release-2.32.8, see README.md)
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) < 2:
    raise SystemExit(__doc__)
VIDAA = os.path.abspath(sys.argv[1])
cmd = [sys.executable, os.path.join(VIDAA, "build.py"), "--sdl", os.path.join(HERE, "vendor", "SDL2")]
if len(sys.argv) > 2:
    cmd += ["--zig", sys.argv[2]]
if subprocess.run(cmd).returncode:
    raise SystemExit("building SDL2 failed")
for name in ("libSDL2.a", "libSDL2main.a"):
    os.makedirs(os.path.join(HERE, "prefix", "lib"), exist_ok=True)
    shutil.copyfile(os.path.join(VIDAA, "prefix", "lib", name), os.path.join(HERE, "prefix", "lib", name))
shutil.copytree(os.path.join(VIDAA, "prefix", "include", "SDL2"), os.path.join(HERE, "prefix", "include", "SDL2"),
                dirs_exist_ok=True)
print("SDL2 is in", os.path.join(HERE, "prefix"))
