#!/bin/sh
# GlowCore's tests – a person's own packs through both readers, where the packs lie.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Core/test/real.sh FOLDER [SHARES]
#
# Every zip in FOLDER is read by the pages' code (packgold.mjs) and by GlowCore's (packtest.c), and the two are
# compared as run.sh compares them over made-up packs: what each zip holds, and every sound made ready at the page's
# budget, to the last bit of every sample. SHARES (say 0.6,0.3,0.1) makes each ready at those shares of its own size
# besides, to see it give way: to mono, to its firm layer, to shortened notes, and at last not at all.
#
# Nothing is written to FOLDER. The pages' answers (names, sizes and sums; no sound) go to GLOW_REAL_OUT, or else to
# a temporary folder that is removed afterwards: never into this repository. What is said is counts, the zips' names,
# and where the two readers differ.
#
# Needs Node and a C compiler (CC, clang if not said). No engine is built (nocopies.c stands in for its copies), so
# any C11 compiler does. For a Windows PC without one, build the program elsewhere and carry it over:
#   x86_64-w64-mingw32-gcc -std=c11 -O2 -ffp-contract=off -D__USE_MINGW_ANSI_STDIO=1 -static -o packtest.exe (the files below)
#   node apple\Core\test\packgold.mjs OUT real FOLDER      then      packtest.exe OUT real FOLDER
set -e
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/.." && pwd)
root=$(cd "$core/../.." && pwd)
folder="$1"
shares="${2:-}"
if [ ! -d "$folder" ]; then echo "real.sh FOLDER [SHARES]: a folder of zips, and shares of each sound's size to make it ready at besides" >&2; exit 2; fi
bin=$(mktemp -d)
out="${GLOW_REAL_OUT:-}"
mine=""
if [ -z "$out" ]; then out=$(mktemp -d); mine=1; fi
trap 'rm -rf "$bin"; if [ -n "$mine" ]; then rm -rf "$out"; fi' EXIT
# shellcheck disable=SC2086
${CC:-clang} -std=c11 -O2 -ffp-contract=off -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$bin/packtest" \
  "$here/packtest.c" "$core/glowcore.c" "$core/glow_zip.c" "$core/glow_audio.c" "$core/glow_packs.c" "$core/glow_preset.c" "$here/nocopies.c" -lm
# shellcheck disable=SC2086
node "$here/packgold.mjs" "$out" real "$folder" $shares
"$bin/packtest" "$out" real "$folder"
