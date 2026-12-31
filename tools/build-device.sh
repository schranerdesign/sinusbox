#!/usr/bin/env bash
# Cross-builds Sinusbox for arm64 handhelds inside an arm64 Debian buster
# container (emulated via qemu binfmt). Buster's old glibc (2.28) keeps the
# binary running on old and new firmwares alike (ArkOS, TrimUI, muOS, Knulli,
# ROCKNIX). SDL2 is linked dynamically against the copy on the device.
set -euo pipefail
cd "$(dirname "$0")/.."
ENGINE=${ENGINE:-$(command -v podman || command -v docker)}
"$ENGINE" run --rm --platform linux/arm64 -v "$PWD":/src:Z -w /src docker.io/library/debian:buster bash -c '
  set -e
  printf "deb http://archive.debian.org/debian buster main\ndeb http://archive.debian.org/debian-security buster/updates main\n" > /etc/apt/sources.list
  apt-get -o Acquire::Check-Valid-Until=false update -qq >/dev/null
  apt-get install -y -qq --no-install-recommends g++ cmake make libsdl2-dev >/dev/null
  rm -rf build-arm64 && cmake -S . -B build-arm64 -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build-arm64 -- -j"$(nproc)"
  ./build-arm64/sinusbox --render /tmp/test.wav 10
'
rm -rf dist && mkdir -p dist/sinusbox
cp build-arm64/sinusbox dist/sinusbox/sinusbox
cp port/Sinusbox.sh dist/
echo "built dist/"
