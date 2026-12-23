#!/bin/sh
# GlowCore – makes what is made from the engine's sources: glow_rename.h and copies/.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Core/tools/gen.sh           writes them (after the engine gained or lost a name that its files share,
#                                        or for another number of engines: GLOW_ENGINES=4 sh ...)
#   sh apple/Core/tools/gen.sh --check   writes nothing; fails when the ones in the tree are not what it would write
#
# Needs clang and nm (Linux's, as the build job has them, or a Mac's). The engine's files are compiled once, only to read the names
# they share with each other: every one of those gets "glowN_" in front in copy N (glow_rename.h), so that any number
# of copies of the engine link into one program. Each engine is two copies: the one that plays and the one the screens
# read (copies 2e and 2e + 1).
set -e
core=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$core/../.." && pwd)
# (how many engines: GLOW_ENGINES, else as many as the tree has now, else one)
have=$(sed -n 's/^const int glow_copies_n = \([0-9]*\);$/\1/p' "$core/copies/glow_copies.c" 2>/dev/null || true)
engines="${GLOW_ENGINES:-$(( ${have:-2} / 2 ))}"
copies=$((engines * 2))
out="$core"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [ "$1" = "--check" ]; then out="$tmp/out"; mkdir -p "$out"; fi
mkdir -p "$out/copies" "$tmp/o"

# the engine's files: a name for the copy's file, and where the source is
files="glue:ipad/core/glue.c engine:app/ag_engine.c play:app/ag_play.c bank:app/ag_bank.c pad:app/ag_pad.c grid:app/ag_grid.c"

for f in $files; do
  name=${f%%:*}; src=${f#*:}
  clang -std=c99 -w -include "$core/glow_build.h" -I "$root/app" -I "$root/ipad/core" -c -o "$tmp/o/$name.o" "$root/$src"
done
# every name one of them defines for the others (and for a host)
# (a Mac's compiler puts a "_" before every C name in an object file: it is no part of the name)
under=; [ "$(uname)" != Darwin ] || under=_
nm -g --defined-only "$tmp"/o/*.o | awk 'NF == 3 { print $3 }' | sed "s/^$under//" | LC_ALL=C sort -u > "$tmp/names"
[ -s "$tmp/names" ] || { echo "gen.sh: no names read" >&2; exit 1; }

{
  echo "/* GlowCore – MADE by tools/gen.sh from the engine's sources: do not edit (sh apple/Core/tools/gen.sh)."
  echo " * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky)."
  echo " *"
  echo " * Every name the engine's files share, with its copy's number in front: copy 0's ag_prm is glow0_ag_prm. */"
  echo "#ifndef GLOW_COPY"
  echo "#error \"GLOW_COPY says which copy this is\""
  echo "#endif"
  echo "#define GLOW_NS2(c, s) glow##c##_##s"
  echo "#define GLOW_NS1(c, s) GLOW_NS2(c, s)"
  echo "#define GLOW_NS(s) GLOW_NS1(GLOW_COPY, s)"
  while read -r n; do echo "#define $n GLOW_NS($n)"; done < "$tmp/names"
} > "$out/glow_rename.h"

rm -f "$out"/copies/glow*.c "$out"/copies/glow*.h
k=0
while [ "$k" -lt "$copies" ]; do
  {
    echo "/* GlowCore – MADE by tools/gen.sh: do not edit. Copy $k of the engine: what each of its files starts with. */"
    echo "#define GLOW_COPY $k"
    echo "#include \"../glow_copy.h\""
    echo "/* everything this copy may change, in two places of its own (glow_engine.h) */"
    echo "#ifdef __APPLE__"
    echo "#pragma clang section bss = \"__DATA,__glow${k}_bss\" data = \"__DATA,__glow${k}_data\""
    echo "#else"
    echo "#pragma clang section bss = \"glow${k}_bss\" data = \"glow${k}_data\""
    echo "#endif"
  } > "$out/copies/glow$k.h"
  for f in $files; do
    name=${f%%:*}; src=${f#*:}
    {
      echo "/* GlowCore – MADE by tools/gen.sh: do not edit. Copy $k of the engine: $src. */"
      echo "#include \"glow$k.h\""
      echo "#include \"../../../$src\""
    } > "$out/copies/glow${k}_$name.c"
  done
  {
    echo "/* GlowCore – MADE by tools/gen.sh: do not edit. Copy $k of the engine: the table of its functions. */"
    echo "#include \"../glow_engine.h\""
    echo "#define GLOW_COPY $k"
    echo "#include \"../glow_rename.h\""
    echo "#ifdef __APPLE__"
    echo "extern unsigned char glow_bss_a __asm(\"section\$start\$__DATA\$__glow${k}_bss\"), glow_bss_z __asm(\"section\$end\$__DATA\$__glow${k}_bss\");"
    echo "extern unsigned char glow_data_a __asm(\"section\$start\$__DATA\$__glow${k}_data\"), glow_data_z __asm(\"section\$end\$__DATA\$__glow${k}_data\");"
    echo "#define GLOW_BSS_A &glow_bss_a"
    echo "#define GLOW_BSS_Z &glow_bss_z"
    echo "#define GLOW_DATA_A &glow_data_a"
    echo "#define GLOW_DATA_Z &glow_data_z"
    echo "#else"
    echo "extern unsigned char __start_glow${k}_bss[], __stop_glow${k}_bss[], __start_glow${k}_data[], __stop_glow${k}_data[];"
    echo "#define GLOW_BSS_A __start_glow${k}_bss"
    echo "#define GLOW_BSS_Z __stop_glow${k}_bss"
    echo "#define GLOW_DATA_A __start_glow${k}_data"
    echo "#define GLOW_DATA_Z __stop_glow${k}_data"
    echo "#endif"
    echo "#include \"../glow_table.inc\""
  } > "$out/copies/glow${k}_table.c"
  k=$((k + 1))
done
{
  echo "/* GlowCore – MADE by tools/gen.sh: do not edit. The copies of the engine this build holds: $engines engine(s). */"
  echo "#include \"../glow_engine.h\""
  k=0; while [ "$k" -lt "$copies" ]; do echo "extern const glow_engine glow${k}_table;"; k=$((k + 1)); done
  printf 'const glow_engine *GLOW_NONNULL const glow_copies[] = {'
  k=0; while [ "$k" -lt "$copies" ]; do printf ' &glow%s_table,' "$k"; k=$((k + 1)); done
  echo " };"
  echo "const int glow_copies_n = $copies;"
} > "$out/copies/glow_copies.c"

if [ "$1" = "--check" ]; then
  if diff -r "$out/glow_rename.h" "$core/glow_rename.h" > "$tmp/diff" && diff -r "$out/copies" "$core/copies" >> "$tmp/diff"; then
    echo "gen.sh: glow_rename.h and copies/ are what the engine's sources make ($(wc -l < "$tmp/names") names, $copies copies)"
  else
    cat "$tmp/diff" >&2
    echo "gen.sh: glow_rename.h or copies/ is stale: run sh apple/Core/tools/gen.sh and commit what it writes" >&2
    exit 1
  fi
else
  echo "gen.sh: $(wc -l < "$tmp/names") names, $copies copies of the engine"
fi
