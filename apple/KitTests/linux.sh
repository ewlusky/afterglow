#!/bin/sh
# GlowKit's tests that need nothing of Apple's, where there is no Mac: the stage (StageTests.swift) against the real
# core and the pretend instruments.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/KitTests/linux.sh
#
# With the Swift that is on the machine (swiftc, and the XCTest that comes with it): the files of Kit/ that import no
# Apple framework (GlowEngine, GlowSources, GlowStage) are compiled as a module GlowKit over GlowCore, and every test
# of StageTests.swift is run. The same file runs in the app's tests on a Mac (.github/workflows/apple.yml, mac-app);
# this is the quick answer before that one. Where there is no swiftc it says so and ends with 0: nothing was tested.
# With GLOW_NEED_SWIFT=1 (CI) that is a failure instead, so that a green run always means the tests ran.
set -e
here=$(cd "$(dirname "$0")" && pwd)
apple=$(cd "$here/.." && pwd)
root=$(cd "$apple/.." && pwd)
if ! command -v swiftc > /dev/null 2>&1; then
  echo "linux.sh: no swiftc on this machine: the stage's Swift tests were NOT run here"
  [ "${GLOW_NEED_SWIFT:-0}" = 1 ] && exit 1
  exit 0
fi
CC="${CC:-clang}"
out="$root/build/kit-linux"
mkdir -p "$out/o"
INC="-I $apple/Core -I $apple/Core/include -I $root/app -I $root/ipad/core"
CFLAGS="-std=c11 -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function"
# the core as the apps have it, and the pretend instruments
for f in "$apple"/Core/copies/*.c "$apple/Core/glowcore.c" "$apple/Core/glow_roli.c"; do
  # shellcheck disable=SC2086
  $CC $CFLAGS $INC -c -o "$out/o/$(basename "$f" .c).o" "$f" &
done
wait
# shellcheck disable=SC2086
$CC $CFLAGS $INC -I "$here" -c -o "$out/o/Pretend.o" "$here/Pretend.c"
rm -f "$out/libglowcore.a"
ar rcs "$out/libglowcore.a" "$out"/o/*.o
SWIFT="-swift-version 5 -Onone -I $apple/Core/include -Xcc -I$root/ipad/core -Xcc -I$root/app -Xcc -I$apple/Core"
# shellcheck disable=SC2086
(cd "$out" && swiftc $SWIFT -module-name GlowKit -emit-module -emit-module-path GlowKit.swiftmodule -emit-object -parse-as-library -wmo \
  "$apple/Kit/GlowEngine.swift" "$apple/Kit/GlowSources.swift" "$apple/Kit/GlowStage.swift" -o GlowKit.o)
# every test the file has (Linux's XCTest is told of each by name)
{
  echo "import XCTest"
  echo "XCTMain([testCase(["
  sed -n 's/^  func \(test[A-Za-z0-9_]*\)().*/  ("\1", StageTests.\1),/p' "$here/StageTests.swift"
  echo "])])"
} > "$out/main.swift"
n=$(grep -c 'StageTests\.' "$out/main.swift")
[ "$n" -gt 0 ] || { echo "linux.sh: StageTests.swift has no test"; exit 1; }
# shellcheck disable=SC2086
(cd "$out" && swiftc $SWIFT -module-name GlowKitTests -I . -import-objc-header "$here/Pretend.h" \
  "$here/StageTests.swift" main.swift GlowKit.o libglowcore.a -lm -lpthread -o stagetests)
"$out/stagetests" > "$out/stagetests.log" 2>&1 && rc=0 || rc=$?
grep -E "error:|passed \(|failed \(|Executed" "$out/stagetests.log" | grep -v "^Test Suite" | sed 's/^/     /' || true
if [ "$rc" -eq 0 ] && grep -q "Executed $n tests, with 0 failures" "$out/stagetests.log"; then
  echo "linux.sh: the stage's $n Swift tests passed ($(swiftc --version 2>/dev/null | head -1))"
else
  echo "linux.sh: FAILED"; tail -n 30 "$out/stagetests.log"; exit 1
fi
