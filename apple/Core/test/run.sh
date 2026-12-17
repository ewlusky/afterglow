#!/bin/sh
# GlowCore's tests – builds the native engine and checks it against the page's.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Core/test/run.sh            the plain build: golden (every mode), the layer's checks, a pretend Lightpad
#                                        and a pretend LUMI keyboard, threads
#   sh apple/Core/test/run.sh asan       the same under AddressSanitizer and UndefinedBehaviorSanitizer
#   sh apple/Core/test/run.sh tsan       the threads under ThreadSanitizer
#   sh apple/Core/test/run.sh arm64      the golden scripts built for arm64 Linux and run in qemu (the iPhone's and the
#                                        iPad's kind of chip; needs gcc-aarch64-linux-gnu's libc and qemu-user)
# CC chooses the compiler (clang: glow_copy.h needs its pragma), RUN what runs the program. The judge is golden.mjs:
# the page's engine made golden/*.expect, and `node apple/Core/test/golden.mjs` checks that it still does.
set -e
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/.." && pwd)
root=$(cd "$core/../.." && pwd)
kind="${1:-plain}"
CC="${CC:-clang}"
RUN="${RUN:-}"
FLAGS="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function"
LIBS="-lm -lpthread"
case "$kind" in
  plain) ;;
  asan) FLAGS="$FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer" ;;
  tsan) FLAGS="$FLAGS -fsanitize=thread" ;;
  arm64) CC="${CC_ARM64:-clang --target=aarch64-linux-gnu}"; RUN="${RUN:-qemu-aarch64 -L /usr/aarch64-linux-gnu}" ;;
  *) echo "run.sh: plain, asan, tsan or arm64" >&2; exit 2 ;;
esac
out="$root/build/glow-$kind"
mkdir -p "$out"
# shellcheck disable=SC2086
$CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/glowtest" \
  "$here/glowtest.c" "$core/glowcore.c" "$core/glow_roli.c" "$core"/copies/*.c $LIBS
# shellcheck disable=SC2086
$CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/rolitest" \
  "$here/rolitest.c" "$core/glowcore.c" "$core/glow_roli.c" "$core"/copies/*.c $LIBS
T="$RUN $out/glowtest"
R="$RUN $out/rolitest"
fails=0

if [ "$kind" != tsan ]; then
  for s in "$here"/golden/*.txt; do
    name=$(basename "$s" .txt)
    for mode in plain chunks stamp host; do
      # shellcheck disable=SC2086
      if $T play "$s" 128 $mode 11 > "$out/$name.$mode" && cmp -s "$out/$name.$mode" "$here/golden/$name.expect"; then
        echo "ok   $name, $mode: the native engine makes what the page's engine made, to the last bit ($(wc -l < "$out/$name.$mode") checkpoints)"
      else
        echo "FAIL $name, $mode: not the page's engine's sound"; diff "$out/$name.$mode" "$here/golden/$name.expect" | head -4; fails=$((fails + 1))
      fi
    done
    # 32 frames at a time, as the apps run: the knobs' glides are spread over four blocks, so not bit for bit the
    # page's sound; but how the host asks for it must still not matter
    # shellcheck disable=SC2086
    $T play "$s" 32 plain 5 > "$out/$name.q32" || { echo "FAIL $name at 32 frames: a checkpoint was too quiet"; fails=$((fails + 1)); }
    for mode in chunks stamp host; do
      # shellcheck disable=SC2086
      if $T play "$s" 32 $mode 23 > "$out/$name.q32.$mode" && cmp -s "$out/$name.q32.$mode" "$out/$name.q32"; then
        echo "ok   $name at 32 frames, $mode: the same sound however the host asks for it"
      else
        echo "FAIL $name at 32 frames, $mode"; fails=$((fails + 1))
      fi
    done
  done
fi
if [ "$kind" != tsan ]; then
  # a Lightpad and a LUMI keyboard, each a pretend one, through the native layer (rolitest.c)
  # shellcheck disable=SC2086
  $R unit "$root/pad/afterglow-grid.bin" || fails=$((fails + 1))
fi
if [ "$kind" != arm64 ]; then
  if [ "$kind" != tsan ]; then
    # shellcheck disable=SC2086
    $T unit "$here/golden" || fails=$((fails + 1))
  fi
  # shellcheck disable=SC2086
  $T threads "${GLOW_THREAD_SECS:-3}" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  $R threads "${GLOW_THREAD_SECS:-3}" || fails=$((fails + 1))
fi
if [ "$fails" -eq 0 ]; then echo "run.sh $kind: all passed"; else echo "run.sh $kind: $fails FAILED"; exit 1; fi
