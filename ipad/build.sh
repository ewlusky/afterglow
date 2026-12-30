#!/bin/sh
# Builds the iPad web apps into ipad/dist/: the engine as WebAssembly (clang, wasm32, freestanding) and the pages.
#   sh ipad/build.sh            -> ipad/dist/atelier/ (ATELIER) and ipad/dist/afterglow/ (AFTERGLOW for iPad)
# Needs clang and wasm-ld with the wasm32 target (any recent LLVM). No ROLI audio is ever part of a build.
set -e
here=$(cd "$(dirname "$0")" && pwd)
app="$here/../app"
out="$here/dist"
mkdir -p "$out/atelier" "$out/afterglow"
# 24 voices (the FM-1 has 10): an iPad has the room. AG_SPLIT only decides which of the two busses a voice mixes into.
# AG_PCM: a person's own sounds as 16-bit PCM in 24 slots of 512 zones each (no flash bank, no QOA); the memory grows
# as the page puts them in (up to 2 GB). AG_PARTS + AG_GROOVE: ATELIER Drums (a kit's pads as parts of any kit, with
# their own knobs; the groove on the loops' clock).
clang --target=wasm32 -O2 -ffreestanding -nostdlib -std=c99 -Wall -Werror=unused-function \
  -DAG_VOICES=24 -DAG_SPLIT=12 -DAG_PCM -DAG_PARTS -DAG_GROOVE -DAGB_SOUNDS=24 -DAGB_ZONES=12288 -DAGB_SAMPLES=12288 -I"$app" \
  -Wl,--no-entry -Wl,--export-memory -Wl,--strip-all -Wl,-z,stack-size=65536 -Wl,--max-memory=2147483648 \
  -o "$out/engine.wasm" "$here/core/glue.c" "$app/ag_engine.c" "$app/ag_play.c" "$app/ag_bank.c" "$app/ag_pad.c" "$app/ag_grid.c"
if command -v wasm-objdump >/dev/null 2>&1; then wasm-objdump -x -j Import "$out/engine.wasm" | grep -q 'func\[' && { echo "engine.wasm imports something" >&2; exit 1; }; fi
cp "$out/engine.wasm" "$out/atelier/engine.wasm"
cp "$here/core/engine.js" "$here/core/worklet.js" "$here/core/surface.js" "$here/core/zip.js" "$here/core/packs.js" "$here/core/library.js" "$here/core/flac.js" "$here/core/lightpad.js" "$here/core/bounce.js" "$out/atelier/"
cp "$here/atelier/index.html" "$here/atelier/atelier.css" "$here/atelier/atelier.js" "$here/atelier/drums.js" "$here/atelier/manifest.webmanifest" "$here/atelier/sw.js" "$here/atelier/icon-180.png" "$here/atelier/icon-512.png" "$out/atelier/"
# AFTERGLOW for iPad: the same engine and core, its own page
cp "$out/engine.wasm" "$out/afterglow/engine.wasm"
cp "$here/core/engine.js" "$here/core/worklet.js" "$here/core/surface.js" "$here/core/zip.js" "$here/core/packs.js" "$here/core/library.js" "$here/core/flac.js" "$here/core/lightpad.js" "$here/core/bounce.js" "$out/afterglow/"
cp "$here/afterglow/index.html" "$here/afterglow/afterglow.css" "$here/afterglow/afterglow.js" "$here/afterglow/manifest.webmanifest" "$here/afterglow/sw.js" "$here/afterglow/icon-180.png" "$here/afterglow/icon-512.png" "$out/afterglow/"
ls -l "$out/atelier" "$out/afterglow"
