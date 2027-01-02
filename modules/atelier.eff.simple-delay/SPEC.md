# atelier.eff.simple-delay - Simple Delay (module spec, version 3)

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

Paper lanterns on a lake at night, a row on the left and one on the right. How far out a lantern floats is how late its echo comes, so a short Length lights
lanterns near by and a long one far ones; rings run out from each a moment later, and the northern light is as bright as the playing. A finger on the left
half sets Length L (up) and Feedback L (across), on the right half those of the right side; while Link is on, the right side says that it follows. What
`src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 76, 77 to 88 | the twelve lanterns on the left, the nearest first, and on the right |
| 89 to 97, 98 to 106 | the rings round the nearest nine, left and right |
| 107 | the northern light |

Lantern k shows the echoes whose time t gives log(1 + t / 0.6 s) / log(1.25) - 0.5 = k, cut to a whole number: 0.13 s, 0.3, 0.5, 0.8 ... to 7 s and later.
What Tone and Low Cut take away is not in the lanterns.

The pictures were made for this module (drawn by a program; dials and frames modelled and rendered in Blender). Nothing in `src/face.h` is read by the sound:
the output of every sound is the same, sample for sample, as in version 2.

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
