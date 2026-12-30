# atelier.eff.flanger - Flanger (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `motion`.
- **Folder:** `modules/atelier.eff.flanger/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `FlangerState` and `flangerRingFrames` from `EffectRack.cpp` in
  TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes, re-expressed
  with real row units.

## What it does

Flanger is a stereo flanger: a triangle-wave LFO sweeps a fractional delay in a power-of-two
stereo ring, two cubic-interpolated taps (left and right with adjustable phase offset) are mixed
with a fixed 2-frame tap, and feedback runs through a soft clip and a one-pole DC blocker. Width
crossfeeds the taps between channels; Mode inverts the tap sign; Mix blends dry and wet. It has
five presets, its own deep violet face and a scope view.

## Parameters (real units)

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `rate` | 0 | Rate | `hz` | 0.1..5 | log | 0.497253 | LFO rate. Source normalized `norm = log(rate/0.1)/log(50)`; source `hz = 0.1*50^norm` (default norm 0.4099999964 gives 0.497253 Hz). `phaseInc = clamp(rate/sr, 0, 1)`. |
| `depth` | 1 | Depth | `ms` | 0..10 | lin | 2.5 | Sweep span. Source `delaySpan = maximumDelay * norm`, `norm = depth_ms/10`; `maximumDelay = max(2, sr*0.01)` frames (10 ms at 44.1/48/96 kHz). |
| `position` | 2 | Position | `ms` | 0..10 | lin | 3 | Base delay. Source `baseDelay = clamp(sr*(norm*0.01), 0, maximumDelay)`, `norm = position_ms/10`. |
| `feedback` | 3 | Feedback | `norm` | 0..1 | lin | 0.65 | `feedback = min(0.985, sqrt(v))`; `inputGain = sqrt(1 - 0.95*feedback)`. The 0.985 cap only touches v > 0.970225 (no preset changes) and keeps the loop fading at the top of the row; source has no cap and rings forever at 1. |
| `width` | 4 | Width | `percent` | 0..100 | lin | 100 | Stereo crossfeed. Source `stereoWidth = percent/100`; `cross = 0.5 - 0.5*stereoWidth`. 100 is fully separate sides, 0 blends both taps. |
| `phase` | 5 | Phase | `deg` | 0..359 | lin | 0 | Right LFO phase offset. Source `phase = deg/360`; `rightSweep = fmod(phase + phaseOffset, 1)`. Max is 359 deg because 360 deg equals 0 deg (source normalized 1 is equivalent to 0); the row covers the full circle with distinct endpoints. |
| `mode` | 6 | Invert | `bool` | 0..1 | lin | 0 | 1 inverts the tap sign (`sign = -1`, source `mode`); 0 leaves it +1. |
| `mix` | 7 | Mix | `norm` | 0..1 | lin | 0.5 | Dry/wet mix (`dryWet` in source). Wet is scaled by 0.5 in the output as in `FlangerState`. |

## Filter, ring and signal path

- Ring capacity: `maximumDelay = max(2, sr*0.01)` frames;
  `ringSize = nextPowerOfTwo(1 + floor(maximumDelay*2 + 4))` per channel; layout `ring[channel][index]`
  stored as floats after the state header (`[ch*ringSize + (index & ringMask)]`). At 48 kHz and
  44.1 kHz ringSize is 1024 (9496 bytes per copy including 1304 state bytes, 9.3 KB); at 96 kHz
  ringSize is 2048 (17688 bytes, 17.3 KB). `open` relies on the zeroed copy and does not clear the
  ring; `AGM_QUIET` clears it.
- LFO wave (source `FlangerState::wave`):
  `angle = |phase * 6.2831854820251465|`; `wrapped = clamp(angle - trunc(angle * 0.15915493667125702) * 6.2831854820251465, 0, 6.2831850051879883)`;
  `quadrant = min(3, trunc(wrapped * 0.63661974668502808))`;
  `triangle = quadrant==0 ? wrapped : quadrant==1 ? 3.1415927410125732 - wrapped : quadrant==2 ? wrapped - 3.1415927410125732 : 6.2831850051879883 - wrapped`;
  `wave = (1 - triangle^2 * 0.40528473258018494) * ((quadrant == 0 || quadrant == 3) ? 1 : -1)`.
  `target(p) = (0.5*(wave(p)+1))*delaySpan + baseDelay`.
- Per frame:
  1. `write = (write + 1) & ringMask`.
  2. `phase = fmod(phase + phaseInc, 1)`; `rightSweep = fmod(phase + phaseOffset, 1)`.
  3. `delay[0] += (target(phase) - delay[0]) * delaySlew`;
     `delay[1] += (target(rightSweep) - delay[1]) * delaySlew`;
     `delaySlew = min(1, 8*phaseInc)`.
  4. Cubic tap per channel: `position = write - delay[ch] - 2`;
     `index = floor(position)`, `fraction = position - index`;
     `a = ring[ch][index-1]`, `b = ring[ch][index]`, `c = ring[ch][index+1]`, `d = ring[ch][index+2]`
     (indices wrap by mask, unwritten ring is 0);
     `A = 0.5*(b - c) + (d - a)*0.1666666716337204`;
     `B = 0.5*(c + a) - b`;
     `C = (c - a*0.3333333432674408) - b*0.5 - d*0.1666666716337204`;
     `tap = sign * (((A*fraction + B)*fraction + C)*fraction + b)`.
  5. Fixed taps: `fixed[ch] = ring[ch][(write - 2) & ringMask]`.
  6. `in = finiteValue(input)`; `same = 1 - cross`; `yl = inL*(1-mix) + ((tapR*cross + tapL*same) + fixedL)*(0.5*mix)`, and symmetrically
     `yr = inR*(1-mix) + ((tapR*same + tapL*cross) + fixedR)*(0.5*mix)`; output
     `limit(finiteSample(y))` (±15.999 guard).
  7. Ring write: `feedbackSample(in*inputGain + feedback*tap, ch)`:
     `clipped = 0.5*(|x+2| - |x-2|)`;
     `shaped = ((|clipped|*0.0625 - 0.25)*clipped*clipped + 1)*clipped`;
     `filtered = shaped - dc[ch]`; `dc[ch] += highPass * filtered`; stored as finiteSample.
     `highPass = min(1, 251.32742309570312 / sr)`.
- Feedback passes through the source's soft clip and DC blocker even at `feedback = 0` (inputGain
  is 1 then); send 0 keeps the DC state at 0.
- `AGM_QUIET` snaps rows, rebuilds parameters and clears the ring, write index, phase, DC and
  scope (tails silent immediately).

## Module additions and fixes vs source

- Real-unit rows (Hz, ms, percent, deg) map exactly to the source's normalized config at
  44.1/48/96 kHz.
- 20 ms row smoothing per 32-frame block (snap on open, first render and `AGM_QUIET`) avoids
  knob zipper. `mode` uses `sign = 1 - 2*mode` while smoothing; settled values are ±1 as source.
- Startup/first-render/QUIET delay initializes to `target(0)` (left) and `target(phaseOffset)`
  (right) at phase 0 instead of the source's `delay = 0` followed by a slow slew, so there is no
  startup sweep (same fix as Chorus). `open` does not memset the ring (copy arrives zeroed).
- Feedback cap (module addition, 30 Dec 2026 review): `feedback = min(0.985, sqrt(v))`. The
  source's `sqrt(1) = 1` loop loses almost nothing (noise tail still -2 dB after 2 minutes);
  at 0.985 the 2 s tail is about -68 dB at Depth 2.5 / Rate 0.5 (and -30 dB at Position 10,
  Depth 0 where the loop is longer, -117 dB after 10 s). Only Feedback above 0.970225 changes;
  no preset changes.
- Inputs are sanitized with `finiteValue` (NaN/Inf -> 0); output is guarded to ±15.999. With
  `mix = 0`, finite inputs within ±15.999 are copied bit for bit (including signed zero) while
  the ring still runs; otherwise finite output is returned.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing
  (64 curve points) plus a peak meter at 64.
- **Look:** deep violet with lavender accents, arc knobs, plain letters; own `art/face.svg` and
  `art/emblem.svg`. Face is 1000 by 470 with 8 controls; panel has one page with Sweep, Colour
  and Output sections. Lightpad field drives `rate` across and `feedback` up. `main` marks rate,
  depth, position, feedback, width and mix.
- Declared `loadQ8 = 8` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Local probe (30 Dec 2026)

Built with MSVC (`cl /O2`) against `module.c`:

- State 1304 bytes; ring 1024 frames/channel at 44.1/48 kHz, 2048 at 96 kHz; copy 9496 bytes at
  48 kHz (one copy 9.3 KB), 17688 at 96 kHz.
- Defaults: baseDelay 144 frames, delaySpan 120 frames, feedback 0.806225760, inputGain
  0.483823860, highPass 0.005235987981, phaseInc 1.03594375153e-05, delaySlew 8.28755001227e-05,
  sign 1, cross 0, mix 0.5, delay targets 264 frames.
- Wave: wave(0) = 1, wave(0.25) = -0.000000, wave(0.5) = -1, wave(0.75) = 0.000000, wave(1) = 1;
  targets 264, 204, 144, 204, 264 frames.
- Impulse at 48 kHz, depth 0, position 10 ms, feedback 0, width 100, mix 1: fixed-tap output
  0.4062 at frame 2 (soft clip of 1.0 is 0.8125, half mixed), delayed tap 0.4061 at frame 482;
  DC-blocker tail -0.002127 at frame 3, -0.000173 at frame 481, -0.002298 at frame 483; right
  channel matches left. Feedback 0 still runs the soft clip/DC path as source.
- `mix = 0`: 8192 random frames bit-exact (exact=1), including ±15.999, +0.0, -0.0, 1e-38,
  -1e-42. NaN/Inf inputs -> 0; ±20 inputs clamp to ±15.999.
- Phase with width 0, mix 1, 0.1 sine at 110 Hz: left RMS 0.03222300 at phase 0 deg vs
  0.01627120 at 180 deg (crossfeed lets the right phase offset reach the left output).
- Extreme: rate 5 Hz, depth 10 ms, position 10 ms, feedback 1, width 100, phase 359, mix 1,
  ±4.0 sine with NaN/Inf samples -> finite, peak 1.0251. After `AGM_QUIET`, 1000 frames peak 0.
- Feedback 1 decay (cap test): depth 2.5 ms, rate 0.5 Hz, mix 0.5, 1 s of 0.1 noise then 2 s
  silence: before stopping -28.973 dB, after 2 s -89.293 dB (drop 60.3 dB). Without the 0.985 cap
  the source feedback is 1.0 and the loop does not fade (Claude measured -2 dB after 2 minutes);
  at 0.985 the 2 s drop is roughly 60-68 dB depending on loop delay and measurement window.

## Common test result (module kit on main `4655855`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.flanger` with Python 3.13 + `ziglang`
0.17.1 (main includes PR #249 sine checks for loud starts, lean and knob edges):

```
== atelier.eff.flanger
      one copy: 9.3 KB
      load: 0.49 % of one core of THIS computer with eight notes, in "Metallic" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Earlier runs on main `4655855` reported 0.48 % in "Phase Motion" and 0.54 % in "Slow Sweep"
(loadQ8 2 here). Timing noise may change the named sound and percent slightly between runs.
`test/check_files.py`: 5 sounds, 0 problem(s). Module-factory checker: 10 modules, 0 problems.
