#!/bin/bash
# Knulli port launcher: copy this file and the groovebox/ folder to /userdata/roms/ports/
DIR="$(cd "$(dirname "$0")" && pwd)/groovebox"
cd "$DIR" || exit 1
export GROOVEBOX_FULLSCREEN=1
./groovebox "$DIR/groovebox.proj" > "$DIR/log.txt" 2>&1
