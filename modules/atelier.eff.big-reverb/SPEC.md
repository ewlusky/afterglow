# atelier.eff.big-reverb - Big Reverb (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `space`.
- **Folder:** `modules/atelier.eff.big-reverb/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `BigReverbState`, `ReverbDelayLine` and `ReverbDiffuser` from
  `EffectRack.cpp` in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes, re-expressed with real row units.

## What it does

Big Reverb is a stereo reverb with sixteen early reflections on a pre-delay/size ring, four
animated allpass diffuser stages in a feedback loop, low/high shelf damping, stereo width and a
dry/wet mix. Early lines and diffuser histories live in the same copy after the state header;
there is no allocation, lock or system call in `render`. It has five presets, a warm copper
face/emblem and a scope view.

## Parameters (real units)

Rows follow source config order.

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `size` | 0 | Size | `percent` | 0..100 | lin | 50 | `room = percent/100`. `roomLength = (30 + 270*room) * (sr/44100)` frames; early travel `= (0.05 + 0.95*room)/882` s per distance unit. |
| `decay` | 1 | Decay | `percent` | 0..100 | lin | 70 | `decay = min(0.98, percent/100)`. Source 100% ring cap added on review (source 1 never fades; only values above 98% change; presets max 88%). Feedback gain `decay^2`; reflection gain `(1 + decay - time)/48`. |
| `density` | 2 | Density | `percent` | 0..100 | lin | 14 | `density = percent/100`; `diffusion = 0.3 + 0.4*density`; `scale = 0.5*(1 + diffusion^2)`; `lateGain = baseLateGain*scale^2`. |
| `dampgain` | 3 | Damp Gain | `db` | -24..-2 | lin | -6.4 | High-shelf gain in dB directly; source normalized `(db + 24)/22` (default 0.8 -> -6.4 dB). |
| `dampfreq` | 4 | Damp Freq | `hz` | 500..20000 | log | 12363.8 | High-shelf cutoff; source normalized `sqrt((hz - 500)/19500)` (default 0.78 -> 12363.8 Hz); angle `2*pi*min(hz/sr, 0.45)`. |
| `predelay` | 5 | Pre-Delay | `ms` | 0.1..120 | lin | 13.15711 | Early start time. Source `preDelay = sqrt(clamp((ms/1000 - 0.0001)/0.1199, 0, 1))`; `start = 0.0001 + 0.1199*preDelay^2` s (default 0.33 -> 13.15711 ms). |
| `early` | 6 | Early | `percent` | 0..100 | lin | 75 | `earlyGain = 1.5 * percent/100`. |
| `late` | 7 | Late | `percent` | 0..100 | lin | 75 | `baseLateGain = percent/100`; `lateGain = baseLateGain * scale^2`. |
| `width` | 8 | Width | `percent` | 0..100 | lin | 60 | `width = percent/100` scaling the side output. |
| `mix` | 9 | Mix | `norm` | 0..1 | lin | 0.4 | Dry/wet mix (`dryWet` in source). |

## Early reflections and lines

- Two early delay lines (left/right), each with capacity
  `earlyCap = (size_t)((0.12 + 486.4/882.0)*sr) + 1` frames: 32231 at 48 kHz, 29615 at 44.1 kHz,
  64463 at 96 kHz. A line writes the current input at its index and advances; `tap(offset)` reads
  `data[(index + cap - min(offset, cap-1) - 1) % cap]` (0 is the most recent sample).
- 16 reflections from source distances
  `{200,316,350,386,400,430,436,448,455,456,464,468,469,476,483,486.4}` and offsets
  `{16,-16,16,-16,16,16,-16,16,16,-16,16,-16,16,-16,-16,-16}`:
  `start = 0.0001 + 0.1199*preDelay^2`, `travel = (0.05 + 0.95*room)/882`;
  for each i: `time = start + distances[i]*travel`;
  `left_target = floor(time*sr)`, `right_target = floor((time + offsets[i]*travel)*sr)`,
  `gain = (1 + decay - time)/48`.
- Per frame early path:
  `earlyLine[ch].process(finiteSample(dry[ch] + return[ch]))`;
  `reflected[ch] = sum_i gain[i] * tap[ch](offset[i])`;
  `returnL = finiteSample(decay*(0.6*reflectedL + 0.15*reflectedR))`, and symmetric `returnR`.
- Module smoothing fixes: current reflection offsets `left`/`right` start at their targets and
  follow target moves with a one-pole `current += (target - current)*(1 - exp(-1/(0.080*sr)))`
  (80 ms) and snap within 0.001 samples; taps use linear interpolation between adjacent early
  line samples while moving (integer source tap when settled). This removes size/pre-delay edges.

## Diffusers and late loop

- Four `ReverbDiffuser` stages with lengths `{5.5, 8.0, 6.0, 7.5}` and rates
  `{0.9, 0.90059114, 0.92497855, 1.00598563}` Hz. Each stage:
  `length = max(2, roomLength*lengths[i])`;
  `maxFrames = 300*lengths[i]*(sr/44100)`;
  history capacity `cap` starts at 4 and doubles while `cap < (size_t)(1.6*maxFrames) + 2`
  (4096, 8192, 4096, 4096 at 48 kHz); `step = rateHz/sr`; phase is advanced 512 times to get
  `initialPhase`; targets are
  `target[0] = length*(1 + 0.01*sin(2*pi*phase))`,
  `target[1] = length*1.3*(1 + 0.01*cos(2*pi*phase))`; delays start at targets; history is three
  floats per frame (ring mask `cap-1`).
- Stage process at `head` (16-bit counter, 0..65535): for line `0..1`,
  `delay[line] += (target[line] - delay[line])/64`;
  read position `= head - delay[line]` (add 65536 if negative), fractional linear read in history;
  `output = read - gain*input`; write `input + gain*output`; `input = output`; write line 2 =
  input; advance phase (wrap at 1); update targets when `head % 512 == 511`; return the line-2 tap
  at `length*1.6`. Module fix: that output tap distance is held in a smoothed `outDelay` state
  (`outDelay += (length*1.6 - outDelay)/64`, snap within 0.001 frames, initialized to target), so
  a size change does not jump the line-2 read; settled output is the source tap.
- Per frame late path: `mid = 0.5*(dryL + dryR)`;
  `a = stage0(mid + lateReturn, diffusion)`;
  `b = stage1(a, diffusion)`;
  `c = stage2(mid + feedback(b, 0), diffusion)`;
  `d = stage3(c, diffusion)`;
  `lateReturn = feedback(d, 1)`; `head = (head + 1) & 0xFFFF`.
- `feedback(input, path)`: low shelf (fixed 30 Hz, butterworth, -2 dB) then high shelf
  (dampingAngle, butterworth, dampGain dB), both direct-form II transposed RBJ shelves with
  `clean`; returns `finiteSample(decay^2 * high)`.
- Output:
  `center = 0.5*earlyGain*(refL + refR) + lateGain*(mid + a + c + 0.5*(b + d))`;
  `side = width*(0.6*earlyGain*(refL - refR) + lateGain*(dryL - dryR + b - d))`;
  `outL = limit(finiteSample((1-mix)*dryL + mix*(center + side)))`; right with `center - side`.
- `AGM_QUIET` snaps rows, recomputes parameters and clears the whole memory blob (early lines,
  diffuser histories), indices, returns, head, shelves, shelf histories, diffuser phases/delays/
  output delays, reflection offsets (settled to targets) and scope.

## Module additions and fixes vs source

- Real-unit rows map to the source's normalized config (percent, dB, Hz, ms, mix norm).
- Decay cap `0.98` (review): source decay 100% loop never fades; only values above 98% change;
  presets use 50..88%.
- 20 ms row smoothing per 32-frame block (snap on open, first render, `AGM_QUIET`) rebuilding
  shelf coefficients, reflections and diffuser length targets while rows settle.
- Reflection tap offset smoothing (80 ms one-pole + fractional early-line read; settled integer)
  and diffuser output-tap smoothing (per-sample; settled integer length*1.6) remove the size and
  pre-delay edges the plain-sine check caught (size bend was 0.02-0.03 before; ~0.003 after).
- Inputs sanitized with `finiteValue`; output guarded to ±15.999 (source returns finiteSample).
  With `mix = 0`, finite inputs within ±15.999 are copied bit for bit (including signed zero)
  while the reverb state still runs.
- `open` relies on the zeroed copy and does not memset the memory blob; first render and
  `AGM_QUIET` reset it. No allocation in `render`; all state is in the copy.
- **Memory:** `sizeof(br_state)` = 2464 bytes; blob floats = `2*earlyCap + sum(cap[i]*3)` =
  125902 at 48 kHz (503608 bytes) -> copy 506072 bytes (494.2 KB); 435976 bytes at 44.1 kHz;
  1009680 bytes (about 0.96 MB) at 96 kHz; all under the 32 MB copy limit.
- **View:** 256-entry x 4-frame history from latest rising zero crossing (64 points) plus peak
  meter at 64.
- **Look:** warm dark brown/copper with cream accents, cap knobs, serif letters; own
  `art/face.svg` and `art/emblem.svg`. Face is 1000x520 with a 5x2 knob grid; panel has Room,
  Tone and Mix sections; Lightpad field drives `size` across and `decay` up. `main` marks size,
  decay, density, dampgain, predelay, early, late and mix.
- Declared `loadQ8 = 32` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Local probe (30 Dec 2026)

Built with MSVC (`cl /O2`) against `module.c`:

- `sizeof(br_state)` = 2464 bytes; copy 435976 bytes at 44.1 kHz, 506072 bytes at 48 kHz
  (494.2 KB), 1009680 at 96 kHz; earlyCap 32231 at 48 kHz; ringFloats 125902; diffuser caps
  4096/8192/4096/4096; refl_coeff 0.00026038276.
- Defaults: room 0.5, decay 0.7, diffusion 0.356, earlyGain 1.125, baseLate 0.75, lateGain
  0.238038, width 0.6, mix 0.4, dampDB -6.40, dampHz 12363.8, preNorm 0.33; reflection 0 left
  6345 / right 6802 / gain 0.032662; reflection 15 left 14528 / right 14071 / gain 0.029111;
  stage lengths 987.755, 1436.735, 1077.551, 1346.939 (stage 0 output tap 1580.408).
- Impulse default: t=0 peak 0.695215 rms 0.010102 dc 0.000146; t=1 s peak 0.000090 rms 0.000024;
  t=2 s peak 0.000002 rms 0.000001.
- Decay row 100 -> 0.9800. Extreme (all rows at max, decay 100, ±4.0 sine + NaN/Inf): finite,
  peak 4.7512, decay 0.980; post-QUIET 1000 frames peak 0.
- `mix = 0`: 8192 frames bit-exact (exact=1) including ±15.999, +0/-0, 1e-38, -1e-42; NaN/Inf ->
  0; ±20 -> ±15.999.
- Pure-sine bend on a size jump (110 Hz 0.1 sine, mix 1): early-only 0.00020 (0 -> 100) and
  0.00053 (100 -> 0); late-only 0.00385 / 0.00322; both 0.00314 / 0.00305 (pre-fix ~0.17-0.18
  for late only).

## Common test result (module kit on main `5ddd7b1`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.big-reverb` with Python 3.13 + `ziglang`
0.17.1 (main includes PR #249 sine checks and PR #252 never-fades test):

```
== atelier.eff.big-reverb
      one copy: 494.2 KB
      load: 1.65 % of one core of THIS computer with eight notes, in "Warm Cathedral" (loadQ8 5 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

An earlier run on the same commit reported 1.50 % in "Bright Plate" (loadQ8 4 here). Timing
noise may change the named sound and percent slightly between runs. `test/check_files.py`:
5 sounds, 0 problem(s). Module-factory checker: 12 modules, 0 problems.
