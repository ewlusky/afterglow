#!/bin/sh
# SynthKit's tests that need nothing of Apple's, where there is no Mac: the parameters, the routes and a patch
# (PatchTests.swift), a person's own sounds (ShelfTests.swift), and the screen in every size with every finger on it (FaceTests.swift, FaceBench.swift), on the real
# core. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Synth/KitTests/linux.sh
#   FACE_SHOTS=FOLDER sh apple/Synth/KitTests/linux.sh     and the screen in every size as SVG pictures, for a browser
#
# With the Swift that is on the machine. The same files run in the app's tests on a Mac (synth.yml, mac); this is the quick
# answer before that one. Where there is no swiftc it says so and ends with 0: nothing was tested. With SYNTH_NEED_SWIFT=1
# (CI) that is a failure instead.
set -e
here=$(cd "$(dirname "$0")" && pwd)
synth=$(cd "$here/../../Core/synth" && pwd)
kit=$(cd "$here/../Kit" && pwd)
face=$(cd "$here/../Face" && pwd)
look=$(cd "$here/../../Look" && pwd)
TESTS="PatchTests ShelfTests WaveTests FaceTests"
if ! command -v swiftc > /dev/null 2>&1; then
  echo "linux.sh: no swiftc on this machine: the Swift tests were NOT run here"
  [ "${SYNTH_NEED_SWIFT:-0}" = 1 ] && exit 1
  exit 0
fi
out=$(cd "$here/../../.." && pwd)/build/synth-swift
mkdir -p "$out"
cd "$out"
for f in synth synth_params synth_fx synth_wave synth_table synth_follow synth_picture; do ${CC:-clang} -std=c11 -O2 -ffp-contract=off -c -o "$f.o" "$synth/$f.c"; done
SWIFT="-swift-version 5 -Onone -I $synth/include"
# shellcheck disable=SC2086
swiftc $SWIFT -module-name SynthKit -emit-module -emit-module-path SynthKit.swiftmodule -emit-object -parse-as-library -wmo \
  -enable-testing "$kit/SynthEngine.swift" "$kit/SynthPatch.swift" "$kit/SynthWave.swift" "$kit/SynthHands.swift" "$kit/SynthShelf.swift" "$kit/SynthRest.swift" "$face"/*.swift "$look/Ink.swift" "$look/Shapes.swift" "$look/SoundPicture.swift" -o SynthKit.o
# (Linux's XCTest is told of every test by name)
{
  echo "import XCTest"
  echo "XCTMain(["
  for t in $TESTS; do
    echo "testCase(["
    sed -n 's/^  func \(test[A-Za-z0-9_]*\)().*/  ("\1", '"$t"'.\1),/p' "$here/$t.swift"
    echo "]),"
  done
  echo "])"
} > main.swift
n=$(grep -c '^  ("test' main.swift)
# shellcheck disable=SC2086
swiftc $SWIFT -I . -module-name SynthKitTests "$here/PatchTests.swift" "$here/ShelfTests.swift" "$here/WaveTests.swift" "$here/FaceBench.swift" "$here/FaceTests.swift" main.swift \
  SynthKit.o synth.o synth_params.o synth_fx.o synth_wave.o synth_table.o synth_follow.o synth_picture.o -lm -o kittests
./kittests > kittests.log 2>&1 && rc=0 || rc=$?
grep -E "error:|passed \(|failed \(" kittests.log | grep -v "^Test Suite" | sed 's/^/     /' | head -n 200 || true
if [ "$rc" -eq 0 ] && grep -q "Executed $n tests, with 0 failures" kittests.log; then
  echo "linux.sh: the $n Swift tests passed ($(swiftc --version 2>/dev/null | head -1))"
else
  echo "linux.sh: FAILED"; tail -n 30 kittests.log; exit 1
fi
