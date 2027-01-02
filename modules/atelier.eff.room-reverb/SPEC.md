# atelier.eff.room-reverb — Room Reverb (clean-room module, version 2)

- **Kind:** effect (whole-mix or per-seat target).
- **Descriptor:** `module.json` (9 rows).
- **Provenance:** Paladin's own clean-room design, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main. The
  comb and allpass shapes follow the documented room-reverb semantics of the TROPIC effect rack
  (Solstice MIT, Copyright (c) 2026 Ahmed Sabbour, with our fixes), re-expressed with real row
  units; the wet-energy law, the damping map, motion, duck, freeze and the level trim are our own.

## What it does

Room Reverb is a compact stereo room. The dry signal passes untouched; a pre-delayed, low-cut mono
send feeds eight damped combs per side, then four allpasses per side, then a mid/side pass. The
comb read places drift slowly through a cubic (Hermite) hand, which takes the metallic ring off
drums. The wet comes back as `level * (dry_gain * dry + wet_gain * duck_gain * wet)`, and its
energy is held to one value across size and damping, so mix means the same everywhere. Mix 0 with
level at 0 dB copies the input bit for bit while the wet path keeps running.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `delay` | 0 | Pre-delay | `ms` | 0..100 | lin | 15 | read place `1 + floor(clamp(delay/1000, 0, 0.1) * sr)`, clamped to ring capacity; a new place fades in over 20 ms, one move at a time. |
| `size` | 1 | Size | `norm` | 0..1 | lin | 0.1 | comb feedback `0.7 + 0.28*size` (0.70..0.98): the tail fades in roughly 1 s to 12 s. |
| `damping` | 2 | Damping | `norm` | 0..1 | lin | 0.7 | loop low-pass cutoff `14000 * (900/14000)^damping` Hz: 14 kHz down to 900 Hz, log in the knob, each quarter about an octave. The one-pole coefficient comes from the half-power law at the copy's rate. |
| `mix` | 3 | Mix | `norm` | 0..1 | lin | 0.25 | wet `3.646 * mix / sqrt(E)`; dry 1 up to 0.5, then `2*(1-mix)` down to 0 at 1. |
| `low` | 4 | Low Cut | `hz` | 20..600 | log | 20 | one-pole highpass on the mono send; 20 Hz is off for all practical purposes. |
| `motion` | 5 | Motion | `norm` | 0..1 | lin | 0.2 | the comb read places drift by up to `0.7 ms * motion`, each comb at its own slow rate (0.05..0.16 Hz) and reach (0.5..1 of the full swing), read with Hermite; 0 is still. |
| `duck` | 6 | Duck | `norm` | 0..1 | lin | 0 | the wet steps back by up to `15 dB * duck` while the input is loud: envelope up in 10 ms, back in 300 ms, full dip once peaks pass 0.25. |
| `freeze` | 7 | Freeze | `bool` | 0..1 | lin | 0 | the send fades out, the loop gain goes to 0.985 and the loop filter opens: the tail hangs as it rang, takes no new input, and is silent within about 17 s. Ramps with the rows. |
| `level` | 8 | Level | `db` | -24..12 | lin | 0 | the last gain on the whole output, `10^(db/20)`, exactly 1 at 0 dB. |

## Network (stereo, sample rate `sr`)

- Pre-delay rings as in version 1: capacity `1 + floor(0.1*sr)` fixed at open, 20 ms fades between
  read places, one move at a time, history never cleared by a move.
- Send: `s = preL + preR`; low cut `hp += k*(s - hp)` with `k = 1 - exp(-2*pi*low/sr)`;
  `combIn = (s - hp) * 0.015 * (1 - freeze)`, the freeze share ramped per sample between
  32-frame chunk values.
- Combs, 8 per side (`comb_bases = 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617` at 44.1 kHz,
  right +23 samples): each ring holds `cap = len + 144` frames, the write point cycles the whole
  ring, and the read is `len + o` frames back through a 4-point Hermite hand, so the drift only
  reaches deeper into history — the loop is never shorter than `len` minus the drift's reach and
  the hand never nears the write point; `o = 0` is the plain comb of version 1;
  loop `last = a*last + (1-a)*out`; store `finiteSample(in + fb*last)`; advance.
  - `fb = 0.7 + 0.28*size`, blended to 0.985 by the freeze share.
  - `a` from the damping cutoff, times `(1 - freeze)`: a frozen loop filter is open, so every
    frequency decays at 0.985 a round and the held tail keeps its spectrum.
- Allpasses, 4 per side (`556, 441, 341, 225`, right +23), gain 0.5: unchanged from version 1.
- Mid/side step (identity as written), then
  `out = level * (dry_gain * dry + wet_gain * duck_gain * wet)`, finite-flushed and guarded to
  ±15.999.
- **Wet energy, held flat.** One comb round is worth, in mean energy,
  `E = 1 + g^2*(1-a)^2 / sqrt((1-a)^2*(1-g^2) * ((1+a)^2 - g^2*(1-a)^2))`
  with loop gain `g` and filter `a`; with no damping this is the plain comb `1/(1-g^2)`. The wet
  gain is `3.646 * mix / sqrt(E)`, so the wet energy is `(3.646*mix)^2 * 8 * sendEnergy` at every
  size and damping. `3.646 = 3*sqrt(1.4767)`, which keeps version 1's default wet level.
- **Duck.** Envelope on `0.5*(|L|+|R|)` of the input, up in 10 ms, back in 300 ms; per chunk the
  wet gain target is `10^(-15*duck*env/20)` with `env` full at a 0.25 peak, ramped per sample.
- **Motion.** Eight slow sines, one per comb pair (shared left and right, so the image stays
  still), advanced once per 32-frame chunk and read per sample as a straight ramp; the offsets
  swing at most 0.7 ms either side of the nominal length (134 samples at 192 kHz, always clamped
  inside the 144 frames of spare ring), read with Hermite; 0 is still.
- Parameter changes keep version 1's 20 ms row smoothing per 32-frame sub-block; the freeze share,
  the duck gain and the drift offsets ramp per sample between chunk values, so nothing clicks.
- `AGM_QUIET` clears pre-delay rings, whole comb rings (all `cap` frames, so a drifting read
  cannot bring back what the quiet cleared) and `last` state, allpass lines, the low-cut and
  duck states and the drift offsets, and snaps the rows.
- No allocation or lock on the audio thread after construction; all state lives in the copy.

## Face

A room in a paper theatre. Its walls stand one behind the other, and the armchair at the far end is as far away as the room is big (Size: drag it).
Behind each wall is a light that glows when the sound gets there, and what one plays flies out as paper birds of light, touches the far wall and comes
back. The carpet soaks up the high tones (Damping), the window freezes the room over (Freeze: tap), a mobile swings as the room moves (Motion). On the
ledge: a cuckoo that calls so late (Pre-delay), a bear that hides with the low tones (Low cut), a mouse that ducks while one plays (Step back), a
lantern (Mix) and books (Level). The module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

What `src/face.h` writes into `io->view` for it, after the wave (0 to 63) and the loudness (64), levels as (dB + 60) / 72:

| view | what |
|---|---|
| 70 to 90 | six lights, the nearest wall first, for each of six sizes of the room |
| 128 | the level going in |

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Tests to write / notes

- Comb lengths at 48 kHz: `floor(48000 * base / 44100)` (+23 spread right), each ring
  `len + 144` frames (the drift's reach: 0.7 ms is 134 frames at 192 kHz, plus the hand); the
  length clamp leaves that much of `RV_MAX_COMB`; allpass lengths same rule; pre-delay
  1..4801 frames at 48 kHz. As version 1 apart from the ring room.
- Size quarters: feedback 0.77, 0.84, 0.91, 0.98 — the tail fades in roughly 0.8, 1.5, 3, 12 s
  (longest comb, 44.1 kHz).
- Damping quarters: 14 kHz, 7 kHz, 3.5 kHz, 1.8 kHz, 900 Hz.
- Freeze: loop gain 0.985 a round; at 44.1 kHz the longest comb (1617) is silent in about 17 s,
  within the contract's 30 s.
- `mix = 0` with `level` at 0 dB is exact dry; `AGM_QUIET` + NaN/Inf input stays finite; reset
  clears tails; `level` at 0 dB multiplies by exactly 1.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing
  plus a peak meter at 64. **Look:** deep plum/copper palette, own `art/face.svg` and
  `art/emblem.svg`.
- Declared `loadQ8 = 18`: version 2's kit run measured 2.27 % of one core (loadQ8 6) in
  "Drum Room Punch" with eight notes, and three times that is the contract's fair guess. The
  Hermite reads, the send filter and the envelope are what lifted version 1's 0.62 %.

## Changes, 31 Dec 2026

- The wet no longer grows with size: its energy is held to one value over the whole size range
  (and over damping too), so mix means the same everywhere and the big halls — Cathedral was
  8 dB over its input, Stone Hall 3 — no longer push above what comes in.
- Damping did almost nothing; it now runs the loop low-pass from 14 kHz down to 900 Hz, and the
  sounds were set anew so each keeps its character: Stone Hall stays stone-bright, Dark Chamber
  is now properly dark, Small Room keeps its bright small-room voice.
- Mix keeps the dry whole below half and fades it to nothing at 1; below half the reverb is added
  on top, as before.
- New rows at the end: Low Cut (20..600 Hz on what goes into the reverb), Motion (a slow small
  drift of the comb read places through a Hermite hand, which takes the metallic ring away),
  Duck (the reverb steps back by up to 15 dB while the input is loud, 10 ms down, 300 ms back),
  Freeze (holds the tail that rings now, takes no new input, and fades to nothing by itself) and
  Level (the last gain).
- The sounds grew from five to thirteen; the tags say where each suits a live set.
- Version 2. The common test result below is version 1's; the new run comes after this change.

## Changes, 31 Dec 2026 (version 3)

- The drift read was inside out, and that one bug was behind every failure of version 2's run.
  The comb read went to `head + o`, which reads `len - o` frames back only while `o` is
  positive; whenever the drift swung negative it read a few frames behind the write point
  instead, and near zero the Hermite hand reached across the write point. So every comb spent
  part of each drift cycle as a loop a few frames long, ringing at gains up to `1/(1-g)`. That
  was the tinny ring, the halls that towered over the input (Stone Hall +14.7, Cathedral
  +37.8, Vanishing Hall +37.0 dB against what came in), the one-sided lean, the motion
  crackle that hit the output limiter, and the freeze clicks, which were those short loops
  changing gain in a millisecond.
- Each comb ring now holds its loop length plus 144 frames, and the read reaches `len + o`
  frames back: the drift only goes deeper into history, never shorter, and the hand never
  nears the write point. A drifting comb is the same comb with a wobbling length. The motion
  scale is clamped inside that spare room, and the length clamp in `open` now leaves room for
  it in `RV_MAX_COMB`.
- `AGM_QUIET` clears the whole ring, not just the loop length, so a drifting read cannot bring
  back what the quiet cleared.
- The sounds, rows and defaults stand as version 2 set them: with the loop whole, the damping
  map and the wet-energy law do what they say, and each sound keeps the character it was given.
- Declared load is 18 now (three times the 6 that version 2's run measured), not the ceiling
  cap. Version 3.

## Common test result (module kit on main `ffa5d5b`, 30 Dec 2026 — version 1)

Run `python modules/kit/check.py modules/atelier.eff.room-reverb` with Python 3.13 + `ziglang`
0.17.1:

```
== atelier.eff.room-reverb
      one copy: 682.6 KB
      load: 0.62 % of one core of THIS computer with eight notes, in "Tight Booth" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (20 ms row
smoothing) and effect, rough handling at 44.1/48/96 kHz and hidden includes. Local probe: default
impulse with mix 1 first returns at 1935 and 1960 frames after the dry impulse (pre-delay 721
frames); `mix = 0` copies finite input bit for bit; `AGM_QUIET` + NaN/Inf input stays finite.
Local load is about 0.62 % of one core (not the iPad); `loadQ8 = 38` is a provisional guess.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Mix and Level walk frame by frame.
