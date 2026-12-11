#!/bin/sh
# Build lfc (ROLI's own LittleFoot compiler and VM, from roli_blocks_basics, ISC) and compile AFTERGLOW GRID with it.
#   sh pad/lfc/build.sh [workdir]      -> pad/afterglow-grid.bin (fails if it differs from the committed one, with CHECK=1)
set -e
here=$(cd "$(dirname "$0")" && pwd); pad=$(dirname "$here"); work=${1:-${TMPDIR:-/tmp}/ag-lfc}
mkdir -p "$work"; cd "$work"
if [ ! -d roli_blocks_basics ]; then
  git clone -q https://github.com/WeAreROLI/roli_blocks_basics.git && git -C roli_blocks_basics checkout -q 212ba4e
fi
if [ ! -d JUCE ]; then
  git clone -q --filter=blob:none --sparse --branch 7.0.12 --depth 1 https://github.com/juce-framework/JUCE.git
  git -C JUCE sparse-checkout set modules/juce_core
fi
if [ ! -f juce_core.o ]; then
  printf '#define JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED 1\n#define JUCE_STANDALONE_APPLICATION 1\n#define JUCE_USE_CURL 0\n#define JUCE_WEB_BROWSER 0\n#define JUCE_LOAD_CURL_SYMBOLS_LAZILY 0\n#include <juce_core/juce_core.cpp>\n' > juce_core_unity.cpp
  g++ -std=c++17 -O1 -w -DNDEBUG=1 -IJUCE/modules -c juce_core_unity.cpp -o juce_core.o
fi
cp "$here/lfc.cpp" "$here/natives.inc" .
g++ -std=c++17 -O1 -w -DNDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_STANDALONE_APPLICATION=1 -DJUCE_USE_CURL=0 \
    -IJUCE/modules -Iroli_blocks_basics/littlefoot -I. lfc.cpp juce_core.o -o lfc -lpthread -ldl
cp "$pad/AfterglowGrid.littlefoot" .
./lfc compile AfterglowGrid.littlefoot out.bin roli_blocks_basics/littlefoot/scripts/LittleFootLibrary | head -1
if [ "${CHECK:-0}" = 1 ]; then cmp out.bin "$pad/afterglow-grid.bin" && echo "afterglow-grid.bin is up to date"; else cp out.bin "$pad/afterglow-grid.bin"; fi
echo "lfc: $work/lfc"
