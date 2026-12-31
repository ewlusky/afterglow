#!/bin/sh
# GlowCore's tools – rolitap.exe for a Windows PC, built on Linux (rolitap.c says what it is).
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#   sh apple/Core/tools/rolitap.sh OUT      -> OUT/rolitap.exe
set -eu
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/.." && pwd)
root=$(cd "$core/../.." && pwd)
out="${1:?rolitap.sh OUT}"
CC="${CC_WIN:-x86_64-w64-mingw32-gcc}"
# (-Werror=stringop-overflow: an array handed to one of glow_roli.c's encoders that is smaller than the encoder says it
#  writes, out[static N], stops the build)
F="-std=c11 -O2 -ffp-contract=off -Wall -Werror=stringop-overflow -Wno-unknown-pragmas -Wno-enum-compare -Wno-unused-function -D__USE_MINGW_ANSI_STDIO=1 -include $here/rolitap.h -I $core -I $core/include -I $root/app -I $root/ipad/core"
mkdir -p "$out/obj"
objs=""
for n in 0 1; do
  for f in bank engine glue grid pad play; do
    # shellcheck disable=SC2086
    $CC $F -c "$core/copies/glow${n}_$f.c" -o "$out/obj/glow${n}_$f.o"
    objs="$objs $out/obj/glow${n}_$f.o"
  done
  # shellcheck disable=SC2086
  $CC $F -DGLOW_COPY=$n -c "$here/rolitap_copy.c" -o "$out/obj/table$n.o"
  objs="$objs $out/obj/table$n.o"
done
# shellcheck disable=SC2086
$CC $F -c "$core/glowcore.c" -o "$out/obj/glowcore.o"
# shellcheck disable=SC2086
$CC $F -c "$core/glow_quads.c" -o "$out/obj/glow_quads.o"
# shellcheck disable=SC2086
$CC $F -c "$core/glow_steer.c" -o "$out/obj/glow_steer.o"
# shellcheck disable=SC2086
$CC $F -c "$here/rolitap.c" -o "$out/obj/rolitap.o"
# shellcheck disable=SC2086
$CC -static -s -o "$out/rolitap.exe" "$out/obj/rolitap.o" "$out/obj/glowcore.o" "$out/obj/glow_quads.o" "$out/obj/glow_steer.o" $objs -lwinmm
echo "$out/rolitap.exe"
