#!/bin/sh
# TRIO's checks on made-up presets, and the step page's (apple/Core/band/band_seq.c): built plain, then under AddressSanitizer and UndefinedBehaviorSanitizer.
#   sh apple/Core/trio/test/run.sh
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
set -e
here=$(cd "$(dirname "$0")" && pwd)
trio=$(cd "$here/.." && pwd)
root=$(cd "$trio/../../.." && pwd)
CC="${CC:-clang}"
out="$root/build/trio"
band="$trio/../band/band_seq.c"
rack="$trio/../rack"
mkdir -p "$out"
FLAGS="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Werror=unused-function -Wno-missing-field-initializers"
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/triotest" "$here/triotest.c" "$trio/trio.c" "$trio/trio_patch.c" "$band" "$rack"/*.c -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/trio_render" "$trio/tools/trio_render.c" "$trio/trio.c" "$trio/trio_patch.c" "$band" "$rack"/*.c -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/trio_read" "$trio/tools/trio_read.c" "$trio/trio.c" "$trio/trio_patch.c" "$band" "$rack"/*.c -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/seqtest" "$here/seqtest.c" "$band" -lm
"$out/triotest"
"$out/seqtest"
if [ "${TRIO_SAN:-1}" = 1 ]; then
  # shellcheck disable=SC2086
  $CC $FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
    -o "$out/triotest-san" "$here/triotest.c" "$trio/trio.c" "$trio/trio_patch.c" "$band" "$rack"/*.c -lm
  "$out/triotest-san" > "$out/san.txt" || { cat "$out/san.txt"; exit 1; }
  # shellcheck disable=SC2086
  $CC $FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
    -o "$out/seqtest-san" "$here/seqtest.c" "$band" -lm
  "$out/seqtest-san" > "$out/san.txt" || { cat "$out/san.txt"; exit 1; }
  echo "ok   the same checks under AddressSanitizer and UndefinedBehaviorSanitizer"
fi
