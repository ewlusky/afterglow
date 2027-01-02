# atelier.eff.simple-delay - Simple Delay (module spec, version 2)

Effect, family `echo`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. It grew out of the effect rack of TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour).

## What it does

Clean stereo echoes in free or musical time, with ping-pong, darker repeats, and echoes that step back while
you play.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `lengthL` | Length L | 0..2000 ms | 500 | Time of the left echo; with Link on, of both. |
| 1 | `feedbackL` | Feedback L | 0..1 norm | 0.1 | How much comes back each time, held at 0.95; with Link on, for both. |
| 2 | `wetL` | Wet L | 0..1 norm | 0.6 | Level of the left echo; with Link on, of both. |
| 3 | `lengthR` | Length R | 0..2000 ms | 500 | The same for the right, with Link off. |
| 4 | `feedbackR` | Feedback R | 0..1 norm | 0.1 | The same for the right, with Link off. |
| 5 | `wetR` | Wet R | 0..1 norm | 0.6 | The same for the right, with Link off. |
| 6 | `sync` | Sync | off, on | off | Takes the musical length nearest to the knob's time as a ratio, 1/32 to four bars with dots and triplets, up to 2.4 s. |
| 7 | `link` | Link | off, on | on | Both sides from the left knobs. |
| 8 | `tone` | Tone | 500..15000 hz, log | 15000 | A one-pole low pass in the loop: each echo is darker. Exactly off at 15000. |
| 9 | `cut` | Low Cut | 20..1000 hz, log | 20 | A one-pole low cut in the loop. Exactly off at 20. |
| 10 | `cross` | Ping-Pong | 0..1 norm | 0 | How much of each echo comes back on the other side; at 1 the playing goes in on the left and the echoes swap sides. |
| 11 | `duck` | Step Back | 0..1 norm | 0 | The echoes step back while you play, up to 18 dB; 10 ms down, 250 ms back. |
| 12 | `level` | Level | -24..12 db | 0 | Output, 0 leaves it as it is. |

## Laws

- Ring: 2.4 s for both sides. A new time fades over in 30 ms, one move at a time.
- Everything else walks evenly through 32 frames.
- Step Back: `1 / (1 + 7.6 duck far^2)`, `far = loud / (loud + 0.06)`.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Face

Echo cats. The neon cat on the right leaps to what is played now, and the ground it stands on is what was played, rolling back over two seconds and a
half with a scale under it. As far back as the echo is late runs the same cat, leaping what was played then, and behind it the next, fainter each
time. Left is the upper lane and right the lower. A collar tag over each lane is dragged back along the scale for the length; a ball of yarn is what
comes round again, a bowl how loud the echoes are. Below: two collars (Link), a game of ping-pong, a fish bone that ends where the tones are cut (Low
cut, Tone), a mouse that goes into its hole while you play (Step back) and a watch (Sync). The module draws all of it itself (`src/drawn.h`, with the
pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

It reads the numbers that "What it tells its face" lists.

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Changes

- Link used to play both sides from the right knobs, so the first three knobs did nothing. A song that was
  saved with Link on and different sides now takes the left times.
- Sync used to put the knob's place on a grid of beats; now it takes the length nearest to the milliseconds shown.

## Sounds

Echo 500, Short Slap, Stereo Spread, Dub Echo, Long Sync Tail, Ping-Pong Eighths, Dotted Lead, Behind the Beat, Tin Can, Tight Double, Far Canyon, Triplet Rain.

## Tests

`python modules/kit/check.py modules/atelier.eff.simple-delay` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.

## What it tells its face (2 January 2027)

For a face that is drawn (CONTRACT.md, "A face the module draws"), `render` writes true numbers to `view` from 128 on while somebody looks;
`src/seen.h` lists every place and its scale. How late an echo really comes on each side (with Sync and Link as they stand), how much of it
comes round again, how loud the first echo is beside what was played, the level going in, and the line itself: 48 pieces of a twentieth of
a second on each side, from what was just played to 2.4 seconds ago. A face that draws the pieces where they are shows every echo that is
still on its way, ping-pong included, at its true loudness.

The sound did not change: `python modules/kit/same.py modules/atelier.eff.simple-delay --from 899c810` says it is the same to the last bit
in all nine ways of playing it. The numbers are held against a sound whose answer is known by `modules/kit/test_seen.py`: a short tone lies in the line
where its age puts it, its echo goes in 300 ms after it at the Feedback's strength, and with Ping-pong on the other side.
