#!/bin/sh
# docs/cards/judge/run.sh [AFTERGLOW_DIR]: the cards' outside judges, in one go. Exit non-zero if any judge fails.
#  1. primitives: the real ag_engine.c's maths, measured (C compiler, -ffp-contract=off like the native builds)
#  2. pointers:   every @src claim in docs/cards resolves at its pinned commit (needs gh, signed in)
#  3. voices:     how the chord voice-leading rules in docs/cards/music.md compare (seeded, Python only)
#  4. glide:      how stepped a finger's glide is as messages, raw and smoothed (seeded, Python only)
#  5. room:       how soon the engine's reverb is as dense as noise (C compiler, Python only)
#  6. littlefoot: our pad programs hold no line that means something else than in C (littlefoot.sh proves the rules)
# Output is meant to be pasted unedited into a PR or a card's "Measured" table.
HERE=$(cd "$(dirname "$0")" && pwd)
AG="${1:-$HERE/../../..}"
T=$(mktemp -d)
rc=0
echo "== primitives (afterglow $(git -C "$AG" rev-parse --short HEAD 2>/dev/null))"
${CC:-cc} -O2 -ffp-contract=off -std=c99 -D_DEFAULT_SOURCE -w -I "$AG/app" -o "$T/prim" "$HERE/primitives.c" "$AG/app/ag_bank.c" -lm && "$T/prim" || rc=1
echo "== pointers"
python3 -I "$HERE/check_pointers.py" "afterglow=$AG" || rc=1
echo "== voice leading"
python3 -I "$HERE/voice_leading.py" || rc=1
echo "== glide"
python3 -I "$HERE/glide.py" || rc=1
echo "== room"
${CC:-cc} -O2 -ffp-contract=off -std=c99 -D_DEFAULT_SOURCE -w -DAG_ROOM_DENSE -I "$AG/app" -o "$T/room" "$HERE/room.c" "$AG/app/ag_bank.c" -lm && "$T/room" 0.5 > "$T/our-room-0.5.f32" && { "$T/room" 0.5 1 > "$T/our-dense-room-0.5.f32" || rm -f "$T/our-dense-room-0.5.f32"; } && python3 -I "$HERE/room.py" "$T"/our-*room-0.5.f32 && python3 -I "$HERE/room.py" || rc=1
echo "== littlefoot"
python3 -I "$HERE/littlefoot_traps.py" "$AG"/pad/*.littlefoot || rc=1
rm -rf "$T"
exit $rc
