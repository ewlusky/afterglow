#!/bin/sh
# SynthKit's tests that need nothing of Apple's, where there is no Mac: the parameters, the routes and a patch
# (PatchTests.swift) on the real core. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Synth/KitTests/linux.sh
#
# With the Swift that is on the machine. The same file runs in the app's tests on a Mac (synth.yml, mac); this is the quick
# answer before that one. Where there is no swiftc it says so and ends with 0: nothing was tested. With SYNTH_NEED_SWIFT=1
# (CI) that is a failure instead.
set -e
here=$(cd "$(dirname "$0")" && pwd)
synth=$(cd "$here/../../Core/synth" && pwd)
kit=$(cd "$here/../Kit" && pwd)
if ! command -v swiftc > /dev/null 2>&1; then
  echo "linux.sh: no swiftc on this machine: the Swift tests were NOT run here"
  [ "${SYNTH_NEED_SWIFT:-0}" = 1 ] && exit 1
  exit 0
fi
out=$(cd "$here/../../.." && pwd)/build/synth-swift
mkdir -p "$out"
cd "$out"
for f in synth synth_params synth_fx; do ${CC:-clang} -std=c11 -O2 -ffp-contract=off -c -o "$f.o" "$synth/$f.c"; done
SWIFT="-swift-version 5 -Onone -I $synth/include"
# shellcheck disable=SC2086
swiftc $SWIFT -module-name SynthKit -emit-module -emit-module-path SynthKit.swiftmodule -emit-object -parse-as-library -wmo \
  "$kit/SynthEngine.swift" "$kit/SynthPatch.swift" -o SynthKit.o
# (Linux's XCTest is told of every test by name)
{
  echo "import XCTest"
  echo "XCTMain([testCase(["
  sed -n 's/^  func \(test[A-Za-z0-9_]*\)().*/  ("\1", PatchTests.\1),/p' "$here/PatchTests.swift"
  echo "])])"
} > main.swift
n=$(grep -c '^  ("test' main.swift)
# shellcheck disable=SC2086
swiftc $SWIFT -I . -module-name SynthKitTests "$here/PatchTests.swift" main.swift SynthKit.o synth.o synth_params.o synth_fx.o -lm -o patchtests
./patchtests > patchtests.log 2>&1 && rc=0 || rc=$?
grep -E "error:|passed \(|failed \(" patchtests.log | grep -v "^Test Suite" | sed 's/^/     /' || true
if [ "$rc" -eq 0 ] && grep -q "Executed $n tests, with 0 failures" patchtests.log; then
  echo "linux.sh: the $n Swift tests passed ($(swiftc --version 2>/dev/null | head -1))"
else
  echo "linux.sh: FAILED"; tail -n 30 patchtests.log; exit 1
fi
