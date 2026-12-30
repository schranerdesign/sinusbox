#!/bin/bash
# Knulli port launcher: copy this file and the sinusbox/ folder to /userdata/roms/ports/
DIR="$(cd "$(dirname "$0")" && pwd)/sinusbox"
cd "$DIR" || exit 1
export SINUSBOX_FULLSCREEN=1
./sinusbox "$DIR/data" > "$DIR/log.txt" 2>&1
