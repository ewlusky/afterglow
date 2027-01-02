# atelier.eff.phaser - Phaser (module spec, version 3)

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
tempo-synced LFO that follows the song's place. A slow seeded drift can be added to the sweep,
and the sound below a chosen frequency can be kept dry. A deterministic low-level LCG noise
feeds the allpass history as in the source. It has 13 sounds, its own deep blue/cyan face and a
scope view.

## Parameters (real units)

Rows 0 to 8 are in source config order; 9 to 11 were added in version 2.

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `pitch` | 0 | Pitch | `hz` | 20..20000 | log | 1000 | Center of the allpass sweep. Source normalized `norm = log(hz/20)/log(1000)`; source `pitchHz = 20*1000^norm` (default 1000 Hz = norm 0.56632334). |
| `resonance` | 1 | Resonance | `percent` | 0..100 | lin | 30 | Feedback amount: `resonance = min(0.98, percent/100)`. Source default 0.3. The 0.98 loop cap was added on review (source 100% never fades). |
| `depth` | 2 | Depth | `semis` | -60..60 | lin | 12 | Sweep span: `octave = triangle * semis/12` (default 12 semis = 1 octave; 0 = no sweep; negative reverses). Source allows -288..288, too wide to set by hand. |
| `rate` | 3 | Rate | `hz` | 0.03..64 | log | 0.416806 | LFO rate. Free mode uses this Hz directly. With Sync its place on the scale picks a note length, see below. |
| `phase` | 4 | Phase | `deg` | 0..359 | lin | 0 | Right channel LFO offset, `deg/360` of a cycle. At 0 both sides sweep together. |
| `mix` | 5 | Mix | `norm` | 0..1 | lin | 0.5 | Dry/wet mix, with the loudness held (see Mix law). At 0 the input passes bit for bit. |
| `sync` | 6 | Sync | `bool` | 0..1 | lin | 1 | 1: the sweep is a note length long and follows the song. 0: free rate in Hz. |
| `feedback` | 7 | Invert | `bool` | 0..1 | lin | 0 | Source `feedback` toggle: `feedbackSign = feedback ? -1 : +1` (sign of input and resonance feedback). Row key stays `feedback`. A change takes 20 ms. |
| `stages` | 8 | Stages | `enum` | 0..3 | lin | 2 | Choices `["4","6","8","12"]` -> 4, 6, 8 or 12 allpass stages per channel. A change fades over 20 ms. |
| `low` | 9 | Dry Below | `hz` | 20..800 | log | 20 | The phaser hears only what is above this, 12 dB per octave. Below it the sound stays as it came. |
| `drift` | 10 | Drift | `norm` | 0..1 | lin | 0 | Slow random movement added to the sweep, up to one octave either way at 1, different left and right. |
| `level` | 11 | Level | `db` | -24..12 | lin | 0 | The last gain on the whole output. Exactly 1 at 0 dB. |

### Synced rate grid

When `sync = 1`, the rate row's position on its 0.03..64 Hz log scale selects a note length, the
same one at every tempo: `norm = clamp(log(rate/0.03)/log(64/0.03), 0, 1)`;
`index = nearbyint(28*norm)`; `selection = 28 - index`,
`beats = 4 * 2^(floor(selection/3) - 7) * divisions[selection % 3]` with
`divisions = {1, 4/3, 3/2}`; index 0 is 32 beats (eight bars). The sweep's rate is
`bpm / (60 * beats)`. Tempo is valid positive finite, else 120 bpm. At default rate 0.416806
(norm 0.3433) index is 10: 2 beats, so 1 Hz at 120 bpm. Rate values for common lengths: 0.04 =
16 beats, 0.09 = 8, 0.2 = 4, 0.46 = 2, 1.05 = 1, 2.4 = half a beat. `AGM_TEMPO` updates it at once.

**Following the song.** While `AGM_BEAT` arrives, the sweep aims at `beat / beats` (fraction of
a cycle; the sweep is lowest on the cycle's first beat) and closes the gap with a time constant
of 0.1 s, so a jump of the song, a new length or switching Sync never makes the sweep jump. A
copy that starts while the song plays starts at the song's place. After `AGM_STOP` it runs on at
the same rate. A rate outside 0.005..64 Hz (extreme tempo) is held at that edge and runs free.

### Dry Below (`low`)

Two equal one-pole high-passes in a row (`k = 1 - exp(-2*pi*low/sr)`; the 12 dB per octave half
of a Linkwitz-Riley pair, whose two bands are in phase) give the band the phaser works on. The
whole phaser, its feedback and its soft clip included, hears only that band, and what it changes
there is added to the untouched input: `out = in + dryGain*band + wetGain*phaser(band)`. So the
bass is not filtered at all, it passes as it came. The notches get shallower in the two octaves
above `low`. At 20 Hz the split does next to nothing.

### Mix law

`power = (1-mix)^2 + mix^2 / (1 - min(resonance^2, 0.75))`, `gain = 1/sqrt(power)`,
`wetGain = gain*mix`, `dryGain = gain*(1-mix) - 1` (it weighs the band, the input itself is
always there once). Dry and phased sound add like two different sounds, so the plain mix was
about 3 dB short at 0.5; this gives it back to the band above `low` only. `gain` is 1 at mix 0;
at mix 1 it is 1 without resonance and less with it.

### Drift

Each side has its own curve: random points between -1 and 1, 0.6 to 2.4 s apart, joined by an
eased step (`u*u*(3-2u)`), from an LCG with a fixed seed. It starts at +0.6 left and -0.6 right.
`octave = triangle * semis/12 + drift * curve`. With Depth 0 it is the only movement.

## Allpass, feedback and output path

- Stage counts `{4, 6, 8, 12}`; each stage history has `input` and `delta`.
- Every 32 frames: `phase += rate * 32 / sr` (and the pull to the song's place), the drift moves
  on, and each side's coefficient is aimed at
  `1 - exp(-2*pi*pitchHz*fastPow2(octave)/sr)` with
  `triangle = wrapped < 0.5 ? 4*wrapped - 1 : 3 - 4*wrapped` of `phase` (right: plus the offset).
  It gets there in a straight line over those 32 frames (version 1: every 64).
  `fastPow2(x)` is the source's bit-level approximation:
  `fraction = x - trunc(x) + (x < 0 ? 1 : 0)`;
  `value = 27.728023529052734/(4.842525482177734 - fraction) + (x + 121.27405548095703) - fraction*1.4901291131973267`;
  bits = `uint32(value * 8388608.0f)` reinterpreted as float.
- Per sample, after one shared LCG draw
  (`random = (random * 0x5DEECE66D + 11) & 0xFFFFFFFFFFFF`, `noise = (2*uniform - 1)*1e-10`):
  - `band` = the input, held to +/-15.999, through the two high-passes;
  - `signal = feedbackSign*band + feedbackSign*resonance*feedbackState[ch]`;
  - soft clip: if `signal < -3` -> -1; if `> 3` -> 1; else
    `((signal^2 + 27)*signal) / (9*signal^2 + 27)`;
  - for each stage: `delta = (((noise - signal) - input_hist) - delta) * coeff[ch] + delta`;
    `input_hist = signal`; `signal += delta`;
  - Stages change fade: both the old and new stage counts run through the cascade;
    `signal = from + stage_fade*(to - from)`, `stage_fade` rising over 20 ms. One change at a
    time; a move made during a fade is picked up when the fade finishes.
  - `feedbackState[ch] = signal - low[ch]`; `low[ch] += 0.1 * coeff[ch] * feedbackState[ch]`;
  - `out = limit(level * (in + amount*(dryGain*band + wetGain*signal)))`; `amount` is 1 except
    round `AGM_QUIET`.
- **Invert** moves `u` from 0 to 1 (or back) in a straight line over 20 ms;
  `feedbackSign = 1 - 2*u*u*(3 - 2u)`, exactly +1 or -1 at rest. The phased sound dips to
  nothing and comes back turned over.
- Fix: wet right channel processes the right input; the source passes the left one to both.
- Start: `open` and the first render set every knob where it is, the coefficients straight to
  their aim (no zero-coefficient start), and the phase to 0 or to the song's place.
- `AGM_QUIET`: the effect's share of the output fades to nothing in 8 ms (at most 900 frames),
  then phase, coefficients, DC blocker, feedback, histories, the split's filters, stage fade,
  drift, both random rows and the scope are cleared, and the effect comes back over 20 ms. The
  dry input is not touched by any of this. Knobs keep gliding.
- Knobs: 20 ms smoothing per 32-frame block; resonance, the two mix gains, level and the
  split's coefficient then run in a straight line inside each block, so nothing moves in steps.
  Sync, Invert and Stages are not smoothed as numbers; each has its own fade.
- Inputs are cleaned (NaN/Inf -> 0); output held to +/-15.999 after Level. With `mix = 0` and
  Level at 0 dB, finite inputs within +/-15.999 are copied bit for bit (including signed zero)
  while the allpass state still runs.
- **View:** scope: 256-entry x 4-frame history from the latest rising zero crossing (64 curve
  points) plus peak meter at 64.
- **Look:** deep blue/cyan with pale ice accents, cap knobs, mono letters; own `art/face.svg`
  and `art/emblem.svg`. Face is 1000x620 with a 3x3 grid of controls; the panel's one page has
  Colour, Motion and Output with four controls each, where Dry Below, Drift and Level are (they
  are not on the drawn face). Lightpad field drives `pitch` across and `resonance` up.
  `main` marks pitch, resonance, depth, rate, phase, mix and stages.
- Declared `loadQ8 = 16` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on.

## Face

A pale morning above the clouds. Two little cloud sheep hold up a soap film: low tones on its left, high ones on its right. It shines where the sound
gets through, and the bands that go dark are the notches. A butterfly sits where the sweep has its middle (Pitch), and its path shows how far it flies
to and fro (Depth): one finger moves both. In front, on the cloud: a flower with as many petals as there are stages, a windmill (Rate), a bird that
beats time (Sync), two bees (Phase), a frog that blows itself up (Resonance), soapy water in a cup (Mix), dandelion seeds (Drift), an umbrella
(Invert), a duck (Dry below) and a balloon (Level). The module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 127 | 63 strips of the film: how much of a tone of that pitch comes out on both sides, worked out from the stages where they stand now. A third of it in silence, all of it while the sound is loud |
| 128 | how loud it is that comes in, from -50 to -10 dB |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Sounds

Every sound keeps the bass dry from 100 Hz up, and all but Wandering Notch (which has no sweep;
its drift differs left and right) turn Phase. For bass: Bass Keeper (320 Hz). For a whole mix:
Whole Mix Tide, Deep Swirl. For drums: Drum Shimmer, Classic Phaser. Synced: Classic Phaser
(2 beats), Deep Swirl and Bass Keeper (4), Whole Mix Tide (16), Glass Ladder (8), Drum Shimmer
(1), Vowel Wobble (half a beat). Level is left at 0 in all of them.

## Changes, 31 Dec 2026

Worked out on paper; nothing here was built or run. The check runs after this.

1. **Bass.** New row Dry Below (`low`): the phaser hears only what is above it, the rest
   passes untouched. A held bass note no longer goes through the notches. All sounds use it;
   160 Hz in the first one.
2. **Loudness.** Two causes of the lost bass on drums. Thin Phase is inverted, which cancels
   everything down to 0 Hz at mix 0.5; the first sound's lowest notch sweeps through 100 to
   400 Hz. Both now keep their lows dry (220 and 160 Hz). And the mix itself was about 3 dB
   short at 0.5 for any sound; the new mix law gives that back, to the phased band only.
3. **Invert** no longer clicks: 20 ms eased ramp of the sign.
4. **Stereo.** 12 of 13 sounds turn Phase. New row Drift: slow seeded random movement on top
   of the sweep, its own for each side.
5. **Sync.** Rate already snapped to a note length, picked by the knob's place and the same at
   every tempo; that is kept, so a sound keeps its length when the tempo changes (it is not the
   length nearest to the knob's Hz). New: the sweep follows `AGM_BEAT` while the song plays,
   and the lowest place of the knob is eight bars instead of a free 0.03 Hz.
6. **Level** row, the last gain. **`AGM_QUIET`** now fades the effect out in 8 ms and clears
   it then, instead of cutting it off. Sync and Invert act at once instead of after the knob
   smoothing. The sweep is updated every 32 frames instead of 64.
7. 13 sounds instead of 5. The five old names are kept; their knobs moved a little (Jet Phase
   is slower and deeper, 0.3 Hz and 30 semis).

## Local probe (30 Dec 2026, version 1)

These numbers are from version 1, before the changes above, and were not measured again.

Built with MSVC (`cl /O2`) against `module.c`:

- State 1752 bytes (one copy 1.7 KB); ramp frames 64 at 48 kHz.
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
- Extreme: pitch 20000 Hz, resonance 100%, depth 288 (clamped to 60 semis), rate 64, phase 359,
  sync 0, feedback 1, stages 12, mix 1, +/-4.0 sine with NaN/Inf samples -> finite, peak 3.1950.
  After `AGM_QUIET`, 1000 frames peak 0.
- Resonance cap / fade (review fix): Resonance row 100 -> `resonance = 0.980000`; 8 stages,
  mix 0.5, sync 0, 1 s of 0.1 noise then 2 s silence: before -19.68 dB, after 2 s -197.25 dB
  (drop 177.6 dB); 12 stages: before -19.99 dB, after 2 s -188.66 dB (drop 168.7 dB).
- Depth clamp (review fix): Depth row 288 -> sweep 60.000 semis; row -288 -> -60.000 semis.
- Stages fade (review fix): 110 Hz 0.1 sine, mix 1, resonance 0: 4 -> 12 stages bends 0.00018
  (stage_from 4, stage_count 12, fade 1 after 20 ms); 12 -> 4 stages bends 0.00021 (stage_from
  12, stage_count 4). Claude measured 0.030 and 0.071 without the fade, 0.0001 with it.

## Common test result (module kit on main `5ddd7b1`, 30 Dec 2026, version 1)

Run `python modules/kit/check.py modules/atelier.eff.phaser` with Python 3.13 + `ziglang`
0.17.1 on main `5ddd7b1` (includes PR #249 sine checks and PR #252 never-fades test):

```
== atelier.eff.phaser
      one copy: 1.7 KB
      load: 0.64 % of one core of THIS computer with eight notes, in "Jet Phase" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Earlier runs on main `4655855` before the review fixes reported 0.67 % and 0.70 % in "Jet Phase"
(loadQ8 2 here). Timing noise may change the named sound and percent slightly between runs.
`test/check_files.py`: 5 sounds, 0 problem(s). Module-factory checker: 11 modules, 0 problems.
