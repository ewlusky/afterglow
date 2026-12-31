# atelier.eff.filter - Filter (module spec, version 3)

Effect, family `tone`. MIT, Copyright (c) 2026 Evan (ewlusky). C11 with the standard library only; no samples, no
presets of anyone's. It grew out of the effect rack of TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour).

## What it does

A filter with fifteen types (ladder, biquad, state variable, comb, saturation, wavefolder) whose cutoff can
move by itself, in the song's time if asked, or with how hard the sound plays.

## Rows

| # | key | name | range | default | what it does |
|---|---|---|---|---|---|
| 0 | `type` | Type | LP12/LP24/BP/Notch/HP12/HP24/Comb/SV LP12/SV BP12/SV HP12/SV LP24/SV BP24/SV HP24/Saturation/Wavefolder | LP24 | Which filter. A change fades over from the old one in 640 frames. |
| 1 | `cutoff` | Cutoff | 20..15000 hz, log | 1800 | Where it cuts. A low pass all the way up, or a high pass all the way down, passes the sound on untouched (while Drive is 0). |
| 2 | `resonance` | Resonance | 0..100 percent | 35 | The peak. What it adds to the loudness is taken back, by a law measured on music for each type. |
| 3 | `drive` | Drive | 0..24 db | 3 | LP12, LP24, HP12, HP24, Saturation and Wavefolder drive inside; the others get a soft clip in front. |
| 4 | `combDelay` | Comb Delay | 0.2..20 ms | 10.1 | Comb only: length of the comb. |
| 5 | `combMix` | Comb Mix | -1..1 pan | 0 | Comb only: how much of it. |
| 6 | `combFeedback` | Comb Fdbk | -1..1 pan | 0 | Comb only: how long it rings. |
| 7 | `shapeBias` | Shape Bias | 0..100 percent | 0 | Saturation and Wavefolder only: leans the wave to one side. |
| 8 | `shapeLevel` | Shape Level | 0..1 norm | 1 | Saturation and Wavefolder only: their level. |
| 9 | `toneOn` | Tone | off, on | off | Switches the two tone filters in; they fade in. |
| 10 | `tonePost` | Tone Post | off, on | off | Off: tone before the filter; on: after it. |
| 11 | `toneHP` | Tone HP | 10..11859.3 hz, log | 10 | Tone's high pass, with Tone on. |
| 12 | `toneLP` | Tone LP | 10..11859.3 hz, log | 11859.3 | Tone's low pass, with Tone on. |
| 13 | `mix` | Mix | 0..1 norm | 1 | 0 is the sound as it came. |
| 14 | `wobble` | Wobble | 0..1 norm | 0 | Moves the cutoff up to three octaves up and down. |
| 15 | `wobbleRate` | Wobble Rate | 0.05..12 hz, log | 1 | How fast. With Sync on, the musical length nearest to it. |
| 16 | `wobbleSync` | Sync | off, on | off | The wobble keeps to the song: open on the beat, shut between. |
| 17 | `follow` | Follow | -1..1 pan | 0 | The cutoff follows how loud the sound is, up to four octaves: up to the right, down to the left. 3 ms up, 120 ms down. |
| 18 | `spread` | Spread | 0..1 norm | 0 | Turns the right side's wobble against the left, up to half a turn. |
| 19 | `level` | Level | -24..12 db | 0 | Output, 0 leaves it as it is. |

Comb, Shape and Tone have pages of their own on the panel; their knobs do nothing in other types.

## Laws

- Each side has a core of its own; coefficients are worked out once in 32 frames and walk there evenly.
- A change of Type or Tone copies the core (and its comb ring) to `old`, empties `now`, and fades with a smooth step.
- Resonance: `extra = r (a + b p + c p^2) + d r^4` in dB, `p` the cutoff's place on its log scale; `-extra`, held
  within -16 and +10 dB, is put on the output. The table is in `fl_aim`.
- Memory: four comb rings of 20 ms and four cores.
- Rows walk to their new value in about 20 ms, worked out once in 32 frames. Output is held within 15.999; what is not a number counts as 0.
- AGM_QUIET empties everything.

## Face

A wall of 31 glass tubes, each for one band from 20 Hz to 15 kHz, red for the lowest to violet for the highest. What comes in lights them. Before each
stands a steel shutter that is as far down as the filter lets that band through, so the shutters draw the curve, and one sees the sound being cut.
A finger on the wall sets Cutoff (across) and Resonance (up). What `src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 95 | how far each shutter stands open: 0 is shut (-40 dB), 0.8 passes the sound as it came, 1 is 18 dB louder. Worked out from the coefficients as they stand now, so Wobble and Follow move them, and Mix counts |
| 96 to 126 | how brightly each tube burns: the loudness of what comes in, in its band |

For Saturation and Wavefolder, which bend the wave and leave the bands, the shutters show the bend from the wave's lowest to its highest place.

The pictures were modelled and rendered for this module (Blender). Nothing in `src/face.h` is read by the sound: the output of every sound is the same, sample for sample, as in version 1.

## Sounds

Warm Low-Pass, Clean Lowpass, Resonant Sweep, Wobble Bass, Auto Wah, Quack Down, Two Sides, Old Radio, Lift Off, Hollow Notch, Comb Chamber, Saturated Fold, Hot Tape, Tone Plate, Tick Tock.

## Tests

`python modules/kit/check.py modules/atelier.eff.filter` passes without a problem at 44.1, 48 and 96 kHz. On the bench each sound is within
about 1 dB of the loudness that goes in (on a mix), sounds differ from one another, every switch was turned under a held tone,
and every quarter of every main knob is heard. `loadQ8` is still a guess until it is measured on the iPad; nobody has listened yet.
