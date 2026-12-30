#!/usr/bin/env bash
# Cross-builds the groovebox for the RG35XX Plus (aarch64) inside an arm64
# Debian container (emulated via qemu binfmt). Old glibc keeps it compatible
# with Knulli; SDL2 is linked dynamically against the copy on the device.
set -euo pipefail
cd "$(dirname "$0")/.."
ENGINE=${ENGINE:-$(command -v podman || command -v docker)}
"$ENGINE" run --rm --platform linux/arm64 -v "$PWD":/src:Z -w /src docker.io/library/debian:bookworm bash -c '
  set -e
  apt-get update -qq >/dev/null
  apt-get install -y -qq --no-install-recommends g++ cmake make libsdl2-dev >/dev/null
  cmake -S . -B build-arm64 -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build-arm64 -j"$(nproc)"
  ./build-arm64/sinusbox --render /tmp/test.wav 10
'
rm -rf dist && mkdir -p dist/sinusbox
cp build-arm64/sinusbox dist/sinusbox/sinusbox
cp port/Sinusbox.sh dist/
echo "built dist/"
