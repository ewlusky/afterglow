# atelier.eff.filter - Filter (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `tone`.
- **Folder:** `modules/atelier.eff.filter/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  Laws follow `RackFilter` in `EffectRack.cpp` and the TROPIC stand-in for the ladder in
  `juce_dsp.h` (TROPIC's own published-maths code, not JUCE code), part of Solstice (MIT,
  Copyright (c) 2026 Ahmed Sabbour), with our fixes.

## Parameters (real units)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `type` | 0 | Type | `enum` | 0..14 | lin | 7 | Choices: LP12, LP24, BP, Notch, HP12, HP24, Comb, SV LP12, SV BP12, SV HP12, SV LP24, SV BP24, SV HP24, Saturation, Wavefolder. |
| `cutoff` | 1 | Cutoff | `hz` | 20..15000 | log | 15000 | Filter cutoff; source frequency norm `log(hz/20)/log(750)`. |
| `resonance` | 2 | Resonance | `percent` | 0..100 | lin | 0 | 0..1; ladder reso target `0.1+0.9*res` (saturated feedback table); SVF damping `min(2-step,2-1.9*res)`; biquad Q `(BP?0.5:Notch?0.25:0.5)+9.5*res`. |
| `drive` | 3 | Drive | `db` | 0..24 | lin | 0 | Source norm `db/24`; ladder drive amount `1.2+8.8*norm`; shaping drive `2^(4*norm)` (≈10^(db/20)). |
| `combDelay` | 4 | Comb Delay | `ms` | 0.2..20 | lin | 10.1 | Comb frames `1+sr*seconds`; source effect law `.0002+.0198*v`, row is ms directly. |
| `combMix` | 5 | Comb Mix | `pan` | -1..1 | lin | 0 | Comb return mix; output `input + combMix*tap`. |
| `combFeedback` | 6 | Comb Fdbk | `pan` | -1..1 | lin | 0 | `feedback=.99*value`. |
| `shapeBias` | 7 | Shape Bias | `percent` | 0..100 | lin | 0 | Waveshaper bias; `1.38*bias*envelope`. |
| `shapeLevel` | 8 | Shape Level | `norm` | 0..1 | lin | 1 | Waveshaper level via source `mixerGain` 128-point table (1 -> 1). |
| `toneOn` | 9 | Tone | `bool` | 0..1 | lin | 0 | Tone high-pass/low-pass stage on. |
| `tonePost` | 10 | Tone Post | `bool` | 0..1 | lin | 0 | 1: tone after filter; 0: before. |
| `toneHP` | 11 | Tone HP | `hz` | 10..11859.3 | log | 10 | Tone high-pass, Q 1/1.4. Source effect law `10*1185.93^(v^1.620145)`; row is Hz directly. |
| `toneLP` | 12 | Tone LP | `hz` | 10..11859.3 | log | 11859.3 | Tone low-pass, Q 1/1.4. |
| `mix` | 13 | Mix | `norm` | 0..1 | lin | 1 | Dry/wet: `dry + mix*(wet-dry)`. |

## Laws

- **LP12/LP24/HP12/HP24 (TROPIC stand-in ladder):** four-pole ladder with a 0.3 zero per stage
  and a 128-point tanh saturator over -5..5 (linear between points). `p=exp(-2*pi*cutoff/sr)`,
  `g=1-p`, `direct=g*(1/1.3)`, `delayed=g*(0.3/1.3)`,
  `in=gain*sat(drive*input)`, `a=in-4*reso*(gain2*sat(drive2*s4)-comp*in)`, then four stages
  `next = delayed*prev + p*stage + direct*prev_in`. Output weights: LP12 `{0,0,1,0,0}*1.2`
  (comp 0.5), LP24 `{0,0,0,0,1}*1.2` (comp 0.5), HP12 `{1,-2,1,0,0}*1.2` (comp 0), HP24
  `{1,-4,6,-4,1}*1.2` (comp 0). Ladder drive amount `1.2+8.8*drive_norm`,
  `drive2=0.96+0.04*drive`, `gain/gain2=0.3903+0.6103*drive^-2.642`, reso target
  `0.1+0.9*res`. Cutoff and resonance targets ramp linearly over 50 ms per sample like the
  stand-in `Ramp`; reset/QUIET snaps them. All ladder work is float like the stand-in.
- **BP/Notch:** RBJ biquad, Q `0.5+9.5*res` (Notch `0.25+9.5*res`), double precision.
- **SV LP12/BP12/HP12:** normalized `n=log(hz/20)/log(750)`,
  `step=min(1.26136756, .00247096*exp(6.629075*n)*48000/sr)`,
  `damping=min(2-step,2-1.9*res)`; `low+=step*band; high=input-low-damping*band;
  band+=step*high`; output low, `2*band`, high.
- **SV LP24/BP24/HP24:** first biquad response low/band/high Q `0.5+9.5*res`, then second biquad
  Q .95; BP24 scaled .684.
- **Comb:** stereo ring of doubles `cap=max(1,(size_t)(1+sr*.02))`; delay frames
  `1+sr*seconds` smoothed with an 80 ms one-pole and read with linear interpolation between
  the two adjacent double taps (module fix; source uses integer delay plus allpass fraction,
  which clicks when the delay moves); feedback `.99*combFeedback`; output
  `input+combMix*tap`; ring stores `finiteValue(input+feedback*tap)`.
- **Saturation/Wavefolder:** envelope `env += (1-exp(-45/sr))*(|input|-env)`;
  `biased=drive*input+1.38*bias*env`; `tanh(biased)` or `fold(x)=1-|((x+1) mod 4)-2|`;
  13-tap source FIR low-pass; DC blocker `high=out-prev+exp(-20*pi/sr)*dc`; `level*high`.
- **Tone:** RBJ high-pass then low-pass Q 1/1.4142857; pre or post filter.
- Per sample: dry=finiteValue(input); update ladder ramps (ladder types only); tone pre if on;
  filter; tone post if on; output `limit(finiteSample(dry + mix*(wet-dry)))`; `mix=0` returns
  finite raw input under ±15.999 bit for bit (including signed zero) while state runs.
  `AGM_QUIET` clears comb ring, biquad/SVF/ladder/shape histories and scope; `open` zeroes
  everything and builds the 128-point ladder table. No allocation in render.
- **Memory:** state 2,584 bytes; copies 16,712 bytes at 44.1 kHz, 17,960 bytes at 48 kHz
  (17.5 KB), 33,320 bytes at 96 kHz. **View:** scope 256 x 4 history + peak. **Look:**
  indigo/peach, dot knobs, mono letters, face 1000x700 with 4x4 grid; panel
  Filter/Comb/Shape/Tone/Out; Lightpad cutoff/resonance. Declared `loadQ8=16` guess; kit local
  0.43-0.52 % across runs (loadQ8 2 here).

## Probe and kit result (30 Dec 2026)

Probe: `sizeof(state)=2584`; copies 16,712 / 17,960 / 33,320 bytes at 44.1/48/96 kHz; comb cap
961, default target 485.8 frames (10.1 ms); defaults type 7, cutoff 15000, resonance 0, drive 0,
shapeLevel 1, mix 1; default ladder pole target 0.140366927, reso target 0.100000, drive amount
1.2; ladder table endpoints ±0.999909222 and middle 0.039349750; `mix=0` exact=1 on 4096 frames
including ±15.999, ±0, tiny; NaN/Inf -> 0, ±20 -> ±15.999; extreme all-max finite peak 1.0729;
post-QUIET 0.

Engine parity probe (MSVC C++17, 48 kHz, 12,288 frames: impulses at 16/20 + tones 440/2800 and
330/1900, first 4096 frames against actual `RackFilter` and `juce_dsp.h` from
`C:\Projekts\afterglow-modular\apple\Core\tropic\engine`, block 256): exact 4096/4096 both
channels for default SV LP12, LP12/LP24 at 1 kHz with resonance 30/60 and drive 12 dB, HP12/HP24
at 800/1200 Hz with resonance and drive, BP 60 %, Notch 40 %, all SV 12/24 types, Saturation
and Wavefolder at drive 6 dB / bias 40 % / level 0.7, tone pre and post (80 Hz..3 kHz), and
LP24 res 70 % mix 0.5. Comb 10.1 ms mix 0.6 feedback 0.5 differs by 2.04 % L / 1.52 % R RMS
(max 0.1126 / 0.0901) because of the deliberate linear fractional read. Parity covers static
settings only, not the module's row smoothing, input sanitize or output guard.

Main kit `5ddd7b1`:

```
== atelier.eff.filter
      one copy: 17.5 KB
      load: 0.48 % of one core of THIS computer with eight notes, in "Resonant Sweep" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Earlier runs on the same branch: load 0.43-0.52 % (loadQ8 2 here). `check_files.py`: 5 sounds,
0 problems. Module-factory checker: 16 modules, 0 problems.
