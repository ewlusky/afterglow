# atelier.syn.bellows - Bellows (module spec, version 2)

- **Kind:** sound (polyphonic MPE instrument), family `winds`, one folder module.
- **Folder:** `modules/atelier.syn.bellows/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/bellows.h`, `src/bellows.c`, `src/bellows_sounds.c` included by `module.c`, `art/face.svg`,
  `art/emblem.svg`, `test/`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, so no
  pack is needed. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Bellows is a 24-voice wind instrument (at most 16 notes held, 8 more ringing out; the quietest voice goes if all 24 are busy). A reed makes
the wave, a bore of half a period sings with it, and a bell of three fixed resonances colours the whole. Strike, press and slide open the
tone as breath does on a real reed: louder is brighter.

## Changes, 31 Dec 2026 (version 2)

Version 1 was a pure waveguide. Its sixteen sounds lay close together and near a sine, and the strike changed only the level. Now:

- a band-limited reed wave drives the bore, so every sound has a full row of partials;
- strike and press raise the tone filter by octaves, push the reed harder and lift the upper partials; slide opens and closes the tone;
- four new rows: Bore, Bell, Body and Ensemble. Their defaults belong to the first sound;
- every voice follows its own level, so a turn of Bright or Reed changes the colour and not the loudness;
- the vibrato comes in as a note settles, and pitch and force wander a little, each voice for itself;
- a voice that is stolen fades in 2 ms, `AGM_QUIET` fades in 6 ms.

Row keys, ranges and sound names of version 1 stay. The sixteen sounds have new settings.

## Rows (`module.json`; key order permanent)

| index | key | name | default | effect |
|---:|---|---|---:|---|
| 0 | `breath` | Breath | 0.55 | Pressure: tone (with the strike) and up to 3 dB of level either way. |
| 1 | `bright` | Bright | 0.5 | Tone filter: 210 Hz times 2^(5.3 bright) at middle C; it follows the key by half. Also the bore's filter, 900 Hz times 2^(4.6 bright), and that of the air. |
| 2 | `reed` | Reed | 0.45 | How hard and how lopsided the reed shuts. |
| 3 | `growl` | Growl | 0.05 | Flutter at 31 to 57 Hz on level and tone. Press brings it out. |
| 4 | `noise` | Noise | 0.12 | Air through the reed; it sounds in the bore. |
| 5 | `attack` | Attack | 0.12 | `0.004 + 0.60 * attack^3` s. |
| 6 | `release` | Release | 0.3 | `0.025 + 2.5 * release^2` s, times `1.25 - 0.75 * lift`. |
| 7 | `vibrato` | Vibrato | 0.18 | Up to 0.38 semitones, 22 % of level and a third of an octave of tone, at 4.6 to 6 Hz. |
| 8 | `spread` | Spread | 0.3 | Voices left and right by turns. |
| 9 | `sub` | Sub | 0 | A sine an octave below. |
| 10 | `glide` | Glide | 0.12 | Bend, press and slide follow the finger in `0.002 + 0.35 * glide^2` s. |
| 11 | `level` | Level | 0.7 | Loudness. |
| 12 | `bore` | Bore | 0.05 | 0 a cylinder (odd partials, as a clarinet), 1 a cone (all of them, as an oboe or a horn). |
| 13 | `bell` | Bell | 1150 Hz | The lowest of the three resonances, 250 to 3500 Hz; the others lie at 2.17 and 3.61 times it. |
| 14 | `body` | Body | 0.35 | How much the bell colours the sound. |
| 15 | `ensemble` | Ensemble | 0 | A second reed, 2 to 16 cents off, wide in stereo. In mono the difference cancels and the middle stays. |

## Signal flow (32-frame sub-blocks)

1. **Once per 32 frames:** the rows glide (15 ms); then for each voice pitch, tone, drive, growl, bore length and gain are worked out and
   walk there evenly.
2. **Reed:** a saw with rounded corners (polyBLEP), less the same saw half a period on by the share of odd partials; two one-pole low
   passes at the tone; a lopsided soft clip `d / (1 + |d|)`; and what lies above about nine parts of the pitch is lifted when the tone is open.
3. **Air:** softened noise, louder towards the end of each period, and a burst at the start of the note.
4. **Bore:** a delay of half a period that turns the wave over, with a low pass whose own delay is counted, fed back by 0.30 to 0.86.
5. **Level:** the voice is divided by the root of its own power (12 ms for the first 70 ms of a note, then 120 ms), then multiplied by the
   gain of strike (18 dB over the range), press (4.5 dB), breath, level and a slope of about 2.5 dB an octave against high keys.
6. **Mix:** pan and side, DC filter at 12 Hz, the bell (three band passes, left and right), and `y / sqrt(1 + y^2)`.

The final output stays inside -1 to 1. Blocks are multiples of 32 frames.

## Factory sounds (`sounds.json`, 16, no recordings)

Reed Clarinet, Oboe Reed, Bassoon, Mellow Horn, Bright Trumpet, Soft Flugel, Cup Mute Buzz, Duduk,
Bagpipe Chanter, Breathy Flute, Shakuhachi Air, Glass Reed, Growl Tenor, Circular Drone,
Overblown Lead, Low Reed Choir. Values are in `sounds.json` (knob deltas only) and in the matching
table in `src/bellows_sounds.c`; `test/check_files.py` checks that they agree. `sound(name)` returns 0
for an unknown name and 1 for a known one, resetting voices and rows. The app also sends every knob as
`AGM_KNOB` after `sound`, so code holds no required defaults (the engine's defaults are only a
standalone-test convenience).

## Check result (31 Dec 2026)

`python modules/kit/check.py modules/atelier.syn.bellows`: 16 sounds, 0 problems, 0 warnings; one copy 199 KB; 1.8 % of one core of the
owner's PC with eight notes (not the iPad's number). Measured at middle C, spectral centres run from 314 Hz (Mellow Horn) to 1570 Hz (Cup
Mute Buzz), a hard strike is 11 to 14 dB louder than a soft one, and no two sounds are nearer than 4 dB.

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

## Moved by something else

A cable can swing a knob over its whole travel many times a second. While Bore, Bright or Reed moves, the follower that keeps a voice at one loudness is quick.
