#!/bin/sh
# Builds the iPad web apps into ipad/dist/: the engine as WebAssembly (clang, wasm32, freestanding) and the pages.
#   sh ipad/build.sh            -> ipad/dist/atelier/
# Needs clang and wasm-ld with the wasm32 target (any recent LLVM). No ROLI audio is ever part of a build.
set -e
here=$(cd "$(dirname "$0")" && pwd)
app="$here/../app"
out="$here/dist"
mkdir -p "$out/atelier"
# 24 voices (the FM-1 has 10): an iPad has the room. AG_SPLIT only decides which of the two busses a voice mixes into.
clang --target=wasm32 -O2 -ffreestanding -nostdlib -std=c99 -Wall -Wno-unused-function \
  -DAG_VOICES=24 -DAG_SPLIT=12 -I"$app" \
  -Wl,--no-entry -Wl,--export-memory -Wl,--strip-all -Wl,-z,stack-size=65536 \
  -o "$out/engine.wasm" "$here/core/glue.c" "$app/ag_engine.c" "$app/ag_play.c" "$app/ag_bank.c"
if command -v wasm-objdump >/dev/null 2>&1; then wasm-objdump -x -j Import "$out/engine.wasm" | grep -q 'func\[' && { echo "engine.wasm imports something" >&2; exit 1; }; fi
cp "$out/engine.wasm" "$out/atelier/engine.wasm"
cp "$here/core/engine.js" "$here/core/worklet.js" "$here/core/surface.js" "$out/atelier/"
cp "$here/atelier/index.html" "$here/atelier/atelier.css" "$here/atelier/atelier.js" "$here/atelier/manifest.webmanifest" "$here/atelier/sw.js" "$here/atelier/icon-180.png" "$here/atelier/icon-512.png" "$out/atelier/"
ls -l "$out/atelier"
