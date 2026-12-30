#!/usr/bin/env bash
# Builds the browser version with Emscripten (in a container) into dist-web/.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p dist-web
podman run --rm --platform linux/amd64 -v "$PWD":/src:Z -w /src docker.io/emscripten/emsdk:latest \
  em++ -std=c++17 -O2 -sUSE_SDL=2 -sALLOW_MEMORY_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=callMain,FS,addRunDependency,removeRunDependency -lidbfs.js \
  -sENVIRONMENT=web -sMINIFY_HTML=0 --shell-file web/shell.html \
  src/main.cpp src/engine.cpp src/ui.cpp src/library.cpp src/menu.cpp -o dist-web/index.html
ls -la dist-web
