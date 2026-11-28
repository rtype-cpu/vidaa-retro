#!/usr/bin/env bash
# Builds vendor/snes9x2005.wasm from the official libretro source with the Zig compiler.
# Run from anywhere: bash D:/AI/TV/snes/build.sh [extra compiler flags]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)"
ZIG="$HERE/../tools/zig/zig-x86_64-windows-0.17.1/zig.exe"
SRC="$HERE/vendor/src/snes9x2005-a79dfe9047e7fec58808aefe48ad2bf499c7af11"
OUT="$HERE/vendor/snes9x2005.wasm"

# The same file list as the project's Makefile (standard sound processor).
FILES=()
for f in c4 c4emu cheats2 cheats clip cpu cpuexec cpuops data dma dsp1 fxemu fxinst gfx getset globals \
         memmap obc1 ppu sa1 sa1cpu sdd1 sdd1emu seta010 seta011 seta018 seta spc7110 spc7110dec srtc tile \
         apu soundux spc700; do
  FILES+=("$SRC/source/$f.c")
done
FILES+=("$SRC/libretro.c" "$HERE/wrapper.c")

"$ZIG" cc -target wasm32-wasi -mexec-model=reactor -O3 -msimd128 -flto \
  -DLOAD_FROM_MEMORY -DLAGFIX -DNDEBUG -fno-strict-aliasing -fno-sanitize=undefined -w \
  -I"$SRC/source" -I"$SRC" -I"$SRC/libretro-common/include" \
  -Wl,--export-memory -z stack-size=1048576 -Wl,--initial-memory=67108864 -s \
  "$@" "${FILES[@]}" -o "$OUT"
ls -l "$OUT"
