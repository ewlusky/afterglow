#!/bin/sh
# How much can play at once: what every module of modules/ costs, and what full songs cost, on this computer (loadtest.c):
#   sh apple/Core/test/load.sh
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)
set -eu
here=$(cd "$(dirname "$0")" && pwd); core=$(cd "$here/.." && pwd); root=$(cd "$core/../.." && pwd)
CC="${CC:-clang}"; CXX="${CXX:-clang++}"; PY="${PYTHON:-python3}"
o="$root/build/load"; rm -rf "$o"; mkdir -p "$o"
F="-O2 -ffp-contract=off -w -I $core -I $core/include -I $root/app -I $root/ipad/core -I $root/modules -I $here"   # (as the app is built)
pids=
for f in "$core"/glow_tropic.c "$core"/glow_store.c "$core"/glow_zip.c "$core"/glow_audio.c "$core"/glow_packs.c "$core"/glow_preset.c \
         "$core"/glow_synth.c "$core"/glow_agm.c "$core"/glowcore.c "$core"/solo/*.c "$core"/trio/*.c "$core"/rack/*.c "$core"/band/*.c \
         "$core"/copies/*.c "$here/loadtest.c"; do
  # shellcheck disable=SC2086
  $CC -std=c11 $F -c "$f" -o "$o/$(basename "$(dirname "$f")")_$(basename "$f" .c).o" & pids="$pids $!"
done
for f in "$core/tropic/tropic.cpp" "$core"/tropic/engine/*.cpp; do
  case "$f" in */EffectRack.cpp) continue ;; esac   # (EffectRackModulation.cpp has it in it)
  # shellcheck disable=SC2086
  $CXX -std=c++17 $F -I "$core/tropic/engine" -c "$f" -o "$o/tropic_$(basename "$f" .cpp).o" & pids="$pids $!"
done
n=0; ext=; list=
for m in "$root"/modules/*/module.json; do
  m=$(dirname "$m"); n=$((n + 1)); g="$o/g$n"; mkdir -p "$g"
  src="$m/src/module.c"; std=-std=c11; [ -f "$src" ] || { src="$m/src/module.cpp"; std="-std=c++17 -fno-exceptions -fno-rtti"; }
  $PY "$root/modules/kit/check.py" --header "$g/gen.h" "$m" > /dev/null
  # shellcheck disable=SC2086
  $CC $std $F -c "$src" -o "$o/mod$n.o" & pids="$pids $!"
  # shellcheck disable=SC2086
  $CC -std=c11 $F -I "$g" -DLOAD_KIND="load_kind_$n" -c "$here/loadkind.c" -o "$o/kind$n.o" & pids="$pids $!"
  ext="$ext extern load_kind *load_kind_$n(void);"; list="$list load_kind_$n,"
done
echo "#include \"loadtest.h\"
$ext
load_kind *(*const LOAD_KINDS[])(void) = { $list 0 };" > "$o/kinds.c"
# shellcheck disable=SC2086
$CC -std=c11 $F -c "$o/kinds.c" -o "$o/kinds.o"
for p in $pids; do wait "$p"; done
$CXX "$o"/*.o -o "$o/loadtest" -lm -lpthread
"$o/loadtest"
