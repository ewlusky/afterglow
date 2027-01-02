# atelier.eff.flanger - Flanger (module spec, version 3)

Effect, family `motion`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. It grew out of the effect rack of TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour).

## What it does

A stereo flanger: a rounded triangle sweeps a short delay on each side, with feedback through a soft
clip and a DC blocker. It can follow the song's beat, pass through zero like two tape machines, and
leave the low end alone.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `rate` | Rate | 0.1..5 hz, log | 0.497253 | Speed of the sweep. With Sync on, the musical length nearest to it. |
| 1 | `depth` | Depth | 0..10 ms | 2.5 | How far the delay moves. |
| 2 | `position` | Position | 0..10 ms | 3 | The shortest delay of the sweep. |
| 3 | `feedback` | Feedback | 0..1 norm | 0.65 | `min(0.985, sqrt(v))` round the loop; the input is turned down with it. |
| 4 | `width` | Width | 0..100 percent | 100 | 100 keeps the sides apart and carries the right sweep a quarter turn further, so a mono sound opens up; 0 blends both. |
| 5 | `phase` | Phase | 0..359 deg | 0 | Turns the right sweep further still. |
| 6 | `mode` | Invert | off, on | off | Turns the swept sound upside down. |
| 7 | `mix` | Mix | 0..1 norm | 0.5 | 0 passes the sound on bit for bit; the loudness holds in between. |
| 8 | `sync` | Sync | off, on | off | The sweep takes 64 beats to a quarter beat, with dots and triplets, whichever is nearest to Rate as a ratio, and glides to the song's place. |
| 9 | `through` | Through Zero | 0..1 norm | 0 | The dry sound waits until the middle of the sweep, so the swept one passes it: at 1 both meet twice a turn. |
| 10 | `low` | Dry Below | 20..800 hz, log | 20 | What lies below stays dry (one-pole split that adds up to the input). At 20 Hz nearly everything is swept. |
| 11 | `level` | Level | -24..12 db | 0 | Output, 0 leaves it as it is. |

Sync, Mode and every knob can be turned while a note is held: no click over -45 dB.

## Laws

- Ring: four channels (wet left and right, dry left and right), a power of two above twice 10 ms.
- `write` moves on, the sweep's target is smoothed twice (14 times its own speed, then 1/500 a frame), so a new
  rate, a new place in the song or a jump of a knob bends in. Phase speed itself glides in about 30 ms.
- Song: once in 32 frames `phase += pull * (beat / length - phase)`, with `pull` for 0.1 s; it eases in when the
  song starts. It never jumps.
- Loop: `high * inputGain + feedback * tap` through the clip `((|c|/16 - 1/4) c^2 + 1) c`, `c` held within 2, then the DC blocker.
- Mix: `g = 1/sqrt((1-m)^2 + m^2 w)`, with `w` the power the loop gives; dry `g(1-m)`, wet `g m`.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Face

The cabin of a small spaceship, flat colour and one dark line. Through the porthole: rings for the tones from deep (the middle) to 2 kHz (the rim). A
ring is dark where the flanger lets that tone through least, so they crowd together and run as it sweeps. The ship stands where the sweep starts
(Position) and the bar under it reaches as far as it goes (Depth): one finger moves both. Round it: a radar that goes round once in every sweep
(Rate), two magnets (Feedback), two satellites (Width), a tank (Mix), and on the desk a lever past a gate (Through zero), two moons (Phase), a
metronome (Sync), a cat afloat (Invert), crystals (Dry below), a loudspeaker (Level). The module draws all of it itself (`src/drawn.h`, with the
pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 108 | 44 rings from the middle outwards: how much of a tone of that pitch comes out, both sides together. A third of it in silence, all of it while the sound is loud |
| 109 | how loud it is that comes in, from -50 to -10 dB |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Changes

- The fixed tap two frames behind the dry sound is gone: with the dry it made a hole at a quarter of the
  sample rate (12 kHz), which cost 8 dB of the top.
- Songs saved with version 1 keep their knobs; they sound brighter, about 3 dB louder and wider.

## Sounds

Classic Jet, Slow Sweep, Metallic, Phase Motion, Negative Flange, Through Zero, Tape Reels, Four Bar Rise, Eighth Pulse, Robot Pipe, Wide Water, Deep Drain.

## Tests

`python modules/kit/check.py modules/atelier.eff.flanger` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.
