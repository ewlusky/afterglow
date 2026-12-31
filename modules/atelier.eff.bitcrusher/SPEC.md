# atelier.eff.bitcrusher — Bitcrusher (module spec, version 4)

- **Kind:** effect (sound input -> sound output), family `dirt`.
- **Folder:** `modules/atelier.eff.bitcrusher/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The soft clip, the tone filter, the reduce law and the mix laws follow `EffectRack.cpp` from
  TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour). The quantizer, the dither, the
  clock (jitter, spread, smooth), the make-downs and the tone mapping are ours.

## What it does

Bitcrusher lowers bit depth and sample rate, with input drive, a tone low-pass and a dry/wet mix.
Drive, soft clip, dither and the bit quantizer run on a reduced clock, one for each side; the
result is held between ticks (or joined by lines), and the tone filter runs on it at the full
rate. `mix = 0` at level 1 copies input bit for bit while the clock and filter keep running.

## Parameters

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `drive` | 0 | Drive | `db` | 0..53 | lin | 0 | `gain = 10^(drive / 20)` (1 .. 446.7x) into the soft clip. The wet sound is turned down by `down = sqrt((25 + gain^2) / 26) / gain`: exactly 1 at 0 dB, 1/5.1 at the top. |
| `crush` | 1 | Crush | `norm` | 0..1 | lin | 0 | Bent, 14 bits .. 1.5: up to a quarter `bits = 14 - 26 * crush` (14 .. 7.5), above it `bits = 7.5 - 8 * (crush - 0.25)` (7.5 .. 1.5, 2 bits a quarter). `2^bits` steps between -1 and 1, so one step is `lsb = 2^(1 - bits)`. |
| `reduce` | 2 | Reduce | `norm` | 0..1 | lin | 0 | Ticks a frame `rate = reductionRate(reduce)`; `reduce <= 0` -> 1.0. `reductionRate` is the source's single-precision approximation: `bits = floatBits(reduce)`, `mantissa = float((bits & 0x7fffff) \| 0x3f000000)`, `log = bits / 8388608 - 124.22551727294922 - 1.4980303049087524*mantissa - 1.7258800268173218/(0.35208871960639954 + mantissa)`, `rate = 1 - 0.999 * fastPow2(0.1 * log)`; `fastPow2`: `f = e - trunc(e) + (e < 0)`, `v = 27.728023529052734/(4.842525482177734 - f) + (e + 121.27405548095703) - f*1.4901291131973267`, `bits = uint32(v * 8388608)`, read back as float. `rate` is 1 .. 0.001. |
| `tone` | 3 | Tone | `hz` | 200..15000 | log | 15000 | Bent: `travel = ln(tone / 200) / ln(75)` (0..1), `cutoff = 590 * (top / 590)^travel`, `top = min(15000, 1.42 * sr / (2*pi))` (10.8 kHz at 48,000). Then as before: `w = min(1.42, 2*pi*cutoff / sr)`, `c = min(1.261367, w*(0.94374872 + w*(0.06500696 + w*(-0.0909565 + w*(0.04596245 + w*(-0.02832556 + w*0.00691689))))))`. |
| `mix` | 4 | Mix | `norm` | 0..1 | lin | 1 | `halfPi = pi/2`; `leak = mixerGain(level)`; `dryGain = (mix == 1) ? 0 : panGain(halfPi*mix) * leak`; `wetGain = (mix == 0) ? 0 : panGain(halfPi*(1-mix)) * leak * down / sqrt(grown)` (see Loudness). `panGain(a) = 1 - a^2*(0.510187924 - 0.0425156616*a^2)`. |
| `level` | 5 | Level | `norm` | 0..1 | lin | 1 | The last gain, on dry and wet: `mixerGain(v)` is the source's 128-point table `t=i/127`, `p=(10^(-0.6*(1-t)) - 10^-0.6)/(1 - 10^-0.6)`, linearly interpolated at `v*127` (1 -> exactly 1, 0 -> 0). The trim script sets this row. |
| `dither` | 6 | Dither | `norm` | 0..1 | lin | 0 | Seeded noise before the steps, up to one step each way (the difference of two even draws). It reaches no further than `4 * env * gain`, `env` being the input's peak with a 20 ms fall, so it ends with the sound. |
| `smooth` | 7 | Smooth | `norm` | 0..1 | lin | 0 | From held steps (0) to lines between them (1). The line arrives one frame before the next tick, so with no reduction it does nothing. |
| `jitter` | 8 | Jitter | `norm` | 0..1 | lin | 0 | Each hold gets its own length: `gap = 1 + 0.9 * jitter * (1 - rate) * wander` ticks, `wander` a seeded value in -1..1 that moves 35 % of the way to a new draw at every tick. |
| `spread` | 9 | Spread | `norm` | 0..1 | lin | 0 | `hold = 1/rate - 1`; left ticks at `1 / (1 + hold * (1 + 0.1*spread))`, right at `1 / (1 + hold * (1 - 0.1*spread))`. At 0 both sides keep one clock. |

Jitter, spread and smooth work on the frames a step is held beyond its own, so they do nothing
while `reduce` is 0.

## Signal flow (per frame, each side)

1. `phase += rate`; if `phase >= gap`: `phase -= gap`, draw the next `gap`, and take a sample:
   ```
   limit   = 35/16 = 2.1875
   value   = clamp(input * gain, -limit, limit)
   square  = value*value / (limit*limit)
   value   = value * (1 + square * (-1 + square * (0.6 - square/7)))      soft clip, ends at +-1
   value  += dither * min(lsb, 4*env*gain) * (u1 - u2)                    u1, u2 in 0..1
   k       = floor(|value| / lsb + 0.9)
   prev    = held
   held    = k < 1 ? 0 : sign(value) * (k - 0.4) * lsb
   ```
   The steps are even to both sides and each answers with its own middle, so nothing is pushed to
   one side. What is nearer to zero than a tenth of a step stays zero, so silence stays silent.
2. `ramp = (phase + rate) / gap`; `y = held + (prev - held) * (1 - ramp) * smooth` while `ramp < 1`.
3. Tone, at the full rate: `low += c * band`; `band += c * (y - low - 0.67 * band)`; wet is `low`.
4. Output `finiteSample(dryGain*finite(input) + wetGain*low)`, guarded to ±15.999. At `mix = 0`,
   `level = 1`, finite input in range is copied bit for bit.

## Loudness

- **Drive** only gets dirtier: `down` (above) takes out what the clip adds on music at about
  -16 dB RMS (+10 dB at a quarter of the travel, +14 at the top, as measured).
- **Crush:** steps that are coarse beside the sound make it louder. With `r = lsb * down / 0.16`
  (one step over the sound's RMS at the quantizer), `grown = 1 + 0.25 * r^2 * (r + 2*dither^2) / (r + 2)`
  is the power it gains, and the wet sound is divided by `sqrt(grown)` (6.4 dB at full crush
  without drive). Both make-downs are static: right for music near that level, and a quiet input
  into full crush or full drive comes out louder than it went in.

## Smoothing, start and AGM_QUIET

- Every row glides with a 20 ms time constant in steps of 32 frames and then arrives exactly;
  drive and the dry and wet gains are ramped frame by frame between the steps. The laws are worked
  out again only in a step where a knob moved. Before the first render the knobs are taken as set.
- `AGM_QUIET`: the wet sound fades out over 8 ms (at most 640 frames), then the filters, holds,
  clocks, envelope and seeds are cleared, and it fades in again over the same time. The knobs keep
  gliding; they are not snapped any more.
- No allocation or lock on the audio thread; fixed state, the seeds are constants.

Notes:
- Defaults (`drive 0, crush 0, reduce 0, tone 15000, mix 1, level 1`, the new rows 0): 14 bits,
  no reduction, the filter at its top: near clean, not bit-transparent. Mix 0 is the exact pass.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing plus
  peak meter at 64.
- **Look:** dark green/charcoal with lime accent; own `art/face.svg` and `art/emblem.svg`. The four
  new knobs are on the panel page "Grain", not on the drawn face.
- `loadQ8 = 12` is a guess: the tone filter and the clocks now run every frame. Measure on the iPad.

## Face

A cat on a roof at night. Reduce makes the picture out of bigger and bigger blocks and Crush out of fewer and fewer colours, as they do with the sound, and
Mix brings the clear picture back. The windows of the town light up with what comes out, the lowest tones on the left. A finger on the picture sets Reduce
(across) and Crush (up). What `src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 to 88 | the picture in six sizes of blocks by four depths of colour (sizes run slower): how much of each is seen. They add up to 1, so at most four are |
| 89 to 97 | nine parts of the town: how brightly their windows burn |

The pictures were made for this module (drawn by a program; dials and frames modelled and rendered in Blender). Nothing in `src/face.h` is read by the sound:
the output of every sound is the same, sample for sample, as in version 2.

## Changes, 31 Dec 2026

- **Drive** no longer gets louder: a make-down follows it in the code.
- **Crush** goes from 14 bits to 1.5, but not evenly over the whole travel, as the task asked. The
  even law was tried first and the check measured it: its quarters changed the sound by -55, -36,
  -17 and -6 dB, and under -40 counts as dead. An even law from 14 bits can't do better, because
  10.9 bits on music is that quiet. So the first quarter now runs through the bits that are hardly
  heard (14 to 7.5) and the other three go evenly, 2 bits each. From those measurements the
  quarters should come to about -34, -22, -10 and -5 dB. The steps are now even to both sides
  (they used to push the sound down by 0.4 of a step), and their loudness is made up for.
- **Tone:** the filter now runs at the full rate, after the hold. It used to run on the reduced
  clock, where its cutoff fell with the rate (2,000 Hz became 34 Hz in "Radio Static"): that is
  where the body went. The knob's travel is bent to 590 Hz .. the filter's top, the same number of
  octaves in every quarter, so the bottom no longer silences the sound.
- **New rows:** `dither`, `smooth`, `jitter`, `spread`, on the panel page "Grain".
- **Sounds:** 14. The five old ones are set anew for the new crush law and keep their names; none
  sets `level` any more, which is left to the trim script. "Clean Crush", the first, now crushes
  (7 bits, a fifth of the rate) so that every knob has something to work on.
- `AGM_QUIET` fades instead of cutting; the wet sound starts with a tick on the first frame.
- **Loudness, as the check measured it** with the even crush law (the sounds have the same bit
  depths now): on the mix every sound is within 3 dB of the input. Quiet material comes out
  louder where it is clipped flat or stepped coarsely: "Burnt Speaker" +7.6 dB on pads and +5.0
  on drums, "Dust Haze" +5.4 on both. A make-down that only follows the knobs can't follow the
  input's level, so this is left as it is.
- The check ran the even crush law and passed all but crush's first quarter. The bent law and
  the sounds' new crush values are worked out from its numbers and have not been run, and nobody
  has listened yet.
