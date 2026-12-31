#!/bin/sh
# The tap tests in a simulator, on a Mac with Xcode and XcodeGen (.github/workflows/taps.yml runs them on GitHub's).
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh taps/run.sh CacophonyTaps "iPhone 17 Pro Max" [TEST...]
#   sh taps/run.sh AtelierTaps "iPad Pro 13-inch (M5)" testFirstLoop testKeepThat
#
# Builds the debug app and its tests, waits until a new simulator has calmed down (as apple/tools/shots.sh does), runs them
# one after the other, and prints what they noted. TAPS_PICTURES=1 prints their pictures as well, as JPEG in base64
# between "@@SHOT <name>" and "@@END". Everything stays in /tmp/taps. -> 0 when every test passed.
set -u
[ $# -ge 2 ] || { echo "run.sh SCHEME SIMULATOR [TEST...]" >&2; exit 2; }
scheme="$1"; sim="$2"; shift 2
only=""
for t in "$@"; do only="$only -only-testing:$scheme/$scheme/$t"; done
apple=$(cd "$(dirname "$0")/../apple" && pwd)
bundle=com.evanlusky.afterglow
[ "$scheme" = CacophonyTaps ] || bundle=com.evanlusky.atelier
mkdir -p /tmp/taps
: > /tmp/taps/notes.txt; rm -f /tmp/taps/touches.txt

cd "$apple" || exit 2
cp ../taps/project.yml taps.yml
xcodegen generate --quiet --spec taps.yml; made=$?
rm -f taps.yml
[ "$made" = 0 ] || exit 2

# (the build first: with a simulator booted it takes ten times as long)
xcodebuild build-for-testing -project Afterglow.xcodeproj -scheme "$scheme" -derivedDataPath DerivedData \
  -destination "generic/platform=iOS Simulator" ARCHS=arm64 > /tmp/taps/build.log 2>&1
built=$?
grep -E "error:|\*\* " /tmp/taps/build.log | sort -u | cut -c1-500 | head -60
[ "$built" = 0 ] || exit 1

dev=$(xcrun simctl list devices available | grep -F "$sim (" | head -1 | grep -oE "[0-9A-F]{8}-[0-9A-F-]{27}")
if [ -z "$dev" ]; then
  kind=$(xcrun simctl list devicetypes | grep -F "$sim (com." | tail -1 | grep -oE "com\.apple\.[A-Za-z0-9.-]+" | tail -1)
  [ -n "$kind" ] || { echo "no simulator named $sim. Xcode knows:"; xcrun simctl list devicetypes | grep -E "iPad|iPhone" | tail -30; exit 1; }
  dev=$(xcrun simctl create "$sim" "$kind" | tail -1)
fi
echo "$sim: $dev"
xcrun simctl boot "$dev" 2>/dev/null
xcrun simctl bootstatus "$dev" -b > /dev/null || exit 1
until=$(($(date +%s) + ${TAPS_SETTLE:-600}))
while [ "$(date +%s)" -lt "$until" ]; do
  load=$(sysctl -n vm.loadavg | tr -d '{}' | awk '{printf "%d", $1}')
  echo "  load $load"
  [ "$load" -lt 8 ] && break
  sleep 30
done

rm -rf "/tmp/taps/$scheme.xcresult"
# (a test that hangs is ended after seven minutes, and the others still run)
# shellcheck disable=SC2086
xcodebuild test-without-building -project Afterglow.xcodeproj -scheme "$scheme" -derivedDataPath DerivedData -destination "id=$dev" \
  -parallel-testing-enabled NO -test-timeouts-enabled YES -maximum-test-execution-time-allowance 1200 \
  -resultBundlePath "/tmp/taps/$scheme.xcresult" $only > /tmp/taps/test.log 2>&1 &
job=$!
# (which test it is at, as it goes: a job that is ended from outside still leaves a log)
told=0
while kill -0 "$job" 2>/dev/null; do
  sleep 10
  n=$(grep -cE "Test Case .*(passed|failed)" /tmp/taps/test.log)
  [ "$n" = "$told" ] || { grep -E "Test Case .*(passed|failed)" /tmp/taps/test.log | tail -n "+$((told + 1))"; told="$n"; }
done
wait "$job"; passed=$?
echo "== $sim"
grep -E "Test Case .*(passed|failed|skipped)|error:|Expected failure|Executed|\*\* " /tmp/taps/test.log | cut -c1-600 | awk '!had[$0]++'
echo "== what they noted"
cut -c1-1500 /tmp/taps/notes.txt

echo "== touches"
cut -c1-420 /tmp/taps/touches.txt | grep -v "touch 1 " | tail -6000

# the sound files the app made
home=$(xcrun simctl get_app_container "$dev" "$bundle" data 2>/dev/null)
if [ -n "$home" ] && ls "$home/Documents/Recordings/"*.wav > /dev/null 2>&1; then
  echo "== recordings"
  for f in "$home/Documents/Recordings/"*.wav; do python3 -I ../taps/wav.py "$f"; done
fi
xcrun simctl shutdown "$dev" 2>/dev/null

if [ "${TAPS_PICTURES:-0}" = 1 ]; then
  for f in /tmp/taps/*.png; do
    [ -f "$f" ] || continue
    sips -s format jpeg -s formatOptions 55 --resampleHeightWidthMax 1000 "$f" --out "$f.jpg" > /dev/null
    echo "@@SHOT $(basename "$f" .png)"
    base64 -b 120 -i "$f.jpg"
    echo "@@END"
    rm -f "$f" "$f.jpg"
  done
fi
exit "$passed"
