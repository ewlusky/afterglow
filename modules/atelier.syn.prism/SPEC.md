# atelier.syn.prism - Prism (module spec, version 1)

- **Kind:** sound (polyphonic MPE additive/formant spectral instrument), family `pad`.
- **Folder:** `modules/atelier.syn.prism/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/prism.h`, `src/prism.c`, `src/prism_sounds.c` included by `module.c`, `art/face.svg`,
  `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, no pack.
  C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Prism is a 24-voice (16 held + 8 ringing out; quietest stolen if all 24 are busy) additive spectral
instrument. Each voice has 12 partials implemented as unit-circle complex rotations. Partial
amplitudes come from a tilt rolloff multiplied by two formant peaks; partial ratios stretch from a
harmonic series to inharmonic glassy spectra. Air adds filtered breath noise, Shimmer detunes
alternating partials and adds slow amplitude drift, Spread pans alternating partials left and right,
and Drive adds saturation. MPE strike opens the partials, press moves the formant and raises level and
drive, slide stretches the spectrum and nudges pitch, bend is pitch, and lift changes release.

## Rows (`module.json`; all 0..1 norm, key order permanent)

| index | key | name | default | law / effect |
|---:|---|---|---:|---|
| 0 | `stretch` | Stretch | 0.30 | Partial ratio `(m+1) * (1 + 0.16*stretch_eff*m)` with `stretch_eff = clamp(stretch + 0.20*slide, 0, 1.5)`: 0 is harmonic, 1 is strongly inharmonic. |
| 1 | `formant` | Formant | 0.40 | Formant centre `fc = 250 * 8^clamp(formant + 0.25*press, 0, 1.25)` Hz; two Gaussian peaks shape partial gains. |
| 2 | `tilt` | Tilt | 0.55 | Spectral rolloff `roll = 0.97 - 0.52*tilt`; partial base weight `roll^m` (tilt 0 bright, 1 dark). |
| 3 | `air` | Air | 0.20 | Filtered breath noise amount `air_amt = 0.80*air`; one-pole noise filter `air_a = 1 - exp(-2*pi*(600 + 2800*air)/sr)`; noise from per-voice LCG added equally to both channels. |
| 4 | `shimmer` | Shimmer | 0.25 | Alternating partial detune `+/-0.006*shimmer`; slow amplitude drift `sh_mod = 1 + 0.12*shimmer*sin(sh_phase)`, LFO rate `0.4 + 0.8*shimmer` Hz evaluated per 32-frame sub-block. |
| 5 | `attack` | Attack | 0.15 | Gate attack `t = 0.005 + 0.80*attack^2` s; `attack_coeff = 1 - exp(-1/(t*sr))`. |
| 6 | `release` | Release | 0.40 | Gate release `t = 0.04 + 3.0*release^2` s; note-off lift scales `t` by `1.25 - 0.75*lift` (clamped >= 5 ms); voice ends below `env < 0.0001`. |
| 7 | `vibrato` | Vibrato | 0.20 | Pitch vibrato depth `0.35*vibrato` semitones; LFO rate `4.5 + 1.5*vibrato` Hz evaluated per 32-frame sub-block. |
| 8 | `spread` | Spread | 0.45 | Partial `m` pan `spread * (+0.5 odd m, -0.5 even m)`; constant-power gains `cos/sin((pan+1)*pi/4)*sqrt(2)` (centre = 1.0). |
| 9 | `drive` | Drive | 0.15 | Nonlinear shaping `d_eff = 0.20 + 1.10*drive + 0.50*press`; channel sum `x` becomes `x*(1 + 0.30*d_eff*|x|)` before gain. |
| 10 | `glide` | Glide | 0.15 | Bend/press/slide smoothing `t = 0.002 + 0.35*glide^2` s; coefficient `1 - exp(-1/(t*sr))`, per-sample one-pole. |
| 11 | `level` | Level | 0.70 | Voice gain `0.16*(0.25 + 0.75*level)`, smoothed per sample with a 10 ms one-pole; multiplied by press factor `(0.65 + 0.75*press)`. |

Main rows (7, limit 8): `stretch`, `formant`, `tilt`, `air`, `shimmer`, `drive`, `level`.
`caps.loadQ8 = 24`, `loadFrom = "guess"`. `sounds.json` stores only knob values differing from defaults.

## Signal flow (per voice, 32-frame sub-blocks)

- **Knob smoothing:** each 32-frame sub-block, `rows_s += (1 - exp(-frames/(0.020*sr)))*(rows - rows_s)`;
  `sound`/`set_rows` snap both rows and rows_s. All derived coefficients come from `rows_s`, so knob
  jumps do not click. State is fixed (no allocation, no locks, no mutable globals; one copy is 7.9 KB).
- **Events:** `AGM_NOTE_ON` stores `id`, `key` 0..127, `strike` 0..1, base frequency
  `440*2^((key-69)/12)` (clamped 8 Hz .. 0.45*sr), marks the voice fresh, env 0, bend/press/slide 0,
  phases from the voice index and a deterministic LCG seed. `AGM_BEND` (any finite semitones; target
  clamped only at -240..240), `AGM_PRESS` (0..1), `AGM_SLIDE` (-1..1) set smoothed targets by id.
  `AGM_NOTE_OFF` sets held=0 with lift-scaled release. `AGM_KNOB` stores row targets. `AGM_QUIET`
  deactivates all voices and clears DC state immediately. `AGM_TEMPO` stored; beat/key/chord/play/stop
  ignored. Unknown ids/rows/events ignored.
- **Per sub-block per active voice:**
  1. Vibrato `vib = sin(vib_phase)*0.35*vibrato` (phase advances per block, wraps 2*pi); pitch
     `freq = base*2^((bend_cur + vib)/12)` clamped 8 Hz .. 0.45*sr. Shimmer phase advances and
     `sh_mod = 1 + 0.12*shimmer*sin(sh_phase)`.
  2. `fc = 250 * 8^clamp(formant + 0.25*press_cur, 0, 1.25)`;
     `stretch_eff = clamp(stretch + 0.20*slide_cur, 0, 1.5)`; `roll = 0.97 - 0.52*tilt`;
     `pitch_slide = 1 + 0.01*slide_cur`.
  3. For partial `m = 0..11`:
     `ratio = (m+1)*(1 + 0.16*stretch_eff*m)*pitch_slide`; if `shimmer > 0`,
     `ratio *= 1 + 0.006*shimmer*(+1 odd m, -1 even m)`; `f = freq*ratio`.
     Weight `w = roll^m * (0.22 + 0.78*(e1 + 0.35*e2))` with
     `e1 = exp(-0.5*((f-fc)/(0.55*fc))^2)`, `e2 = exp(-0.5*((f-2.6*fc)/(0.65*fc))^2)`; weight is 0
     when `f > 0.45*sr` or `f < 1`. Normalize weights so `sum(w) = 1`.
     `ang = 2*pi*f/sr` (f clamped 1 .. 0.45*sr), `mc = cos(ang)`, `ms = sin(ang)`.
  4. `a0 = 0.55 + 0.45*strike`; per partial `amp = w*a0*(1 + 0.45*strike*m/11)`; `mg` ramps to it over the
     sub-block, so a held note follows press, slide and the knobs. Fresh note: `mg = amp`,
     phase `ph = 2.39996323*m + 0.4*voice_index`; `re = cos(ph)`, `im = sin(ph)`.
- **Per sample while active:**
  1. Gate env: held -> `env += attack_coeff*(1-env)`; after off -> `env += release_coeff*(0-env)`;
     deactivate below `1e-4`. Smooth bend/press/slide toward targets with `glide_coeff`.
  2. Noise `u` from LCG `state = state*1664525 + 1013904223`, `u = (state >> 8)/8388608 - 1`;
     `air_z += air_a*(u - air_z)`.
  3. For each partial: unit rotation `nr = re*mc - im*ms`, `ni = re*ms + im*mc`; store; accumulate
     `sum_l += nr*mg*pan_l[m]`, `sum_r += nr*mg*pan_r[m]`. Add `air_sig = air_amt*air_z` equally to both.
  4. Shape: `x = sum*(1 + 0.30*d_eff*|sum|)`; gain `g = env*out_gain*(0.65 + 0.75*press_cur)*sh_mod`;
     add `x*g` into left/right.
- **Mix:** DC blocker per channel `y = x - x1 + 0.995*y1`; final soft limiter `y/(1+|y|)` bounds output
  to (-1, 1); every output frame is written. No sound inputs in v1. The wrapper fills `io->view` with a
  triggered piece of the output wave (0..63, `src/scope.h`) and a peak meter (64) when a face is showing, so the face curve and
  emblem move with the sound; `io->light` is zeroed (no Lightpad lights in v1).

## Factory sounds (`sounds.json`, 16, no recordings)

Glass Choir, Vowel Pad, Crystal Bell, Mouth Harp, Neon Choir, Hollow Flute, Prism Organ, Formant
Lead, Air Choir, Spectra Pad, Wire Choir, Mellow Vox, Bright Vox, Shimmer Drone, Frozen Vowel, Prism
Bass. Values are in `sounds.json` (knob deltas only) and the matching table in `src/prism_sounds.c`;
`test/check_files.py` checks agreement. `sound(name)` returns 0 for unknown names and 1 for known
names, resetting voices and rows.

## Common test result (module kit on main, 29 Dec 2026)

`python modules/kit/check.py modules/atelier.syn.prism` (Python 3.13 + `ziglang` 0.17.1):

```
== atelier.syn.prism
      one copy: 7.9 KB
      load: 1.88 % of one core of THIS computer with eight notes, in "Spectra Pad" (loadQ8 5 here; not the iPad's number)
PASSED: 16 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look/phrase, symbols/no mutable globals, 16 sounds, phrase loudness, eight
hard notes <= 1.0, release/quiet tails (including `AGM_QUIET` at 96 kHz), determinism, 32/128/256
block equality, copy independence, knob clicks across all 16 sounds and knob effect, rough handling
at 44.1/48/96 kHz, and hidden includes. Local load measured about 1.5-1.9 % of one core (not the iPad);
`loadQ8 24` is a provisional guess below the 38 ceiling; measure on iPad mini 7 at 48 kHz, 128-frame
host buffer before default-on. A single hard note peaks 0.164-0.190 across the 16 sounds (inside the
about 0.1-0.2 guide); eight hard notes stay <= 1.0. Phrase WAVs can be written with
`modules/kit/check.py modules/atelier.syn.prism --wav OUT`; they are not in the repo.

## Look

Prism has its own look in `module.json` (`look.colors`: deep blue-black, cyan accent, pale glow;
`knob: dot`, `letters: round`) and its own face: `art/face.svg` (dark prism field with a cyan beam),
`art/emblem.svg` (prism triangle), a live waveform curve, and six main knobs. `io->view` drives the
waveform and the emblem's turn from the actual output; the panel still carries every row.

## Open items

- No listening test yet; tuning is from the model. Partial weights/ratios may need revision after
  Evan hears it. No audio comparison against TROPIC/SOLO/TRIO.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app; names may
  change. Re-run the kit check after kit updates.
- No `save`/`restore` (0): sound and knobs are stored by the platform; no non-knob state in v1. No
  control outputs or pack (16 procedural sounds only); Lightpad lights are zero in v1.
