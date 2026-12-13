#!/bin/sh
# SPDX-License-Identifier: MIT
# AFTERGLOW for the FM-1: app/ built with fm1-base (github.com/charlesvestal/fm1-base, MPL-2.0) at a pinned commit, with
# the felucca-bsp commit that fm1-base itself pins.
#   sh build.sh check       the sound engine and the player on the bench (bench/): a C compiler and Node. Every
#                           sound's loudness, DC, ending and NaNs; every macro and touch heard; a stress run; the
#                           player's checks; the chords', the arp's and the loops'; a sample bank made by tools/bank, played. With PAD=1 also the pad's program
#                           in ROLI's own VM (pad/: needs g++ and git)
#   sh build.sh prepare     fetch fm1-base and felucca-bsp into work/fm1-base (once)
#   sh build.sh host        prepare, then the app in fm1-base's host simulator: a C compiler, Node and Python 3 with Pillow;
#                           no FM-1, no toolchain. It runs app/tests/*.txt: the log, the screenshots and the recordings
#                           are in out/host
#   sh build.sh [package]   prepare, then the FM-1 package: out/afterglow-fm1-<version>.fwsc. It needs JieLi's
#                           toolchain (Linux x86-64): fm1-base's tools/setup_toolchain.sh fetches it, pinned by hash;
#                           .github/workflows/fm1-build.yml does all of it on GitHub
# AFTERGLOW_FM1_VERSION sets the release's version (X.Y). A release needs docs/screen.png (the hubs' card); without it
# the build is a development build ("DEV" on the SETUP page, identity FM-1_95400).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
PIN=a62027dd80f663e1bec8e22662c8343872d76cb8
BSP_PIN=135fe4ba3ae1c7988a0c95e41eda4cf22d556844
VERSION="${AFTERGLOW_FM1_VERSION:-0.3}"
B="${FM1_BASE_DIR:-$HERE/work/fm1-base}"
MODE="${1:-package}"

fetch_pin() {    # DIR URL COMMIT: that commit alone, checked
    if [ ! -e "$1/.git" ]; then
        mkdir -p "$1"
        git -C "$1" init -q
        git -C "$1" fetch -q --depth 1 "$2" "$3"
        git -C "$1" checkout -q FETCH_HEAD
    fi
    [ "$(git -C "$1" rev-parse HEAD)" = "$3" ] || { echo "build.sh: $1 is not at $3" >&2; exit 1; }
}

prepare() {
    fetch_pin "$B" https://github.com/charlesvestal/fm1-base "$PIN"
    fetch_pin "$B/bsp" https://github.com/hugelton/felucca-bsp "$BSP_PIN"
    echo "build.sh: fm1-base $PIN with felucca-bsp $BSP_PIN in $B"
}

py() {           # fm1-base's own Python (its .venv, from tools/setup_toolchain.sh) when it is there
    if [ -x "$B/.venv/bin/python" ]; then echo "$B/.venv/bin/python"; else echo "${PYTHON:-python3}"; fi
}

check() {
    CC="${CC:-cc}"
    F="-O2 -ffp-contract=off -std=c99 -D_POSIX_C_SOURCE=199309L -Wall -Wextra -Wno-unused-function -Wno-unused-parameter"
    mkdir -p "$HERE/build"
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/bench" "$HERE/bench/bench.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/playtest" "$HERE/bench/playtest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -DAG_NOTE_HOOK=mt_note -I "$HERE/app" -o "$HERE/build/modtest" "$HERE/bench/modtest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -DAG_NOTE_HOOK=lt_note -I "$HERE/app" -o "$HERE/build/looptest" "$HERE/bench/looptest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -c -o "$HERE/build/ag_pad.o" "$HERE/app/ag_pad.c"
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -c -o "$HERE/build/ag_grid.o" "$HERE/app/ag_grid.c"
    echo "== the player"
    "$HERE/build/playtest"
    echo "== Smart Chords and the arp: the chord a key gets, its name, voice leading, strum; Studio's ten presets, the patterns, latch, density"
    "$HERE/build/modtest"
    echo "== the loops: REC, the count-in, the bars, layers, UNDO, CLEAR, PLAY, the tempo, chords and the arp through a loop, memory, timing"
    "$HERE/build/looptest"
    echo "== every sound: loudness, DC, ending, NaN"
    "$HERE/build/bench" sounds
    echo "== every macro and touch, heard"
    "$HERE/build/bench" dims
    echo "== stress"
    "$HERE/build/bench" stress
    echo "== the time a voice takes (this machine)"
    "$HERE/build/bench" cpu
    echo "== the 14 effects: heard, every macro moves them, tails end, taps, latch, stop all"
    "$HERE/build/bench" fx
    echo "== effects stress: 30 s of random touches, latches, macros and effects"
    "$HERE/build/bench" fxstress
    echo "== the time the effects take (this machine)"
    "$HERE/build/bench" fxcpu
    echo "== a sample bank: tools/bank's made-up test bank, coded by the tool, decoded and played by the engine"
    node "$HERE/tools/bank/agbank.mjs" test "$HERE/build/test.agb"
    node "$HERE/tools/bank/agbank.mjs" wav "$HERE/build/test.agb" "$HERE/build/testwav"
    "$HERE/build/bench" bank "$HERE/build/test.agb" "$HERE/build/testwav"
    node "$HERE/tools/bank/agbank.mjs" hosttest "$HERE/build/test.agb" | cmp -s - "$HERE/app/tests/5_bank.txt" || {
        echo "build.sh: app/tests/5_bank.txt is not what tools/bank makes now:" >&2
        echo "  node tools/bank/agbank.mjs test build/test.agb && node tools/bank/agbank.mjs hosttest build/test.agb > app/tests/5_bank.txt" >&2
        exit 1
    }
    echo "== the page that writes a bank from Chrome (tools/bank/send.html) against agb.mjs and a stand-in FM-1"
    node "$HERE/tools/bank/sendcheck.mjs" "$HERE/build/test.agb"
    if [ "${PAD:-0}" = 1 ]; then
        echo "== the pad's program, in ROLI's own VM"
        CHECK=1 sh "$HERE/pad/lfc/build.sh" "${LFC_WORK:-${TMPDIR:-/tmp}/ag-lfc}"
        LFC="${LFC_WORK:-${TMPDIR:-/tmp}/ag-lfc}/lfc" sh "$HERE/pad/test.sh"
    fi
    echo "build.sh: every bench check passed"
}

case "$MODE" in
check)
    check ;;
prepare)
    prepare ;;
host)
    prepare
    (cd "$HERE" && "$(py)" "$B/tools/build.py" app --host)
    OUT="$HERE/out/host"
    rm -rf "$OUT"
    mkdir -p "$OUT" "$HERE/build"
    node "$HERE/tools/bank/agbank.mjs" test "$HERE/build/test.agb"   # (5_bank.txt puts it into the flash: "data")
    for t in "$HERE"/app/tests/*.txt; do
        n=$(basename "$t" .txt)
        mkdir -p "$OUT/$n"
        echo "== $n" | tee -a "$OUT/host.log"
        (cd "$HERE" && "$HERE/app/build/host/afterglow_host" "$t" "$OUT/$n") 2>&1 | tee -a "$OUT/host.log" || true
    done
    "$(py)" "$HERE/tools/wavstat.py" "$OUT"/*/*.wav | tee -a "$OUT/host.log" || true
    n=$(grep -c '^host: ' "$OUT/host.log" || true)
    want=$(ls "$HERE"/app/tests/*.txt | wc -l)
    if grep -q '^FAIL' "$OUT/host.log" || [ "$n" != "$want" ]; then
        echo "build.sh: the host simulator's checks failed ($n of $want scripts ran to their end):" >&2
        grep '^FAIL' "$OUT/host.log" >&2 || true
        exit 1
    fi
    echo "build.sh: $want scripts, every check passed" ;;
package)
    prepare
    rm -f "$HERE"/app/build/*.fwsc
    mkdir -p "$HERE/out"
    if [ -f "$HERE/docs/screen.png" ]; then
        (cd "$HERE" && "$(py)" "$B/tools/build.py" app --release "$VERSION")
        cp "$HERE/app/build/afterglow-$VERSION.fwsc" "$HERE/out/afterglow-fm1-$VERSION.fwsc"
    else
        (cd "$HERE" && "$(py)" "$B/tools/build.py" app)
        cp "$HERE/app/build/afterglow.fwsc" "$HERE/out/afterglow-fm1-dev.fwsc"
    fi
    ls -l "$HERE"/out/*.fwsc
    sha256sum "$HERE"/out/*.fwsc 2>/dev/null || shasum -a 256 "$HERE"/out/*.fwsc ;;
*)
    echo "usage: sh build.sh [check|prepare|host|package]" >&2; exit 2 ;;
esac
