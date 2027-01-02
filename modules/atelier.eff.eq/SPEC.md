# atelier.eff.eq - EQ (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `tone`.
- **Folder:** `modules/atelier.eff.eq/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `EqualizerState` and `Biquad.h` from `EffectRack.cpp` /
  `Biquad.h` in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our fixes,
  re-expressed with real row units.

## What it does

EQ is a five-band stereo peaking equalizer. Each band is one peaking RBJ biquad, applied in
series band 1 to band 5 per channel; frequency, gain and Q are separate rows for each band.
With all gains at 0 dB and zero history the chain is an exact identity (bit for bit, including
signed zero). It has five presets, its own forest/teal face and a computed response curve view.

## Parameters (real units, band n = 1..5)

| key | index | name | unit | range | curve | default (n=1..5) | meaning |
|---|---|---|---|---|---|---|---|
| `bandN.freq` | 3*(n-1) | Bn Freq | `hz` | 20..15000 | log | 60.284668, 181.712059, 547.722558, 1650.963624, 4976.389692 | Center frequency. Source normalized value `norm = log(freq/20)/log(750)`; `frequency(norm) = 20*750^norm` Hz. Defaults are `20*750^(n/6)` (the source's `(band + 1)/6`). |
| `bandN.gain` | 3*(n-1)+1 | Bn Gain | `db` | -24..24 | lin | 0 | Peaking gain in dB; source normalized `gain = db/24`. Bipolar: -24 cuts, 0 is flat, +24 boosts. |
| `bandN.q` | 3*(n-1)+2 | Bn Q | `ratio` | 0.1..10 | log | 2.08 | Quality factor; source `Q = 0.1 + 9.9*qnorm` (default qnorm 0.2 gives 2.08). |

All five bands are peaking; the source preset format keeps a type token but uses a peak for all
its settings. `gain` is bipolar and must not be clamped to 0..1 (the row is already -24..+24 dB).

## Filter and audio path

For each band: `w = 2*pi*min(freq/sr, 0.45)`, `boundedQ = max(0.1, Q)`,
`gain = (gainDb == 0) ? 1 : 10^(gainDb/40)`, `alpha = sin(w) / (2*boundedQ)`, `cosine = cos(w)`:

```
b0 = 1 + alpha*gain      b1 = -2*cosine      b2 = 1 - alpha*gain
a0 = 1 + alpha/gain      a1 = -2*cosine      a2 = 1 - alpha/gain
```

All coefficients are divided by `a0`. Direct-form II transposed per channel (`Biquad::process`):
`out = b0*in + z1`; `z1 = clean(b1*in - a1*out + z2)`; `z2 = clean(b2*in - a2*out)`; `clean`
maps denormal-range, NaN and infinity to 0 (`|x| >= 1e-30` and finite, else 0).

Per channel per frame:

```
out = finiteValue(input)
for band = 1..5: out = band(out, history[ch][band])
return limit(finiteSample(out))
```

- `finiteValue` maps NaN/Inf to 0. `limit` guards the output to ±15.999 (module addition; source
  returns `finiteSample`).
- Flat identity: at all gains 0 dB, `b0 = a0 = 1+alpha`, `b1 = a1`, `b2 = a2`; after normalization
  `b0 = 1` and `b1 = a1`, `b2 = a2` exactly, so zero history gives bit-exact pass-through. The
  flat path preserves the sign of zero (`-0.0` stays `-0.0`).
- Module additions: 20 ms row smoothing per 32-frame block (snap on open, before the first render
  and on `AGM_QUIET`) computes target biquads and the response curve while rows settle. Within
  each 32-frame block the five active biquad coefficients glide linearly per sample from the
  previous coefficients to the new target (then become the active set). The source has no
  smoothing and recomputes immediately; the per-sample coefficient glide avoids knob zipper and
  the discrete coefficient-step edges that the plain-sine check caught on `band5.gain` (edge
  0.0387 on Smile and 0.0280 on Air Lift before the glide, gone after). A jump from 0 dB to
  +24 dB at a band center measured a bend of 0.0003 and settled to 1.584 on a 0.1 sine (expected
  1.585).
- `AGM_QUIET` clears all 5 biquad histories per channel, snaps rows and rebuilds; output is
  silent immediately. No allocation, lock or system call in `render`; all state is in the copy.
- **View:** `io->view` shows the computed magnitude response of the five bands sampled at 64
  log-spaced frequencies from 20 to 15000 Hz: clamp dB to -24..+24 and map to
  `0.5 + dB/48`; other entries are 0. Flat shows a straight 0.5 line.
- **Look:** deep forest/teal with mint accents, dot knobs, mono letters; own `art/face.svg` and
  `art/emblem.svg`. Face is 1000 by 620 with five band columns (frequency, gain, Q). Panel has one
  page with five sections (Low, Low-Mid, Mid, High-Mid, High). Lightpad field drives
  `band1.gain` across and `band5.gain` up. `main` marks the five gain rows.
- Declared `loadQ8 = 16` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Face

An organ with five small ghosts on its thirty-two pipes, from low tones to high. Every ghost is a band: where it sits is its pitch, and the pipes rise
or sink under it as far as its gain. The light in a pipe is how loud that pitch is in what comes out, and a pipe that is nearly full lets off steam.
Under the pipes lies how far each ghost reaches, and its fan is opened or closed for that. The module draws all of it itself (`src/drawn.h`, with the
pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

In `io->view`, 0 to 63 are the curve, and `src/face.h` writes 64 to 95: how loud each of the 32 pipes is in what comes out.

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Tests and local probe (30 Dec 2026)

Local C probe built with MSVC (`cl /O2`) against `module.c`:

- `sizeof(eq_state)` = 2040 bytes; kit reports one copy 2.0 KB.
- Defaults: frequencies 60.2847, 181.7121, 547.7225, 1650.9636, 4976.3896 Hz; Q 2.0800.
- Frequency angles: 20 Hz -> 0.002617994; 547.722558 Hz -> 0.071696715, matching source
  `20*750^0.5`; 15000 Hz -> 1.963495408.
- Flat identity: 4096 random frames bit-exact (exact=1), including ±15.999, +0.0, -0.0, 1e-38
  and -1e-42; output finite. Flat curve min=max=0.5000.
- Gain +6 dB at 1000 Hz Q 2.08: measured RMS ratio 6.000 dB; curve peak 0.6237 at grid index 37
  (976.2 Hz, nearest point to 1000 Hz). Gain -24 dB: measured -24.000 dB. Gain 99 dB clamps to
  +24 dB: measured 24.000 dB.
- Q 10, +12 dB at 1000 Hz measured at 1500 Hz: 0.224 dB (narrow, as expected).
- Five-band curve (bands +3, -3, +3, -6, +4 dB at 100, 250, 1000, 3000, 8000 Hz): range
  0.3828..0.5786, all within 0..1.
- Extreme: all bands +24 dB, ±4.0 sine input plus NaN/Inf samples -> finite, peak 15.9990
  (limit 15.999). After `AGM_QUIET`, 1000 frames peak 0.000000.
- Smoothing jump: band 1 0 -> +24 dB at 110 Hz Q 2.08 on a 110 Hz 0.1 sine, bend 0.0003, final
  peak 1.584 (expected 1.585).

## Common test result (module kit on main `cdbe146`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.eq` with Python 3.13 + `ziglang` 0.17.1:

```
== atelier.eff.eq
      one copy: 2.0 KB
      load: 0.41 % of one core of THIS computer with eight notes, in "Smile" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Timing noise between runs varied 0.38 to 0.41 % and named a different sound each time (loadQ8 1-2
here). `test/check_files.py`: 5 sounds, 0 problem(s).

Also run against the stronger kit on PR #249 (`claude/kit-sine`, commit 751481e, 30 Dec 2026),
which plays a plain sine through every effect and warns on loud starts, lean or knob/tempo edges:

```
== atelier.eff.eq
      one copy: 2.0 KB
      load: 0.38 % of one core of THIS computer with eight notes, in "Smile" (loadQ8 1 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Before the per-sample coefficient glide, that kit flagged `band5.gain` on Smile (edge 0.0387) and
Air Lift (edge 0.0280); after it, no warnings.
