#!/bin/sh
# TROPIC's checks on made-up presets (test/made): the engine and its C face built as the apps will build them, the
# test (face_test.c) run plain, then again under AddressSanitizer and UndefinedBehaviorSanitizer.
#   sh apple/Core/tropic/test/run.sh          (TROPIC_SAN=0 leaves out the second run)
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). engine/ is Solstice's (MIT), its LICENSE there.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tropic=$(cd "$here/.." && pwd)
root=$(cd "$tropic/../../.." && pwd)
CC="${CC:-clang}"
CXX="${CXX:-clang++}"
out="$root/build/tropic"
e="$tropic/engine"
mkdir -p "$out"
# What the apps compile: Solstice's engine with our fixes in it (EffectRackModulation.cpp brings in EffectRack.cpp),
# its table of where each control starts (Baseline.cpp), and the face. -ffp-contract=off as for every native build.
units="$e/Baseline.cpp $e/Preset.cpp $e/Structural.cpp $e/Upgrade.cpp $e/EffectRackModulation.cpp $e/FilterProcessor.cpp
       $e/MidiTransformer.cpp $e/Modulation.cpp $e/SourceProcessor.cpp $e/RuntimePreset.cpp $e/LiveOutput.cpp $tropic/tropic.cpp"
build() {   # build NAME EXTRA-FLAGS...: every unit into $out/NAME, then face_test linked against them
  name=$1; shift
  rm -rf "${out:?}/$name"   # (nothing of an earlier build, or of another C++ library's, is linked by mistake)
  mkdir -p "$out/$name"
  objs=
  pids=
  for f in $units "$here/count.cpp"; do
    o="$out/$name/$(basename "$f" .cpp).o"
    case "$f" in "$e"/*) warn="-w" ;; *) warn="-Wall -Wextra" ;; esac   # (Solstice's own code is left as it is)
    # shellcheck disable=SC2086
    $CXX -std=c++17 -O2 -ffp-contract=off $warn -I"$e" -I"$tropic" "$@" -c "$f" -o "$o" &
    pids="$pids $!"
    objs="$objs $o"
  done
  # shellcheck disable=SC2086
  $CC -std=c99 -O2 -ffp-contract=off -Wall -Wextra -I"$tropic" "$@" -c "$here/face_test.c" -o "$out/$name/face_test.o"
  failed=0
  for pid in $pids; do wait "$pid" || failed=1; done   # (a bare wait would not tell a unit that failed)
  [ "$failed" = 0 ] || { echo "FAIL a unit did not compile"; exit 1; }
  # shellcheck disable=SC2086
  $CXX "$@" "$out/$name/face_test.o" $objs -lm -o "$out/$name/face_test"
}
build plain
"$out/plain/face_test" "$here/made"
if [ "${TROPIC_SAN:-1}" = 1 ]; then
  build san -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
  leaks=1; [ "$(uname)" != Darwin ] || leaks=0   # (Apple's AddressSanitizer cannot look for leaks and stops when asked to)
  ASAN_OPTIONS=detect_leaks=$leaks "$out/san/face_test" "$here/made" > "$out/san.txt" 2>&1 || { cat "$out/san.txt"; exit 1; }
  echo "ok   the same checks under AddressSanitizer and UndefinedBehaviorSanitizer"
fi
