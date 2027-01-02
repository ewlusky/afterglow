#!/bin/sh
# SPDX-License-Identifier: MIT
# AFTERGLOW for the FM-1: app/ built with fm1-base (github.com/charlesvestal/fm1-base, MPL-2.0) at a pinned commit, with
# the felucca-bsp commit that fm1-base itself pins.
#   sh build.sh check       the sound engine and the player on the bench (bench/): a C compiler and Node. Every
#                           sound's loudness, DC, ending and NaNs; every macro and touch heard; a stress run; the
#                           player's checks; the chords', the arp's and the loops'; a sample bank made by tools/bank, played;
#                           a bank made of a USB stick's library as the FM-1 makes it (0.10). With PAD=1 also the pad's program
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
    $CC $F -DAG_LOOP_SLOTS -DAG_NOTE_HOOK=lt_note -I "$HERE/app" -o "$HERE/build/looptest-slots" "$HERE/bench/looptest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -DAG_LOOP_SLOTS -DLP_CHUNKS=64 -DAG_NOTE_HOOK=st_note -I "$HERE/app" -o "$HERE/build/songtest" "$HERE/bench/songtest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -include "$HERE/apple/Core/glow_build.h" -DAG_NOTE_HOOK=jt_note -I "$HERE/app" -o "$HERE/build/jamtest" "$HERE/bench/jamtest.c" "$HERE/app/ag_play.c" "$HERE/app/ag_engine.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -DAG_ROOM_DENSE -I "$HERE/app" -o "$HERE/build/roomtest" "$HERE/bench/roomtest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/roomtest-plain" "$HERE/bench/roomtest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -include "$HERE/apple/Core/glow_build.h" -I "$HERE/app" -o "$HERE/build/stealtest" "$HERE/bench/stealtest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -include "$HERE/apple/Core/glow_build.h" -DSTEAL_PLAIN -I "$HERE/app" -o "$HERE/build/stealtest-plain" "$HERE/bench/stealtest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -DAG_SPARE -I "$HERE/app" -o "$HERE/build/stealtest-ten" "$HERE/bench/stealtest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/glidetest" "$HERE/bench/glidetest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -include "$HERE/apple/Core/glow_build.h" -I "$HERE/app" -o "$HERE/build/glidetest-apps" "$HERE/bench/glidetest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/phasetest" "$HERE/bench/phasetest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -include "$HERE/apple/Core/glow_build.h" -I "$HERE/app" -o "$HERE/build/phasetest-apps" "$HERE/bench/phasetest.c" "$HERE/app/ag_bank.c" -lm
    # shellcheck disable=SC2086
    $CC $F -I "$HERE/app" -o "$HERE/build/sticktest" "$HERE/bench/sticktest.c" "$HERE/app/ag_stick.c" "$HERE/app/ag_bank.c" -lm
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
    echo "== the native apps' loop slots: a slot in on a bar line, from its own top; a set; stopped; REC handed over; every slot cleared"
    "$HERE/build/looptest-slots"
    echo "== the native apps' song: every slot's loop as bytes and back, what is being laid left out, older and damaged ones, hands that do anything"
    "$HERE/build/songtest"
    echo "== the native apps' looper as it is played: a lot of expression, a speed of one's own, a loop let back in, an early first hit, a layer left open, Undo and Redo"
    "$HERE/build/jamtest"
    echo "== the room: one click in, plain and dense (the native apps' switch)"
    "$HERE/build/roomtest"
    "$HERE/build/roomtest" raw > "$HERE/build/room-dense-off.f32"; "$HERE/build/roomtest-plain" raw > "$HERE/build/room-plain.f32"
    cmp "$HERE/build/room-dense-off.f32" "$HERE/build/room-plain.f32"   # (alone on its line: set -e stops at it)
    echo "ok   with the switch off it is the room of a build without it, to the last bit"
    echo "== a note that gives way to another, with voices kept back (the native apps' setting): as the apps build the engine, then with ten voices"
    "$HERE/build/stealtest"
    "$HERE/build/stealtest-ten"
    "$HERE/build/stealtest" raw > "$HERE/build/steal-spare-off.f32"; "$HERE/build/stealtest-plain" raw > "$HERE/build/steal-plain.f32"
    cmp "$HERE/build/steal-spare-off.f32" "$HERE/build/steal-plain.f32"   # (alone on its line: set -e stops at it)
    echo "ok   with none kept back it is the engine of a build without the setting, to the last bit"
    echo "== a sample that glides down from far above its own key: as the FM-1 reads samples, then as the apps do"
    "$HERE/build/glidetest"
    "$HERE/build/glidetest-apps"
    echo "== a pair of oscillators in a voice that others have played in: as the FM-1 plays, then as the apps do"
    "$HERE/build/phasetest"
    "$HERE/build/phasetest-apps"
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
    echo "== (0.10) a bank made on the FM-1 from a USB stick's library: its fit and merge against the computer's, then played"
    rm -rf "$HERE/build/stick"
    node "$HERE/tools/bank/agbank.mjs" sticktest "$HERE/build/stick"
    L1="$HERE/build/stick/AFTERGLOW/TEST PACK ONE.agl"
    L2="$HERE/build/stick/AFTERGLOW/TEST PACK TWO.agl"
    node "$HERE/tools/bank/agbank.mjs" merge "$HERE/build/stick-big.agb" 386304 "$L1" 0 "$L1" 1 "$L1" 2 "$L2" 0
    node "$HERE/tools/bank/agbank.mjs" merge "$HERE/build/stick-small.agb" 40000 "$L1" 0 "$L1" 1 "$L1" 2 "$L2" 0
    "$HERE/build/sticktest" "$L1" "$L2" "$HERE/build/stick-big.agb" "$HERE/build/stick-small.agb"
    node "$HERE/tools/bank/agbank.mjs" wav "$HERE/build/stick-big.agb" "$HERE/build/stickwav"
    "$HERE/build/bench" bank "$HERE/build/stick-big.agb" "$HERE/build/stickwav"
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
    # (0.10) 15_stick.txt's USB sticks: the made-up library in AFTERGLOW/ on a FAT32 one, at the top of an exFAT one, and
    # one with no FAT; the computer's merges of the same picks, which the flash must hold byte for byte after
    "${CC:-cc}" -std=c99 -O1 -DFF_USE_MKFS=1 -DFM1B_SD_EXFAT=1 -I "$B/lib" -o "$HERE/build/mkstick" "$HERE/bench/mkstick.c"
    rm -rf "$HERE/build/stick" "$HERE"/build/stick-*.img "$HERE"/build/stick-flash*.bin
    node "$HERE/tools/bank/agbank.mjs" sticktest "$HERE/build/stick"
    L1="$HERE/build/stick/AFTERGLOW/TEST PACK ONE.agl"
    L2="$HERE/build/stick/AFTERGLOW/TEST PACK TWO.agl"
    "$HERE/build/mkstick" "$HERE/build/stick-fat.img" 40 fat32 "AFTERGLOW/TEST PACK ONE.agl=$L1" "AFTERGLOW/TEST PACK TWO.agl=$L2"
    "$HERE/build/mkstick" "$HERE/build/stick-exfat.img" 8 exfat "TEST PACK ONE.agl=$L1" "TEST PACK TWO.agl=$L2"
    "$HERE/build/mkstick" "$HERE/build/stick-fat.img" ls AFTERGLOW
    "$HERE/build/mkstick" "$HERE/build/stick-exfat.img" ls ""
    head -c 2097152 /dev/zero > "$HERE/build/stick-raw.img"
    node "$HERE/tools/bank/agbank.mjs" merge "$HERE/build/stick-big.agb" 386304 "$L1" 0 "$L1" 1 "$L1" 2 "$L2" 0
    node "$HERE/tools/bank/agbank.mjs" merge "$HERE/build/stick-two.agb" 386304 "$L1" 2 "$L2" 0
    for t in "$HERE"/app/tests/*.txt; do
        n=$(basename "$t" .txt)
        mkdir -p "$OUT/$n"
        echo "== $n" | tee -a "$OUT/host.log"
        (cd "$HERE" && "$HERE/app/build/host/afterglow_host" "$t" "$OUT/$n") 2>&1 | tee -a "$OUT/host.log" || true
    done
    "$(py)" "$HERE/tools/wavstat.py" "$OUT"/*/*.wav | tee -a "$OUT/host.log" || true
    for m in "stick-flash.bin stick-big.agb" "stick-flash2.bin stick-two.agb"; do   # (0.10) the banks the FM-1 made
        set -- $m
        node -e '
            const fs = require("fs"), [f, b] = process.argv.slice(1), d = fs.readFileSync(f), w = fs.readFileSync(b);
            const at = 0x97000, same = Buffer.compare(d.subarray(at, at + w.length), w) === 0;
            console.log(same ? `host: ${b.split("/").pop()}: the bank the FM-1 made from the stick is the one the computer made, byte for byte (${w.length} bytes)`
                             : `FAIL ${b.split("/").pop()}: the bank the FM-1 made from the stick is not the one the computer made`);
        ' "$HERE/build/$1" "$HERE/build/$2" 2>&1 | tee -a "$OUT/host.log" || echo "FAIL $1: no flash dump" | tee -a "$OUT/host.log"
    done
    n=$(grep -c '^host: ' "$OUT/host.log" || true)
    want=$(( $(ls "$HERE"/app/tests/*.txt | wc -l) + 2 ))   # (the scripts, and the two banks made from a stick)
    if grep -q '^FAIL' "$OUT/host.log" || [ "$n" != "$want" ]; then
        echo "build.sh: the host simulator's checks failed ($n of $want scripts ran to their end):" >&2
        grep '^FAIL' "$OUT/host.log" >&2 || true
        exit 1
    fi
    echo "build.sh: $((want - 2)) scripts and the stick's two banks, every check passed" ;;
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
