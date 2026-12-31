# atelier.eff.noise-gate - Noise Gate (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `dynamics`.
- **Folder:** `modules/atelier.eff.noise-gate/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29-30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main. The
  equations follow the documented noise-gate semantics of the TROPIC effect rack (Solstice MIT plus
  our fixes), including the audit corrections, re-expressed with real row units (seconds, dB, Hz).

## What it does

Noise Gate is a stereo-linked gate: a two-channel side-chain low-pass/high-pass detector opens a
smooth attack/hold/release gain envelope, with adjustable threshold, hysteresis, and dry/wet mix.
It is not transparent at defaults (mix 0.5, threshold -30 dB); `mix = 0` is an exact dry copy.

## Rows (`module.json`; real units, ranges fixed before songs hold them)

| index | key | name | unit/range | curve | default | meaning |
|---:|---|---|---|---|---:|---|
| 0 | `attack` | Attack | `s` 0.0001..5 | log | 0.0102248 | Opening time in seconds; pole `-expm1(-2*pi / max(1, sr*t))`. |
| 1 | `hold` | Hold | `s` 0.0001..5 | log | 0.0001 | Hold time; hold samples `round_nearest_even(sr * t)`. |
| 2 | `release` | Release | `s` 0.0001..5 | log | 0.496215 | Closing time in seconds and peak decay factor `1 - pole`, same guarded pole law. |
| 3 | `threshold` | Threshold | `db` -60..0 | lin | -30 | Opening level `opening = 10^(threshold/20)` (-30 dB = 0.0316, 0 dB = 1.0, -60 dB = 0.001). |
| 4 | `hysteresis` | Hysteresis | `db` -12..0 | lin | -12 | Closing level `closing = opening * 10^(hysteresis/20)` (0 dB = same as opening, -12 dB = 12 dB lower). |
| 5 | `mix` | Mix | `norm` 0..1 | lin | 0.5 | Output `in * (1 + mix*(gain - 1))`; 0 = dry, 1 = fully gated. |
| 6 | `lowpass` | Low Pass | `hz` 20..20000 | log | 20000 | Detector side-chain low-pass pole `-expm1(-2*pi*hz / sr)` (no `max(1,...)` guard). |
| 7 | `highpass` | High Pass | `hz` 20..20000 | log | 20 | Detector side-chain high-pass after the low-pass, same pole law. |

Main rows (5): `attack`, `release`, `threshold`, `hysteresis`, `mix`.

These ranges preserve the audited normalized laws at the defaults: time(v)=0.0001+4.9999*v^2 gave
attack 0.0102248 s (v=0.045), hold 0.0001 s (v=0), release 0.496215 s (v=0.315); threshold
`10^(3*(v-1))` equals `10^(db/20)` with `db = 60*(v-1)` (default -30 dB); hysteresis factor
`10^(0.6*(v-1))` equals `10^(db/20)` with `db = 12*(v-1)` (default -12 dB); filters
`20*1000^v` Hz (20..20000 Hz). Knob travel now uses the real-unit ranges and the platform log curves
for times and frequencies.

## Per-sample detector and gate

For each channel `c`:

0. Sanitize input first: `in[c] = finiteValue(input[c])` (non-finite -> 0); use this sanitized pair
   for both detector and output.
1. `low[c] += lpCoeff*(in[c] - low[c])`.
2. `d = low[c] - high[c]`; `high[c] += hpCoeff*d`.
3. Detector candidate `|(1 - hpCoeff)*d|`; take the maximum over both channels.
4. `peak = max(detector, (1 - releaseCoeff)*peak)`.
5. Hold counter: `previous = counter - 1`; if `detector > opening || (peak > closing && previous > 0)`
   then `counter = holdSamples`, else if `counter >= 0` then `counter = max(-1, previous - 1)`.
6. Gain: if `counter >= 0` then `gain += attackCoeff*(1 - gain)`, else
   `gain *= 1 - releaseCoeff`.
7. Output per channel: `in[c] * (1 + mix*(gain - 1))` through finiteSample and the final limit
   (±15.999, so output stays under 16).

At 48 kHz and minimum time the guarded attack/release pole differs slightly from a plain `sr*t`
denominator only below about 10 kHz; at 48 kHz the guard is inactive for the default times. A
decaying peak can rearm the hold counter; a failed rearm drops the counter by two (for example 5
loaded frames become 3, 1, -1). A high-pass-filtered DC step need not hold the gate open.

**Smoothing and quiet:** knob targets are smoothed with a 20 ms one-pole per 32-frame sub-block
(before the first render, all knobs snap). `mix = 0` after settling copies the input bit for bit
(within the ±15.999 guard). `AGM_QUIET` resets detector filters, peak, gain (0), hold counter (-1),
and snaps knobs. **View:** `io->view` shows a 256-entry x 4-frame (~10 ms at 48 kHz) output history
from the latest rising zero crossing plus a peak meter; `io->light` is zeroed.

## Common test result (module kit on `claude/effect-screens`, commit 96bc932, 30 Dec 2026)

Run with that effect kit (`modules/kit/check.py` from 96bc932; main's older kit still uses the 4.0
effect ceiling) and Python 3.13 + `ziglang` 0.17.1:

```
== atelier.eff.noise-gate
      one copy: 1.2 KB
      load: 0.31 % of one core of THIS computer with eight notes, in "Gentle Gate" (loadQ8 1 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness and effect, rough
handling at 44.1/48/96 kHz and hidden includes. A local probe confirmed `mix = 0` is bit-for-bit dry
and NaN/Inf inputs become finite 0. Local load is about 0.3-0.4 % of one core (not the iPad);
`loadQ8 4` is a provisional guess.

## Look

Indigo/violet console: `look.colors` deep indigo back, violet accent, pale glow; `knob: dot`,
`letters: round`; own face art (`art/face.svg` gate bars and `art/emblem.svg` shutter) and all eight
knobs on the face; panel pages carry every row.

## Open items

- No listening test yet; no measurements beyond the common kit check and local probe.
- `loadQ8 4` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host buffer before
  default-on. No pack, no save/restore, no control outputs; Lightpad lights are zero in v1.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app.
- An idea from review (not done yet): show gate gain and detector level in `io->view` for a face
  lamp/curve, since an open/closed gate indicator matters more than the raw waveform.
