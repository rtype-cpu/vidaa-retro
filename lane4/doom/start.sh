#!/bin/sh
# Starts PrBoom as an alvidaa Lane 4 app. The program folder is read-only there; HOME is the app's own
# writable folder (/APPS/alvidaa/app-data/doom). Your game file goes in HOME. Everything this script
# makes, and the saved games, are in HOME/run.
app="${ALVIDAA_APP_DIR:-$PWD}"
run="$HOME/run"

game=""
for f in "$HOME/doom.wad" "$HOME"/*.wad "$HOME"/*.WAD /APPS/doom/doom.wad; do
  case "$f" in */prboom.wad) continue ;; esac      # PrBoom's own data, not a game
  if [ -f "$f" ] && [ -r "$f" ]; then game="$f"; break; fi
done
if [ -z "$game" ]; then
  echo "No game file. Copy yours (DOOM.WAD, DOOM2.WAD, freedoom1.wad ...) to $HOME/"
  exit 1
fi

# Picture size and drawing threads: lines 2 and 3 of HOME/game.txt, if you made one. Line 1 is not used.
size=1600x1000
threads=4
if [ -r "$HOME/game.txt" ]; then
  { read -r skip; read -r a; read -r b; } < "$HOME/game.txt"
  [ -n "$a" ] && size="$a"
  [ -n "$b" ] && threads="$b"
fi

mkdir -p "$run/save" || exit 1
# Links left from an earlier start, so an old game file is never used by mistake.
for f in "$run"/*.wad "$run"/*.WAD; do
  [ -L "$f" ] && rm -f "$f"
done
name="${game##*/}"
ln -s "$app/prboom.wad" "$run/prboom.wad" || exit 1
ln -s "$game" "$run/$name" || exit 1
printf '%s\n%s\n%s\n' "$name" "$size" "$threads" > "$run/game.txt" || exit 1

echo "game file: $game"
exec "$app/bin/doomdfb" "$run" 864000 play
