# atelier.eff.model-delay - Model Delay (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `echo`.
- **Folder:** `modules/atelier.eff.model-delay/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  Laws follow `DelayState` ModelDelay branch, `delayStorageFrames`, `delayBeats`, `modelSeconds`
  and `loopGain` from `EffectRack.cpp` in TROPIC, part of Solstice (MIT, Copyright (c) 2026
  Ahmed Sabbour), with our fixes, re-expressed in real row units.

## Parameters (real units)

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `lengthL` | 0 | Length L | `ms` | 0..2000 | lin | 500 | Left length when unlinked; free seconds `= ms/1000`. In sync mode the beat step nearest to this time within 2 s is used. |
| `lengthR` | 1 | Length R | `ms` | 0..2000 | lin | 500 | Right length, and both sides when linked; same sync-nearest rule. |
| `sync` | 2 | Sync | `bool` | 0..1 | lin | 0 | Delay BPM Sync Enabled. Sync picks the beat step nearest to the knob's own time (within 2 s), so the knob's seconds hold; free mode is bit-identical. |
| `link` | 3 | Link | `bool` | 0..1 | lin | 1 | 1 both use right length; 0 independent left/right. |
| `model` | 4 | Model | `enum` | 0..2 | lin | 0 | 0 word-cut/DC model, 1 held digital model, 2 tape/reverse model. |
| `pingpong` | 5 | Ping Pong | `bool` | 0..1 | lin | 0 | Ping-pong routing. |
| `lowPass` | 6 | Low Pass | `hz` | 20..15000 | log | 15000 | Low-pass at 2*pi*min(hz/sr,.45), Q 1.212. |
| `highPass` | 7 | High Pass | `hz` | 20..15000 | log | 20 | High-pass at same angle/Q. |
| `inputGain` | 8 | Input Gain | `db` | 0..20 | lin | 0 | `pow(model==2?10.3:10, db/20)` (source pow(base, norm); model 2 reaches 20.26 dB at row 20). |
| `slew` | 9 | Slew | `percent` | 0..100 | lin | 50 | Glide: model 0 fixed 1229 frames; model 1 `81+16*floor(624*slew)`; model 2 speeds from `max(32, sr*floor(3+span*slew)*.001)`. |
| `feedback` | 10 | Feedback | `norm` | 0..1 | lin | 0.1 | Loop gain, capped at `min(v, .6/driveGain)` (see fixes). |
| `crossover` | 11 | Crossover | `percent` | 0..100 | lin | 0 | `cross = 0.5*pct/100`. |
| `tone` | 12 | Tone | `percent` | 0..100 | lin | 100 | Model 0 words `2^(7+16*v^1.5)`; model 1 `holdShare=1/(1+15*v)`; model 2 low-pass `1000+6500*v` Hz. |
| `width` | 13 | Width | `percent` | 0..100 | lin | 100 | Mid/side width on wet output. |
| `mix` | 14 | Mix | `norm` | 0..1 | lin | 0.5 | Wet (`dry = 1-wet`). |
| `drive` | 15 | Drive | `db` | 0..20 | lin | 0 | `driveGain=10^(db/20)`; `driveSlope=hypot(.3,.6*driveGain)`. |

## Laws (DelayState ModelDelay)

- Ring: `ceil(sr*2.002)+3` frames (longest Time 2 s, plus model 2's .00125 s): 96,099 at
  48 kHz; stereo float ring stored after state header. `read(ch, frames, currentBlock, cubic)`
  clamps `[1,size-2]`, linear interpolation, four-point Lagrange for model 2, valid/current-block
  guards; write finiteSample at head.
- `prepareTempo`: bpm positive finite else 120 floored at 30; sync ignored when free and already
  prepared; free seconds = knob ms/1000; sync picks `nearest(bpm, knob_seconds, 2.0)` scanning
  the 28 `delayBeats(i/28)*60/bpm` steps and minimizing `|log(step/wanted)|`; target frames
  `sr*modelSeconds(seconds, model)` (model 2 clamps `seconds+.00125` to .005..4 s; models 0/1
  floor .005 s); holdFrames `int(64*seconds[1]*holdShare + 1e-9)`.
- Per frame: `distance=target-tap`; step `ceil(|distance|*speed*1000)/1000` updated each frame
  for models 0/1 and on 32-frame edges for model 2; `tap += copysign(min(step,|distance|),distance)`
  (taps start at 0 and glide to target, as source reset); read line at tap (cubic for model 2);
  high-pass → low-pass → tone; model 2 adds de-emphasis shelf; other models
  `(driveGain/driveSlope)*tanh(driveSlope*filtered)`.
- Routing: ping-pong sends left return to right; models 0/1 block-shared DC blocker with
  `dcCoeff=1-exp(-2*pi*10/sr)`; output DC blocker on delayed; input gain/feedback matrix with
  crossover; model 0 cuts words; model 1 holds/clocks input (`held`, `previous`, `holdPhase`,
  ping-pong leak fix); model 2 emphasis shelf and `tanh(next*driveGain*.75)/.75`; other models
  `tanh(.8*next)/.8`; write line; width mid/side; output `dry*in + wet*delayed`.
- Fixed filters: HighShelf emphasis/de-emphasis 500 Hz Q .5 ±6 dB; tone lowpass 10 kHz (model 1)
  or `0.8*pi` (model 0), `1000+6500*tone` (model 2).

## Module additions/fixes

- Feedback loop cap `min(feedback, 0.6/driveGain)` (drive sits before feedback in the source loop,
  so drive 20 dB made loop gain > 1 and never faded); every preset stays below the cap.
- `cutWords` zero deadband fix: samples `< 0.5/wordSteps` are set to 0 before the source
  `floor(x*words)+.5` quantizer (source offset leaves a permanent ±half-step noise floor at low
  tone / any feedback).
- 20 ms row smoothing per 32-frame block, lengths use 250 ms smoothing (removes length-jump edge on
  the plain-sine check); snap on open, first render, QUIET.
- Input sanitize; output guarded ±15.999; `wet=0` returns finite input under ±15.999 bit for bit
  (including signed zero) while line runs; `AGM_QUIET` clears line valid/write, taps to 0, DC,
  filter histories, held/previous, tape frame, scope; `open` relies on zeroed copy. No allocation.
- **Memory:** state 1888 bytes; ring `ceil(sr*2.002)+3`; copy 708,224 bytes at 44.1 kHz,
  770,680 bytes at 48 kHz (752.6 KB), 1,539,448 bytes at 96 kHz; all under 32 MB. Sync uses the
  nearest beat step inside the knob's own 0..2 s range (review suggestion), so no 32 s grid or
  96 kHz clamp is needed.
- **View:** scope 256 x 4 history + peak. **Look:** charcoal/lime, cap knobs, mono letters; face
  1000x700 with 4x4 control grid; panel Echo/Tone/Out; Lightpad lengthR/feedback.
- Declared `loadQ8 = 16` guess; kit local 0.75 % (loadQ8 2 here). No iPad measurement yet.

## Probe and kit result (30 Dec 2026)

MSVC probe: state 1888 bytes; copy 708,224 / 770,680 / 1,539,448 bytes at 44.1/48/96 kHz; cap
96,099 frames at 48 kHz. Defaults target 24000 frames (0.5 s), tap 0, feedback .1, dry/wet .5,
low 15000 Hz, high 20 Hz, inputGain 1, driveGain 1, dc .001308141; sync default bpm 120 target
24000 frames (0.5 s nearest beat); `wet=0` 4096 frames bit-exact including ±15.999, ±0, tiny;
NaN/Inf -> 0, ±20 -> ±15.999; extreme model2 rows max finite, post-QUIET 0.

Engine parity probe (MSVC C++17, 48 kHz, 80,000 frames: impulses at 16/40 + tones 220/1760/6300
and a later 110 Hz burst, block 32 engine vs block 256 module, against actual `DelayState` from
`C:\Projekts\afterglow-modular\apple\Core\tropic\engine\EffectRack.cpp`): free mode default
model 0, 1 and 2, ping-pong for all three, model 1 link 0 with lengths 300/700, crossover 60 %,
tone 30 %, width 40 %, feedback 0.3, model 2 drive 12 dB, input gain 6 dB, slew 20 %, tone 50 %,
mix 0.8, low pass 8000 Hz, high pass 120 Hz, width 60 %, and model 0 wet 0 all exact
80000/80000 both channels. Model 0 tone 50 % feedback 0.5 differs max 2.84e-5 L / 5.69e-5 R
(first at frame 24140) from the deliberate `cutWords` deadband zeroing below half a word step.
Sync parity is not compared because the module sync holds the knob's own seconds with the
nearest beat step (review fix) while the engine quantizes the raw grid. Parity covers static
free-mode settings only, not row/length smoothing, input sanitize, output guard or QUIET.

Main kit `5ddd7b1` (PR 249 sine + PR 252 never-fades checks):

```
== atelier.eff.model-delay
      one copy: 752.6 KB
      load: 0.75 % of one core of THIS computer with eight notes, in "Model 0 Echo" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

`check_files.py`: 5 sounds, 0 problems. Module-factory checker: 16 modules, 0 problems.
