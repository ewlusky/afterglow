#!/bin/sh
# Pictures of an app in a simulator, on a Mac with Xcode: for where nobody can look at the screen.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/tools/shots.sh SCHEME BUNDLE-ID VARIABLE "SIMULATOR'S NAME" NAME...
#   sh apple/tools/shots.sh Atelier com.evanlusky.atelier ATELIER_SHOT "iPad mini (A17 Pro)" stage seated
#
# Builds the scheme's debug build for the simulator (after `xcodegen generate`, in apple/), opens it once for each
# NAME with VARIABLE=NAME in its environment (a debug build shows the state that name asks for: Atelier/AtelierApp.swift
# shot()), and prints each picture as JPEG in base64 between "@@SHOT <scheme> <name> <width> <height>" and "@@END".
# In CI the log is where the pictures are read from. A debug build shows the built-in sounds and made-up
# instruments' names: no sound pack, nothing signed.
#
# It never holds the Mac. All of the work runs beside this script with its words in a file, from which this script
# prints them as they come; it waits SHOTS_LIMIT seconds at most (600, by the clock: on a Mac out of breath a sleep of
# five seconds takes ten), then stops what is left of the work. Each simulator command has a time of its own as well.
# (A simulator that will not boot once held a job until its last minute.) An app has SHOTS_WAIT seconds (9) from its
# launch to its picture: longer where it plays itself something first (NAME:SECONDS for one of them). A picture is
# made smaller and JPEG, so that a log holds many of them; NAME:SECONDS:whole prints that one as it is, as PNG, for a
# picture that is measured and not only looked at.
#
# A simulator that has just been made is busy with itself for minutes after it says it has booted, and on a runner of
# three cores nothing else gets through meanwhile (no install, no picture). So it is given time to calm down:
# SHOTS_SETTLE seconds at most (0), or until the load is under 12. Xcode 27's runner image of December 2026 never
# calms down (actions/runner-images issue 15553): pictures come from another (.github/workflows/screens.yml).
# -> 0 when every picture was made.
set -u
[ $# -ge 5 ] || { echo "shots.sh SCHEME BUNDLE-ID VARIABLE SIMULATOR NAME..." >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
apple=$(cd "$here/.." && pwd)
scheme="$1"; bundle="$2"; variable="$3"; sim="$4"; shift 4
limit="${SHOTS_LIMIT:-600}"
tmp="${TMPDIR:-/tmp}/shots-$$"
mkdir -p "$tmp"

# a process and every one under it (each held first, so that none goes on to its next command while the others are stopped)
stop() { kill -STOP "$1" 2>/dev/null || true; for c in $(pgrep -P "$1" 2>/dev/null); do stop "$c"; done; kill -9 "$1" 2>/dev/null || true; }

within() { # within <seconds> <command...>: the command, stopped with all it started if it takes longer
  secs="$1"; shift
  "$@" & p=$!
  ( trap 'kill "$s" 2>/dev/null; exit 0' TERM      # (the command ended first: the clock goes with its watcher)
    sleep "$secs" & s=$!
    wait "$s" && { stop "$p"; echo "  (stopped after $secs s: $*)"; } ) & w=$!
  r=0; wait "$p" || r=$?
  kill "$w" 2>/dev/null || true; wait "$w" 2>/dev/null || true
  return $r
}

# the simulator of that name, or one made now: a runner's image has not every model ready. Where
# Xcode does not know the very model, the newest of its kind ("iPad mini").
simulator() {
  found=$(xcrun simctl list devices available | grep -F "$sim (" | head -1 | grep -oE "[0-9A-F]{8}-[0-9A-F-]{27}")
  if [ -z "$found" ]; then
    types=$(xcrun simctl list devicetypes)
    kind=$(echo "$types" | grep -F "$sim (com." | tail -1)
    [ -n "$kind" ] || kind=$(echo "$types" | grep -F "${sim%% (*} (" | tail -1)
    kind=$(echo "$kind" | grep -oE "com\.apple\.[A-Za-z0-9.-]+" | tail -1)
    [ -z "$kind" ] || found=$(within 60 xcrun simctl create "$sim" "$kind" | tail -1)
  fi
  echo "$found"
}

# until the Mac has breath again after a boot
calm() {
  until=$(($(date +%s) + ${SHOTS_SETTLE:-0}))
  while [ "$(date +%s)" -lt "$until" ]; do
    load=$(sysctl -n vm.loadavg | tr -d '{}' | awk '{printf "%d", $1}')
    echo "  load $load"
    [ "$load" -lt 12 ] && return 0
    sleep 30
  done
}

work() {
  cd "$apple" || return 1
  # (the build first, for any simulator: with one booted it takes ten times as long; the engine's C as fast as in a
  # release, so that a sound is measured and played in time)
  within 120 xcrun simctl shutdown all 2>/dev/null || true
  within 600 xcodebuild build -project Afterglow.xcodeproj -scheme "$scheme" -configuration Debug -derivedDataPath DerivedData \
    -destination "generic/platform=iOS Simulator" ARCHS=arm64 GCC_OPTIMIZATION_LEVEL=2 > "$tmp/build.log" 2>&1 || true
  grep -E "error:|\*\* " "$tmp/build.log" | cut -c1-600 | head -60
  app="DerivedData/Build/Products/Debug-iphonesimulator/$scheme.app"
  # (the build's own word, not only the folder: one from a build before is no picture of this code)
  grep -q "\*\* BUILD SUCCEEDED \*\*" "$tmp/build.log" && [ -d "$app" ] || { echo "no simulator build of $scheme"; return 1; }
  dev=$(simulator)
  [ -n "$dev" ] || { echo "no simulator named $sim, and none can be made. Xcode knows:"; xcrun simctl list devicetypes | grep -E "iPad|iPhone" | tail -30; return 1; }
  echo "$sim: booting"
  within 60 xcrun simctl boot "$dev" 2>/dev/null || true
  within 300 xcrun simctl bootstatus "$dev" -b > /dev/null || { echo "$sim: did not boot"; return 1; }
  calm
  within 60 xcrun simctl status_bar "$dev" override --time "9:41" --batteryState charged --batteryLevel 100 2>/dev/null || true
  echo "$sim: installing"
  within 240 xcrun simctl install "$dev" "$app" || within 240 xcrun simctl install "$dev" "$app" || { echo "$sim: not installed"; return 1; }
  # (the first launch after an install shows its launch screen for as long as the first picture waits: that one is not looked at)
  within 120 xcrun simctl launch "$dev" "$bundle" > /dev/null || true
  sleep "${SHOTS_WAIT:-9}"
  missed=0
  for shot in "$@"; do
    pause="${SHOTS_WAIT:-9}"
    whole=""
    case "$shot" in *:whole) whole=1; shot="${shot%:whole}" ;; esac
    case "$shot" in *:*) pause="${shot##*:}"; shot="${shot%:*}" ;; esac
    echo "$sim: $shot"
    within 60 xcrun simctl terminate "$dev" "$bundle" 2>/dev/null || true
    # (simctl hands every SIMCTL_CHILD_x on to the app as x)
    within 120 env "SIMCTL_CHILD_$variable=$shot" xcrun simctl launch "$dev" "$bundle" > /dev/null || { echo "  not launched"; missed=$((missed + 1)); continue; }
    sleep "$pause"
    f="$tmp/$shot"
    within 120 xcrun simctl io "$dev" screenshot "$f.png" > /dev/null 2>&1 || { echo "  no picture"; missed=$((missed + 1)); continue; }
    if [ -n "$whole" ]; then cp "$f.png" "$f.jpg"; else sips -s format jpeg -s formatOptions 60 --resampleHeightWidthMax 1200 "$f.png" --out "$f.jpg" > /dev/null; fi
    echo "@@SHOT $(echo "$scheme" | tr '[:upper:]' '[:lower:]') $shot $(sips -g pixelWidth -g pixelHeight "$f.png" | awk '/pixel/ {printf "%s ", $2}')"
    base64 -b 120 -i "$f.jpg"
    echo "@@END"
  done
  within 60 xcrun simctl terminate "$dev" "$bundle" 2>/dev/null || true
  within 60 xcrun simctl shutdown "$dev" 2>/dev/null || true
  return "$missed"
}

( work "$@"; echo "$?" > "$tmp/done" ) > "$tmp/log" 2>&1 < /dev/null &
job=$!
end=$(($(date +%s) + limit))
told=0
tell() { # what the work has said since the last time
  all=$(wc -c < "$tmp/log" | tr -d ' ')
  [ "$all" -le "$told" ] || { tail -c "+$((told + 1))" "$tmp/log" 2>/dev/null | head -c "$((all - told))"; told="$all"; }
}
while kill -0 "$job" 2>/dev/null && [ "$(date +%s)" -lt "$end" ]; do sleep 5; tell; done
if kill -0 "$job" 2>/dev/null; then
  stop "$job"
  late=1
fi
tell
[ -z "${late:-}" ] || { echo; echo "shots.sh: not done after $limit s: what was left of it is stopped."; }
rc=1
[ -f "$tmp/done" ] && rc=$(cat "$tmp/done")
[ "$rc" = 0 ] || { echo "shots.sh: not every picture was made"; grep -n -B2 -A8 "error:" "$tmp/build.log" 2>/dev/null | cut -c1-600 | head -200; }
rm -rf "$tmp"
exit "$rc"
