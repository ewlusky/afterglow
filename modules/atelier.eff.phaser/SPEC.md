# atelier.eff.phaser - Phaser (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `motion`.
- **Folder:** `modules/atelier.eff.phaser/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `PhaserState` from `EffectRack.cpp` in TROPIC, part of Solstice
  (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed with real row units.

## What it does

Phaser is a stereo phaser: a triangle LFO sweeps the frequency of a cascade of 4, 6, 8 or 12
first-order allpass stages through a fast 2^x multiplier, with resonance feedback, a cubic soft
clip, a DC blocker, polarity feedback switch, right-channel phase offset and a free-running or
tempo-synced LFO. A deterministic low-level LCG noise feeds the allpass history as in the
source. It has five presets, its own deep blue/cyan face and a scope view.

## Parameters (real units)

Rows are in source config order: pitch, resonance, depth, rate, phase, mix, sync, feedback, stages.

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `pitch` | 0 | Pitch | `hz` | 20..20000 | log | 1000 | Center of the allpass sweep. Source normalized `norm = log(hz/20)/log(1000)`; source `pitchHz = 20*1000^norm` (default 1000 Hz = norm 0.56632334). |
| `resonance` | 1 | Resonance | `percent` | 0..100 | lin | 30 | Feedback amount (`resonance = percent/100`). Source default 0.3. |
| `depth` | 2 | Depth | `semis` | -288..288 | lin | 12 | Sweep span. Source `octave = triangle*(48*depth_norm - 24)`; `depth_norm = (semis+288)/576`, so the multiplier span is `semis/12` octaves (default 12 semis = 1 octave; 0 = no sweep; negative reverses). |
| `rate` | 3 | Rate | `hz` | 0.03..64 | log | 0.416806 | LFO rate. Free mode uses this Hz directly (`phaseAdvanceHz = clamps the row to 0.03..64`). The source's approximate norm-to-Hz curve gives 0.416806 Hz at its default norm 0.4099999964; the real row replaces that approximation with the exact frequency. |
| `phase` | 4 | Phase | `deg` | 0..359 | lin | 0 | Right channel LFO offset: source `phaseOffset = 2*pi*(deg/360)`. Max 359 deg because 360 deg equals 0 (source normalized 1 is equivalent to 0). |
| `mix` | 5 | Mix | `norm` | 0..1 | lin | 0.5 | Dry/wet mix (`dryWet` in source). |
| `sync` | 6 | Sync | `bool` | 0..1 | lin | 1 | 1: tempo-synced beat grid (source default true). 0: free rate in Hz. |
| `feedback` | 7 | Feedback | `bool` | 0..1 | lin | 0 | Source `feedback` toggle: `feedbackSign = feedback ? -1 : +1` (sign of input and resonance feedback). Smoothed linearly as `1 - 2*v` so settled values are +/-1. |
| `stages` | 8 | Stages | `enum` | 0..3 | lin | 2 | Choices `["4","6","8","12"]` -> 4, 6, 8 or 12 allpass stages per channel (source default 2 = 8). |

### Synced rate grid

When `sync = 1`, the rate row's position on its 0.03..64 Hz log scale selects the source's 29-step
beat grid: `norm = clamp(log(rate/0.03)/log(64/0.03), 0, 1)`;
`index = nearbyint(28*norm)`; if `index == 0` the rate is 0.03 Hz; otherwise
`selection = 28 - clamp(index, 1, 28)`,
`fraction = 2^(floor(selection/3) - 7) * divisions[selection % 3]` with
`divisions = {1, 4/3, 3/2}`, `seconds = (60 / bpm) * 4 * fraction`,
`phaseAdvanceHz = clamp(1 / seconds, 0.03, 64)`. Tempo is valid positive finite, else 120 bpm
(no lower floor in the source's phaser prepareTempo). At default rate 0.416806 (norm 0.3433)
index is 10, selection 18, fraction 1/2: `seconds = 120/bpm`, so 1 Hz at 120 bpm (same selection
as the source default norm 0.36). `AGM_TEMPO` updates the synced rate immediately.

## Allpass, feedback and output path

- Stage counts `{4, 6, 8, 12}`; each stage history has `input` and `delta`.
- LFO `phase` advances every 64 samples: `phase += phaseAdvanceHz * 64 / sr; phase -= floor(phase)`;
  then allpass coefficients ramp over `rampFrames` (source:
  `max(1, floor((64.0f/sr)*sr))`; 64 frames at 48 kHz):
  `coefficientTarget = 1 - exp(-2*pi*pitchHz*fastPow2(octave)/sr)` where
  `phasePosition = phase + (right ? phaseOffset : 0)`, `wrapped = phasePosition - floor(...)`,
  `triangle = wrapped < 0.5 ? 4*wrapped - 1 : 3 - 4*wrapped`, `octave = triangle * (semis/12)`.
  `fastPow2(x)` is the source's bit-level approximation:
  `fraction = x - trunc(x) + (x < 0 ? 1 : 0)`;
  `value = 27.728023529052734/(4.842525482177734 - fraction) + (x + 121.27405548095703) - fraction*1.4901291131973267`;
  bits = `uint32(value * 8388608.0f)` reinterpreted as float. Per-channel coefficient moves
  linearly from its current value to the target over `rampFrames` frames.
- Per sample, after coefficient ramp and one shared LCG draw
  (`random = (random * 0x5DEECE66D + 11) & 0xFFFFFFFFFFFF`, uniform from `(random >> 16) *
  2.3283064365386963e-10` capped at 0.99999988079071045, `noise = (2*uniform - 1)*1e-10`):
  - `signal = feedbackSign*input + feedbackSign*resonance*feedbackState[ch]`;
  - soft clip: if `signal < -3` -> -1; if `> 3` -> 1; else
    `((signal^2 + 27)*signal) / (9*signal^2 + 27)`;
  - for each stage: `delta = (((noise - signal) - input_hist) - delta) * coeff[ch] + delta`;
    `input_hist = signal`; `signal += delta`;
  - `feedbackState[ch] = signal - low[ch]`; `low[ch] += 0.1 * coeff[ch] * feedbackState[ch]`;
  - wet = finiteSample(signal); output = `limit(finiteSample((1-mix)*dry + mix*wet))`.
- Fix: wet right channel processes `dryRight` (`raw_r`); source line passes `dryLeft` to both
  channels. Left impulse with right silence and mix 1 gives right peak 0.
- Startup fix: `open`, first render and `AGM_QUIET` initialize `coefficient` directly to the
  target at phase 0 (right with phase offset), remaining 0, instead of the source's 64 samples of
  coefficient 0 followed by a ramp. No zero-coefficient startup.
- `AGM_QUIET` clears phase, chunk counter, coefficients/targets/steps/remaining, low, feedback,
  histories, random = 1 and scope.
- Module additions: 20 ms row smoothing per 32-frame block for continuous rows (snap on open,
  first render and `AGM_QUIET`); `stages` snaps immediately. Inputs are sanitized with
  `finiteValue` (NaN/Inf -> 0); output guarded to +/-15.999. With `mix = 0`, finite inputs within
  +/-15.999 are copied bit for bit (including signed zero) while the allpass state still runs.
- **View:** scope: 256-entry x 4-frame history from the latest rising zero crossing (64 curve
  points) plus peak meter at 64.
- **Look:** deep blue/cyan with pale ice accents, cap knobs, mono letters; own `art/face.svg`
  and `art/emblem.svg`. Face is 1000x620 with a 3x3 grid of controls; panel has one page with
  Colour, Motion and Output sections. Lightpad field drives `pitch` across and `resonance` up.
  `main` marks pitch, resonance, depth, rate, phase, mix and stages.
- Declared `loadQ8 = 16` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Local probe (30 Dec 2026)

Built with MSVC (`cl /O2`) against `module.c`:

- State 1736 bytes (one copy 1.7 KB); ramp frames 64 at 48 kHz.
- Defaults: pitch 1000 Hz, resonance 0.3, sweep 12 semis, rate 0.416806 Hz, phase 0, mix 0.5,
  sync 1, sign 1, stages 8; synced phase advance 1.0 Hz at 120 bpm; default target coefficient
  0.063355382 (fastPow2 approximation; exact exp form 0.063353979).
- Unsynced default phase advance 0.416806 Hz; sync rate 0.03 -> 0.03 Hz, rate 64 -> 64 Hz;
  synced default at bpm 60 -> 0.5 Hz; phase 180 deg changes right target coefficient from
  0.063355382 to 0.230334588 while left stays 0.063355382.
- Stages indices 0..3 -> 4, 6, 8, 12 stages.
- `mix = 0`: 8192 frames bit-exact (exact=1), including +/-15.999, +0/-0, 1e-38, -1e-42.
  NaN/Inf -> 0; +/-20 -> +/-15.999.
- Left impulse only, mix 1, resonance 0: left peak 0.598625, right peak 0.000000 (wetRight uses
  right input fix).
- Extreme: pitch 20000 Hz, resonance 100%, depth 288, rate 64, phase 359, sync 0, feedback 1,
  stages 12, mix 1, +/-4.0 sine with NaN/Inf samples -> finite, peak 3.1830. After `AGM_QUIET`,
  1000 frames peak 0.

## Common test result (module kit on main `4655855`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.phaser` with Python 3.13 + `ziglang`
0.17.1 (main includes PR #249 sine checks for loud starts, lean and knob edges):

```
== atelier.eff.phaser
      one copy: 1.7 KB
      load: 0.70 % of one core of THIS computer with eight notes, in "Jet Phase" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

An earlier run on the same commit reported 0.67 % in "Jet Phase" (loadQ8 2 here). Timing noise
may change the named sound and percent slightly between runs. `test/check_files.py`: 5 sounds,
0 problem(s). Module-factory checker: 11 modules, 0 problems.
