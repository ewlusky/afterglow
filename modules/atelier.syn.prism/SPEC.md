# atelier.syn.prism - Prism (module spec, version 3)

- **Kind:** sound (polyphonic MPE additive/formant spectral instrument), family `pad`.
- **Folder:** `modules/atelier.syn.prism/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/prism.h`, `src/prism.c`, `src/prism_sounds.c`, `src/face.h` included by `module.c`, `art/`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, no pack.
  C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Prism is a 24-voice choir of partials (16 notes held, 8 more ringing out). Each note is up to 32 sine waves, shaped by a mouth of four resonances that Formant and slide open and close.

## Changes, 31 Dec 2026 (version 2)

Version 1 had twelve partials and a gentle bump for a mouth. Now:

- 32 partials a note, none above 16 kHz;
- real vowels, oo, oh, ah, eh and ee, up to 27 dB deep;
- strike and press bring in the upper partials; slide opens the mouth;
- every partial drifts for itself, left and right apart, and Shimmer brings them forward one after another;
- the breath goes through the same mouth;
- three new rows: Focus, Hollow and Decay.

Tilt has changed its direction: up is brighter, as the names of the sounds always meant. A voice that is stolen fades in 2 ms, `AGM_QUIET` fades in 6 ms. Row keys, ranges and sound names of version 1 stay; the sixteen sounds have new settings.

## Rows (`module.json`; key order permanent)

| index | key | name | default | effect |
|---:|---|---|---:|---|
| 0 | `stretch` | Stretch | 0.5 | 0 harmonic, 1 glass and bells: partial n sounds at `n^(1 + 0.36 * stretch^2)`. |
| 1 | `formant` | Formant | 0.78 | oo, oh, ah, eh, ee. Slide adds up to 0.38 either way. |
| 2 | `tilt` | Tilt | 0.74 | Slope of the partials: up is brighter. |
| 3 | `air` | Air | 0.16 | Breath through the mouth. |
| 4 | `shimmer` | Shimmer | 0.45 | How far the partials drift, and a slow wave that lifts one after another. |
| 5 | `attack` | Attack | 0.22 | `0.002 + 0.80 * attack^2` s. |
| 6 | `release` | Release | 0.55 | `0.04 + 3 * release^2` s, times `1.25 - 0.75 * lift`. |
| 7 | `vibrato` | Vibrato | 0.12 | Depth and, a little, speed. |
| 8 | `spread` | Spread | 0.65 | Partials left and right by turns; the lowest stays in the middle. |
| 9 | `drive` | Drive | 0 | Warm, slightly lopsided saturation of the whole voice; the loudness is held. |
| 10 | `glide` | Glide | 0.18 | Bend, press and slide follow the finger in `0.002 + 0.35 * glide^2` s. |
| 11 | `level` | Level | 0.7 | Loudness. |
| 12 | `focus` | Focus | 0.45 | Depth of the vowel, 0 to 27 dB. |
| 13 | `odd` | Hollow | 0.55 | Takes the even partials away, as in a closed pipe. |
| 14 | `decay` | Decay | 0.1 | 0 the note holds, 0.5 and more it dies away, high partials first. |

## Signal flow (32-frame sub-blocks)

1. **Once per 32 frames:** rows glide (15 ms); for each voice the place and strength of every partial are worked out: slope, hollow, the mouth's gain at that frequency, the drift; they are divided by their power, so that the vowel changes the colour and not the loudness.
2. **Every frame:** 32 arrows turn and are added up, four at a time; noise runs through four resonators at the mouth's frequencies.
3. **Mix:** Drive, envelope and gain, the DC filter at 12 Hz, and `y / sqrt(1 + y^2)`.

## Factory sounds (`sounds.json`, 16, no recordings)

Glass Choir, Vowel Pad, Crystal Bell, Mouth Harp, Neon Choir, Hollow Flute, Prism Organ, Formant
Lead, Air Choir, Spectra Pad, Wire Choir, Mellow Vox, Bright Vox, Shimmer Drone, Frozen Vowel, Prism
Bass. Values are in `sounds.json` (knob deltas only) and the matching table in `src/prism_sounds.c`;
`test/check_files.py` checks agreement. `sound(name)` returns 0 for unknown names and 1 for known
names, resetting voices and rows.

## Check result (31 Dec 2026)

`python modules/kit/check.py modules/atelier.syn.prism`: 16 sounds, 0 problems, 0 warnings; one copy 42 KB; about 3.7 % of one core of the owner's PC with eight notes (not the iPad's number). No two sounds are nearer than 4 dB.

## Look (version 3)

Forty-eight crystals stand round a mouth of dark metal. Each crystal is a sixth of an octave, from 55 Hz at the lower left to 14 kHz at the
lower right, and lights as loud as the partials sound there. So the picture is the sound: Stretch moves the lit crystals apart, Hollow puts
out every second one, Tilt lights the high side, Shimmer makes them come and go.

- **The mouth** is Formant. Thirteen shapes lead from oo to ee, and it follows slide and press as the sound does. The light in it is the loudness.
- **The seven glass stops** below are Stretch, Tilt, Air, Shimmer, Hollow, Drive and Level: the higher a stop stands, the more. The crown is
  a second, larger handle for Stretch.
- **Everything else** is on the panel's pages, as before.

What `src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64) of `scope.h`:

| view | what |
|---|---|
| 65 to 112 | the crystals |
| 113 to 125 | the mouth's shapes: the one it has is 1, the next as far as it has gone there |
| 126 | the breath |
| 127 | the light in the mouth |

The pictures were modelled and rendered for this module (Blender). The light of each crystal is a render of its own, with only that crystal lit,
so it falls on its neighbours as it would. Nothing in `face.h` is read by the sound: the output is the same to the last bit as in version 2.

## Open items

- No listening test yet; tuning is from the model. Partial weights/ratios may need revision after
  Evan hears it. No audio comparison against TROPIC/SOLO/TRIO.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app; names may
  change. Re-run the kit check after kit updates.
- No `save`/`restore` (0): sound and knobs are stored by the platform; no non-knob state in v1. No
  control outputs or pack (16 procedural sounds only); Lightpad lights are zero in v1.
