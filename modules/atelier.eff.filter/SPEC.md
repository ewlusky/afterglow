# atelier.eff.filter - Filter (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `tone`.
- **Folder:** `modules/atelier.eff.filter/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  Laws follow `RackFilter` in `EffectRack.cpp` and `FilterProcessor.cpp` in TROPIC, part of
  Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes. The ladder and oversampling
  behaviour is written from published filter maths with our own coefficients; no JUCE code is
  copied (repo MIT, JUCE DSP is AGPL/commercial).

## Parameters (real units)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `type` | 0 | Type | `enum` | 0..14 | lin | 7 | Choices: LP12, LP24, BP, Notch, HP12, HP24, Comb, SV LP12, SV BP12, SV HP12, SV LP24, SV BP24, SV HP24, Saturation, Wavefolder. |
| `cutoff` | 1 | Cutoff | `hz` | 20..15000 | log | 15000 | Filter cutoff; source frequency norm `log(hz/20)/log(750)`. |
| `resonance` | 2 | Resonance | `percent` | 0..100 | lin | 0 | 0..1; ladder loop capped at 98% to fade; SVF damping `min(2-step,2-1.9*res)`; biquad Q `(BP?0.5:Notch?0.25:0.5)+9.5*res`. |
| `drive` | 3 | Drive | `db` | 0..24 | lin | 0 | Source norm `db/24`; ladder drive `1.2+8.8*norm`; shaping drive `2^(4*norm)` (≈10^(db/20)). |
| `combDelay` | 4 | Comb Delay | `ms` | 0.2..20 | lin | 10.1 | Comb frames `1+sr*seconds`; source RuntimePreset `.0002+.0198*v`. |
| `combMix` | 5 | Comb Mix | `pan` | -1..1 | lin | 0 | Comb return mix; output `input + combMix*past`. |
| `combFeedback` | 6 | Comb Fdbk | `pan` | -1..1 | lin | 0 | `feedback=.99*value`. |
| `shapeBias` | 7 | Shape Bias | `percent` | 0..100 | lin | 0 | Waveshaper bias; `1.38*bias*envelope`. |
| `shapeLevel` | 8 | Shape Level | `norm` | 0..1 | lin | 1 | Waveshaper level via source `mixerGain` 128-point table (1 -> 1). |
| `toneOn` | 9 | Tone | `bool` | 0..1 | lin | 0 | Tone high-pass/low-pass stage on. |
| `tonePost` | 10 | Tone Post | `bool` | 0..1 | lin | 0 | 1: tone after filter; 0: before. |
| `toneHP` | 11 | Tone HP | `hz` | 10..11859.3 | log | 10 | Tone high-pass, Q 1/1.4. Source norm maps through `10*1185.93^(v^1.620145)`; row is Hz directly. |
| `toneLP` | 12 | Tone LP | `hz` | 10..11859.3 | log | 11859.3 | Tone low-pass, Q 1/1.4. |
| `mix` | 13 | Mix | `norm` | 0..1 | lin | 1 | Dry/wet: `dry + mix*(wet-dry)`. |

## Laws

- **LP12/LP24/HP12/HP24 (own ladder):** 4 one-pole stages, two sub-steps per sample with
  `g=1-exp(-0.5*w)` (w=`2*pi*min(hz/sr,.45)`), feedback `k=4*min(0.98,resonance)`, input
  `v=tanh(input*ladderDrive - k*s4)`; LP12=s2, LP24=s4, HP12=input-s2, HP24=input-s4.
  Ladder drive `1.2+8.8*drive_norm`. Settled response follows a four-pole ladder; no JUCE code.
- **BP/Notch:** RBJ biquad, Q `0.5+9.5*res` (Notch `0.25+9.5*res`).
- **SV LP12/BP12/HP12:** normalized `n=log(hz/20)/log(750)`,
  `step=min(1.26136756, .00247096*exp(6.629075*n)*48000/sr)`,
  `damping=min(2-step,2-1.9*res)`; `low+=step*band; high=input-low-damping*band;
  band+=step*high`; output low, `2*band`, high.
- **SV LP24/BP24/HP24:** first biquad response low/band/high Q `0.5+9.5*res`, then second biquad
  Q .95; BP24 scaled .684.
- **Comb:** stereo ring `cap=(size_t)(1+sr*.02)`; delay frames `1+sr*seconds` smoothed with 80 ms
  one-pole and read with linear fractional interpolation (module fix; source uses integer delay
  plus allpass fraction, which clicked when the delay moved); feedback `.99*combFeedback`;
  output `input+combMix*past`.
- **Saturation/Wavefolder:** envelope `env += (1-exp(-45/sr))*(|input|-env)`;
  `biased=drive*input+1.38*bias*env`; `tanh(biased)` or `fold(x)=1-|((x+1) mod 4)-2|`;
  13-tap source FIR low-pass; DC blocker `high=out-prev+exp(-20*pi/sr)*dc`; `level*high`.
- **Tone:** RBJ high-pass then low-pass Q 1/1.4142857; pre or post filter.
- Per sample: dry=finiteValue(input); tone pre if on; filter; tone post if on; output
  `limit(finiteSample(dry + mix*(wet-dry)))`; `mix=0` returns finite raw input under ±15.999 bit
  for bit (including signed zero) while state runs. `AGM_QUIET` clears comb ring, biquad/SVF/
  ladder/shape histories and scope; `open` relies on zeroed copy. No allocation in render.
- **Memory:** state 2048 bytes; copy 9,112 bytes at 44.1 kHz, 9,736 bytes at 48 kHz (9.5 KB),
  17,416 bytes at 96 kHz. **View:** scope 256 x 4 history + peak. **Look:** indigo/peach, dot
  knobs, mono letters, face 1000x700 with 4x4 grid; panel Filter/Comb/Shape/Tone/Out; Lightpad
  cutoff/resonance. Declared `loadQ8=16` guess; kit local 0.45-0.52 % across runs (loadQ8 2 here).

## Probe and kit result (30 Dec 2026)

Probe: state 2048; copies 9,112 / 9,736 / 17,416 bytes at 44.1/48/96 kHz; comb cap 961,
default target 485.8 frames (10.1 ms); defaults type 7, cutoff 15000, resonance 0, drive 0,
shapeLevel 1, mix 1; `mix=0` 4096 frames bit-exact including ±15.999, ±0, tiny; NaN/Inf -> 0,
±20 -> ±15.999; extreme finite; post-QUIET 0.

Main kit `5ddd7b1`:

```
== atelier.eff.filter
      one copy: 9.5 KB
      load: 0.52 % of one core of THIS computer with eight notes, in "Resonant Sweep" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

`check_files.py`: 5 sounds, 0 problems. Module-factory checker: 16 modules, 0 problems.
