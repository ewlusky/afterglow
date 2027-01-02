#!/bin/sh
# The tests that run on Linux with no account, no pack and no Mac, with one command: a line for each, what each said in
# build/check/NAME.log. Ends with an error if one failed.
#   sh tools/check.sh               all but pad (eight to eleven minutes on four cores)
#   sh tools/check.sh engine trio   only these
# engine     the sound engine, player, chords, arp, loops (build.sh check)
# pages      the pages' engine and readers under Node, and that they still are the judge the core is held against
# core       the apps' core, SOLO, RACK, pretend instruments, pack reader (the longest)
# trio, tropic, synth: the engines of those names
# tools      the pack tools, on made-up packs; the synth's way to TestFlight, on a pretend repository
# made       that generated files are up to date, and that the privacy manifest names what the apps call
# swift      the Swift that needs nothing of Apple's, where there is a swiftc
# pad        engine, and the Lightpad's program in ROLI's own VM: fetches ROLI's compiler (g++, git), so only when named
# Not here: the sanitizers and arm64 (`run.sh asan` and so on, for core and synth), the pages in a browser
# (ipad/README.md), and all that needs a Mac. CI runs those.
# Needs clang, lld, Node, python3 with numpy, ffmpeg.
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
cd "$(dirname "$0")/.." || exit 1
out=build/check
mkdir -p "$out"
# (two runs in one folder would build over each other)
mkdir "$out/running" 2> /dev/null || { echo "check.sh: another run is at work here (if not: rmdir $out/running)"; exit 1; }
trap 'rmdir "$out/running"' EXIT
trap 'exit 1' INT TERM

pages() {
  sh ipad/build.sh || return 1
  for t in engine packs slots drums loops lightpad; do node "ipad/test/$t.mjs" || return 1; done
  # (now and then Node does not end after this one's last line: ipad.yml says more)
  timeout -k 5 60 node ipad/test/flac.mjs || { [ $? = 124 ] && timeout -k 5 60 node ipad/test/flac.mjs; } || return 1
  node apple/Core/test/golden.mjs
}
run() {
  case "$1" in
    engine) sh build.sh check ;;
    pages) pages ;;
    core) sh apple/Core/test/run.sh plain ;;
    trio) TRIO_SAN=0 sh apple/Core/trio/test/run.sh ;;
    tropic) TROPIC_SAN=0 sh apple/Core/tropic/test/run.sh ;;
    synth) sh apple/Core/synth/test/run.sh ;;
    tools) python3 tools/openpacks/test.py && node tools/glowpack/test.mjs && sh apple/Synth/tools/gatetest.sh && node apple/Synth/tools/asctest.mjs ;;
    made) sh apple/Core/tools/gen.sh --check && node apple/Core/synth/tools/gen_params.mjs --check && sh apple/tools/privacy.sh && python3 apple/tools/hubgen.py --check && node parked/wiring-table/draft/shapes.test.cjs && node apple/tools/table/gold.mjs ;;
    swift) GLOW_NEED_SWIFT=1 sh apple/KitTests/linux.sh && sh apple/Synth/KitTests/linux.sh ;;
    pad) PAD=1 sh build.sh check ;;
    *) echo "check.sh: no test is called $1"; return 1 ;;
  esac
}
one() {    # a test, and its line
  if [ "$1" = swift ] && ! command -v swiftc > /dev/null 2>&1; then echo "swift: NOT RUN, no swiftc here (CI has one)"; return 0; fi
  from=$(date +%s)
  if run "$1" > "$out/$1.log" 2>&1; then echo "$1: ok ($(($(date +%s) - from)) s)"
  else echo "$1: FAILED, see $out/$1.log"; return 1; fi
}
[ $# -gt 0 ] || set -- engine pages core trio tropic synth tools made swift
started=
for t in "$@"; do one "$t" & started="$started $!"; done
bad=0
for p in $started; do wait "$p" || bad=$((bad + 1)); done
[ "$bad" = 0 ] || { echo "check.sh: $bad of $# failed"; exit 1; }
echo "check.sh: nothing failed"
