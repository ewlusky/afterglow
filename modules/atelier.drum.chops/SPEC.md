# Chops

A drummer's two bars, cut into sixteen pieces. It runs with the song. Your hands take it apart, and when you let go the beat is
where it would have been.

It is good for the live moment: one Lightpad turns a plain beat into breaks, rolls, fills and drops, without a wrong move.

## What the hands do

The sixteen note squares are the sixteen pieces, an eighth note each, from bottom left (the first) to top right (the last). Any keyboard
plays them too: key 36 is the first piece, and they come round every sixteen keys.

| Touch | Does |
|---|---|
| **strike** | the piece sounds at once, as loud as it is struck, in front of the beat. Held, it repeats every eighth on the grid. Several held fingers take turns |
| **press** | past half it repeats twice as fast, and past four fifths four times as fast |
| **slide** | up makes the piece thinner, down makes it duller, from its next hit on |
| **bend** | moves its pitch |
| **lift** | a normal lift lets the piece play to its end. A flick (above 0.75) chops it off there |

A piece that begins with silence borrows the drum before it, so every square answers at once. When the song is stopped, the first
touch is the clock.

The other nine squares are held, and what counts is how hard:

| Square | Does |
|---|---|
| Roll | the last hit again and again: eighths, sixteenths, thirty-seconds, sixty-fourths |
| Build | the same, faster and louder over four beats, while the lows drain away |
| Fill | the drummer turns the corner: one of three figures |
| Reverse | the last beat backwards; pressed hard, the last half beat |
| Stop | the tape slows to a halt, sooner when pressed harder |
| Sink | everything falls, by up to an octave |
| Filter, Crush | closes from the top; fewer bits and samples |
| Echo | what plays while it is held goes into an echo that rings on |

## What it does by itself

Four rules change the beat while it runs. At 0 each does nothing. They follow **Dice**: the same number gives the same beat every
time, also after a jump in the song, and it comes round after 2, 4, 8 or 16 bars.

- **Wander** reads the beat from a place up to two beats away, a quarter at a time, and is drawn back to its own.
- **Trade** hands a quarter to one of the kit's three other beats.
- **Swap** takes the kick, the snare or all drums from another kit, hit by hit.
- **Accent** makes some steps loud and the rest softer.

A hit may land a sixteenth away from its place, but none of them leaves a hole there. **Human** makes hits softer and duller, never late.

## How the sound is made

Nothing is a recording. When the module opens it works out 64 short sounds in its own memory: four kits (Dust, Steel, Club, Attic) of eight
drums, two takes of each. Skins are the modes of a round membrane, cymbals are partials that fit no scale, wires and hands are
filtered noise; then each drum goes through its kit's room, drive and top end. `src/chops_kit.h` holds the numbers. Opening takes about
0.16 s on the cloud machine it was written on, and one copy is 7 MB at 48 kHz.

Playing is two layers of voices. The beat runs on unheard while something stands in front of it, so letting go only makes it heard
again. A tape loop (Reverse, Stop) and the effects come after the mix.

Outputs besides the sound: every drum that is heard, as a note (36 kick, 38 snare, 42 and 46 hats, 51 ride, 45 tom, 39 clap, 63
percussion), so the remix can play any other instrument; a pulse on each kick, to duck a pad with; and the loudness.

## Where it comes from

The idea is PIKOVIBE, firmware for the FM-1 and the VIBE FM by the same owner (ewlusky/pikovibe, MIT), made after the Erica Synths Pikocore XL. No code was copied, and none of its
recordings: some of its kits were cut from other people's records. `src/db_dice.h` is this repository's own `app/db_dice.h`, unchanged. Beats, kits,
sounds and drawings were made for this module. The mode ratios of a membrane are textbook physics.

## Known limits

- **Nobody has listened to it yet.** Levels and spectra were measured, the taste was not judged.
- `loadQ8` is a guess on the high side. The check measured 0.54 % of one core on an x86 cloud machine.
- One new finger while others are held takes over at once; the others get their turn at the next eighth.
- Not in this version: PIKOVIBE's ghost and its learning of your playing, recording its own output, and breaks or kits from a pack.
- It can't sample the sound of another module: it has no sound input.

## Tests

`python3 modules/kit/check.py modules/atelier.drum.chops` for what every module needs. `python3 test/run.py` here for the rest: the same beat
after every hold, all 64 pieces answering within 12 ms, dice that repeat, jumps, two random hands after which the beat is back exactly, no clicks from eight knobs. After a change
to `module.json` or `sounds.json`, run `python3 test/gen.py`.
