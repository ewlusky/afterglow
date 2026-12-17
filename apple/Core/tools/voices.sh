#!/bin/sh
# GlowCore's tools – builds voices (voices.c says what it is).
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#   sh apple/Core/tools/voices.sh OUT        -> OUT/voices       (here: CC, clang if not said)
#   sh apple/Core/tools/voices.sh OUT win    -> OUT/voices.exe   (for a Windows PC: CC_WIN, x86_64-w64-mingw32-gcc)
# The Windows build: gcc has no pragma that keeps a copy of the engine's state in sections of its own (glow_copy.h),
# so each copy's objects have theirs renamed afterwards (objcopy), and the linker says where they start and end as it
# does on Linux. An engine opened again is then the same engine there too: `voices self` checks it.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/.." && pwd)
root=$(cd "$core/../.." && pwd)
out="${1:?voices.sh OUT [win]}"
kind="${2:-here}"
I="-I $core -I $core/include -I $root/app -I $root/ipad/core"
mkdir -p "$out/obj"
if [ "$kind" = here ]; then
  # shellcheck disable=SC2086
  ${CC:-clang} -std=c11 -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -DGLOW_PRESET_TRACE $I -o "$out/voices" \
    "$here/voices.c" "$core/glowcore.c" "$core/glow_zip.c" "$core/glow_audio.c" "$core/glow_packs.c" "$core/glow_preset.c" "$core"/copies/*.c -lm -lpthread
  echo "$out/voices"
  exit 0
fi
[ "$kind" = win ] || { echo "voices.sh OUT [win]" >&2; exit 2; }
CC="${CC_WIN:-x86_64-w64-mingw32-gcc}"
OBJCOPY="${OBJCOPY_WIN:-x86_64-w64-mingw32-objcopy}"
F="-std=c11 -O2 -ffp-contract=off -Wall -Wno-unknown-pragmas -Wno-enum-compare -Wno-unused-function -D__USE_MINGW_ANSI_STDIO=1 -DGLOW_PRESET_TRACE $I"
objs=""
for c in "$core"/copies/*.c; do
  name=$(basename "$c" .c)
  # shellcheck disable=SC2086
  $CC $F -c "$c" -o "$out/obj/$name.o"
  case "$name" in
    glow_copies|glow*_table) ;;
    *) k=${name#glow}; k=${k%%_*}
       $OBJCOPY --rename-section .bss="glow${k}_bss" --rename-section .data="glow${k}_data" "$out/obj/$name.o" ;;
  esac
  objs="$objs $out/obj/$name.o"
done
for f in "$here/voices.c" "$core/glowcore.c" "$core/glow_zip.c" "$core/glow_audio.c" "$core/glow_packs.c" "$core/glow_preset.c"; do
  name=$(basename "$f" .c)
  # shellcheck disable=SC2086
  $CC $F -include "$here/voices.h" -c "$f" -o "$out/obj/$name.o"
  objs="$objs $out/obj/$name.o"
done
# shellcheck disable=SC2086
$CC -static -s -o "$out/voices.exe" $objs
echo "$out/voices.exe"
