# atelier.eff.compressor - Compressor (module spec, version 2)

- **Kind:** effect (sound input -> sound output), family `dynamics`.
- **Folder:** `modules/atelier.eff.compressor/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29-30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main. The
  equations follow the documented compressor semantics of the TROPIC effect rack (Solstice MIT plus
  our fixes), including the audit corrections, with real row units (ms, dB, ratio).

## What it does

Compressor is a stereo-linked feed-forward compressor: the detector reads the larger of the two
channel magnitudes (so left/right/opposite stereo material compresses alike), follows it with a
smoothed attack/release envelope, computes a gain from threshold and ratio, applies make-up gain,
passes the wet signal through the measured soft-clip curve, and blends dry and wet with `mix`.
`mix = 0` is an exact dry copy. This is a deliberate module change from the source's average-of-sides
detector, which cancelled opposite sides (a wide sound was hardly compressed).

## Rows (`module.json`; real units, ranges fixed before songs hold them)

| index | key | name | unit/range | curve | default | meaning |
|---:|---|---|---|---|---:|---|
| 0 | `attack` | Attack | `ms` 0.1..100 | log | 0.9 | Attack half-life in ms; pole `attack_coeff = (float)exp2(-1/(sr * attack/1000))`. |
| 1 | `release` | Release | `ms` 10..2000 | log | 680 | Release half-life in ms; same float-rounded pole form. |
| 2 | `threshold` | Threshold | `db` -60..0 | lin | -12 | Linear threshold `threshold = 10^(db/20)` (default -12 dB = 0.2512). |
| 3 | `ratio` | Ratio | `ratio` 2..51 | log | 3.33617 | Compression ratio `R` (default 3.33617); `exponent = 1 - 1/R`. Ratio knob travel is log-spaced so useful ratios are spread out. |
| 4 | `makeup` | Makeup | `db` -40..24 | lin | 0 | Wet make-up gain `gain = 10^(db/20)`; combines the source's two trim rows into one real dB control. Range capped at +24 dB (source went to +100 dB, which turned -80 dB hiss into full scale on one finger slip). |
| 5 | `mix` | Mix | `norm` 0..1 | lin | 1 | Dry/wet blend `out = dry + mix*(wet - dry)`; 0 = dry only, 1 = wet only. |
| 6 | `auto` | Auto | switch | | 0 | Make-up that gives back half of what the curve takes from a full-scale sound. |
| 7 | `listen` | Listen From | `hz` 20..500 | log | 20 | Low cut (12 dB an octave) of what the detector hears. At 20 it hears everything. |
| 8 | `knee` | Knee | `db` 0..24 | lin | 0 | A soft knee this wide round the threshold. |
| 9 | `punch` | Punch | `norm` 0..1 | lin | 0 | Lets the start of a hit through: less reduction while a fast ear is ahead of a slow one. |
| 10 | `pump` | Pump | `norm` 0..1 | lin | 0 | Ducks on the beat while the song plays, up to 24 dB. |
| 11 | `pumpLen` | Pump Length | `beats` 0.25..2 | log | 1 | How often it ducks. It is back up after four fifths of that. |

Main rows (6, under 8): all rows. Defaults preserve the audited normalized behavior: attack 0.9 ms,
release 680 ms, threshold -12 dB (0.25119), ratio 1 + 50^0.2168992 = 3.33617, makeup 0 dB, full wet.
The clean-room spec's two normalized trim rows `inGain`/`outGain` sum to one dB value
`70*(inGain + outGain) - 40`; here that is the single `makeup` row in dB (-40..+24). Poles are
narrowed to float before storing in double, as in the source.

## Signal flow (per sample, stereo linked)

1. `l = finite(L)`, `r = finite(R)` (non-finite inputs become 0).
2. Detector `level = max(threshold, max(|l|, |r|))` (larger side magnitude; deliberate module fix so
   opposite polarity and hard-panned sounds compress like centred ones).
3. Envelope: `env += (level - env)*(1 - c)`, with `c = attack_coeff` if `level > env` else
   `release_coeff`. Reset sets `env = max(0.25, threshold)`.
4. Gain `scale = gain * (threshold/env)^exponent` (one scale for both channels).
5. Soft clip (measured curve), per channel with `dry = l` or `r`:
   `x = clamp(dry*scale/(2*0.9999843), -1, 1)`,
   `wet = 2*0.9999843*x*(1 - x^2*(1 - 0.5*|x|))`.
6. Blend `out = dry + mix*(wet - dry)`; finiteSample; final limit ±15.999 so output stays under 16.

**Smoothing and quiet:** knob targets are smoothed with a 20 ms one-pole per 32-frame sub-block
(before the first render, all knobs snap and the reset value handles the preset threshold).
`AGM_QUIET` snaps knobs, recomputes and resets `env = max(0.25, threshold)`. `mix = 0` copies the
input bit for bit while the detector/envelope keep running. **View:** `io->view` shows a 256-entry
x 4-frame (~10 ms at 48 kHz) output history from the latest rising zero crossing (0..63), a peak
meter at index 64, and normalized gain reduction `1 - (threshold/env)^exponent` at index 65 (0 = no
reduction, 1 = full reduction); `io->light` is zeroed.

## Common test result (module kit on `claude/effect-screens`, commit 96bc932, 30 Dec 2026)

Run with that effect kit (`modules/kit/check.py` from 96bc932; main's older kit still uses the 4.0
effect ceiling) and Python 3.13 + `ziglang` 0.17.1:

```
== atelier.eff.compressor
      one copy: 1.1 KB
      load: 0.59 % of one core of THIS computer with eight notes, in "Loud Wall" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (20 ms row
smoothing) and effect, rough handling at 44.1/48/96 kHz and hidden includes. Local load is about
0.5-0.6 % of one core (not the iPad); `loadQ8 8` is a provisional guess (loadQ8 2 on this PC).
A local probe confirmed `mix = 0` is bit-for-bit dry, default output is finite, and a 220 Hz 0 dB
tone is reduced by the same 8.50 dB whether both sides are alike, only the left has signal, or the
two sides are opposite polarity.

## Face

A sweet factory, flat colour and one dark line. The jelly is the sound. On the left a ball floats as high as the sound comes in; when it gets over the
shelf (Threshold: drag it), the press comes down as far as the compressor turns the sound down, and the ruler says how far. The weight on the press is
the Ratio. The jelly's face knows how hard it is pressed. On the bench: a bomb with a fuse (Attack), a parachute (Release), a slide with a sharp or a
round corner (Knee), a glove on a spring (Punch), an accordion that breathes with the beat (Pump), a flower (Make up) and a blender (Mix). The module
draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64), levels as (dB + 60) / 72:

| view | what |
|---|---|
| 65 | how far the sound is turned down: 1 is 24 dB |
| 76 to 84 | how brightly the jelly shines: the level coming out |
| 128 | the level going in |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Open items

- No listening test yet. `loadQ8 8` is a provisional guess; measure on iPad mini 7 at 48 kHz,
  128-frame host buffer before default-on. No pack, no save/restore, no control outputs; Lightpad
  lights are zero in v1. `module.json`, `agm.h` and the kit are draft until the first module plays in
  the app.

## Changes, 31 Dec 2026

- Six new rows, 6 to 11 above. At their defaults the module computes what it did before.
- `makeup` of the older sounds is set so that each is about as loud as what comes in. Soft Vocal, Drum Punch, Loud Wall and Parallel
  Crush have new settings, and there are eight new sounds.
- Threshold, make-up and pump glide from sample to sample, so turning a knob or switching Auto makes no edge.
- `view[65]` is now the reduction in dB, whole at 24 dB, the pump included.
- The song's beat is only used by Pump. Without a playing song it does nothing.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Ratio walks frame by frame.
