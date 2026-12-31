# atelier.eff.chorus - Chorus (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `motion`.
- **Folder:** `modules/atelier.eff.chorus/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29-30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main. The
  equations follow the documented chorus semantics of the TROPIC effect rack (Solstice MIT plus our
  fixes, including Studio's measured mix table), re-expressed with real row units.

## What it does

Chorus is a stereo chorus: a dry signal is filtered (72 Hz high-pass then 2092 Hz low-pass), written
into a delay line, and read at three taps 120 degrees apart around a swept centre delay. The right
channel's LFO pair is rotated by `width` degrees. A direct path (with a small high shelf) and the
three-tap wet signal are mixed by the measured table. `mix = 0` is an exact dry copy. The shared
centre delay starts at `centerFrames` (15 ms) in open and `AGM_QUIET` rather than 0, so there is no
first-200 ms pitch glide; the sine/cosine pair still smooths in from 0 and the line fills naturally.

## Rows (`module.json`; real units, ranges fixed before songs hold them)

| index | key | name | unit/range | curve | default | meaning |
|---:|---|---|---|---|---:|---|
| 0 | `depth` | Depth | `ms` 1..5 | lin | 2.2 | Delay excursion `excursion = delayRate * depth/1000` frames, `delayRate = sr/1.02` (1..5 ms). |
| 1 | `speed` | Speed | `hz` 0.1..1 | log | 0.37 | LFO rate in Hz; phase advance `2*pi*speed/sr` per sample. |
| 2 | `width` | Width | `deg` 0..60 | lin | 15 | Right-channel LFO offset angle `offset = width*pi/180`; source normalized `width^2*60 deg` is exposed directly as degrees. |
| 3 | `mix` | Mix | `norm` 0..1 | lin | 0.25 | Dry/wet by the measured table below (not a straight crossfade). |

Main rows (4): all rows. Defaults preserve the audited behavior: total delay 4.4 ms (2.2 ms
excursion), rate 0.37 Hz, 15 degree right offset (the old 0.5 width gave 15 deg), mix 0.25.

## Signal flow

State: delay line `delayLen = ceil(0.015*delayRate + 0.005*sr) + 2` frames per channel (max 4096),
write index, phase wrapped at 2*pi, shared smoothed centre and sine/cosine, 2 side-chain filters per
channel, previous input. Coeffs: high-pass 72 Hz/Q 0.684, low-pass 2092 Hz/Q 1.33 (RBJ forms, with
history cleaning below 1e-30 or non-finite to 0).

Per sample:
1. Smooth `center -> centerFrames` (`centerFrames = 0.015*delayRate`), `sine -> sin(phase)`,
   `cosine -> cos(phase)` with `delay_smooth = -expm1(-1/(0.1*sr))` (100 ms one-pole). Right channel
   pair is `sR = sine*rightCos + cosine*rightSin`, `cR = cosine*rightCos - sine*rightSin`.
   (Source width/depth were immediate; this module additionally smooths row values over 20 ms, see
   Smoothing.)
2. Each channel filters dry input through the 72 Hz high-pass then 2092 Hz low-pass and writes the
   float result into `delay[write][channel]`.
3. Three taps at modular offsets `{s, -0.5*s + 0.8660254037844386*c, -0.5*s - 0.8660254037844386*c}`;
   each frame offset `center + excursion*modulation` is read with linear interpolation between
   adjacent samples and summed into `tap`.
4. `directInput = dry - 0.025*(dry - previousInput[channel])`; `previousInput[channel] = dry`.
5. `wet = 0.300365*directInput + 0.9524*tap`.
6. Output = `gainDry*dry + gainWet*wet`, finite-flushed and limited to ±15.999 (stays under 16).
   `gains = mixGains(mix)` linearly interpolates the measured table:

| mix stop | 0 | 0.125 | 0.25 | 0.5 | 0.75 | 0.875 | 1.0 |
|---|---|---|---|---|---|---|---|
| dry gain | 1.0 | 0.939963 | 0.855100 | 0.621729 | 0.325794 | 0.164320 | 0.0 |
| wet gain | 0.0 | 0.158058 | 0.316152 | 0.610870 | 0.847538 | 0.935520 | 1.0 |

**Smoothing and quiet:** knob targets are smoothed with a 20 ms one-pole per 32-frame sub-block
(before the first render all knobs snap); this is a module addition to keep width/depth edits from
stepping the taps. `mix = 0` after settling copies input bit for bit while the delay line keeps
filling and the LFO keeps moving. `AGM_QUIET` clears the delay line, write index and phase and sets
centre back to `centerFrames` (no tuning glide), clears the LFO states, previous inputs and filter
histories, and snaps knobs. **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising
zero crossing (0..63) and a peak meter at 64; `io->light` is zeroed.

## Common test result (module kit on main `aafd532`, 30 Dec 2026)

Main now carries the effect rules (under 16 output ceiling) and the face checks. Run
`python modules/kit/check.py modules/atelier.eff.chorus` with Python 3.13 + `ziglang` 0.17.1:

```
== atelier.eff.chorus
      one copy: 33.3 KB
      load: 0.56 % of one core of THIS computer with eight notes, in "Subtle Width" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (20 ms row
smoothing) and effect, rough handling at 44.1/48/96 kHz and hidden includes. Local load is about
0.55-0.56 % of one core (not the iPad); `loadQ8 16` is a provisional guess (loadQ8 2 on this PC).

## Look

Deep ocean/teal console: `look.colors` near-black teal back, cyan accent, pale mint glow;
`knob: arc`, `letters: plain`; own face art (`art/face.svg` ripple curves,
`art/emblem.svg` wave-circle emblem) and four large knobs on the face; panel pages carry every row.

## Open items

- No listening test yet. `loadQ8 16` is a provisional guess (source spec weight); measure on iPad
  mini 7 at 48 kHz, 128-frame host buffer before default-on. No pack, no save/restore, no control
  outputs; Lightpad lights are zero in v1. `module.json`, `agm.h` and the kit are draft until the
  first module plays in the app.
- Review ideas left for by-ear decision: the fixed 72 Hz high-pass before the delay lets steady bass
  notes chorus unevenly (e.g. 82 Hz vs 110 Hz level differences); a high-pass nearer 200 Hz before
  the delay would even them out, at the cost of departing from the audited 72 Hz filter.
