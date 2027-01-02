# atelier.eff.model-dist - Drive Lab (module spec, version 1; sent in as Model Dist)

- **Kind:** effect (sound input -> sound output), family `dirt`.
- **Folder:** `modules/atelier.eff.model-dist/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; includes `agm.h`. Laws follow `ModelDistortionState` in
  `EffectRack.cpp` and the TROPIC stand-in for the ladder and half-band oversampler in
  `juce_dsp.h` from TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes. That stand-in is TROPIC's own published-maths code, not JUCE code.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `drive` | 0 | Drive | `percent` | 0..100 | lin | 35 | How hard the chosen kind works. |
| `kind` | 1 | Kind | `enum` | 0..24 | | 2 | 25 ways to bend a wave, from Soft Clip and Tube to Splinter and Rate Step. |
| `lowCut` | 2 | Highs | `hz` | 500..22000 | log | 14000 | Low-pass, 24 dB an octave. Out of the way at 22000. |
| `highCut` | 3 | Lows | `hz` | 20..1000 | log | 20 | High-pass, 24 dB an octave. Out of the way at 20. |
| `inputGain` | 4 | Push | `db` | -12..36 | lin | 10 | Level into the kind. |
| `level` | 5 | Level | `db` | -24..12 | lin | 0 | The very last gain, over dry and wet. |
| `mix` | 6 | Mix | `norm` | 0..1 | lin | 1 | At 0 (and Level 0) the input passes bit for bit. |

## Face

An alley behind a repair shop, in neon tubes. The sign on the left is bent into the curve that the distortion works with, in from the left and out
upwards, and two lights run on it as far as the sound swings now; one bends it with a finger (Drive). The sign on the right is the wave that comes
out. Below: the sign with the Kind (its two arrows step it), two cats on a row of tubes that sit where the lows and the highs are cut, a plunger
(Push), a plain wave that turns into the bent one (Mix) and a horn (Level). The module draws all of it itself (`src/drawn.h`, with the pencil in
`src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64), levels as (dB + 60) / 72:

| view | what |
|---|---|
| 65 to 127 | the curve at 63 places, 0 (all the way down) to 1, for a sound from -1/2 to 1/2 before Push, as tall as the sign |
| 128, 129 | the level going in (before Push) and the level coming out |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Changes before its first release, 31 Dec 2026

What follows here wins over the older text under "Laws" and "Probe and kit result", which describes the module as it was sent in. Its exact
match with TROPIC's engine was measured on that version, and no longer holds.

- **Loudness.** Each kind has a make-up gain that brings it to the level of the dry sound. It follows the powers of both, with a little less
  bass (150 ms up, 400 ms down, at most +30 dB). It starts from a guess made with a sine through the kind, so nothing starts loud, and rests in silence.
  While Push or Drive moves it goes along at once, by the same guess at the loudness of what plays: turned up fast, the sound stays within 3 dB
  of its steady level (it came out up to 13 dB louder without).
- **Changing the kind** runs the old and the new one side by side for 25 ms and fades over.
- **Left and right** have a DC filter and a tube servo each. They shared one, so each side leaked into the other.
- **Push, Drive, Level and the two filters' on and off** glide over about 3 ms on top of the rows' 20 ms. The start ramp from drive 0 is gone.
- Gains that depend on the drive alone are worked out only when it moves.
- New names for the kinds, and 14 new sounds in place of the five.

## Laws

- **4x oversampling:** TROPIC's two-stage half-band polyphase IIR pair (closed-form elliptic
  all-pass method). Stage 0: 6 coefficients, transition 0.06; stage 1: 3 coefficients,
  transition 0.11. Coefficients are built at `open` in double and stored float; each channel has
  two all-pass chains per half-band (even and odd, one first-order all-pass in z^-2 per
  coefficient). Up produces the 4x frame in order stage1(stage0 even), stage1(stage0 odd); down
  averages the even-chain output with the held odd-chain output at each stage. Streaming per
  input frame, no block buffer.
- **Ladders (Low Cut then High Cut):** TROPIC stand-in four-pole ladder with a 0.3 zero per stage
  and a 128-point tanh saturator over -5..5 (linear between points). At 4x rate:
  `p=exp(-2*pi*hz/(4*sr))`, `g=1-p`, `direct=g*(1/1.3)`, `delayed=g*(0.3/1.3)`,
  `in=gain*sat(drive*x)`, `a=in-4*reso*(gain2*sat(drive2*s4)-comp*in)`, then four stages
  `next = delayed*prev + p*stage + direct*prev_in`; output weighted sum. LP24 weights
  `{0,0,0,0,1}*1.2`, comp 0.5; HP24 `{1,-4,6,-4,1}*1.2`, comp 0. Resonance target
  `0.1+0.9*0.15`; drive 1.2, `drive2=0.96+0.04*drive`,
  `gain/gain2=0.3903+0.6103*drive^-2.642`. Cutoff/resonance targets ramp linearly over 50 ms
  per 4x sample like the stand-in `Ramp`; reset/QUIET snaps them.
- **Shape at 4x:** all float source laws. `drive = row percent/100`; kind 0 `clip`;
  kinds 1..5 2049-entry float lookups (`1024+32*in*(1+scale*drive^2)`, scale 4/4/3/4/4; five
  tables built in `open` with float diode Newton 5 iterations or kind 2/5 tanh-difference
  formula); kind 6 1999-entry float tube table with 12-iteration Newton + polynomial, tube
  process with input RC, shared servo, output RC; the three RC pole constants are precomputed
  in `open`, and the tube state is warmed once in `open` over one second at 4x from drive 0 to
  1 and saved as `init_tube`; kinds 7..24 explicit source formulas
  (fold/clip/diode/tanh/compressor/sin/quantize); DC blocker `shaped -= dc;
  dc += dcCoeff*shaped` per channel sequentially,
  `dcCoeff=1-exp(-62.831855773925781/(sr*4))`; kind 24 sample-hold
  `reduceCounter += .01+.99*(1-drive)^3`.
- **Start ramp:** like the engine state, input gain and output gain start at 1, drive at 0 and
  reach their targets by linear division over 2048 4x frames (512 input frames); output gain is
  latched per 4x frame.
- **Mix and down:** at 4x `(1-dryWet)*dryUp + dryWet*outGain*postHighCut` saved into the
  downsampler; output finite and limited to ±15.999.
- **Fixes/additions:** input finite-value sanitize; 20 ms row smoothing (kind immediate; mix
  smoothed per 4x sample by a 20 ms one-pole instead of row blocks; cutoff/resonance targets
  use the stand-in's 50 ms per-sample ramp); tiny-mix blend below 1% between sanitized raw dry
  and the processed output so mix=0 bit-exact pass-through joins without a click; `mix=0`
  returns finite raw input under ±15.999 bit for bit including signed zero while state keeps
  running (the engine early-returns and leaves state frozen); `AGM_QUIET` resets oversampling,
  ladders, DC, sample-hold, ramp state and restores the warmed tube initial state; all five
  shape tables, the tube table, tube poles and the warmed tube snapshot are built once in
  `open`, so `render` and `say` never build tables or warm the tube; no allocation, locks or
  memory calls in render.
- **Memory:** state 51,464 bytes (five float tables 2049 + tube table 1999, half-band states,
  two ladders, scope 1 KB); one copy 50.3 KB at all rates. **View:** scope 256 x 4 history +
  peak. **Look:** dark navy/blue, cap knobs, mono letters, face 1000x540 4+3 grid; panel
  Dist/Cut & Mix; Lightpad drive/mix. Declared `loadQ8=32` guess; kit local 2.53 % in
  "Model 6 Tube" (loadQ8 7 here).

## Probe and kit result (30 Dec 2026)

Probe: `sizeof(state)=51464` at 44.1/48/96 kHz; `open` wall time on the PC 4 / 6 / 10 ms at
44.1 / 48 / 96 kHz (under the 0.1 s contract limit); first 256-frame render with kind 6 rows
set before start 0.0000 ms same as second (no warm-up in render); tube poles 0.0970825553 /
0.999950886 / 0.00408226252 at 48 kHz; defaults kind 2, drive_control 0.2, input target
0.214411482, output target 5.789109230, dry 1, dcCoeff 0.000327196, mix_step 0.000260383;
half-band stage counts 3/3 and 2/1; LP target pole 0.486777425, reso 0.235000014, HP target
pole 0.999345720; mix0 exact=1 on 4096 frames including ±15.999, ±0, tiny; NaN/Inf -> 0,
±20 -> ±15.999; extreme all-max finite peak 10.2120; post-QUIET 0.

Engine parity probe (MSVC C++17, 48 kHz, 12,288 frames: impulses at 16/20 + tones 440/2800 and
330/1900, against actual `RackFilter`/`ModelDistortionState` and `juce_dsp.h` from
`C:\Projekts\afterglow-modular\apple\Core\tropic\engine`, block 256): cold first 4096 frames
default kind 2 exact 4096/4096 both channels; after 8192-frame warm, all 25 kinds at default
drive 20 exact 4096/4096 both channels; kind 2 drive 80, kind 0 drive 60, kind 6 tube drive 35,
kind 24 crush drive 80, kind 2 mix 0.5 all exact 4096/4096 both channels; rerun after moving all
tables and tube warm-up to `open` still exact on every case. Parity does not cover the module
fixes (limit/NaN, mix below 1%, live knob ramps).

Main kit `5ddd7b1`:

```
== atelier.eff.model-dist
      one copy: 50.3 KB
      load: 2.53 % of one core of THIS computer with eight notes, in "Model 6 Tube" (loadQ8 7 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Earlier runs on the same branch: pre-parity one copy 33.1 KB, load 1.80-1.91 % (loadQ8 5
here); pre-open-table one copy 18.2 KB, load 2.65-3.00 % (loadQ8 7-8 here). `check_files.py`:
5 sounds, 0 problems. Module-factory checker: 16 modules, 0 problems.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. While Input or Drive moves, the ear that keeps the loudness level is quick.
