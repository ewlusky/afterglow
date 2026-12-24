#!/bin/sh
# SynthCore's tests (synthtest.c says what each looks at). SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
#   sh apple/Core/synth/test/run.sh            the bench, the script (golden.txt), the oscillators (osctest.c), the waves one
#                                              can move through (wavetest.c), a wave of one's own (tabletest.c), unison
#                                              (manytest.c), one note after another and glides (linetest.c), the filter
#                                              (filttest.c), the modulation (modtest.c), the effects (fxtest.c; tonetest.c:
#                                              drive, equalizer, phaser, compressor and the order), what a sound looks like
#                                              (picturetest.c), threads, the parameters' generator
#   sh apple/Core/synth/test/run.sh asan       the same under AddressSanitizer and UndefinedBehaviorSanitizer
#   sh apple/Core/synth/test/run.sh tsan       the threads under ThreadSanitizer
#   sh apple/Core/synth/test/run.sh arm64      the bench and the script built for arm64 Linux and run in qemu
# CC chooses the compiler, RUN what runs the program.
set -e
here=$(cd "$(dirname "$0")" && pwd)
synth=$(cd "$here/.." && pwd)
root=$(cd "$synth/../../.." && pwd)
kind="${1:-plain}"
slow=
CC="${CC:-clang}"
brief=
RUN="${RUN:-}"
FLAGS="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-psabi"
case "$kind" in
  plain) ;;
  asan) slow=slow; FLAGS="$FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer" ;;
  tsan) FLAGS="$FLAGS -fsanitize=thread" ;;
  arm64) brief=brief; CC="${CC_ARM64:-clang --target=aarch64-linux-gnu}"; RUN="${RUN:-qemu-aarch64 -L /usr/aarch64-linux-gnu}" ;;
  *) echo "run.sh: plain, asan, tsan or arm64" >&2; exit 2 ;;
esac
out="$root/build/synth-$kind"
mkdir -p "$out"
for f in synth synth_params synth_fx synth_wave synth_table synth_follow; do
  # shellcheck disable=SC2086
  $CC $FLAGS -c -o "$out/$f.o" "$synth/$f.c"
done
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/synthtest" "$here/synthtest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm -lpthread
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/osctest" "$here/osctest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/wavetest" "$here/wavetest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/tabletest" "$here/tabletest.c" "$out/synth_table.o" "$out/synth_follow.o" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm -lpthread
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/manytest" "$here/manytest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/linetest" "$here/linetest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/filttest" "$here/filttest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/modtest" "$here/modtest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/fxtest" "$here/fxtest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/tonetest" "$here/tonetest.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
# shellcheck disable=SC2086
$CC $FLAGS -o "$out/picturetest" "$here/picturetest.c" "$synth/synth_picture.c" "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" -lm
T="$RUN $out/synthtest"
fails=0
if [ "$kind" != tsan ]; then
  # shellcheck disable=SC2086
  $T $brief || fails=$((fails + 1))
  # shellcheck disable=SC2086
  $T golden "$here/golden.txt" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  $RUN "$out/tabletest" ${brief:-$slow} || fails=$((fails + 1))
fi
# (their thousands of spectra take minutes in qemu, and the script has said already that arm64 makes the same sound)
if [ "$kind" != tsan ] && [ "$kind" != arm64 ]; then
  "$out/osctest" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/wavetest" $slow || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/manytest" $slow || fails=$((fails + 1))
  "$out/linetest" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/filttest" $slow || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/modtest" $slow || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/fxtest" $slow || fails=$((fails + 1))
  # shellcheck disable=SC2086
  "$out/tonetest" $slow || fails=$((fails + 1))
  "$out/picturetest" || fails=$((fails + 1))
fi
if [ "$kind" != arm64 ]; then
  $T threads "${SYNTH_THREAD_SECS:-3}" || fails=$((fails + 1))
  "$out/tabletest" threads "${SYNTH_THREAD_SECS:-3}" || fails=$((fails + 1))
fi
if [ "$kind" = plain ]; then
  # what the core asks of the system: memory once, and nothing that sounds different from one system to the next
  # (.._chk: the same memset and memcpy, which Apple's headers have look at the room there is; .._chkstk_darwin: Apple's
  # compiler looks, before a function with much on its stack, whether the thread's stack has room for it: a few
  # instructions of libpthread's, no call of the system; memset_pattern16: what Apple's compiler makes of a loop that
  # writes one number into a whole array)
  asked=$(nm -u "$out/synth.o" "$out/synth_params.o" "$out/synth_fx.o" "$out/synth_wave.o" "$out/synth_table.o" "$out/synth_follow.o" | awk 'NF && !/:$/ { print $NF }' | sed 's/^_//' | grep -vE '^(synth_.*|calloc|free|memset|memset_pattern16|memcpy|bzero|strcmp|_*(memset|memcpy)_chk|_*stack_chk_.*|_*chkstk_darwin)$' | sort -u)
  if [ -z "$asked" ]; then echo "ok   the core asks the system for nothing but memory"; else echo "FAIL the core asks the system for:" $asked; fails=$((fails + 1)); fi
  node "$here/genparams.mjs" || fails=$((fails + 1))
fi
if [ "$fails" -eq 0 ]; then echo "run.sh $kind: all passed"; else echo "run.sh $kind: $fails FAILED"; exit 1; fi
