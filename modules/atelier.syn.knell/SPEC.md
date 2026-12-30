# atelier.syn.knell - Knell (module spec, version 1)

- **Kind:** sound (polyphonic MPE modal resonator instrument), family `keys`.
- **Folder:** `modules/atelier.syn.knell/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/knell.h`, `src/knell.c`, `src/knell_sounds.c` included by `module.c`, the face's pictures
  in `art/`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, no pack.
  C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Knell is a 24-voice (16 held + 8 ringing out; quietest voice stolen if all 24 are busy) modal
resonator instrument. Each voice has 12 inharmonic modes implemented as complex one-pole resonators
(`re/im` pair rotated by `cos/sin` and scaled by decay). A note injects a strike impulse spread over
the modes, optionally adds a short noise burst, and can be sustained by a noise bow. The Material knob
morphs mode ratios between a free-bar set and a bell/plate set; Damp sets ring time; Tone tilts mode
levels; Drive adds nonlinear shaping; Spread pans alternating modes left and right so a single note is
already wide. It is meant for mallets, bells, glass, wood, metal and bowed resonant surfaces.

## Rows (`module.json`; all 0..1 norm, key order permanent)

Defaults are in `module.json`; the app sends every row as `AGM_KNOB` before the first render.

| index | key | name | default | law / effect |
|---:|---|---|---:|---|
| 0 | `material` | Material | 0.35 | Mode ratio `BAR[m]*(1-material) + BELL[m]*material` (BAR = 1, 2.756, 5.404, 8.933, 13.344, 18.638, 24.81, 31.87, 39.8, 48.6, 58.3, 68.9; BELL = 1, 2.32, 3.61, 5.18, 6.85, 8.91, 11.10, 13.6, 16.4, 19.7, 23.3, 27.2). Also sets high-mode damping `0.45 - 0.20*material`. |
| 1 | `damp` | Damp | 0.45 | Base ring `tau_base = 0.05 + 6.0*(1-damp)^2` s; mode `m` decay `tau_m = tau_base / (1 + (0.45-0.20*material)*m)`, radius `d_m = exp(-1/(tau_m*sr))` clamped 1e-4..0.9999995 (the old 0.99995 cap limited every mode to about 0.42 s at 48 kHz; raised 30 Dec 2026 so Damp spans its full 0.05..6 s range). |
| 2 | `tone` | Tone | 0.55 | Mode gains `base[m]*tilt^m` with `base = {1.0, .71, .53, .41, .33, .27, .22, .18, .15, .12, .10, .08}`, `tilt = 0.20 + 0.80*tone`. |
| 3 | `bow` | Bow | 0.15 | Sustained excitation `bow_amt = 0.80*bow`; noise injection per sample `env*bow_amt*(0.45 + 0.55*press)*u`. |
| 4 | `noise` | Noise | 0.25 | Burst noise amount `noise_amt = 0.80*noise`; burst starts at `0.7*strike` and decays `exp(-1/(0.015*sr))` per sample; injects `burst*noise_amt*1.5*u` (`u` uniform -1..1 from the voice LCG). |
| 5 | `attack` | Attack | 0.12 | Gate envelope attack `t = 0.0005 + 0.080*attack^2` s; `attack_coeff = 1 - exp(-1/(t*sr))`. |
| 6 | `release` | Release | 0.35 | Gate release `t = 0.03 + 2.5*release^2` s; note-off lift scales `t` by `1.25 - 0.75*lift` (clamped >= 5 ms); voice ends below `env < 0.0001`. |
| 7 | `vibrato` | Vibrato | 0.15 | Pitch vibrato depth `0.30*vibrato` semitones; LFO rate `4.8 + 1.2*vibrato` Hz, evaluated per 32-frame sub-block. |
| 8 | `spread` | Spread | 0.45 | Mode `m` pan `spread * (+0.5 odd m, -0.5 even m)`; constant-power gains `cos/sin((pan+1)*pi/4)*sqrt(2)` (centre = 1.0). |
| 9 | `drive` | Drive | 0.25 | Nonlinear shaping `d_eff = 0.20 + 1.20*drive + 0.50*press`; channel sum `x` becomes `x*(1 + 0.35*d_eff*|x|)` before gain. |
| 10 | `glide` | Glide | 0.15 | Bend/press/slide smoothing `t = 0.002 + 0.35*glide^2` s; coefficient `1 - exp(-1/(t*sr))`, per-sample one-pole. |
| 11 | `level` | Level | 0.72 | Voice gain `0.10*(0.25 + 0.75*level)`, smoothed per sample with a 10 ms one-pole; multiplied by press factor `(0.65 + 0.75*press)`. |

Main rows (7, limit 8): `material`, `damp`, `tone`, `bow`, `noise`, `drive`, `level`.
`caps.loadQ8 = 24`, `loadFrom = "guess"`. `sounds.json` stores only knob values differing from defaults.

## Signal flow (per voice, 32-frame sub-blocks)

- **Knob smoothing:** each 32-frame sub-block, `rows_s += (1 - exp(-frames/(0.020*sr)))*(rows - rows_s)`;
  `sound`/`set_rows` snap both rows and rows_s. All derived coefficients come from `rows_s`, so knob
  jumps do not click. State is fixed (no allocation, no locks, no mutable globals; one copy is 7.8 KB).
- **Events:** `AGM_NOTE_ON` stores `id`, `key` 0..127, `strike` 0..1, base frequency
  `440*2^((key-69)/12)` (clamped 8 Hz .. 0.45*sr), marks the voice fresh, sets `burst = 0.7*strike`,
  env 0, bend/press/slide 0 and a deterministic LCG seed. `AGM_BEND` (any finite semitones; target
  clamped only at -240..240), `AGM_PRESS` (0..1), `AGM_SLIDE` (-1..1) set smoothed targets by id.
  `AGM_NOTE_OFF` sets held=0 with lift-scaled release. `AGM_KNOB` stores row targets. `AGM_QUIET`
  deactivates all voices and clears DC state immediately. `AGM_TEMPO` stored; beat/key/chord/play/stop
  ignored. Unknown ids/rows/events ignored.
- **Per sub-block per active voice:**
  1. Vibrato `vib = sin(vib_phase)*0.30*vibrato` (phase advances per block, wraps 2*pi); pitch
     `freq = base*2^((bend_cur + vib)/12)` clamped 8 Hz .. 0.5*sr.
  2. For mode `m`: `ratio = BAR[m]*(1-material)+BELL[m]*material`, stretched by slide:
     `ratio *= (1 + 0.03*slide)*(1 + 0.10*slide*m/11)`; `f = freq*ratio`; if `f > 0.45*sr` or
     `f < 1`, mode gain 0; else `ang = 2*pi*f/sr`, `mc=cos(ang)`, `ms=sin(ang)`, `mg=mode_gain[m]`.
  3. Fresh note: `a0 = (0.30 + 0.70*strike)*0.55`, `sb = 0.65 + 0.55*strike`; for each mode
     `amp = a0*mg*sw` (`sw` starts 1 and multiplies by `sb` per mode), phase
     `ph = 2.39996323*m + 0.4*voice_index`, `re = amp*cos(ph)`, `im = amp*sin(ph)`.
- **Per sample while active:**
  1. Gate env: held -> `env += attack_coeff*(1-env)`; after off -> `env += release_coeff*(0-env)`;
     deactivate below `1e-4`. Smooth bend/press/slide toward targets with `glide_coeff`.
  2. Noise `u` from LCG `state = state*1664525 + 1013904223`, `u = (state >> 8)/8388608 - 1`.
     Excitation `exc = env*bow_amt*(0.45 + 0.55*press_cur)*u + burst*noise_amt*1.5*u`;
     `burst *= exp(-1/(0.015*sr))`.
  3. For each mode: `inject = exc*sqrt(1-d_m)*mg`;
     `nr = d_m*(re*mc - im*ms) + inject`; `ni = d_m*(re*ms + im*mc)`; store; accumulate
     `sum_l += nr*pan_l[m]`, `sum_r += nr*pan_r[m]`.
  4. Shape: `x = sum*(1 + 0.35*d_eff*|sum|)`; gain `g = env*out_gain*(0.65 + 0.75*press_cur)`;
     add `x*g` into left/right.
- **Mix:** DC blocker per channel `y = x - x1 + 0.995*y1`; final soft limiter `y/(1+|y|)` bounds output
  to (-1, 1); every output frame is written. No sound inputs in v1. The wrapper fills `io->view` with a
  triggered piece of the output wave (0..63, `src/scope.h`), a peak meter (64), the last strike's freshness (65) and
  how much rings in twelve bands from low to high (66..77, `knell_show`) when a face is showing; `io->light` is zeroed
  (no Lightpad lights in v1).

## Factory sounds (`sounds.json`, 16, no recordings)

Rosewood Mallet, Glass Marimba, Steel Tongue, Temple Bell, Bronze Bowl, Kalimba, Music Box, Woodblock,
Glass Harp, Bowed Cymbal, Frozen Chimes, Clay Drum, Slate Bar, Silver Bell, Bowed Glass, Gong Shimmer.
Values are in `sounds.json` (knob deltas only) and the matching table in `src/knell_sounds.c`;
`test/check_files.py` checks agreement. `sound(name)` returns 0 for unknown names and 1 for known
names, resetting voices and rows.

**Damp fix (30 Dec 2026):** with the decay cap raised, the sixteen sounds' Damp values were retuned
to the new law and levels rebalanced (measurements at 48 kHz, held C3, strike 0.7 gave RMS in the
first 0.5 s within 0.0125-0.0127 for the sustained sounds; the short Woodblock/Clay Drum stay about
0.009-0.010 with comparable peaks). Damp now runs from very short (Woodblock 0.82, Clay Drum 0.78)
through mallets and chimes (0.56-0.68) to long bells and bowed bodies (0.16-0.43).

## Common test result (module kit on main `ffa5d5b` + claude/three-synths, 30 Dec 2026)

`python modules/kit/check.py modules/atelier.syn.knell` (Python 3.13 + `ziglang` 0.17.1):

```
== atelier.syn.knell
      one copy: 8.8 KB
      a note that is held does not hear these knobs (right for an attack or a release, seldom for others): noise, attack, release, glide
      load: 2.44 % of one core of THIS computer with eight notes, in "Woodblock" (loadQ8 7 here; not the iPad's number)
PASSED: 16 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look/phrase, symbols/no mutable globals, 16 sounds, phrase loudness, eight
hard notes <= 1.0, release/quiet tails (including `AGM_QUIET` at 96 kHz), determinism, 32/128/256
block equality, copy independence, knob clicks across all 16 sounds and knob effect, rough handling
at 44.1/48/96 kHz, and hidden includes. Local load 2.44 % of one core (loadQ8 7 here, not the
iPad); `loadQ8 24` is a provisional guess below the 38 ceiling; measure on iPad mini 7 at
48 kHz, 128-frame host buffer before default-on. With the retuned sounds, a local probe at 48 kHz
(strike 1.0, C4, first 0.9 s) peaks 0.05-0.08 across the 16 sounds; held C3 with strike 0.7 gives
first-0.5 s RMS 0.0125-0.0127 for the sustained sounds and 0.009-0.010 for the short Woodblock/Clay
Drum. Phrase WAVs can be written with
`modules/kit/check.py modules/atelier.syn.knell --wav OUT`; they are not in the repo.

## Look

A plate hangs in a well, and it is what you play: nine places on it are strike pads (D5 G5 C5, G4 C3 A4, C4 G3 D4). When it rings,
sand and light gather in the patterns a real ringing plate makes. The twelve figures (`mode-01` to `mode-12`) are calculated from
the modes of a round plate with a free edge. `knell_show` lights them: each mode of each note lights the two figures nearest its
frequency, from 65 Hz up in steps of 0.62 of an octave, so low notes draw simple figures and high ones intricate ones.

| Control | What it does to the drawing |
|---|---|
| Material | the plate turns from wood through glass to bronze (`plate-wood`, `plate-glass`; the bronze one is part of `rig.jpg`) |
| Tone | twelve lamps round the knob; each also shows how much its band rings |
| Noise | sand lies scattered on the plate |
| Drive | a coil heats up and the plate's rim glows |
| Damp | a felt pad slides to the plate from the left |
| Bow | a bow slides to the plate from the right, so its knob has `flip` (more is to the left) |

`plate-glass` lies there four times on purpose: together they stay dense until Material is nearly up, which one `fade` can't do.
The wood plate's `fade` to -1 is gone halfway. Everything was drawn and rendered for this module; the engraved words use the open
font Michroma (SIL Open Font License), as pixels. Level, attack, release, vibrato, spread and glide are on the standard pages.

## Open items

- The face was only previewed in a browser on a computer. 52 pictures lie on it (28 of them small lamps and pointers), twelve large ones added as light and
  moved thirty times a second: its speed on an iPad mini is not known.
- No listening test yet; tuning is from the model. The modal ratios/decays may need revision after
  Evan hears it. No audio comparison against TROPIC/SOLO/TRIO.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app; names may
  change. Re-run the kit check after kit updates.
- No `save`/`restore` (0): sound and knobs are stored by the platform; no non-knob state in v1. No
  control outputs or pack (16 procedural sounds only); Lightpad lights are zero in v1.
