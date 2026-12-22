#!/bin/sh
# SOLO on the bench: builds the engine and its made-up-preset test with the native apps' flags and runs it.
#   sh apple/Core/solo/test/run.sh [plain|asan]
set -e
here=$(cd "$(dirname "$0")" && pwd); solo="$here/.."; out=${TMPDIR:-/tmp}/solotest.$$
flags="-std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -ffp-contract=off"
[ "${1:-plain}" = asan ] && flags="$flags -g -fsanitize=address,undefined -fno-omit-frame-pointer"
${CC:-cc} $flags -o "$out" "$here/solotest.c" "$solo/solo.c" "$solo/solo_patch.c" -lm
${CC:-cc} $flags -o "$out.render" "$solo/tools/solo_render.c" "$solo/solo.c" "$solo/solo_patch.c" -lm
"$out"; status=$?; rm -f "$out" "$out.render"; exit $status
