#!/usr/bin/env bash
# Packs the release zips from dist/ (run tools/build-device.sh first) and art/.
#   release/Sinusbox-knulli.zip      unpack into roms/ports on a Knulli card
#   release/Sinusbox-portmaster.zip  PortMaster: ArkOS, ROCKNIX, muOS, Knulli, CrossMix, TrimUI ...
set -euo pipefail
cd "$(dirname "$0")/.."
[ -x dist/sinusbox/sinusbox ] || { echo "run tools/build-device.sh first"; exit 1; }
rm -rf release && mkdir -p release/knulli/sinusbox release/knulli/images release/pm/sinusbox

cp dist/Sinusbox.sh release/knulli/
cp dist/sinusbox/sinusbox LICENSE release/knulli/sinusbox/
cp art/marquee.png release/knulli/images/sinusbox-marquee.png
cp art/cover.png release/knulli/images/sinusbox-cover.png
cp art/screen.png release/knulli/images/sinusbox-image.png

cp port/portmaster/Sinusbox.sh release/pm/
cp dist/sinusbox/sinusbox LICENSE port/portmaster/port.json port/portmaster/gameinfo.xml release/pm/sinusbox/
cp art/marquee.png art/cover.png release/pm/sinusbox/
cp art/screen.png release/pm/sinusbox/screenshot.png
chmod +x release/knulli/Sinusbox.sh release/pm/Sinusbox.sh

(cd release/knulli && bsdtar -a -cf ../Sinusbox-knulli.zip Sinusbox.sh sinusbox images)
(cd release/pm && bsdtar -a -cf ../Sinusbox-portmaster.zip Sinusbox.sh sinusbox)
rm -rf release/knulli release/pm
ls -l release
