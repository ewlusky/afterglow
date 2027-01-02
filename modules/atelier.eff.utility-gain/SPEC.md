# atelier.eff.utility-gain - Utility Gain (module spec, version 3)

- **Kind:** effect (sound input -> sound output), family `tone`.
- **Folder:** `modules/atelier.eff.utility-gain/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's own clean-room design, 29-30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The equations follow the documented utility-gain semantics of the TROPIC effect rack (Solstice MIT
  plus our fixes); no vendor code or names are copied.

## What it does

Utility Gain applies smooth gain, a pan law, mid/side width, independent polarity flips and a 2x2
output routing matrix. It is transparent at unity settings (gain 0.5, pan 0, width 0.5, phases off,
output Stereo) apart from the pan law's centre attenuation (about -0.07 dB) and output polarity.
When called from the app, a copy receives every knob before its first render, so its stored defaults
are only for standalone use.

## Rows (`module.json`)

| index | key | name | range | default | meaning |
|---:|---|---|---|---|---|
| 0 | `gain` | Gain | -100..36 db | 0 | Gain in dB: `-100 dB` (or lower) is silence; otherwise linear `10^(db/20)` (0 dB = unity, +36 dB max). The audited normalized law `-100 + 136*v^(1/2.254249334335327)` dB is now exposed directly as the dB range. |
| 1 | `pan` | Pan | -1..1 pan | 0 | `angle = (pan + 1)*pi/4` (0 = hard left, pi/4 = centre, pi/2 = hard right). |
| 2 | `width` | Width | 0..1 norm | 0.5 | `side = 2*width` (0 = mono, 0.5 = standard stereo, 1 = extra wide). |
| 3 | `phaseL` | Phase L | 0/1 bool | 0 | 1 negates the left output after the matrix (smoothed over the ramp). |
| 4 | `phaseR` | Phase R | 0/1 bool | 0 | 1 negates the right output (smoothed over the ramp). |
| 5 | `output` | Output | 0..3 enum | 0 | 0 Stereo (`L->L, R->R`), 1 Left (`L->L, L->R`), 2 Right (`R->L, R->R`), 3 Swap (`L->R, R->L`); choices `["Stereo","Left","Right","Swap"]`. |

Main rows (3): `gain`, `pan`, `width`.

## Signal flow (per sample)

1. Look up the current ramped values (below). Let `L, R` be the raw input samples; `g` the current
   linear gain (from the dB row); `a = (1 + side)/2`, `b = (1 - side)/2`.
2. `l = g*L`, `r = g*R`.
3. Mid/side: `u = a*l + b*r`, `v = b*l + a*r`.
4. Pan: `pL = u * panNorm(angle)`, `pR = v * panNorm(pi/2 - angle)`, with
   `panNorm(t) = panGain(t) / panGain(pi/4)`, `panGain(t) = 1 - t^2*(0.510187924 - 0.0425156616*t^2)`.
   Dividing by the centre value makes the centre gain exactly 1.0 (the raw curve at pi/4 is about
   0.701468, not 0.707107, which had made unity 0.07 dB quiet). No extra sqrt(2) factor is applied.
5. Routing matrix `M[2][2]` chosen by `output`:
   `outL = signL*(M[0][0]*pL + M[0][1]*pR)`, `outR = signR*(M[1][0]*pL + M[1][1]*pR)`, where `signL`
   and `signR` are +1 (phase off) or -1 (phase on).
6. Write finite samples: non-finite values become 0, finite values are clamped to ±FLT_MAX and cast
   to float; there is no explicit FLT_MIN subnormal flush. The final sample is hard-limited to
   ±15.999 so output stays under 16 even when the input or gain is hot (effects may go over full
   scale; the host mix can be up to about 4).

**Unity is bit-exact.** When gain is 0 dB (linear 1.0), pan is at centre, width is 0.5 (side 1.0),
output is Stereo, and both polarity signs are +1, the renderer copies each input sample unchanged
(only non-finite values map to 0). This lets the host keep the player's own echo and room while the
effect is doing nothing.

Smoothing: a knob change retargets the affected parameter over
`ramp_frames = floor((double)(float)0.01 * (double)(float)sr)` samples (479 at 48 kHz, not 480;
reaches target on the 479th sample). The ramp advances before use and snaps to target when done.
`gain`, `pan` angle, `width` side, the four matrix coefficients and the two polarity signs ramp;
before the first render (the app sends all knobs after open), targets snap. The output selector is
treated as an enum index (integer 0..3). `AGM_QUIET` snaps all ramps to their targets; the effect has
no delay or filter state, so an input of silence produces silence.

**View:** `io->view` shows about 10 ms of the output, averaged in groups of 4 frames into a 256-entry
history and drawn from the most recent rising zero crossing (64 points) plus a peak meter at index
64; values stay 0..1.

## Common test result (module kit on `claude/effect-screens`, commit 96bc932, 30 Dec 2026)

The effect rule for output ceiling (under 16 instead of under 4) is on branch `claude/effect-screens`
(PR 228), not yet on main at the time of writing. Run with that kit (`modules/kit/check.py` from
96bc932) and Python 3.13 + `ziglang` 0.17.1:

```
== atelier.eff.utility-gain
      one copy: 1.2 KB
      load: 0.44 % of one core of THIS computer with eight notes, in "Polarity Flip" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Covers files/JSON/faces/look, symbols/no external calls, five sound presets, phrase and ending
checks, `AGM_QUIET`, determinism, block-size equality, copy independence, knob smoothness (ramped
gain/pan/width/matrix/phases) and knob effect, rough handling at 44.1/48/96 kHz and hidden includes.
A local unity probe confirmed bit-exact input copy at defaults. Local load is about 0.3-0.4 % of one
core (not the iPad); `loadQ8 2` is a provisional guess. On main's older kit (ceiling 4) the
rough-handling test would still complain about the allowed hot gain; PR 228 raises it to 16.

## Look

Utility Gain has its own dark green console look (`look.colors`; `knob: bar`, `letters: mono`), its
own face art (`art/face.svg` level bars and `art/emblem.svg` fader panel), a live output waveform
curve (10 ms scope history from a rising zero crossing) and six controls. `io->view` carries the
waveform (0..63) and a peak meter (64); `io->light` is zeroed. The panel still carries every row.

## Face

A balance at night. It leans to the louder side, all the way when the two are 12 dB apart, and behind each of its pans a moon shines as loud as that side comes
out. In silence it comes to rest level. A drag on it sets Pan. What `src/face.h` writes into `io->view`, after the wave (0 to 63) and the loudness (64):

| view | what |
|---|---|
| 65 | the beam: 0 all the way down on the left, 0.5 level, 1 on the right |
| 66, 67 | how high the left and the right pan hang |
| 68, 69 | the left and the right moon |

The pictures were made for this module (drawn by a program; dials and frames modelled and rendered in Blender). Nothing in `src/face.h` is read by the sound:
the output of every sound is the same, sample for sample, as in version 2.

## Open items

- No listening test yet; no measurements beyond the common kit check and local probe.
- No pack, no save/restore state (all state is ramps derived from knobs), no control outputs; Lightpad
  lights are zero in v1. Measure on iPad mini 7 at 48 kHz, 128-frame host buffer before default-on.
- `module.json`, `agm.h` and the kit are draft until the first module plays in the app.
- The gain row now carries dB directly (-100..+36 dB, default 0 dB) instead of normalized 0..1;
  +36 dB can stay or be narrowed to +12/+18 dB later, but the range can no longer change once songs
  hold it.
