#!/bin/sh
# The Swift tests that need nothing of Apple's, where there is no Mac: the stage (StageTests.swift) against the real
# core and the pretend instruments, the touch layouts (TouchTests.swift) on the real core, the recorded loops' file (KeepTests.swift), what both apps draw and say
# (LookTests.swift), ATELIER's screens without a screen (DeskTests.swift), the rules of its wiring table (WiringTests.swift) and how
# that table moves (WiringMovesTests.swift), its page without a screen (WiringPlanTests.swift, WiringShelfTests.swift, WiringListTests.swift, WiringLifeTests.swift),
# and its shapes in line and its light against what the draft of the table draws (WiringWireTests.swift, WiringLightTests.swift; apple/tools/table).
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/KitTests/linux.sh
#
# With the Swift that is on the machine (swiftc, and the XCTest that comes with it): the files of Kit/ that import no
# Apple framework (GlowEngine, GlowSources, GlowStage, GlowTouch, GlowPicture, GlowLoops) are compiled as a module GlowKit over GlowCore, and
# every test of the files in TESTS below is run. Then each app's plain files (LOOK, and its own) are compiled as a
# module named as the app is, for the tests that import it. StageTests, TouchTests, KeepTests and LookTests run in the app's tests
# on a Mac too (.github/workflows/apple.yml, mac-app); this is the quick answer before that one. (DeskTests, ArrangeTests and
# WiringTests (with WiringSongTests, WiringMovesTests, WiringPlanTests, WiringShelfTests, WiringListTests, WiringLifeTests, WiringWireTests and WiringLightTests) run only here: a Mac's tests live inside AFTERGLOW, which has none of ATELIER's files.) A test file that imports nothing of
# Apple's and needs no file of the app's bundle can join TESTS. Where there is no swiftc it says so and ends with 0:
# nothing was tested.
# With GLOW_NEED_SWIFT=1 (CI) that is a failure instead, so that a green run always means the tests ran.
set -e
here=$(cd "$(dirname "$0")" && pwd)
apple=$(cd "$here/.." && pwd)
root=$(cd "$apple/.." && pwd)
if ! command -v swiftc > /dev/null 2>&1; then
  echo "linux.sh: no swiftc on this machine: the Swift tests were NOT run here"
  [ "${GLOW_NEED_SWIFT:-0}" = 1 ] && exit 1
  exit 0
fi
CC="${CC:-clang}"
out="$root/build/kit-linux"
rm -rf "$out/o"          # (a file that no longer compiles must not be linked from the last time)
mkdir -p "$out/o"
INC="-I $apple/Core -I $apple/Core/include -I $root/app -I $root/ipad/core"
CFLAGS="-std=c11 -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function"
# the core as the apps have it, and the pretend instruments
for f in "$apple"/Core/copies/*.c "$apple/Core/glowcore.c" "$apple/Core/glow_roli.c" "$apple/Core/glow_quads.c" "$apple/Core/glow_steer.c" "$apple/Core/glow_picture.c" "$apple/Core/glow_keep.c" "$apple"/Core/touch/*.c; do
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
  "$apple/Kit/GlowEngine.swift" "$apple/Kit/GlowSources.swift" "$apple/Kit/GlowStage.swift" "$apple/Kit/GlowTouch.swift" "$apple/Kit/GlowQuads.swift" "$apple/Kit/GlowSteer.swift" "$apple/Kit/GlowPicture.swift" "$apple/Kit/GlowLoops.swift" "$apple/Kit/GlowInstrument.swift" "$apple/Kit/GlowDrawn.swift" "$apple/Kit/GlowHub.swift" "$apple/Kit/GlowHub.gen.swift" "$apple/Kit/HubDrums.swift" "$apple/Kit/HubControl.swift" "$apple/Kit/GlowPackWords.swift" "$apple/Kit/GlowPackFile.swift" -o GlowKit.o)
# plain <module> <files under apple/>: an app's files that import nothing of Apple's, as the module its tests import
plain() {
  module="$1"; shift
  mkdir -p "$out/$module"
  # shellcheck disable=SC2086
  (cd "$apple" && swiftc $SWIFT -I "$out" -module-name "$module" -enable-testing -emit-module -emit-module-path "$out/$module/$module.swiftmodule" \
    -emit-object -parse-as-library -wmo "$@" -o "$out/$module/$module.o")
}
LOOK="Look/Ink.swift Look/Shapes.swift Look/SoundPicture.swift Look/LoopRing.swift Look/PadLight.swift Look/FaceLife.swift Look/LayoutLight.swift
  Look/KeyLight.swift Look/StageLight.swift Look/ShowMe.swift Look/Line.swift Look/Band.swift Look/ChordWheel.swift Look/ChordHand.swift Look/ArpLight.swift Look/EffectScene.swift Look/NeonLine.swift Look/NeonCat.swift Look/NeonFrog.swift Look/TerrainLight.swift Look/FieldLight.swift
  Look/PlayerDials.swift Look/LoopParts.swift Look/FingerSize.swift Look/SoundFinder.swift Look/SongShelf.swift Look/SongKeeper.swift
  Look/PunchLight.swift Look/QuadLight.swift Look/SteerLight.swift Look/Strand.swift Look/Trace.swift Look/Signs.swift"
# run <name> <module, or none> <test files>: every test the files have (Linux's XCTest is told of each by name; a class
# is named as its file), and all of them passed
run() {
  name="$1"; module="$2"; shift 2
  mkdir -p "$out/$name"
  main="$out/$name/main.swift"
  files=""; with=""
  [ "$module" = none ] || with="-I $out/$module $out/$module/$module.o"
  {
    echo "import XCTest"
    echo "XCTMain(["
    for t in "$@"; do
      echo "testCase(["
      sed -n "s/^  func \\(test[A-Za-z0-9_]*\\)().*/  (\"\\1\", $t.\\1),/p" "$here/$t.swift"
      echo "]),"
    done
    echo "])"
  } > "$main"
  for t in "$@"; do
    files="$files $here/$t.swift"
    grep -q "$t\\." "$main" || { echo "linux.sh: $t.swift has no test"; exit 1; }
  done
  n=$(grep -c '^  ("test' "$main")
  # shellcheck disable=SC2086
  (cd "$out" && swiftc $SWIFT -module-name "${name}Tests" -I . $with -import-objc-header "$here/Pretend.h" \
    $files "$main" GlowKit.o libglowcore.a -lm -lpthread -o "$name/tests")
  "$out/$name/tests" > "$out/$name/tests.log" 2>&1 && rc=0 || rc=$?
  grep -E "error:|passed \(|failed \(|Executed" "$out/$name/tests.log" | grep -v "^Test Suite" | sort -u | sed 's/^/     /' || true
  # (as root two of KeepTests cannot be tried, and are skipped)
  if [ "$rc" -eq 0 ] && grep -Eq "Executed $n tests, with ([0-9]+ tests? skipped and )?0 failures" "$out/$name/tests.log"; then
    echo "linux.sh: the $n Swift tests of $* passed ($(swiftc --version 2>/dev/null | head -1))"
  else
    echo "linux.sh: FAILED"; tail -n 30 "$out/$name/tests.log"; exit 1
  fi
}
TESTS="StageTests TouchTests KeepTests LettersTests HubTests HubDrumsTests HubControlTests InstrumentTests PackWordsTests PackFileTests"
# shellcheck disable=SC2086
run kit none $TESTS
# shellcheck disable=SC2086
plain Afterglow $LOOK App/Guide.swift App/Parts.swift App/Snap.swift App/Beat.swift App/Extras.swift App/LoopLength.swift App/Lesson.swift App/AmountLight.swift App/Song.swift App/SoundKnobs.swift App/SoundIndex.swift App/Packs.swift App/Strip.swift App/SongBody.swift
run look Afterglow LookTests
# shellcheck disable=SC2086
plain Atelier $LOOK Arrange/Arrangement.swift Arrange/Arranging.swift Atelier/StageGuide.swift Atelier/Told.swift Atelier/Dials.swift Atelier/Chains.swift Atelier/Cables.swift Atelier/Wiring.swift Atelier/WiringSong.swift Atelier/WiringMoves.swift Atelier/WiringPlan.swift Atelier/WiringShelf.swift Atelier/WiringList.swift Atelier/WiringLife.swift Atelier/WiringWire.swift Atelier/WiringShapes.swift Atelier/WiringLight.swift Atelier/WiringCard.swift Atelier/BackPlan.swift Atelier/Layouts.swift Atelier/Bench.swift Atelier/Hub.swift Atelier/Rack.swift Atelier/SynthPages.swift Atelier/SongBody.swift
run desk Atelier DeskTests ArrangeTests WiringTests WiringSongTests WiringMovesTests WiringPlanTests WiringShelfTests WiringListTests WiringLifeTests WiringWireTests WiringLightTests
