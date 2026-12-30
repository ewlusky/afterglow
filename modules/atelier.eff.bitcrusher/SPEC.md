# atelier.eff.bitcrusher — Bitcrusher (module spec, version 1)

- **Kind:** effect (sound input -> sound output), family `dirt`.
- **Folder:** `modules/atelier.eff.bitcrusher/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  Equations follow the documented bitcrusher semantics of the TROPIC effect rack (Solstice MIT,
  Copyright (c) 2026 Ahmed Sabbour, with our fixes), re-expressed with real row units.

## What it does

Bitcrusher lowers bit depth and sample rate, with input drive, a tone band-pass and a dry/wet mix.
The drive ramp, soft clip, bit quantizer and tone filter run on a reduced clock; the tone filter
output is held between ticks (sample-and-hold). `mix = 0` at level 1 copies input bit for bit while
the clock and filter state keep running.

## Parameters (real units where useful)

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `drive` | 0 | Drive | `db` | 0..53 | lin | 0 | `driveTarget = 10^(2.65 * (drive / 53))` = `10^(drive / 20)` (1 .. 446.7x). Starts at `initialDrive = 21.1348904` and ramps to target over `driveTicks = max(1, int(0.005 * sr))` reduced-clock ticks; live knob moves jump to the target. |
| `crush` | 1 | Crush | `norm` | 0..1 | lin | 0 | `resolution = 2^(16 - 15.9 * crush)` (65536 .. 2^0.1 ~= 1.0718). |
| `reduce` | 2 | Reduce | `norm` | 0..1 | lin | 0 | Sample-rate/phase rate `r = reductionRate(reduce)`; `reduce <= 0` -> 1.0. `reductionRate` is the source's single-precision approximation: `bits = floatBits(reduce)`, `mantissa = float((bits & 0x7fffff) \| 0x3f000000)`, `log = bits / 8388608 - 124.22551727294922 - 1.4980303049087524*mantissa - 1.7258800268173218/(0.35208871960639954 + mantissa)`, `r = 1 - 0.999 * fastPow2(0.1 * log)`; `fastPow2`: `f = e - trunc(e) + (e < 0)`, `v = 27.728023529052734/(4.842525482177734 - f) + (e + 121.27405548095703) - f*1.4901291131973267`, `bits = uint32(v * 8388608)`, read back as float. `r` is 1 .. 0.001. |
| `tone` | 3 | Tone | `hz` | 200..15000 | log | 15000 | `w = min(1.42, 2*pi*tone / sr)`, `c = min(1.261367, w*(0.94374872 + w*(0.06500696 + w*(-0.0909565 + w*(0.04596245 + w*(-0.02832556 + w*0.00691689))))))`. |
| `mix` | 4 | Mix | `norm` | 0..1 | lin | 1 | `halfPi = pi/2`; `leak = mixerGain(level)` where `mixerGain(v)` is the source's 128-point table `t=i/127`, `p=(10^(-0.6*(1-t)) - 10^-0.6)/(1 - 10^-0.6)`, linearly interpolated at `v*127`; `dryGain = (mix == 1) ? 0 : panGain(halfPi*mix) * leak`; `wetGain = (mix == 0) ? 0 : panGain(halfPi*(1-mix)) * leak`. `panGain(a) = 1 - a^2*(0.510187924 - 0.0425156616*a^2)`. |
| `level` | 5 | Level | `norm` | 0..1 | lin | 1 | `leak = mixerGain(level)` as above (1 -> 1, 0 -> 0). |

## Signal flow (per sample, stereo)

1. `phase += r`; if `phase >= 1`: `phase -= 1`; update the drive ramp if ticks remain
   (`remaining--`, reaching `driveTarget` at 0); run `tick(finite(left), 0)` and `tick(finite(right), 1)`.
2. Output `left = finiteSample(dryGain*finite(left) + wetGain*low[0])` and same for right, guarded
   to ±15.999. `low[]` holds the last tick's filtered value (held between ticks, i.e. sample-and-hold).
   At `mix = 0`, `level = 1`, finite input in range is copied bit for bit while the clock and filter
   state keep running.

`tick(input, ch)`:
```
limit   = 35/16 = 2.1875
value   = clamp(input * drive, -limit, limit)
square  = value*value / (limit*limit)
clipped = value * (1 + square * (-1 + square * (0.6 - square/7)))
crushed = floor(clipped * resolution + 0.1) / resolution
low[ch]  += c * band[ch]
band[ch] += c * (crushed - low[ch] - 0.67 * band[ch])
```
(`low`/`band` are one state-variable band-pass step per channel; output uses `low`.)

`open` / `AGM_QUIET`: clear `low`, `band`, `phase`, set `drive = initialDrive` and
`remaining = driveTicks` so the 5 ms drive ramp starts again; `AGM_QUIET` also snaps row smoothing.
Knob targets use a 20 ms row smoothing per 32-frame sub-block (snap before first render) as a module
addition against clicks. No allocation or lock on the audio thread; fixed state.

Notes:
- Defaults (`drive 0, crush 0, reduce 0, tone 15000, mix 1, level 1`): after the 5 ms tick ramp,
  drive is 1, resolution 65536 (16-bit), rate 1, tone low-pass at 15 kHz, fully wet at level 1; not
  bit-transparent because of quantization + tone filter. Use hub `on = false` for true bypass.
- **View:** `io->view` shows a 256-entry x 4-frame history from the latest rising zero crossing plus
  peak meter at 64.
- **Look:** dark green/charcoal with lime accent; own `art/face.svg` and `art/emblem.svg`.
- Declared `loadQ8 = 8` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame host
  buffer before default-on. No listening test yet.

## Tests to write / notes

- `reduce = 0` -> `r = 1` (tick every sample); `reduce = 1` -> `r ~ 0.001`; `crush = 0` ->
  resolution 65536; `crush = 1` -> 2^0.1 ~ 1.0718.
- `drive` law endpoints: 0 dB -> 1x, 53 dB -> ~446.7x (source 2.65 normalized); ramp from
  21.1348904 over `max(1,int(0.005*sr))` ticks; reset returns to initial drive.
- Tick quantization: `floor(clipped*resolution + 0.1)/resolution`; waveshaper clip at 2.1875 and
  soft cubic at small x; SVF update with damping 0.67; sample-and-hold output between ticks.
- `mix = 0` exact dry; `NaN` input finite; reset clears phase/state; no output above Float finite.

## Common test result (module kit on main `cdbe146`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.bitcrusher` with Python 3.13 + `ziglang`
0.17.1:

```
== atelier.eff.bitcrusher
      one copy: 1.2 KB
warn  [Clean Crush] peaks 13 dB above what comes in: whoever switches it on gets that jump. Fine if it is meant
warn  [8-Bit Arcade] peaks 12 dB above what comes in: whoever switches it on gets that jump. Fine if it is meant
warn  [Dirty Drive] peaks 10 dB above what comes in: whoever switches it on gets that jump. Fine if it is meant
warn  [Subtle Bits] peaks 12 dB above what comes in: whoever switches it on gets that jump. Fine if it is meant
      load: 0.39 % of one core of THIS computer with eight notes, in "Clean Crush" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 4 warnings
OK: 0 problems, 4 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five presets, phrase/ending checks,
`AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (20 ms row
smoothing), effect checks and rough handling at 44.1/48/96 kHz and hidden includes. The four
warnings are the kit's 9 dB effect warning: the source resonant tone filter (and the 5 ms initial
drive ramp from 21.1349) makes the crushed signal peak above the input; it is intended and the
final ±15.999 guard keeps it under 16. Local probe: `reductionRate(0)=1.000000`,
`reductionRate(0.5)=0.067931`, `reductionRate(1)=0.000985`; resolution `65536` at crush 0 and
`1.07177` at crush 1; `mix = 0` copies finite input bit for bit; extreme drive/crush/reduce/tone
stays finite. Local load 0.39 % of one core (not the iPad); `loadQ8 = 8` is a provisional guess.
