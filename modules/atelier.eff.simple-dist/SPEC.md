# atelier.eff.simple-dist - Simple Dist (module spec, version 4)

Effect, family `dirt`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. It grew out of the effect rack of TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour).

## What it does

A loud, direct distortion with bass cut, tone, fuzz and bite, the top of the dry sound beside it, a soft
gate, and a sag that lets a loud start swell back.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `drive` | Drive | 0..80 db | 16 | 0 to 80 on the knob are 0 to 46 dB in front of the clipper, which is full there. |
| 1 | `bass` | Bass | 0..1 norm | 0.5 | Cuts the bass in front of the clipper. |
| 2 | `tone` | Tone | 200..15000 hz, log | 15000 | Low pass behind it. |
| 3 | `fuzz` | Fuzz | 0..1 norm | 0.75 | Leans the wave with its own loudness. |
| 4 | `bite` | Bite | 0..1 norm | 0.2 | Cuts a band round 861 Hz in front of the clipper. |
| 5 | `mix` | Mix | 0..1 norm | 1 | 0 is the sound as it came, whatever Level says; dirt and dry add up the right way round. |
| 6 | `level` | Level | 0..1 norm | 0.4 | Level of the dirt. |
| 7 | `air` | Air | 0..1 norm | 0 | Lets the top of the dry sound, above about 5 kHz, past the distortion. |
| 8 | `gate` | Gate | 0..1 norm | 0 | Closes softly under -60 to -14 dB; opens in 2 ms, closes in 60. Only heard on quiet sound. |
| 9 | `sag` | Sag | 0..1 norm | 0 | A loud start pushes the drive down for a moment, and it swells back in about 150 ms. |

## Laws

- Input low pass, bass and bite bands, follower, clip at eight times the rate, shelf and peak, one-step tone filter: as in version 1.
- Drive under 25 on the knob gets up to 5 dB back, so that a clean push is not quieter than the rest.
- Sag: `start = max(0, quick - 1.3 slow) / quick`, 2 ms against 150 ms; the drive falls by up to 85 %, the level by 70.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Changes

- Drive's knob is spread over what the clipper can use. A song saved with version 1 sounds cleaner at the same number:
  the old 16 is about 28 now.
- Level is the level of the dirt only; before, it turned the dry sound down as well.

## Face

Nine low volcanoes at dusk, from the lowest tones to the highest (`src/drawn.h`, drawn with `src/ink.h`). Each throws its lava as high as what comes out is loud
there, a little further the harder it is driven, so one sees the new overtones light the mountains on the right, and Tone put them out again. A dragon stokes
them: across is Tone, up is Drive, and its flame is as long as the drive is hard. Below stand the other rows as things that do what the row does: a boulder
(Bass), a cactus that grows its spines (Fuzz), jaws (Bite), a bridge that gives way (Sag), a gate that comes down (Gate), a kite (Air), a crucible (Mix) and a
horn (Level). What `src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 127 | nine fields with seven steps each: how far each has come up |

`art/evening.jpg` is the sky and the plain, drawn by a program for this module. Nothing of the face is read by the sound: `kit/same.py` says that it is the same
as before, to the last bit.

## Sounds

Warm Drive, Bass Growl, Bite Lead, Fuzz Wall, Gentle Grit, Drum Crush, Slow Swell, Sputter, Tiny Speaker, Clean Push, Velvet Lead, All the Way.

## Tests

`python modules/kit/check.py modules/atelier.eff.simple-dist` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Bass and Bite walk frame by frame, and what Fuzz leans on goes along at
once, reckoned from the power of the wave, its bass and its bite: before, a fast swing of Bite went through a hole of 20 dB and a burst.
