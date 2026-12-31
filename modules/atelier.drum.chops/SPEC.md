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

Nothing is a recording. When the module opens it works out 64 short sounds in its own memory, in stereo: four kits (Dust, Steel, Club,
Attic) of eight drums, two takes of each. Skins are the modes of a round membrane, with a shell and a beater round them; cymbals are
partials that fit no scale, with the lower body of two plates that meet; wires and hands are filtered noise. Then each drum goes through
its kit's room (its own early echoes for each ear), drive and top end. A drum struck softly is also duller. `src/chops_kit.h` holds the
numbers. Opening takes about 0.23 s on the cloud machine it was written on. One copy is 11 MB at 48 kHz and stays under 32 MB at any rate:
above 100 kHz the drums are kept at half of it.

The octaves of kick, snare and hat, and of whole beats, were compared with recorded drum loops (Fraunhofer's IDMT-SMT-Drums, only
measured; none of it is here). That is where the beater's knock and the hats' body come from. That collection is mono, so the width was
set without it.

Playing is two layers of voices. The beat runs on unheard while something stands in front of it, so letting go only makes it heard
again. A tape loop (Reverse, Stop) and the effects come after the mix.

**Comes round** says after how many bars the dice begin again, so it is heard from the third bar on, later than the kit's check listens.

Outputs besides the sound: every drum that is heard, as a note (36 kick, 38 snare, 42 and 46 hats, 51 ride, 45 tom, 39 clap, 63
percussion), so the remix can play any other instrument; a pulse on each kick, to duck a pad with; and the loudness.

## The face

A paper theatre. Two mountain ranges of coloured card, one behind the other, are cut into eight pieces each: the front range is the first
bar, the back one the second. The slots in a piece are cut from the sound itself, the loudness of that eighth in the plain first beat of
Dust, so a kick, a hat and an empty place look different. Each piece has a lamp of its own behind it, and lights when it sounds (`view` 0
to 15). Touch a piece to play it.

| What moves | What it says |
|---|---|
| the sky, one of four, and the lantern | Kit |
| the lit slot of four | Beat |
| the moon, and the blade on its rail | the place in the bar (`view` 18; 17 is the place in both bars) |
| the dark hills behind | how loud it was, over the last second and a half (`view` 32 to 95) |
| the cat, the two birds, the mask in halves, the spikes, the flame | Wander, Trade, Swap, Accent and Drive: each rises from behind the board as its knob goes up |
| the die | Dice |

33 pictures lie on it. At any moment one sky, the moon, the paper, the board, the blade, the five figures and the few lamps that are lit are
drawn; the sixteen lamps are small, about a tenth of the face each. The pictures were modelled and rendered for this module; the words use the open
font Londrina Solid (SIL Open Font License), as pixels.

## Where it comes from

The idea is PIKOVIBE, firmware for the FM-1 and the VIBE FM by the same owner (ewlusky/pikovibe, MIT), made after the Erica Synths Pikocore XL. No code was copied, and none of its
recordings: some of its kits were cut from other people's records. `src/db_dice.h` is this repository's own `app/db_dice.h`, unchanged. Beats, kits,
sounds and drawings were made for this module. The mode ratios of a membrane are textbook physics.

## Known limits

- **The face was only seen in a browser on a computer,** not in the app or on an iPad.
- **Nobody has listened to it yet.** Levels and spectra were measured, the taste was not judged.
- `loadQ8` is a guess on the high side. The check measured 0.54 % of one core on an x86 cloud machine.
- One new finger while others are held takes over at once; the others get their turn at the next eighth.
- Not in this version: PIKOVIBE's ghost and its learning of your playing, recording its own output, and breaks or kits from a pack.
- It can't sample the sound of another module: it has no sound input.

## Tests

`python3 modules/kit/check.py modules/atelier.drum.chops` for what every module needs. `python3 test/run.py` here for the rest: the same beat
after every hold, all 64 pieces answering within 12 ms, dice that repeat, jumps, two random hands after which the beat is back exactly, no clicks from eight knobs. After a change
to `module.json` or `sounds.json`, run `python3 test/gen.py`.
