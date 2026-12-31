#!/bin/sh
# The effects' own places (chainrace.c), cables between modules (cablerace.c), and a player's two sounds (tworace.c), each with two threads, under a checker:
#   sh apple/Core/test/chainrace.sh tsan|asan [seconds]
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)
set -eu
here=$(cd "$(dirname "$0")" && pwd); core=$(cd "$here/.." && pwd); root=$(cd "$core/../.." && pwd)
kind="${1:-tsan}"; CC="${CC:-clang}"; CXX="${CXX:-clang++}"
case "$kind" in
  tsan) san="-fsanitize=thread" ;;
  asan) san="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer" ;;
  *) echo "chainrace.sh: tsan or asan" >&2; exit 2 ;;
esac
o="$root/build/chainrace-$kind"; rm -rf "$o"; mkdir -p "$o"
F="-O2 -g -ffp-contract=off -w $san -I $core -I $core/include -I $root/app -I $root/ipad/core"
pids=
for f in "$core"/glow_tropic.c "$core"/glow_store.c "$core"/glow_zip.c "$core"/glow_audio.c "$core"/glow_packs.c "$core"/glow_preset.c \
         "$core"/glow_synth.c "$core"/glow_agm.c "$core"/glowcore.c "$core"/solo/*.c "$core"/trio/*.c "$core"/rack/*.c "$core"/band/*.c \
         "$core"/copies/*.c "$here/chainrace.c" "$here/cablerace.c" "$here/tworace.c"; do
  # shellcheck disable=SC2086
  $CC -std=c11 $F -c "$f" -o "$o/$(basename "$(dirname "$f")")_$(basename "$f" .c).o" & pids="$pids $!"
done
for f in "$core/tropic/tropic.cpp" "$core"/tropic/engine/*.cpp; do
  case "$f" in */EffectRack.cpp) continue ;; esac   # (EffectRackModulation.cpp has it in it)
  # shellcheck disable=SC2086
  $CXX -std=c++17 $F -I "$core/tropic/engine" -c "$f" -o "$o/tropic_$(basename "$f" .cpp).o" & pids="$pids $!"
done
for p in $pids; do wait "$p"; done
for t in chainrace cablerace tworace; do
  objs=$(ls "$o"/*.o | grep -vE "_(chainrace|cablerace|tworace)\.o$")
  # shellcheck disable=SC2086
  $CXX $san $objs "$o/test_$t.o" -o "$o/$t" -lm -lpthread
done
# (stopped at the first finding: an engine that two threads have trodden on may never come back)
TSAN_OPTIONS="${TSAN_OPTIONS:-halt_on_error=1}"; export TSAN_OPTIONS
"$o/chainrace" "${2:-20}"
"$o/cablerace" "${2:-20}"
"$o/tworace" "${2:-20}"
echo "chainrace.sh $kind: passed"
