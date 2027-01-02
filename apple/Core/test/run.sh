#!/bin/sh
# GlowCore's tests – builds the native engine and checks it against the page's.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   sh apple/Core/test/run.sh            the plain build: golden (every mode), the layer's checks (with three
#                                        instruments on a track each: GLOW_SOAK_SECS of three scripted players,
#                                        600), a pretend Lightpad and a pretend LUMI keyboard, and two Lightpads
#                                        beside a keyboard (and, on Linux, the Windows tool rolitap before them),
#                                        threads, and the pack reader against the pages' own over made-up
#                                        packs (whole, and damaged GLOW_FUZZ ways each: 60, on arm64 10), and the
#                                        touch layouts and tunings, by themselves and on the engine, the pictures
#                                        of the sounds, and the file the recorded loops are kept in
#   sh apple/Core/test/run.sh asan       the same under AddressSanitizer and UndefinedBehaviorSanitizer
#   sh apple/Core/test/run.sh tsan       the threads under ThreadSanitizer
#   sh apple/Core/test/run.sh arm64      the golden scripts and the pack reader built for arm64 Linux and run in qemu
#                                        (the iPhone's and the iPad's kind of chip; needs gcc-aarch64-linux-gnu's libc
#                                        and qemu-user)
# CC chooses the compiler (clang: glow_copy.h needs its pragma), RUN what runs the program. The judge of the engine is
# golden.mjs: the page's engine made golden/*.expect, and `node apple/Core/test/golden.mjs` checks that it still does.
# The judge of the pack reader is packgold.mjs: Node makes the made-up packs and the pages' answers afresh each run.
set -e
python3 "$(dirname "$0")/../../tools/modules.py" --check
here=$(cd "$(dirname "$0")" && pwd)
core=$(cd "$here/.." && pwd)
root=$(cd "$core/../.." && pwd)
kind="${1:-plain}"
CC="${CC:-clang}"
RUN="${RUN:-}"
FLAGS="-std=c11 -O2 -g -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Werror=unused-function"
LIBS="-lm -lpthread"
case "$kind" in
  plain) ;;
  asan) FLAGS="$FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
        # too large a request gets no memory, as on a phone, instead of ending the run: the "no memory" paths are run too
        ASAN_OPTIONS="${ASAN_OPTIONS:-allocator_may_return_null=1}"; export ASAN_OPTIONS ;;
  tsan) FLAGS="$FLAGS -fsanitize=thread" ;;
  arm64) CC="${CC_ARM64:-clang --target=aarch64-linux-gnu}"; RUN="${RUN:-qemu-aarch64 -L /usr/aarch64-linux-gnu}" ;;
  *) echo "run.sh: plain, asan, tsan or arm64" >&2; exit 2 ;;
esac
out="$root/build/glow-$kind"
mkdir -p "$out"
# The engine's copies and the layer over them are in most of the programs below: compiled once here, side by side.
e="${out:?}/engine"; rm -rf "$e"; mkdir -p "$e"; pids=
for f in "$core/glowcore.c" "$core"/copies/*.c; do
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -c "$f" -o "$e/$(basename "$f" .c).o" &
  pids="$pids $!"
done
for pid in $pids; do wait "$pid"; done   # (one that did not compile stops the script; a bare wait would not)
# shellcheck disable=SC2086
$CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/glowtest" "$here/glowtest.c" "$core/glow_roli.c" "$core/glow_quads.c" "$core/glow_steer.c" "$e"/*.o $LIBS
# shellcheck disable=SC2086
$CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/rolitest" "$here/rolitest.c" "$core/glow_roli.c" "$core/glow_quads.c" "$core/glow_steer.c" "$e"/*.o $LIBS
# shellcheck disable=SC2086
$CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/packtest" \
  "$here/packtest.c" "$core/glow_zip.c" "$core/glow_audio.c" "$core/glow_packs.c" "$core/glow_preset.c" "$e"/*.o $LIBS
# the punch-ins, with the engine included whole
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -o "$out/punchtest" "$here/punchtest.c" "$root/app/ag_bank.c" $LIBS
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/quadtest" \
  "$here/quadtest.c" "$core/glow_roli.c" "$core/glow_quads.c" "$core/glow_steer.c" "$e"/*.o $LIBS
# Steer: a pad's finger as lanes for cables, by itself and from the pretend Lightpad
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/steertest" \
  "$here/steertest.c" "$core/glow_roli.c" "$core/glow_quads.c" "$core/glow_steer.c" "$e"/*.o $LIBS
# the loops by letter and the arrangement, with the player included whole
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -o "$out/lettertest" "$here/lettertest.c" "$root/app/ag_engine.c" "$root/app/ag_bank.c" $LIBS
# a sample that glides down from far above its own key, with the engine included whole
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -o "$out/glidetest" "$root/bench/glidetest.c" "$root/app/ag_bank.c" $LIBS
# a pair of oscillators in a voice that others have played in, the same way
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -o "$out/phasetest" "$root/bench/phasetest.c" "$root/app/ag_bank.c" $LIBS
# what the arrangement does to the mix, with the engine included whole; and what each letter has of its own, with the glue
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -o "$out/ridetest" "$here/ridetest.c" "$root/app/ag_bank.c" $LIBS
# shellcheck disable=SC2086
$CC $FLAGS -Wno-unused-function -Wno-error=unused-function -include "$core/glow_build.h" -I "$root/app" -I "$root/ipad/core" -o "$out/jamtest" "$here/jamtest.c" "$root/app/ag_play.c" "$root/app/ag_engine.c" "$root/app/ag_bank.c" "$root/app/ag_pad.c" "$root/app/ag_grid.c" $LIBS
T="$RUN $out/glowtest"
Q="$RUN $out/quadtest"
R="$RUN $out/rolitest"
P="$RUN $out/packtest"
fails=0

if [ "$kind" != tsan ]; then
  for s in "$here"/golden/*.txt; do
    name=$(basename "$s" .txt)
    for mode in plain chunks stamp host; do
      # shellcheck disable=SC2086
      if $T play "$s" 128 $mode 11 > "$out/$name.$mode" && cmp -s "$out/$name.$mode" "$here/golden/$name.expect"; then
        echo "ok   $name, $mode: the native engine makes what the page's engine made, to the last bit ($(wc -l < "$out/$name.$mode") checkpoints)"
      else
        echo "FAIL $name, $mode: not the page's engine's sound"; diff "$out/$name.$mode" "$here/golden/$name.expect" | head -4; fails=$((fails + 1))
      fi
    done
    # 32 frames at a time, as the apps run: the knobs' glides are spread over four blocks, so not bit for bit the
    # page's sound; but how the host asks for it must still not matter
    # shellcheck disable=SC2086
    $T play "$s" 32 plain 5 > "$out/$name.q32" || { echo "FAIL $name at 32 frames: a checkpoint was too quiet"; fails=$((fails + 1)); }
    for mode in chunks stamp host; do
      # shellcheck disable=SC2086
      if $T play "$s" 32 $mode 23 > "$out/$name.q32.$mode" && cmp -s "$out/$name.q32.$mode" "$out/$name.q32"; then
        echo "ok   $name at 32 frames, $mode: the same sound however the host asks for it"
      else
        echo "FAIL $name at 32 frames, $mode"; fails=$((fails + 1))
      fi
    done
    # As the apps start their engine, with four voices kept back (GlowHost.voicesKeptBack, GS_VOICE_SPARE): while no
    # note has to give way and no one-voice sound is struck again as it rings, that changes nothing, so such a script
    # is still the page's sound to the last bit. The five named here are such scripts and must stay so; player runs
    # out of twenty voices and sounds strikes one-voice sounds again, so theirs is another sound, as a new script's
    # may be: such a script is then played at 32 frames too, as the apps run, where how the host asks must not matter
    # with voices kept back either. Not in qemu, which is slow: the Mac job plays these on a real chip of that kind.
    if [ "$kind" != arm64 ]; then
      # shellcheck disable=SC2086
      if GLOW_KEPT_BACK=4 $T play "$s" 128 plain 11 > "$out/$name.kept"; then
        if cmp -s "$out/$name.kept" "$here/golden/$name.expect"; then
          echo "ok   $name with four voices kept back, as the apps start their engine: still the page's engine's sound, to the last bit"
        else
          case "$name" in
            drums|fx|loops|slides|slots) echo "FAIL $name with four voices kept back: no longer the page's engine's sound, though no note of it has to give way"; fails=$((fails + 1)) ;;
            *) echo "ok   $name with four voices kept back: it plays through (another sound than the page's: notes of it give way, or a one-voice sound is struck again as it rings)"
               # shellcheck disable=SC2086
               if GLOW_KEPT_BACK=4 $T play "$s" 32 plain 5 > "$out/$name.kept.q32" && GLOW_KEPT_BACK=4 $T play "$s" 32 host 23 > "$out/$name.kept.q32.host" && cmp -s "$out/$name.kept.q32.host" "$out/$name.kept.q32"; then
                 echo "ok   $name with four voices kept back, at 32 frames: the same sound however the host asks for it"
               else
                 echo "FAIL $name with four voices kept back, at 32 frames"; fails=$((fails + 1))
               fi ;;
          esac
        fi
      else
        echo "FAIL $name with four voices kept back: a checkpoint was too quiet"; fails=$((fails + 1))
      fi
    fi
  done
fi
if [ "$kind" != tsan ]; then
  # shellcheck disable=SC2086
  $RUN "$out/punchtest" || fails=$((fails + 1))
  $RUN "$out/lettertest" "$([ "$kind" = plain ] && echo 40 || echo 6)" || fails=$((fails + 1))
  $RUN "$out/ridetest" || fails=$((fails + 1))
  $RUN "$out/jamtest" || fails=$((fails + 1))
  $RUN "$out/glidetest" || fails=$((fails + 1))
  $RUN "$out/phasetest" || fails=$((fails + 1))
fi
if [ "$kind" != tsan ]; then
  # a Lightpad and a LUMI keyboard, each a pretend one, through the native layer (rolitest.c)
  # shellcheck disable=SC2086
  $R unit "$root/pad/afterglow-grid.bin" "$root/pad/afterglow-keys.bin" || fails=$((fails + 1))
  # the chord pad: what the engine does for it, and on the pretend Lightpad (quadtest.c)
  # shellcheck disable=SC2086
  $Q "$root/pad/afterglow-grid.bin" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  $RUN "$out/steertest" "$root/pad/afterglow-grid.bin" || fails=$((fails + 1))
fi
if { [ "$kind" = plain ] || [ "$kind" = asan ]; } && [ "$(uname -s)" = Linux ]; then
  # rolitap (tools/rolitap.c), which puts these drivers before a person's real instruments on a Windows PC, before the
  # same pretend ones: tapsim.c answers its Windows calls. Built as rolitap.sh builds it (two copies of the engine,
  # tables of its own; an array too small for what an encoder writes into it stops the build). A line below: how the
  # tool must end (1: it saw that something was wrong, 2: nothing to try it on), who is plugged in, and what it is
  # asked. Linux only: the sanitizers here are the judge of its buffers.
  taps=""
  for n in 0 1; do
    for f in bank engine glue grid pad play; do taps="$taps $core/copies/glow${n}_$f.c"; done
    # shellcheck disable=SC2086
    $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -DGLOW_COPY=$n -c "$core/tools/rolitap_copy.c" -o "$out/tap_table$n.o"
    taps="$taps $out/tap_table$n.o"
  done
  # shellcheck disable=SC2086
  $CC $FLAGS -Wno-unused-function -Werror=array-bounds -I "$here/win" -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/tapsim" \
    "$here/tapsim.c" "$core/glowcore.c" "$core/glow_quads.c" "$core/glow_steer.c" $taps $LIBS
  while read -r want who args; do
    rc=0
    # shellcheck disable=SC2086
    (cd "$out" && ./tapsim $who "$root/pad/afterglow-grid.bin" "$root/pad/afterglow-keys.bin" $args > tap.out 2>&1) || rc=$?
    if [ "$rc" -eq "$want" ]; then
      echo "ok   rolitap before pretend instruments ($who): $args"
    else
      echo "FAIL rolitap before pretend instruments ($who): $args ended with $rc, not $want"; tail -n 12 "$out/tap.out"; fails=$((fails + 1))
    fi
  done << TAPS
0 both self
0 both list
0 both look tap.log
0 both play tap.log 3
0 both lights tap.log 3
0 keys lights tap.log 3
0 pad play tap.log 3
1 mute lights tap.log 3
2 pad lights tap.log 3
0 real look tap.log
0 real play tap.log 3
0 real lights tap.log 3
0 told play tap.log 3
0 told lights tap.log 3
0 held look tap.log
0 held play tap.log 3
0 held lights tap.log 3
TAPS
fi
if [ "$kind" != tsan ]; then
  # a person's own sounds: zips of made-up packs read here and by the pages' own code (packgold.mjs), then the same
  # files damaged every which way (packtest.c)
  if command -v node > /dev/null 2>&1; then
    rm -rf "$out/packs"
    if node "$here/packgold.mjs" "$out/packs"; then
      # shellcheck disable=SC2086
      $P "$out/packs" || fails=$((fails + 1))
      fuzz="${GLOW_FUZZ:-60}"; [ "$kind" = arm64 ] && fuzz="${GLOW_FUZZ:-10}"   # (qemu is slow, and asan is the judge of these)
      # shellcheck disable=SC2086
      $P "$out/packs" fuzz "$fuzz" || fails=$((fails + 1))
      # and the judge of a person's own packs (real.sh), on the made-up ones: a folder of zips read where it lies
      if [ "$kind" = plain ]; then sh "$here/real.sh" "$out/packs" 0.45 > "$out/real.log" 2>&1 && tail -n 3 "$out/real.log" || { echo "FAIL real.sh over the made-up packs"; tail -n 12 "$out/real.log"; fails=$((fails + 1)); }; fi
      # and the judge of a pack's synth voices (tools/voices.c), on the made-up ones: an engine opened again is the same
      # engine, and every voice is played into its files
      if [ "$kind" = plain ]; then
        rm -rf "$out/synth" "$out/played"; mkdir -p "$out/synth"; cp "$out/packs/Synth Pack.zip" "$out/packs/Synth Ways.zip" "$out/synth/"
        { CC="$CC" sh "$core/tools/voices.sh" "$out/voices" && "$out/voices/voices" self && "$out/voices/voices" "$out/synth" "$out/played"; } > "$out/voices.log" 2>&1 \
          && tail -n 1 "$out/voices.log" || { echo "FAIL voices over the made-up synth packs"; tail -n 12 "$out/voices.log"; fails=$((fails + 1)); }
        rm -rf "$out/played"
      fi
    else
      echo "FAIL the pages' pack reader did not read the made-up packs (packgold.mjs)"; fails=$((fails + 1))
    fi
  else
    echo "FAIL the pack reader is not tested: Node makes the made-up packs and the pages' answers (packgold.mjs), and there is none here"; fails=$((fails + 1))
  fi
fi
if [ "$kind" = plain ] || [ "$kind" = asan ]; then
  # TROPIC in a slot of the player's (glow_tropic.c), on its made-up presets and two zips that share their samples
  # (its engine is C++: with the C++ compiler that goes with $CC, or with CXX)
  cxx="${CXX:-$(printf %s "$CC" | sed 's/clang/clang++/; s/^gcc/g++/')}"
  o="$out/tropicslot.o"; rm -rf "$o"; mkdir -p "$o"; te="$core/tropic/engine"
  for f in "$here/tropicslot.c" "$core/glow_tropic.c" "$core/glow_store.c" "$core/glow_zip.c" "$core/glow_audio.c" "$core/glow_packs.c" "$core/glow_preset.c" \
           "$core/glow_synth.c" "$core"/solo/*.c "$core"/trio/*.c "$core"/rack/*.c "$core"/band/*.c; do
    # shellcheck disable=SC2086
    $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -c "$f" -o "$o/$(basename "$f" .c).o" &
  done
  san=; [ "$kind" = asan ] && san="-fsanitize=address,undefined"
  for f in "$core/tropic/tropic.cpp" "$te"/*.cpp; do
    case "$f" in */EffectRack.cpp) continue ;; esac   # (EffectRackModulation.cpp has it in it)
    # shellcheck disable=SC2086
    $cxx -std=c++17 -O2 -ffp-contract=off -w $san -I "$te" -c "$f" -o "$o/$(basename "$f" .cpp).o" &
  done
  wait
  # shellcheck disable=SC2086
  if $cxx $san "$o"/*.o "$e"/*.o -o "$out/tropicslot" $LIBS && rm -rf "$out/store" && mkdir -p "$out/store" && $RUN "$out/tropicslot" "$core/tropic/test/made" "$out/store"; then :; else echo "FAIL tropicslot"; fails=$((fails + 1)); fi
  # modules in the player's slots (glow_agm.c): one made up in agmtest.c, then every sound of every module in modules/
  a="$out/agm"; rm -rf "$a"; mkdir -p "$a"; rm "$o/tropicslot.o"; I="-I $core -I $core/include -I $root/app -I $root/ipad/core"
  # shellcheck disable=SC2086
  if $CC $FLAGS $I -c "$core/glow_agm.c" -o "$o/glow_agm.o" && $CC $FLAGS $I -c "$here/agmtest.c" -o "$a/agmtest.o" \
     && $cxx $san "$a/agmtest.o" "$o"/*.o "$e"/*.o -o "$a/agmtest" $LIBS && $RUN "$a/agmtest"; then :; else echo "FAIL agmtest"; fails=$((fails + 1)); fi
  for m in "$root"/modules/*/module.json; do
    m=$(dirname "$m"); n=$(basename "$m"); src="$m/src/module.c"; std=
    [ -f "$src" ] || { src="$m/src/module.cpp"; std="-x c++ -std=c++17 -fno-exceptions -fno-rtti"; }
    # shellcheck disable=SC2086
    if python3 "$root/modules/kit/check.py" --header "$a/gen.h" "$m" > "$a/$n.log" \
       && $CC ${std:--std=c11} -O2 -ffp-contract=off -w $san -I "$root/modules" -c "$src" -o "$a/m.o" \
       && $CC $FLAGS -w -DTHE_MODULE $I -I "$root/modules" -I "$a" -c "$here/agmtest.c" -o "$a/t.o" \
       && $cxx $san "$a/t.o" "$a/m.o" "$o"/*.o "$e"/*.o -o "$a/$n" $LIBS && $RUN "$a/$n"; then :; else echo "FAIL $n in the player's slots"; cat "$a/$n.log"; fails=$((fails + 1)); fi
  done
fi
if [ "$kind" != tsan ]; then
  # SOLO (the engine for ".Strobe2" presets, solo/) and RACK (the effects of ".Strobe2" and ".Cypher2" presets, rack/)
  # on the bench with a preset made up in solotest.c: read whole, numbers only, the same in any blocks, silence after a
  # note, every cut of the file read or refused. How they sound is judged against the original on the owner's PC.
  # Not built into an app yet (apple/project.yml).
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -o "$out/solotest" "$here/solotest.c" "$core"/solo/solo.c "$core"/solo/solo_patch.c "$core"/rack/*.c "$core"/band/band_arp.c "$core"/band/band_seq.c $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/solotest" || fails=$((fails + 1))
  # RACK alone: all 29 kinds at 44.1, 88.2 and 96 kHz (numbers only, any blocks, reset, quiet again) and the laws its
  # sources say were measured on the original, with made-up inputs
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -o "$out/racktest" "$here/racktest.c" "$core"/rack/*.c $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/racktest" || fails=$((fails + 1))
  # The arpeggiator and step sequencer of those presets (band/band_arp.c) against its rules (band/arpeggiator.md):
  # 36 made-up key patterns, each note's key, time and strike.
  # shellcheck disable=SC2086
  $CC $FLAGS -o "$out/arp_check" "$here/arp_check.c" "$core"/band/band_arp.c $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/arp_check" || fails=$((fails + 1))
fi
if [ "$kind" = plain ] || [ "$kind" = asan ]; then
  # A chord struck hard, on every built-in sound: clean at the output as the apps start their engine (GS_HEADROOM).
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/knocktest" "$here/knocktest.c" "$e"/*.o $LIBS
  $RUN "$out/knocktest" || fails=$((fails + 1))
  # Four players at once: each as loud as its own fader has it, whatever the others do (GS_MIX_DB).
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/mixtest" "$here/mixtest.c" "$e"/*.o $LIBS
  $RUN "$out/mixtest" || fails=$((fails + 1))
  # The FX pad's effects on one player (AG_FX_TO).
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/fxto" "$here/fxto.c" "$e"/*.o $LIBS
  $RUN "$out/fxto" || fails=$((fails + 1))
  # The twenty knobs every sound has (AG_SHAPE), each on every built-in sound.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/shapetest" "$here/shapetest.c" "$e"/*.o $LIBS
  $RUN "$out/shapetest" || fails=$((fails + 1))
  # The module hub's first path (AG_HUB, ADR-001 Slice 1a): the groove's twin and a written loop from its notes. The
  # engine's copies are built again with the note hook (AG_NOTE_HOOK) so every note-on and note-off played is seen.
  eh="$out/hub"; rm -rf "$eh"; mkdir -p "$eh"; pids=
  for f in "$core/glowcore.c" "$core"/copies/*.c; do
    # shellcheck disable=SC2086
    $CC $FLAGS -DAG_NOTE_HOOK=hub_note_hook -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -c "$f" -o "$eh/$(basename "$f" .c).o" &
    pids="$pids $!"
  done
  for pid in $pids; do wait "$pid"; done
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/hub_groove" "$here/hub_groove.c" "$eh"/*.o $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/hub_groove" || fails=$((fails + 1))
  # A track's two sounds (AG_TWO): notes, chords and arps stay with the one they began in, and an empty place changes nothing.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/two_test" "$here/two_test.c" "$e"/*.o $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/two_test" || fails=$((fails + 1))
  # The hub's live modulation (PE_MOD / PE_MOD_REST) and hardware source drive (AG_HUB, ADR-001 Slice 2): the offsets in
  # the picture and in the sound, last finger up rest, and a second thread's port.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/hub_control" "$here/hub_control.c" "$e"/*.o $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/hub_control" || fails=$((fails + 1))
  # The hub under pressure: more movement than the queue holds, writes among edits, panic, a number used again, and that
  # every written loop can be saved and opened.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/hub_audit" "$here/hub_audit.c" "$e"/*.o $LIBS
  $RUN "$out/hub_audit" || fails=$((fails + 1))
  # The hub's FX mask (AG_HUB, ADR-001 Slice 3 / D8): GS_FX_MASK, a bit a track; 0xF is the default and today's sound,
  # a track's bit clear is the dry voice summed after the FX pad.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/hub_fx_mask" "$here/hub_fx_mask.c" "$e"/*.o $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/hub_fx_mask" || fails=$((fails + 1))
  # An effect that comes on under a soft low chord: no click as the apps start their engine (GS_FX_LINE).
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/clicktest" "$here/clicktest.c" "$core/glowcore.c" "$core"/copies/*.c $LIBS
  $RUN "$out/clicktest" || fails=$((fails + 1))
fi
if [ "$kind" != tsan ]; then
  # The loops' file (glow_keep.c): damaged, cut short, no room for it, and its writer ended at every step and at any moment.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core/include" -o "$out/keeptest" "$here/keeptest.c" $LIBS
  rm -rf "$out/kept"; mkdir -p "$out/kept"
  # shellcheck disable=SC2086
  $RUN "$out/keeptest" "$out/kept" || fails=$((fails + 1))
fi
if [ "$kind" != tsan ]; then
  # The touch layouts (touch/): the layouts by themselves against their rules (touch/layouts.md), Scala's files against
  # theirs (touch/tunings.md) and another program's pitches, then both on the engine.
  # shellcheck disable=SC2086
  $CC $FLAGS -Wno-misleading-indentation -I "$core" -I "$core/include" -o "$out/layout_check" "$here/layout_check.c" "$core/touch/glow_layout.c" "$core/touch/glow_made.c" $LIBS
  # shellcheck disable=SC2086
  $CC $FLAGS -Wno-misleading-indentation -I "$core" -I "$core/include" -o "$out/tune_check" "$here/tune_check.c" "$core/touch/glow_tune.c" $LIBS
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/playtest" \
    "$here/playtest.c" "$core"/touch/*.c "$e"/*.o $LIBS
  for t in layout_check tune_check playtest; do
    # shellcheck disable=SC2086
    if $RUN "$out/$t" > "$out/$t.log" 2>&1; then cat "$out/$t.log"; else echo "FAIL $t"; cat "$out/$t.log"; fails=$((fails + 1)); fi
  done
  # The pictures of the sounds, which the screens draw (glow_picture.c): every sound here, every sixth where it is slow.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/pictest" \
    "$here/pictest.c" "$core/glow_picture.c" "$e"/*.o $LIBS
  every=6; [ "$kind" = plain ] && every=1
  # shellcheck disable=SC2086
  $RUN "$out/pictest" $every || fails=$((fails + 1))
  # The land of a sound while it is played (glow_land.c): it follows an engine that plays, and says what each touch adds.
  # shellcheck disable=SC2086
  $CC $FLAGS -I "$core" -I "$core/include" -I "$root/app" -I "$root/ipad/core" -o "$out/landtest" \
    "$here/landtest.c" "$core/glow_land.c" "$e"/*.o $LIBS
  # shellcheck disable=SC2086
  $RUN "$out/landtest" $every || fails=$((fails + 1))
fi
if [ "$kind" != arm64 ]; then
  if [ "$kind" != tsan ]; then
    # (with three players' long run, glowtest.c soak: ten minutes of sound, one under the sanitizers)
    if [ "$kind" = asan ]; then GLOW_SOAK_SECS="${GLOW_SOAK_SECS:-60}"; export GLOW_SOAK_SECS; fi
    # shellcheck disable=SC2086
    $T unit "$here/golden" || fails=$((fails + 1))
  fi
  # shellcheck disable=SC2086
  $T threads "${GLOW_THREAD_SECS:-3}" "$here/golden" || fails=$((fails + 1))
  # shellcheck disable=SC2086
  $R threads "${GLOW_THREAD_SECS:-3}" || fails=$((fails + 1))
fi
if [ "$kind" = tsan ]; then
  # the effects' own places, put and cleared by one thread while the other renders
  sh "$here/chainrace.sh" tsan "${GLOW_THREAD_SECS:-3}" || fails=$((fails + 1))
fi
if [ "$fails" -eq 0 ]; then echo "run.sh $kind: all passed"; else echo "run.sh $kind: $fails FAILED"; exit 1; fi
