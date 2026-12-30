# atelier.syn.bellows - Bellows (module spec, version 1)

- **Kind:** sound (polyphonic MPE instrument), family `winds`, one folder module.
- **Folder:** `modules/atelier.syn.bellows/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/bellows.h`, `src/bellows.c`, `src/bellows_sounds.c` included by `module.c`, `art/face.svg`,
  `art/emblem.svg`, `test/`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, so no
  pack is needed. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Bellows is a 24-voice breath-and-reed waveguide instrument (at most 16 notes held, 8 more ringing out
after note off; the quietest voice is stolen if all 24 are busy). Each note drives a closed-open tube
through a saturating reed valve whose flow depends on the pressure drop across the reed, so the tube
self-oscillates instead of only filtering. Breath noise, growl modulation, vibrato, a sub oscillator,
per-voice stereo pan and a loop low-pass shape the tone. It is meant for expressive lead and chord
parts that sound blown rather than filtered: pressure changes the reed drive and the output level, and
slide leans on drive and brightness.

## Rows (`module.json`; all 0..1 norm, key order permanent)

| index | key | name | default | law / effect |
|---:|---|---|---:|---|
| 0 | `breath` | Breath | 0.55 | Breath drive gain `breath_gain = 0.35 + 0.75 * breath`; also scales reflection slightly. |
| 1 | `bright` | Bright | 0.45 | Bore loop cutoff `fc = 450 * 80^bright` Hz (clamped 120 Hz .. 0.42*sr); `loop_a = 1 - exp(-2*pi*fc/sr)` (clamped 0.0005..0.96). |
| 2 | `reed` | Reed | 0.50 | Valve nonlinearity `reed_drive = 0.6 + 4.4 * reed`. |
| 3 | `growl` | Growl | 0.15 | Pressure amplitude modulation depth `0.55 * growl`; LFO rate `28 + 22*growl` Hz; `growl = 1 - depth * (0.5 + 0.5*sin(phase))`. |
| 4 | `noise` | Noise | 0.20 | Breath noise `noise_amt = 0.35 * noise`; `u * noise_amt * (0.35 + 0.65*pressure)` plus `u * 0.35 * chiff`; `u` is uniform -1..1 from a per-voice LCG. |
| 5 | `attack` | Attack | 0.18 | Envelope attack `t = 0.004 + 0.60 * attack^3` s; coefficient `1 - exp(-1/(t*sr))`. |
| 6 | `release` | Release | 0.35 | Envelope release `t = 0.025 + 2.5 * release^2` s; coefficient `1 - exp(-1/(t*sr))`; note-off lift scales `t` by `1.25 - 0.75*lift` (clamped >= 5 ms). |
| 7 | `vibrato` | Vibrato | 0.20 | Pitch vibrato depth `0.45 * vibrato` semitones; LFO rate `4.6 + 1.8*vibrato` Hz. |
| 8 | `spread` | Spread | 0.40 | Per-voice pan `spread * (+0.65 odd voices, -0.65 even voices)`; constant-power `cos/sin((pan+1)*pi/4)` gains. |
| 9 | `sub` | Sub | 0.08 | Sub sine at half the tube frequency, mix `0.35 * sub`. |
| 10 | `glide` | Glide | 0.15 | Bend/press/slide smoothing `t = 0.002 + 0.35 * glide^2` s; coefficient `1 - exp(-1/(t*sr))`. |
| 11 | `level` | Level | 0.70 | Voice gain `0.12 * (0.25 + 0.75 * level)`, smoothed per sample with a 10 ms one-pole. |

Main rows (7, contract limit 8): `breath`, `bright`, `reed`, `growl`, `noise`, `vibrato`, `level`.
`module.json` carries the contract fields (`family`, `about`, `tags`, `caps` with `loadQ8: 24` and
`loadFrom: "guess"`, `rows` with names/curves, `ports`, `faces` panel/lightpad field, `look` colours
with ink contrast >= 4.5, `phrase`). `sounds.json` stores only knob values that differ from defaults.

## Signal flow (per voice, per sample, 32-frame sub-blocks)

State per voice: 2048-frame float delay line (delay 2..2044 samples after phase compensation; pitch
clamped to about 23 Hz .. 12 kHz at 48 kHz), write position, envelope `env`, smoothed bend/press/slide,
chiff, three LFO phases, loop-filter state, sub phase, 32-bit LCG state. No allocation, no locks, no
mutable globals; everything lives in the copy (about 194.3 KB).

- **`say` events:** `AGM_NOTE_ON` (`id`, `index` = MIDI key 0..127, `v` = strike 0..1): reuse active id
  or a free voice, else steal the quietest (released ones first); clear the voice; base frequency
  `440 * 2^((key-69)/12)`; `chiff = 0.9 * strike`; `touch = 0.6 + 0.5 * strike`; envelope starts 0; bend/press/slide 0.
  `AGM_BEND` (any finite semitones; target clamped only at -240..240 so `exp2f` stays finite),
  `AGM_PRESS` (0..1), `AGM_SLIDE` (-1..1) set smoothed targets for that id. `AGM_NOTE_OFF` sets held=0
  and the lift-scaled release. `AGM_KNOB` stores row values (clamped 0..1). `AGM_QUIET`
  deactivates all voices and clears DC state immediately. `AGM_TEMPO` is stored; `AGM_BEAT`,
  `AGM_KEY`, `AGM_CHORD`, `AGM_PLAY`, `AGM_STOP` are ignored (free-running). Unknown ids, rows and
  events are ignored without side effects.
- At each 32-frame sub-block the row laws are recomputed from stored row targets (so output is
  identical whether render is called with 32, 128 or 256 frames).
- Per sample while active:
  1. Envelope: `env += attack_coeff*(1-env)` held; after off `env += release_coeff*(0-env)`; voice
     deactivates below `env < 0.00003`.
  2. Smooth bend/press/slide; vibrato `vib = sin(vib_phase) * 0.45*vibrato`;
     `freq = base_freq * 2^((bend_cur + vib)/12)` (clamped >= 8 Hz).
  3. Loop coefficient `a = loop_a * (1 + 0.5*slide)` (clamped 0.0004..0.96).
  4. Closed-open tube with inverting reflection: `delay = sr/(2*freq) - comp`, clamped 2..2044,
     where `comp` is the loop filter's phase delay at `freq`, `atan2((1-a)*sin w, 1-(1-a)*cos w)/w`, set per sub-block and
     ramped over it;
     read fractional delay by linear interpolation (read before write). `lp_z += a*(delayed - lp_z)`;
     `filtered = lp_z`.
  5. Growl and pressure:
     `pressure = env * breath_gain * (0.55 + 0.25*press_cur) * growl + chiff` (clamped >= 0).
  6. Reed valve with bore feedback:
     `drive = (pressure - 0.55*filtered) * reed_drive * (1 + 0.35*slide_cur)` (clamped >= 0);
     `valve = drive / (1 + drive)`.
  7. Noise: LCG `state = state*1664525 + 1013904223`; `u = (state >> 8)/8388608 - 1`;
     `noise = u * noise_amt * (0.35 + 0.65*pressure) + u * 0.35 * chiff`.
  8. Reflection `reflect = 0.990 + 0.005*breath_gain` (clamped <= 0.997);
     `w = (valve + noise - reflect*filtered) / (1 + 0.2*|...|)`; store `w` in the line and advance.
  9. Sub: `sub = sin(sub_phase) * sub_gain`; `sub_phase += pi * freq / sr` (actual delay-clamped
     frequency), wrap 2*pi.
  10. Voice output: `(0.9*delayed + 0.10*valve + sub) * env * touch * out_gain * (0.65 + 0.85*press_cur)`,
      panned by `pan_l/pan_r` and summed; `chiff *= exp(-1/(0.018*sr))`.
- **Mix:** sum voices; DC blocker per channel `y = x - x1 + 0.995*y1`; final soft limiter
  `y / (1 + |y|)` bounds output to (-1, 1); every output frame is written. No sound inputs in v1.

## Factory sounds (`sounds.json`, 16, no recordings)

Reed Clarinet, Oboe Reed, Bassoon, Mellow Horn, Bright Trumpet, Soft Flugel, Cup Mute Buzz, Duduk,
Bagpipe Chanter, Breathy Flute, Shakuhachi Air, Glass Reed, Growl Tenor, Circular Drone,
Overblown Lead, Low Reed Choir. Values are in `sounds.json` (knob deltas only) and in the matching
table in `src/bellows_sounds.c`; `test/check_files.py` checks that they agree. `sound(name)` returns 0
for an unknown name and 1 for a known one, resetting voices and rows. The app also sends every knob as
`AGM_KNOB` after `sound`, so code holds no required defaults (the engine's defaults are only a
standalone-test convenience).

## Common test result (module kit on main, PR 198, 29 Dec 2026)

Run `python modules/kit/check.py modules/atelier.syn.bellows` on main `f5230e3` + this module (Python
3.13 + `ziglang` 0.17.1 pip package; no local gcc/clang). Result:

```
== atelier.syn.bellows
      one copy: 194.3 KB
      load: 2.27 % of one core of THIS computer with eight notes, in "Reed Clarinet" (loadQ8 6 here; not the iPad's number)
PASSED: 16 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

That covers files/JSON/faces/look/phrase, no external calls or mutable globals, 16 sounds, phrase
loudness, eight hard notes <= 1.0, one hard note peak 0.104-0.132 across the 16 sounds, release and
quiet tails (including `AGM_QUIET` at 96 kHz), determinism, 32 vs 128 vs 256 blocks, copy independence,
knob smoothness on the first 24 sounds and knob effect, random rough handling at 44.1/48/96 kHz, and
includes hidden behind comments. The local load measured about 2.3-3.5 % of one core across runs
(loadQ8 6-10 here). `loadQ8 24` in `module.json` is a provisional guess (9.4 % of one core, below the
38 ceiling); the local figure is not an iPad measurement. Measure on iPad mini 7 at 48 kHz, 128-frame
host buffer before default-on.

## Own tests

- `test/test_bellows.c`: single-translation-unit MSVC test of the engine core (includes
  `src/bellows.c`, `src/bellows_sounds.c`): sizes/defaults/clamps, 16 sounds audible, determinism,
  32/128/96 block invariance, copy independence, 24-voice/17th-note behaviour, decay/quiet, MPE
  press/bend/slide, A4 440 Hz energy, knob sweep smoothness.
- `test/check_files.py`: `sounds.json` vs `module.json` vs `bellows_sounds.c` agreement, name length,
  phrase bounds.

## Look

Bellows has its own look in `module.json` (`look.colors`: dark wood, brass accent, warm glow;
`knob: cap`, `letters: serif`) and its own face: `art/face.svg` (woodcut wind curves and reed shapes),
`art/emblem.svg` (reed/air emblem), a live waveform curve, and six main knobs. The wrapper fills
`io->view` with a triggered piece of the output wave (0..63, `src/scope.h`) and a peak meter (64) when a face is showing, so
the curve and emblem move with the sound; `io->light` is zeroed (no Lightpad lights in v1). The panel
still carries every row.

## Open items

- No listening test yet; tuning is from the model above. The waveguide/rede character may need
  revision after Evan hears it. No audio comparison against TROPIC/SOLO/TRIO.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app; names may
  change. Re-run the kit check after kit updates.
- No `save`/`restore` (0): all state that matters (sound, knobs) is stored by the platform; no
  non-knob state to save in v1. No control outputs or pack; Lightpad lights are zero in v1.
- No pack needed; 16 procedural sounds only.
