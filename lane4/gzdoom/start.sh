#!/bin/sh
# Starts GZDoom as an alvidaa Lane 4 app. The program folder is read-only there; HOME is the app's own
# writable folder (/APPS/alvidaa/app-data/gzdoom), where the settings and saved games are kept. Your game
# file goes in HOME too, or in the Doom app's folder, so that one copy serves both.
app="${ALVIDAA_APP_DIR:-$PWD}"

game=""
for f in "$HOME/doom.wad" "$HOME"/*.wad "$HOME"/*.WAD \
         "${HOME%/*}/doom/doom.wad" "${HOME%/*}/doom"/*.wad "${HOME%/*}/doom"/*.WAD /APPS/doom/doom.wad; do
  case "$f" in */prboom.wad) continue ;; esac      # PrBoom's own data, not a game
  if [ -f "$f" ] && [ -r "$f" ]; then game="$f"; break; fi
done
if [ -z "$game" ]; then
  echo "No game file. Copy yours (DOOM.WAD, DOOM2.WAD, freedoom1.wad ...) to $HOME/"
  exit 1
fi

echo "game file: $game"
export TV_GZ_HOME="$HOME"
exec "$app/bin/gzdoom" -iwad "$game" +exec "$app/bin/autoexec.cfg"
