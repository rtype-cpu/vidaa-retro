#!/usr/bin/env bash
# Builds vendor/geolith.wasm from the official libretro/geolith-libretro source with the Zig compiler.
# Run from anywhere: bash D:/AI/TV/neogeo/build.sh [extra compiler flags]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)"
ZIG="$HERE/../tools/zig/zig-x86_64-windows-0.17.1/zig.exe"
SRC="$HERE/vendor/src/geolith-libretro-f91bfdee1e821c4078cea68187f72d7ee0f59d1b"
OUT="$HERE/vendor/geolith.wasm"

FILES=()
# cartridge core; geo_cue.c and geo_chd.c (CD disc images) are replaced by stubs.c
for f in geo geo_cd geo_disc geo_lc8951 geo_lspc geo_m68k geo_memcard geo_mixer geo_neo geo_rtc \
         geo_serial geo_vfs geo_ymfm geo_z80; do
  FILES+=("$SRC/src/$f.c")
done
FILES+=("$SRC/src/m68k/m68kcpu.c" "$SRC/src/m68k/m68kops.c" "$SRC/src/z80/z80.c"
        "$SRC/src/ymfm/ymfm_adpcm.c" "$SRC/src/ymfm/ymfm_opn.c" "$SRC/src/ymfm/ymfm_ssg.c"
        "$SRC/deps/miniz/miniz.c" "$SRC/deps/speex/resample.c"
        "$HERE/wrapper.c" "$HERE/stubs.c")

"$ZIG" cc -target wasm32-wasi -mexec-model=reactor -O3 -msimd128 -flto \
  -DNDEBUG -fsigned-char -fno-strict-aliasing -fno-sanitize=undefined -w \
  -I"$HERE/shim" -I"$SRC/src" -I"$SRC/deps" -I"$SRC/deps/miniz" -I"$SRC/deps/libretro-common/include" \
  -Wl,--export-memory -z stack-size=1048576 -Wl,--initial-memory=134217728 -s \
  "$@" "${FILES[@]}" -o "$OUT"
ls -l "$OUT"
