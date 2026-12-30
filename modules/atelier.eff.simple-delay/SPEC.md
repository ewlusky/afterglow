# atelier.eff.simple-delay - Simple Delay (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `echo`.
- **Folder:** `modules/atelier.eff.simple-delay/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `EffectRack.cpp` (`DelayState` for `SimpleDelay`, `DelayLine`,
  `delayBeats`) from TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes, re-expressed with real row units.

## What it does

Simple Delay is a stereo echo effect: each side reads its own delay line, adds feedback into the
line and adds the wet signal to the dry input (dry is always 1.0). Delay time is free (0..2 s)
or tempo-synced to the song's tempo; a `link` switch lets both sides share the right-side length,
feedback and wet level instead of using independent left/right controls.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `lengthL` | 0 | Length L | `ms` | 0..2000 | lin | 500 | Left delay length when unlinked. `raw = length / 2000`; unsynced seconds `= 2*raw`; synced seconds `= delayBeats(raw)*60/bpm`. |
| `feedbackL` | 1 | Feedback L | `norm` | 0..1 | lin | 0.1 | Left feedback when unlinked; `unit(v)`, 1 is unity feedback. |
| `wetL` | 2 | Wet L | `norm` | 0..1 | lin | 0.6 | Left wet level when unlinked, added to dry. |
| `lengthR` | 3 | Length R | `ms` | 0..2000 | lin | 500 | Right delay length, and the length both sides use when linked. |
| `feedbackR` | 4 | Feedback R | `norm` | 0..1 | lin | 0.1 | Right feedback, and both sides when linked. |
| `wetR` | 5 | Wet R | `norm` | 0..1 | lin | 0.6 | Right wet level, and both sides when linked. |
| `sync` | 6 | Sync | `bool` | 0..1 | lin | 0 | 0: free time `2*raw` s. 1: tempo sync via `delayBeats(raw)*60/bpm`. |
| `link` | 7 | Link | `bool` | 0..1 | lin | 1 | 1: both sides use the right-side length, feedback and wet. 0: each side uses its own left/right rows. |

In synced mode the length rows keep their ms display; `raw = length_ms / 2000` selects the beat
grid below. The effective side for channel `ch` (0 left, 1 right) is `eff = link ? 1 : ch`.

## Delay time and line

- `delayBeats(raw)`: `step = nearbyint(28*raw)`; if `step == 0` return 0; `stop = 28 - step`;
  `third = {1.0, 4/3, 3/2}`; return `16 * 2^(-ceil(stop/3)) * third[(3 - stop % 3) % 3]` beats.
  At 120 bpm, `raw = 1` gives 16 beats = 8 s; `raw = 0.5` gives 2/3 beat = 1/3 s.
- `seconds = sync ? delayBeats(raw) * 60 / bpm : 2 * raw`.
- Target delay frames per channel: `target = 1.0 + sr * seconds` (minimum 1 frame).
- Tempo: `AGM_TEMPO` v is clamped to at least 30 bpm (120 if non-finite or not positive). In free
  mode tempo changes do not affect the target.
- Stereo ring capacity: `ceil(sr * 32 s) + 3` frames, capped at 12,288,003 frames (32 s is 16
  beats at the 30 bpm minimum). The float ring `[frames][2]` lives in the same copy right after
  the header. At 48 kHz that is 1,536,003 frames; one copy is 12,301,216 bytes (12001.2 KB). At
  96 kHz one copy is about 24 MB, under the 32 MB copy limit.
- `read(channel, frames)`: clamp `frames` to `[1, size-2]`; `offset = floor(frames)`;
  `fraction = frames - offset`; `index = (head - offset) mod size`; `next = (index - 1) mod size`;
  `a = ring[index][channel]` if `offset <= valid` else 0; `b = ring[next][channel]` if
  `offset < valid` else 0; return `a + fraction*(b - a)` (linear interpolation, unwritten history
  reads 0).
- `write(l, r)`: store `finiteSample(l)`, `finiteSample(r)` at `head`, advance `head` (wrap),
  increment `valid` up to `size`.

## Per-frame processing

Given effective side rows (`feedback[ch]`, `wet[ch]` from side `eff`):

```
in[ch]      = finiteValue(input[ch])
delayed[ch] = line.read(ch, target[ch])
line.write(in[0] + feedback[0]*delayed[0], in[1] + feedback[1]*delayed[1])
out[ch]     = limit(finiteSample(in[ch] + wet[ch]*delayed[ch]))
```

- Dry is always 1.0; there is no dry/wet crossfade, wet is added. With `wet = 0`, finite input
  within ±15.999 is copied to the last bit; values outside are clamped to ±15.999.
- Source note: `DelayState` realizes independent sides only with its legacy stereo flag on; this
  module defines `link = 0` as independent left/right sides (the module format's own intent).
- Module additions: a 20 ms row smoothing per 32-frame block (snap before the first render, and
  on `AGM_QUIET`), with `sync` and `link` read as their smoothed value reaching 0.5. Length changes
  therefore glide slightly instead of jumping the read tap as the source's per-frame `tap = target`
  does. `AGM_QUIET` also resets `head` and `valid`, which clears the line immediately. Output is
  finite and guarded to ±15.999. No allocation, lock or system call in `render`; all state is in
  the copy.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing
  plus a peak meter at 64.
- **Look:** charcoal amber with cream accents; own `art/face.svg` and `art/emblem.svg`.
- Declared `loadQ8 = 8` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Tests and local probe (30 Dec 2026)

Local C probe built with MSVC (`cl /O2`) against `module.c`:

- `size(48000)` = 12,301,216 bytes (12001.2 KB); cap 1,536,003 frames. Defaults target = 24001
  frames (500 ms + 1).
- Sync: bpm 120, raw 1 -> target 384001 (8 s); bpm 30, raw 1 -> 1,536,001 (32 s, cap-2); bpm 120,
  raw 0.5 -> 16001.
- Link: `link = 1`, L 1000 ms / R 250 ms -> both targets 12001; `link = 0` -> left 48001, right
  12001.
- Impulse, 10 ms (target 481), feedback 0.5, wet 1: dry at frame 0 = 1.0; echoes at 481 = 1.0,
  962 = 0.5, 1443 = 0.25, 1924 = 0.125.
- Fractional target at 44100 Hz, length 123.456 ms: target 5445.409657; wet impulse splits
  0.590343 at frame 5445 and 0.409657 at frame 5446 (wet sum 1.0; dry at frame 0).
- `wet = 0`: 2000 frames bit-exact; NaN/Inf input -> 0; ±20 input -> ±15.999.
- `AGM_QUIET` mid-tail: pre-quiet output 0.5 dry, echoes 0.4 at 481 and 0.32 at 962; after quiet,
  1000 frames peak = 0.000000.
- Extreme: 10 ms, feedback 1, wet 1, ±4.0 sine input -> finite, peak clamped 15.999.

## Common test result (module kit on main `cdbe146`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.simple-delay` with Python 3.13 +
`ziglang` 0.17.1:

```
== atelier.eff.simple-delay
      one copy: 12001.2 KB
      load: 0.33 % of one core of THIS computer with eight notes, in "Long Sync Tail" (loadQ8 1 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

A rerun on the same commit reported `load: 0.30 % ... in "Short Slap" (loadQ8 1 here)`, timing
noise between runs. `test/check_files.py`: 5 sounds, 0 problem(s). The one-copy figure is the reserve for the longest
synced delay (32 s at 30 bpm) at 48 kHz; 96 kHz is about 24 MB, still under the 32 MB copy limit.
A smaller reserve would clip valid sync times unless the tempo floor or beat grid changed.
