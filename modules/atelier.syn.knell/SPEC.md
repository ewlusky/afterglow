# atelier.syn.knell - Knell (module spec, version 2)

- **Kind:** sound (polyphonic MPE modal resonator instrument), family `keys`.
- **Folder:** `modules/atelier.syn.knell/` (`module.json`, `sounds.json`, `SPEC.md`, `src/module.c`
  plus `src/knell.h`, `src/knell.c`, `src/knell_sounds.c` included by `module.c`, the face's pictures
  in `art/`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29 Dec 2026. No third-party code, samples or
  presets. All 16 factory sounds are procedural knob settings in `sounds.json`; no recordings, no pack.
  C11, standard library only; `module.c` includes `agm.h` from the module kit on main.

## What it is

Knell is a 24-voice instrument of struck and bowed bodies (16 notes held, 8 more ringing out). Each note has sixteen ringing modes, a mallet whose hardness follows the strike, and a bow that catches and lets go once a period.

## Changes, 31 Dec 2026 (version 2)

Version 1 rang close to a sine: the upper modes were quiet, the strike changed only the level, and the bow was plain noise. Now:

- five bodies in the place of two: a tuned wooden bar, a steel tongue, a plate, a glass or bowl, and a bell with hum, prime, tierce, quint and nominal; Material walks from one to the next;
- a hard strike is a short one and wakes high modes, a soft one only the low ones; each hit lands in a slightly different place;
- the bow has a wave of its own; slide moves the brightness of what rings, press feeds and brightens it;
- two new rows, Mallet and Beating.

A voice that is stolen fades in 2 ms, `AGM_QUIET` fades in 6 ms. Row keys, ranges and sound names of version 1 stay; the sixteen sounds have new settings.

## Rows (`module.json`; key order permanent)

| index | key | name | default | effect |
|---:|---|---|---:|---|
| 0 | `material` | Material | 0 | 0 wood, 0.25 steel, 0.5 plate, 0.75 glass, 1 bell; between them the modes glide. |
| 1 | `damp` | Damp | 0.5 | Ring time of the lowest mode at middle C: `0.03 + 6 * (1 - damp)^3` s; low notes ring longer. |
| 2 | `tone` | Tone | 0.55 | Slope of the modes, about 1.6 powers of their ratio from end to end; also the tone of the bow. |
| 3 | `bow` | Bow | 0 | A bowed drive as long as the note is held. Press brings it out. |
| 4 | `noise` | Noise | 0.22 | The knock of the mallet, 6 to 20 ms; with the bow, its roughness. |
| 5 | `attack` | Attack | 0 | `0.0003 + 0.35 * attack^2` s. |
| 6 | `release` | Release | 0.25 | `0.03 + 2.5 * release^2` s, times `1.25 - 0.75 * lift`. |
| 7 | `vibrato` | Vibrato | 0.05 | Depth and, a little, speed. |
| 8 | `spread` | Spread | 0.3 | Partials left and right by turns; the lowest stays in the middle. |
| 9 | `drive` | Drive | 0.05 | A loose rivet: it buzzes on one side of the swing. |
| 10 | `glide` | Glide | 0.1 | Bend, press and slide follow the finger in `0.002 + 0.35 * glide^2` s. |
| 11 | `level` | Level | 0.72 | Loudness. |
| 12 | `mallet` | Mallet | 0.55 | Felt to steel: how high the hit reaches. |
| 13 | `beat` | Beating | 0.05 | Modes swell and fade slowly, each for itself, as pairs of close modes do. |

## Signal flow (32-frame sub-blocks)

1. **Once per 32 frames:** rows glide (15 ms); for each voice the pitch, the turn and decay of every mode, how loud it is left and right, and the bow's tone are worked out and walked to evenly.
2. **The hit** sets the sixteen modes at once: `where / (1 + (f / reach)^2)`, with `reach` from Mallet, strike and key. The whole is divided by its power, so that Mallet and Tone change the colour and not the loudness.
3. **Every frame:** each mode is an arrow that turns and shrinks; a little noise feeds them; the knock and the bow's saw (corners rounded, two low passes) are added.
4. **Mix:** Drive, envelope and gain, the DC filter at 12 Hz, and `y / sqrt(1 + y^2)`.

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

## Check result (31 Dec 2026)

`python modules/kit/check.py modules/atelier.syn.knell`: 16 sounds, 0 problems, 0 warnings; one copy 23 KB; about 5 % of one core of the owner's PC with eight notes (not the iPad's number). A hard strike is 1.3 to 5 times brighter than a soft one in all but three soft-malleted sounds, and no two sounds are nearer than 5 dB.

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

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Tone turned while a note rings keeps the loudness the note would have had if struck so.
