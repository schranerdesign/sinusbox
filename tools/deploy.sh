#!/bin/bash
# Copy the device build to the RG35XX over WiFi (SSH).
# Usage: tools/deploy.sh <ip-address>   (build first with tools/build-device.sh)
set -e
HOST="${1:?usage: tools/deploy.sh <ip-address>}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST=/userdata/roms/ports
[ -x "$ROOT/dist/sinusbox/sinusbox" ] || { echo "no device build: run tools/build-device.sh"; exit 1; }
# the song library in sinusbox/data stays as it is on the device
ssh "root@$HOST" "mkdir -p $DEST/sinusbox"
scp "$ROOT/dist/sinusbox/sinusbox" "root@$HOST:$DEST/sinusbox/sinusbox.new"
scp "$ROOT/dist/Sinusbox.sh" "root@$HOST:$DEST/Sinusbox.sh"
ssh "root@$HOST" "mv $DEST/sinusbox/sinusbox.new $DEST/sinusbox/sinusbox && chmod +x $DEST/sinusbox/sinusbox $DEST/Sinusbox.sh && sync"
echo "deployed to $HOST"
