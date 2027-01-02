# atelier.eff.model-delay - Echo Machine (module spec, version 2)

Effect, family `echo`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. It grew out of the effect rack of TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour).

## What it does

Echoes from three machines. Clean keeps the sound and can lose a little top each time round, Digital has a
slower clock and fewer bits, Tape has emphasis, a soft tape and a few cents of wow. The id stays
`atelier.eff.model-delay`.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `lengthL` | Length L | 0..2000 ms | 500 | Time of the left echo; with Link on, of both. |
| 1 | `lengthR` | Length R | 0..2000 ms | 500 | Time of the right echo, with Link off. |
| 2 | `sync` | Sync | off, on | off | Takes the musical length nearest to the knob's time as a ratio, up to 2.4 s. |
| 3 | `link` | Link | off, on | on | Both sides from Length L. |
| 4 | `model` | Machine | Clean/Digital/Tape | Clean | Clean, Digital or Tape; a change fades over. |
| 5 | `pingpong` | Ping Pong | off, on | off | The playing goes in on the left and every echo swaps sides (Crossover all the way). |
| 6 | `lowPass` | Low Pass | 20..15000 hz, log | 15000 | In the loop; out of it at 15000. |
| 7 | `highPass` | High Pass | 20..15000 hz, log | 20 | In the loop; out of it at 20. |
| 8 | `inputGain` | Input Gain | 0..20 db | 0 | Pushes the playing into the loop. |
| 9 | `slew` | Swoop | 0..100 percent | 0 | What happens when a time is turned: at 0 the echo fades to the new place, above it glides there and the pitch swoops, from 20 ms to over a second. Only heard while a time changes. |
| 10 | `feedback` | Feedback | 0..1 norm | 0.35 | How much comes back, up to 0.95. All of its way counts, and it always fades. |
| 11 | `crossover` | Crossover | 0..100 percent | 0 | How much of each echo comes back on the other side. |
| 12 | `tone` | Tone | 0..100 percent | 70 | Clean and Tape: how much top is left each time round. Digital: clock (2.5 to 50 kHz) and steps (6 to 16 bits). |
| 13 | `width` | Width | 0..100 percent | 100 | How far apart the echoes are. |
| 14 | `mix` | Mix | 0..1 norm | 0.35 | At 0.35 the dry sound is whole and the echo at 0.7; from 0.5 on the echo is whole and the dry goes. |
| 15 | `drive` | Drive | 0..20 db | 0 | Colours what goes into the loop; the loudness stays within about 3 dB. |
| 16 | `wobble` | Wobble | 0..1 norm | 0 | Wow and flutter for any machine, up to about 40 cents. |
| 17 | `duck` | Step Back | 0..1 norm | 0 | The echoes step back while you play, up to 18 dB. |
| 18 | `level` | Level | -24..12 db | 0 | Output, 0 leaves it as it is. |

## Laws

- Loop: four-point read, de-emphasis (Tape), clock and steps (Digital), tone, passes, DC blocker; then feedback, crossover,
  the playing, emphasis (Tape) and `tanh(g x) / g`, which is never steeper than 1. So the loop's gain is Feedback at most.
- Measured with Drive 10 and Feedback 1: 2 s of drums are 46 dB down after 38 s, in every machine.
- Swoop: the place moves by `far / (sr 0.02 60^slew)` a frame, at most 0.6.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Face

Neon lines on a night road. The gate in front is what is played now; every gate behind it is the next echo, as far down the road as the echo is late.
The light walks from gate to gate as the sound comes back, the left half of each and the right half by itself, and bars of light between them are the
sound on its way. The sign on the first echo's gate sets the time, the sun at the end of the road how much comes back. On the shoulder: the machine, a
rainbow (Tone), a bolt (Drive), a snake (Wobble), a robot that backs away while one plays (Step Back), a glass (Mix) and two paddles (Ping Pong). The
module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 74, 75 to 84 | gates 1 to 10, left half and right half, while the machine is Clean |
| 85 to 104, 105 to 124 | the same for Digital and for Tape |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Changes

- From the first version: the choices have names, Link takes the left time, the loop is new (it used to stop at
  0.6 / drive), a change of machine or sides no longer clicks, and Wobble, Step Back and Level are new.

## Sounds

Clear Echo, Digital Twin, Tape Memory, Ping Pong, Broken Radio, Crumbling Bits, Melted Tape, Dub Siren Room, Room for You, Slap and Go, Arcade Hall, Endless Pier, Thick Double.

## Tests

`python modules/kit/check.py modules/atelier.eff.model-delay` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.
