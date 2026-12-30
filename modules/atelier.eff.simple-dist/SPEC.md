# atelier.eff.simple-dist — Simple Dist (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `dirt`.
- **Folder:** `modules/atelier.eff.simple-dist/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `EffectRack.cpp` and `Biquad.h` from TROPIC, part of Solstice
  (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed with real row units.

## What it does

Simple Dist is a stereo distortion: an input low-pass, bass and bite band-pass cuts, a per-channel
envelope follower, an aliased 8x clip with a 10-tap FIR, low-shelf and peaking EQ, then a one-step
tone band-pass and dry/wet mix. `mix = 0` multiplies the dry signal by the mixer level (bit-exact
only at level 1); `on = false` in the hub is the true bypass.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `drive` | 0 | Drive | `db` | 0..80 | lin | 16 | `drive = 10^(drive / 20)` (1 .. 10000x). The source's 64-step `exponential(10000, v)` is approximated to within ~0.03 dB; the default 16 dB is the source's normalized default 0.2 (16.022 dB). |
| `bass` | 1 | Bass | `norm` | 0..1 | lin | 0.5 | `bassGain = 1 + 4*bass` (1..5). |
| `tone` | 2 | Tone | `hz` | 200..15000 | log | 15000 | `cutoff = tone` Hz (source: `200 * exponential(75, v)`); `angle = halfPi - pi*min(0.22, cutoff/sr)`; `toneCoeff = 2*panGain(angle)`; `damping = min(2 - toneCoeff, 2 - 1.9*0.45)` (1.145 max). |
| `fuzz` | 3 | Fuzz | `norm` | 0..1 | lin | 0.75 | `fuzz = 2.5*fuzz` (0..2.5). |
| `bite` | 4 | Bite | `norm` | 0..1 | lin | 0.2 | `biteGain = 10^1.2 * bite` (~15.85 * bite). |
| `mix` | 5 | Mix | `norm` | 0..1 | lin | 1 | `mix=unit(v)`, `leak=mixerGain(level)`; `dryGain = (mix==1) ? 0 : leak*panGain(halfPi*mix)`; `wetGain = (mix==0) ? 0 : leak*panGain(halfPi*(1-mix))*10^-0.9`. |
| `level` | 6 | Level | `norm` | 0..1 | lin | 0.4 | `leak = mixerGain(level)` (128-point table, linearly interpolated at `v*127`; 1 -> 1, 0 -> 0). |

Fixed filters (RBJ biquads from `Biquad.h`, `frequencyAngle(f) = 2*pi*min(f/sr, 0.45)`):
- `inputFilter`: Lowpass 875.51 Hz, Q = `10^0.475` (~2.985).
- `bass`: Bandpass 93.69 Hz, Q 0.478.
- `bite`: Bandpass 861.24 Hz, Q 0.947.
- `shelf`: LowShelf 484.56 Hz, Q 0.70709346, gain +19.2 dB.
- `peak`: Peaking 1958.6 Hz, Q 0.34430507, gain +15.3 dB.
Envelope follower: `attack = 1 - exp(-1/(0.057*sr))`, `release = 1 - exp(-1/(0.0095*sr))`.

## Per-channel signal flow

1. `dry = finite(input)`.
2. `wet = inputFilter(dry)`; `wet -= bassGain * bass(wet)`; `wet -= biteGain * bite(wet)`.
3. `delta = |wet| - env`; `env += delta * (delta > 0 ? attack : release)` (per-channel envelope).
4. `wet = clip(drive * (wet + fuzz * env), history)`.
5. `wet = shelf(wet)`; `wet = peak(wet)`.
6. State-variable filter: `low += toneCoeff * band`; `band += toneCoeff * (wet - low - damping * band)`.
7. Wet-side offset blocker (module addition): `lean += level_out * (low - lean)` where
   `level_out = 1 - exp(-2*pi*12/sr)`, then `wetOut = low - lean`. This is a 12 Hz one-pole
   high-pass on the wet side only; it removes the DC lean from the envelope injection and low shelf
   (offset ~0.000, settled level within 0.1 dB), and does not affect the dry path.
8. Output `finiteSample(dryGain*dry + wetGain*wetOut)`, guarded to ±15.999. At `mix = 0`,
   `level = 1`, finite input in range is copied bit for bit.

### `clip(input, history)` (aliased 8x clip + 5-point interpolation)

- Shift `samples[5]` left by one, put `input` at the end.
- Shift `clipped[33]` left by 8; precompute `weights[8][5]`:
  `weights[p][i] = product over j=0..4, j != i of (2 + p/8 - j)/(i - j)`.
- For each phase `p = 0..7`: `value = sum_i weights[p][i]*samples[i]`;
  `x = clamp(value * (8/15), -1, 1)`; `clipped[25 + p] = x * (1.875 + x*x*(-1.25 + 0.375*x*x))`.
- FIR combine with 10 symmetric taps:
  `taps = {0.00029530204, 0.00476288713, 0.01267153750, 0.02705309203, 0.04195462220,
  0.06028972423, 0.07541086229, 0.09311483502, 0.10648504306, 0.11529540947}`;
  `result = sum_{i=0..9} taps[i] * (clipped[i] + clipped[19 - i])`.
- `AGM_QUIET` clears all histories (biquad states, envelope, filter state, sample/clipped arrays)
  and snaps row smoothing; knob targets otherwise use a 20 ms row smoothing per 32-frame sub-block
  (snap before first render) as a module addition against clicks.

Notes:
- Defaults (`drive 16 dB, bass .5, tone 15000, fuzz .75, bite .2, mix 1, level .4`): mix 1 gives
  `dryGain = 0`, `wetGain = leak * panGain(0) * 10^-0.9 = mixerGain(.4) * 0.1259`; not transparent.
- The 12 Hz wet-side offset blocker is one step more than the source has; it was added on review
  (30 Dec 2026) to remove the thump/headroom loss from the source's positive envelope injection
  plus +19.2 dB low shelf (offset was up to 0.249 on Fuzz Wall). `AGM_QUIET` clears `lean` with the
  rest of the channel history; `mix = 0` excitation path is unchanged.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing plus
  peak meter at 64.
- **Look:** midnight navy with hot coral/cream accents; own `art/face.svg` and `art/emblem.svg`.
- Declared `loadQ8 = 24` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Tests to write / notes

- `drive = 0 dB` -> 1x, `80 dB` -> 10000x; `bassGain` endpoints 1..5; `biteGain` 0..15.85;
  `fuzz` 0..2.5; `tone = 15000 Hz` at 48 kHz -> angle `0.28*pi`.
- `clip()` exact output for a known sequence (Lagrange weights, cubic shaper and FIR taps);
  `AGM_QUIET` clears arrays to zero.
- `mix = 1` dry path zero; `mix = 0, level = 1` dry = input; `NaN` input finite.
- No allocation/lock on the audio thread; fixed state.

## Common test result (module kit on main `cdbe146`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.simple-dist` with Python 3.13 + `ziglang`
0.17.1:

```
== atelier.eff.simple-dist
      one copy: 2.2 KB
      load: 0.62 % of one core of THIS computer with eight notes, in "Bass Growl" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

The wet-side 12 Hz offset blocker removed the kit's DC warnings (offset was 0.064-0.094 before the
review patch, now within the 0.02 check; Claude measured 0.000). Local probe: `drive` 0/16/80 dB ->
1 / 6.3096 / 10000; `bassGain` 0.5 -> 3; `fuzz` 0.75 -> 1.875; `biteGain` 0.2 -> 3.1698;
`mix=0, level=1` copies finite input bit for bit; extreme settings finite. Local load 0.62 % of one
core (not the iPad); `loadQ8 = 24` is a provisional guess.
