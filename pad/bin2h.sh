#!/bin/sh
# The two programs as C: pad/afterglow-grid.bin -> app/ag_grid_bin.h (the bytes the FM-1 uploads to the pad) and
# pad/afterglow-keys.bin -> apple/Core/glow_keys_bin.h (a LUMI keyboard's). CHECK=1: fail if one is out of date.
set -e
here=$(cd "$(dirname "$0")" && pwd)
one() {    # BIN HEADER NAME PROGRAM SOURCE
  bin=$here/$1; out=$here/../$2; tmp=$(mktemp)
  {
    echo "/* $4, compiled (pad/$5 with ROLI's compiler, pad/lfc): made by pad/bin2h.sh */"
    echo "#define $3_N $(wc -c < "$bin" | tr -d ' ')"
    echo "static const unsigned char $3[$3_N] = {"
    od -An -v -tu1 "$bin" | awk '{ s = "  "; for (i = 1; i <= NF; i++) s = s $i ","; print s }'
    echo "};"
  } > "$tmp"
  if [ "${CHECK:-0}" = 1 ]; then
    cmp -s "$tmp" "$out" && echo "$(basename "$out") is up to date" || { echo "$(basename "$out") is out of date (sh pad/bin2h.sh)"; rm -f "$tmp"; exit 1; }
    rm -f "$tmp"
  else mv "$tmp" "$out"; fi
}
one afterglow-grid.bin app/ag_grid_bin.h AGRID_BIN "AFTERGLOW GRID" AfterglowGrid.littlefoot
one afterglow-keys.bin apple/Core/glow_keys_bin.h KEYS_BIN "AFTERGLOW KEYS" AfterglowKeys.littlefoot
