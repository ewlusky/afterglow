#!/bin/sh
# TRIO's checks on made-up presets: built plain, then under AddressSanitizer and UndefinedBehaviorSanitizer.
#   sh apple/Core/trio/test/run.sh
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
set -e
here=$(cd "$(dirname "$0")" && pwd)
trio=$(cd "$here/.." && pwd)
root=$(cd "$trio/../../.." && pwd)
CC="${CC:-clang}"
out="$root/build/trio"
mkdir -p "$out"
FLAGS="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function"
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/triotest" "$here/triotest.c" "$trio/trio.c" "$trio/trio_patch.c" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/trio_render" "$trio/tools/trio_render.c" "$trio/trio.c" "$trio/trio_patch.c" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/trio_read" "$trio/tools/trio_read.c" "$trio/trio.c" "$trio/trio_patch.c" -lm
"$out/triotest"
if [ "${TRIO_SAN:-1}" = 1 ]; then
  # shellcheck disable=SC2086
  $CC $FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
    -o "$out/triotest-san" "$here/triotest.c" "$trio/trio.c" "$trio/trio_patch.c" -lm
  "$out/triotest-san" > "$out/san.txt" || { cat "$out/san.txt"; exit 1; }
  echo "ok   the same checks under AddressSanitizer and UndefinedBehaviorSanitizer"
fi
