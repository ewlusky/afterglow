# atelier.eff.model-dist - Model Dist (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `dirt`.
- **Folder:** `modules/atelier.eff.model-dist/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; includes `agm.h`. Laws follow `ModelDistortionState` in
  `EffectRack.cpp` from TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes. 4x oversampling and ladders are our own published-maths implementations (no JUCE code).

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `drive` | 0 | Drive | `percent` | 0..100 | lin | 20 | `drive = pct/100` (source driveControl). |
| `kind` | 1 | Kind | `enum` | 0..24 | lin | 2 | Choices Model 0 .. Model 24. Models 1..5 use the 2049-entry source tables; 6 is the tube solver/table; 7..24 source formulas. |
| `lowCut` | 2 | Low Cut | `hz` | 20..22000 | log | 22000 | Low-pass ladder cutoff (source `20+21980*v^4`; row is Hz directly, clamped). |
| `highCut` | 3 | High Cut | `hz` | 20..22000 | log | 20 | High-pass ladder cutoff. |
| `inputGain` | 4 | In Gain | `norm` | 0..1 | lin | 0.3 | Source `gainValue(v)=2*(1.5835*v)^3` (0.214411 at default). |
| `outputGain` | 5 | Out Gain | `norm` | 0..1 | lin | 0.9 | Same `gainValue` (5.789109 at default). |
| `mix` | 6 | Mix | `norm` | 0..1 | lin | 1 | Dry/wet; mix 0 returns finite raw input under ±15.999 bit for bit while state runs. |

## Laws

- 4x oversampling is our own: per input frame four linear-interpolated subsamples (`prev` to
  `cur`, t=1/4..1), processing at 4x rate, averaging the four mixed outputs. Source uses JUCE
  polyphase half-band filters; this is an approximation with our own maths.
- Shape at 4x: drive = row percent/100; source `clip`, 2049 table lookup (kinds 1..5; tables built
  in the copy), diode solves (Newton 5 iterations), tube table 1999 entries + Newton 12
  iterations, tube process with servo/output poles, fold/clamp/tanh/quantize formulas for kinds
  7..24, kind 24 sample-hold `reduceCounter += .01+.99*(1-drive)^3`.
- DC blocker `shaped -= dc; dc += dcCoeff*shaped` shared sequentially per channel at 4x,
  `dcCoeff=1-exp(-62.831855773925781/(sr*4))`.
- Low Cut then High Cut: own 24 dB ladder at 4x with fixed resonance .15, drive 1.2, `k=0.6`,
  `v=tanh(input*1.2-k*s4)`, 4 one-pole stages `g=1-exp(-w)`; LP24=s4, HP24=input-s4. Source uses
  JUCE LadderFilter LPF24/HPF24; ours is exact own maths only.
- Output `outGain*wet`; mix at 4x `(1-mix)*dry+ mix*wet`; average four; `limit(finiteSample)`.
- Fixes/additions: input finiteValue sanitize; ±15.999 output guard; mix 0 finite raw pass-through
  (finite non-NaN under 16 exactly, NaN/Inf -> 0); AGM_QUIET resets dc, sample-hold, oversampling
  history, ladder states, tube state (restores warmed initial state when tube ready), scope;
  tube warm-up runs one second at 4x when kind 6 is first built (source warmTube; prevents loud
  DC start); tables built lazily in copy; open relies zeroed copy; no allocation/memory calls.
- **Memory:** state 33,912 bytes (table 2049 doubles, tube table 1999 doubles, scope 1 KB);
  one copy 33.1 KB at all rates. **View:** scope 256 x 4 history + peak. **Look:** dark
  navy/blue, cap knobs, mono letters, face 1000x540 4+3 grid; panel Dist/Cut & Mix; Lightpad
  drive/mix. Declared `loadQ8=32` guess; kit local 1.80-1.91 % (loadQ8 5 here).

## Probe and kit result (30 Dec 2026)

Probe: sizeof(state)=33912; default kind 2, drive .2, inGain .214411, outGain 5.789109, mix 1,
g_low .513, g_high .001, dcCoeff .000327196; mix0 exact=1 on 4096 frames including ±15.999, ±0,
tiny; NaN/Inf -> 0 after mix0 override; ±20 -> ±15.999; extreme all max finite peak 8.1254;
post-QUIET 0.

Main kit `5ddd7b1`:

```
== atelier.eff.model-dist
      one copy: 33.1 KB
      load: 1.80 % of one core of THIS computer with eight notes, in "Model 6 Tube" (loadQ8 5 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Earlier run on the same commit: load 1.91% in Model 6 Tube (loadQ8 5 here). `check_files.py`:
5 sounds, 0 problems. Module-factory checker: 16 modules, 0 problems.
