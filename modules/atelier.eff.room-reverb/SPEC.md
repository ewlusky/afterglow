# atelier.eff.room-reverb — Room Reverb (clean-room module, version 1)

- **Kind:** effect (whole-mix or per-seat target).
- **Descriptor:** `module.json` (4 rows).
- **Provenance:** Paladin's own clean-room design, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main. The
  equations follow the documented room-reverb semantics of the TROPIC effect rack (Solstice MIT,
  Copyright (c) 2026 Ahmed Sabbour, with our fixes), re-expressed with real row units.

## What it does

Room Reverb is a compact stereo room: a pre-delayed dry signal feeds eight damped comb filters per
channel, then four allpasses per channel, then a mid/side pass; the result is added to the dry signal
as `dry + 3 * mix * wet`. `mix = 0` copies the input bit for bit while the wet path keeps running.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `delay` | 0 | Pre-delay | `ms` | 0..100 | lin | 15 | Pre-delay: target frames `1 + floor(clamp(delay / 1000, 0, 0.1) * sr)`, clamped to ring capacity `1 + floor(0.1 * sr)`; moving to a new target fades for 20 ms from the old read place to the new one, one move at a time. |
| `size` | 1 | Size | `norm` | 0..1 | lin | 0.1 | Comb feedback `0.7 + 0.28 * size` (0.70 .. 0.98). |
| `damping` | 2 | Damping | `norm` | 0..1 | lin | 0.7 | Comb damping gain `0.4 * damping` (0 .. 0.4). |
| `mix` | 3 | Mix | `norm` | 0..1 | lin | 0.25 | Dry/wet: `out = dry + 3.0 * mix * wet` (not a crossfade; 0 = dry only). |

## Network (stereo, sample rate `sr`)

- Pre-delay rings `pre_l` / `pre_r`: capacity `1 + floor(0.1 * sr)` (4801 frames at 48 kHz), fixed at
  open; changing the active delay only changes the read place, so history is kept across changes.
  When the knob asks for a new read place, the ring reads the old and new places and fades between
  them over 20 ms (one move at a time, starting the next only after the last fade has finished), so
  a moving pre-delay does not step or crackle and does not change pitch. The finite input is stored
  at `index` and `index` advances.
- 8 damped combs per channel (`comb_bases = 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617` at
  44.1 kHz; right adds spread `+23`): length `floor(sr * (base + spread) / 44100)`; float storage.
  `DampedComb`: read `out` at head; `last = dampingGain * last + (1 - dampingGain) * out`; store
  `finiteSample(input + feedbackGain * last)`; advance. Return `out`.
- 4 allpasses per channel (`allpass_bases = 556, 441, 341, 225`, right `+23`), gain `0.5`,
  feedforward gain `1.0`: `out = line[head]`; `line[head] = finiteSample(in + 0.5 * out)`;
  advance; return `finiteSample(out - in)`.
- Per frame:
  1. `dl = preDelayLeft(dryL)`, `dr = preDelayRight(dryR)`; `combIn = (dl + dr) * 0.015`.
  2. `wetL = sum(8 combs left on combIn)`, `wetR = sum(8 combs right on combIn)`.
  3. Chain 4 allpasses in order on each side.
  4. Mid/side step (identity as written): `mid = 0.5*(wetL+wetR)`, `side = 0.5*(wetL-wetR)`,
     `wetL = mid + side`, `wetR = mid - side`.
  5. `outL = dryL + 3.0 * mix * wetL`, `outR = dryR + 3.0 * mix * wetR`, finite-flushed and
     guarded to ±15.999 (stays under 16).
- `AGM_QUIET` clears pre-delay rings, all comb lines and `last` state, all allpass lines, snaps row
  targets and clears smoothing.
- Parameter changes use a 20 ms row smoothing per 32-frame sub-block (snap before first render);
  delay changes only move the read place, never clear history, and fade over 20 ms. This is a module
  addition against zipper noise; the source state sets values immediately.
- No allocation or lock on the audio thread after construction; all state lives in the copy.

## Tests to write / notes

- Comb lengths at 48 kHz: `floor(48000 * base / 44100)` (+23 spread right); allpass lengths same rule.
- `size = 0` -> feedback 0.7, `size = 1` -> 0.98; `damping = 0` -> no damping, `damping = 1` -> 0.4.
- Pre-delay frame counts: `delay = 0` -> 1 frame; `delay = 15` -> `1 + floor(0.015*sr)` (721 at 48 kHz);
  clamp at `1 + floor(0.1*sr)`.
- `mix = 0` is exact dry; reset clears tails; `NaN` input finite.
- Short impulse: default pre-delay is 721 frames at 48 kHz and the first returns are at 1935 and
  1960 frames (default comb lengths 1214 left and 1239 right).
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing plus
  peak meter at 64.
- **Look:** deep plum/copper palette, own `art/face.svg` and `art/emblem.svg`.
- Declared `loadQ8 = 38` is a provisional guess capped at the kit's 15 % effect ceiling (the source
  spec weight suggested 40); measure on iPad mini 7 at 48 kHz, 128-frame host buffer before
  default-on. No listening test yet.

## Common test result (module kit on main `ffa5d5b`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.room-reverb` with Python 3.13 + `ziglang`
0.17.1:

```
== atelier.eff.room-reverb
      one copy: 682.6 KB
      load: 0.62 % of one core of THIS computer with eight notes, in "Tight Booth" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (20 ms row
smoothing) and effect, rough handling at 44.1/48/96 kHz and hidden includes. Local probe: default
impulse with mix 1 first returns at 1935 and 1960 frames after the dry impulse (pre-delay 721
frames); `mix = 0` copies finite input bit for bit; `AGM_QUIET` + NaN/Inf input stays finite.
Local load is about 0.62 % of one core (not the iPad); `loadQ8 = 38` is a provisional guess.
