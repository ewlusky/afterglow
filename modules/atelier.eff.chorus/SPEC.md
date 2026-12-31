# atelier.eff.chorus - Chorus (module spec, version 3)

Effect, family `motion`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. A clean-room chorus.

## What it does

A warm stereo chorus with three or six voices, a low end that stays put, slow drift, and a vibrato that
leaves one moving voice.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `depth` | Depth | 1..5 ms | 2.2 | How far the voices move. |
| 1 | `speed` | Speed | 0.1..1 hz, log | 0.37 | How fast; the three extra voices go at 0.618 of it. |
| 2 | `width` | Width | 0..60 deg | 15 | How far the right side runs ahead of the left. |
| 3 | `mix` | Mix | 0..1 norm | 0.25 | Along a measured dry and wet table; 0 passes the sound on bit for bit. |
| 4 | `low` | Dry Below | 20..500 hz, log | 90 | What lies below stays dry, at full level (one-pole split that adds up to the input). |
| 5 | `bright` | Bright | 1000..16000 hz, log | 2100 | The low pass of the voices. |
| 6 | `voices` | Voices | Three/Six | Three | Six adds three softer voices at 9.5, 19 and 12 ms; it fades in. |
| 7 | `drift` | Drift | 0..1 norm | 0 | Each voice leans slowly to places picked by chance, up to 3 ms. The same every time. |
| 8 | `vibrato` | Vibrato | 0..1 norm | 0 | The dry sound leaves and one voice stays. |
| 9 | `level` | Level | -24..12 db | 0 | Output, 0 leaves it as it is. |

## Laws

- Three voices round 15 ms, a third of a turn apart, read through four points; places are worked out once in 32 frames
  and walk there evenly.
- Drift: a new place every one to three seconds, smoothed twice with 0.7 s, from a seed that AGM_QUIET sets again.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Face

Northern lights over a lake. Every voice is a curtain that sways as far as that voice's delay does; Voices at Six brings three more in other colours, and
Vibrato leaves one. The sound as it came is the moon's light on the water. A finger in the sky sets Speed (across) and Depth (up). What `src/face.h` writes
into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 118 | six curtains, nine pictures each from as far left as a voice sways to as far right: how brightly each shines, so that two next to each other share a place between them |
| 119 | the light on the water |

The pictures were made for this module (drawn by a program; dials and frames modelled and rendered in Blender). Nothing in `src/face.h` is read by the sound:
the output of every sound is the same, sample for sample, as in version 2.

## Changes

- The voices are read through four points instead of two, so they no longer dull as they move.
- Below 90 Hz the sound is dry now: the lowest octave used to lose 3 to 5 dB.

## Sounds

Gentle Chorus, Wide Slow, Fast Shimmer, Deep Swirl, Subtle Width, Six Strings, Glass Choir, Worn Reel, Seasick, Bass Friend, Old Rack, Rotary Haze.

## Tests

`python modules/kit/check.py modules/atelier.eff.chorus` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.
