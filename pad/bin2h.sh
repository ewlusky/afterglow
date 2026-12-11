#!/bin/sh
# pad/afterglow-grid.bin -> app/ag_grid_bin.h (the bytes the FM-1 uploads to the pad). CHECK=1: fail if out of date.
set -e
here=$(cd "$(dirname "$0")" && pwd); bin=$here/afterglow-grid.bin; out=$here/../app/ag_grid_bin.h
tmp=$(mktemp)
{
  echo "/* AFTERGLOW GRID, compiled (pad/AfterglowGrid.littlefoot with ROLI's compiler, pad/lfc): made by pad/bin2h.sh */"
  echo "#define AGRID_BIN_N $(wc -c < "$bin" | tr -d ' ')"
  echo "static const unsigned char AGRID_BIN[AGRID_BIN_N] = {"
  od -An -v -tu1 "$bin" | awk '{ s = "  "; for (i = 1; i <= NF; i++) s = s $i ","; print s }'
  echo "};"
} > "$tmp"
if [ "${CHECK:-0}" = 1 ]; then cmp -s "$tmp" "$out" && echo "ag_grid_bin.h is up to date" || { echo "ag_grid_bin.h is out of date (sh pad/bin2h.sh)"; rm -f "$tmp"; exit 1; }; rm -f "$tmp"
else mv "$tmp" "$out"; fi
