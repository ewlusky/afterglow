# atelier.eff.big-reverb - Big Reverb (module spec, version 2)

- **Kind:** effect (sound input -> sound output), family `space`.
- **Folder:** `modules/atelier.eff.big-reverb/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `BigReverbState`, `ReverbDelayLine` and `ReverbDiffuser` from
  `EffectRack.cpp` in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes, re-expressed with real row units. Version 2 (31 Dec 2026) re-tunes wet level, decay and
  damping and adds motion, low cut, duck, shimmer and level. Version 3 (31 Dec 2026) counts the
  loop's true round trip and bounds the shimmer's feedback, so every tail ends when its knob
  says. Version 4 (31 Dec 2026) moves the damping corner to 3 kHz and widens its skirt, so Damp
  Gain counts on real material.

## What it does

Big Reverb is a stereo reverb with sixteen early reflections on a pre-delay/size ring, four
animated allpass diffuser stages in a feedback loop, low/high shelf damping, input ducking, an
octave-up shimmer fed back into the tail, stereo width and a dry/wet mix that keeps the dry whole
up to half mix. Early lines, diffuser histories and the shimmer grain buffer live in the same
copy after the state header; there is no allocation, lock or system call in `render`. Fourteen
sounds, a warm copper face/emblem and a scope view.

## Parameters (real units)

Rows 0 to 9 follow source config order; new rows go at the end.

| key | index | name | unit | range | curve | default | meaning |
|---|---|---|---|---|---|---|---|
| `size` | 0 | Size | `percent` | 0..100 | lin | 50 | `room = percent/100`. `roomLength = (30 + 270*room)*(sr/44100)` frames; early travel `= (0.05 + 0.95*room)/882` s per distance unit. |
| `decay` | 1 | Decay | `percent` | 0..100 | lin | 50 | RT60, log-even: `RT60 = 0.3*100^(percent/100)` s, so the knob walks 0.3 s to 30 s evenly in a log sense. Loop gain below; reflection gain `(1 + decay - time)/48`. |
| `density` | 2 | Density | `percent` | 0..100 | lin | 14 | `diffusion = 0.1 + 0.8*percent/100`, the allpass gain of the four diffusers: 0.1 sparse echoes to 0.9 smooth wash. No level change. |
| `dampgain` | 3 | Damp Gain | `db` | -24..-2 | lin | -6.4 | High-shelf gain in dB a pass, applied both inside the late loop and to the whole wet output: airy at -2 dB (the tail's top then outlives its mid a touch), very dark at -24 dB (the tail above the corner dies about seven times faster than the knob's time). |
| `dampfreq` | 4 | Damp Freq | `hz` | 500..20000 | log | 3000 | Damping corner; angle `2*pi*min(hz/sr, 0.45)`. The shelf is wide (Q 0.5), reaching about an octave below the corner, so the pair moves a band real material has - the old 12.4 kHz default touched only the empty top octave. |
| `predelay` | 5 | Pre-Delay | `ms` | 0.1..120 | lin | 13.15711 | Early start time. `start = 0.0001 + 0.1199*preDelay^2` s with `preDelay = sqrt(clamp((ms/1000 - 0.0001)/0.1199, 0, 1))`. |
| `early` | 6 | Early | `percent` | 0..100 | lin | 75 | `earlyGain = 2.5*percent/100` (0 to 2.5). |
| `late` | 7 | Late | `percent` | 0..100 | lin | 75 | `lateGain = 0.56*percent/100` (0 to 0.56). |
| `width` | 8 | Width | `percent` | 0..100 | lin | 60 | Side scale `1.5*width` and cross-feed `cross = 0.25 + 0.75*width` (never less than a quarter). 0: wet is mono. 100: wide. |
| `mix` | 9 | Mix | `norm` | 0..1 | lin | 0.4 | Dry gain 1 up to mix 0.5, then `2*(1 - mix)` to 0; wet gain `mix`. |
| `motion` | 10 | Motion | `norm` | 0..1 | lin | 0.5 | Diffuser sway depth `0.02*motion`: 0 still (in tune), 0.5 as version 1, 1 lush chorus-like sweep. |
| `low` | 11 | Low Cut | `hz` | 20..600 | log | 20 | 12 dB/oct butterworth highpass into the reverb only (both sides and the late loop); the dry passes untouched. |
| `duck` | 12 | Duck | `norm` | 0..1 | lin | 0 | Pulls the wet down with the input's own level, up to 15 dB: `10^(-0.75*duck*env/(env+0.02))`, envelope 10 ms down, 300 ms back. 0 costs nothing. |
| `shimmer` | 13 | Shimmer | `norm` | 0..1 | lin | 0 | Part of the tail an octave higher: two crossfaded grains read the tail at 2x speed and it is fed back softly at `0.35*shimmer*(1 - loopGain)`, so its octave ladder stays under 0.7 at every setting and it fades away. |
| `level` | 14 | Level | `db` | -24..12 | lin | 0 | Last gain of the whole output: `10^(db/20)`, exactly 1 at 0 dB. Not main; a script sets it per sound. |

## Early reflections and lines

- The reverb input is cross-fed before anything else:
  `rinL = (dryL + cross*dryR)/(1 + cross)`, `rinR = (dryR + cross*dryL)/(1 + cross)`, so a sound
  on one side still leaves a tail on the other (at -12 dB at width 0, equal at width 100), and a
  mono input stays at its own level. Then the low-cut highpass runs on both channels.
- Two early delay lines (left/right), capacity `(0.12 + 486.4/882)*sr + 1` frames (32231 at
  48 kHz). A line writes the current input at its index and advances; `tap(offset)` reads
  `data[(index + cap - min(offset, cap-1) - 1) % cap]` with linear interpolation.
- 16 reflections from distances `{200,316,350,386,400,430,436,448,455,456,464,468,469,476,483,486.4}`
  and offsets `{16,-16,16,-16,16,16,-16,16,16,-16,16,-16,16,-16,-16,-16}`:
  `time = start + distances[i]*travel`; `left_target = floor(time*sr)`,
  `right_target = floor((time + offsets[i]*travel)*sr)`, `gain = (1 + decay - time)/48`.
- Per frame: `earlyLine[ch].process(finiteSample(rin[ch] + return[ch]))`;
  `reflected[ch] = sum_i gain[i]*tap[ch](offset[i])`;
  `returnL = finiteSample(decay*(0.6*reflectedL + 0.15*reflectedR))`, and symmetric `returnR`.
  The early recirculation peaks at `0.75*decay*sum(gains)` <= 0.38, so it always fades.
- Reflection offsets glide to their targets with an 80 ms one-pole and snap within 0.001 samples
  (removes size/pre-delay edges).

## Diffusers and late loop

- Four stages, lengths `{5.5, 8.0, 6.0, 7.5}` room units, rates
  `{0.9, 0.90059114, 0.92497855, 1.00598563}` Hz, history capacity a power of two past
  `1.6*300*lengths[i]*(sr/44100) + 2`. Targets sway by `0.02*motion` of their length at those
  rates; delays follow their targets one-pole at /64 per sample, output tap at `length*1.6`
  smoothed the same way.
- **Decay law.** The loop passes both feedback multiplies per round trip, so its gain per trip is
  `decay^4`. A round trip walks each stage's two allpass delays (1.0 and 1.3 of its length) and
  its output tap (1.6): `T = 3.9*(5.5 + 8.0 + 6.0 + 7.5)*(30 + 270*room)/44100` =
  `105.3*(30 + 270*room)/44100` s (394 ms at size 50, 72 to 716 ms across size), the same at
  every rate. Version 2 counted only the output taps (43.2 units), so every tail rang 2.44 times
  its knob and the two longest sounds were still audible 30 s after the song stopped. Given
  `RT60`: `loopGain g = 0.001^(T/RT60)` and `decay = g^0.25`. Defaults: RT60 3.0 s, g 0.404,
  decay 0.799. Extremes stay under one: g <= 0.984 at RT60 30 s (size 0), so the effect always
  fades and `AGM_QUIET` is not the only way out. Past diffusion 0.7 (density 75; no sound goes
  past 0.66) the trip grows by `62.1*40*(diffusion - 0.7)` room units, because there the
  allpasses' group-delay spikes (`(1+g)/(1-g)` of a delay each) would let narrow bands outlive
  the knob; between density 70 and 80 with decay at its top a few narrow bands can still reach
  about twice the knob's time. The fixed 30 Hz low shelf (-2 dB, twice per trip) bounds the band
  where all the delays line up at once, at the very bottom.
- Per frame: `mid = 0.5*(rinL + rinR) + shimInject*shimStep()`;
  `a = stage0(mid + lateReturn)`; `b = stage1(a)`; `c = stage2(mid + feedback(b, 0))`;
  `d = stage3(c)`; `lateReturn = feedback(d, 1)`; `head = (head + 1) & 0xFFFF`.
  `feedback` is the fixed low shelf then the damping high shelf, times `decay^2`.

## Shimmer

- The grain buffer holds `0.085*sr` frames (4080 at 48 kHz) of the tail `d`. Each frame one value
  is written and two grains read it back at 2x speed (their age runs down by one frame per
  frame, wrapping at the grain length). The grains sit half a grain apart with triangle weights
  `1 - |2*age/n - 1|`, which sum to one at every instant, and each wrap lands under a zero
  weight, so the shifted signal is continuous and free of per-sample trigonometry.
- The shifted tail joins `mid` at `shimInject = 0.35*shimmer*(1 - g)`: it rides the main tail's
  decay, and each round adds an octave until the damping shelf bounds the stack. Its octave
  ladder gains `shimInject/(1 - decay^2) = 0.35*shimmer*(1 + decay^2)` a step, under 0.7 at
  every setting, so it always fades away. (At 0.5 the corner of size 0, decay 100, shimmer 1
  stood at 0.998 a step - a shimmer that would in principle never end; 0.35 is also a touch
  stronger than that at every normal room, because the loop it rides is tamer now.)

## Wet output

- `center = 0.5*earlyGain*(refL + refR) + lateGain*(mid + a + c + 0.5*(b + d))`;
  `side = 1.5*width*(0.6*earlyGain*(refL - refR) + lateGain*(dryL - dryR + b - d))`.
  On a held pad the chain lands near 1.25x the input (early about 0.25, late about 1.0), so at
  mix 0.4 the wet is about 6 dB under the dry at full level.
- The damping high shelf (Q 0.5, its skirt reaching about an octave below the corner) then runs
  on the wet output per side (its own histories), which is what makes Damp Gain and Damp Freq
  speak from airy to very dark; the dry is untouched.
- Duck: the envelope of `|0.5*(dryL + dryR)|` runs through 10 ms / 300 ms one-poles; the target
  gain `10^(-0.75*duck*env/(env+0.02))` is taken once per 32-frame step and glided per sample
  with the same two poles. Silence releases the duck, so tails ring out unducked.
- Mix and output: `out = dryGain*dry + mix*wet`, then `level` as the very last gain, then the
  ±15.999 limit. With `mix` 0 and `level` 0 dB the input passes bit for bit (raw passthrough,
  NaN and Inf cleaned, over-scale clamped); `level` 0 dB is exactly 1.0.
- **AGM_QUIET** snaps the rows, recomputes, fades the wet out over `0.010*sr` frames
  (441/480/960 at 44.1/48/96 kHz - never more than 960, no click), and only then clears the
  whole state: lines, diffuser and shimmer histories, filter states, duck envelope, reflections
  and scope. The dry keeps passing, as it always has.

## Hand-derived numbers (31 Dec 2026, not yet measured)

- Defaults: RT60 3.0 s, trip 394 ms, loop gain 0.404, decay 0.799, diffusion 0.42 with the
  default sound's density 40, earlyGain 1.875, lateGain 0.42, side scale 0.9, cross 0.7, and
  the damping shelf at 3 kHz, -6.4 dB a pass, wide skirt.
- RT60 at knob values used by the sounds: 8 -> 0.43 s, 21 -> 0.8, 30 -> 1.2, 41 -> 2.0,
  46 -> 2.5, 50 -> 3.0, 52 -> 3.3, 56 -> 4.0, 60 -> 4.76, 65 -> 6.0, 70 -> 7.5, 78 -> 10.9,
  85 -> 15.0, 88 -> 17.3.
- The bands that ring longest are the narrow ones where the allpasses' group delays line up
  (each allpass stretches to `(1+g)/(1-g)` of its delay there). At the sounds' densities they
  sit within about a tenth (Cavern Deep, g 0.22) to about a half (Bright Plate, g 0.58) above
  the knob's time, and the 30 Hz shelf bounds the band where everything lines up at once. The
  longest sound, Cavern Deep at 17.3 s, is more than 90 dB down in every band 30 s after the
  song stops; Infinite Bloom, at 15.0 s, is about 90 dB down. Version 2 rang them about 47 s
  and failed the gate.
- Memory: state header about 2.6 KB; ring floats at 48 kHz about 129,984 (early 64,462,
  diffusers 61,440, shimmer 4,082), copy about 522 KB (the check says 510.5 KB at its rate).
  About 451 KB at 44.1 kHz and 1.04 MB at 96 kHz. All far under the 32 MB copy limit.
- Version 1's kit check passed 5 sounds with no problems (load 1.65 % of one core of that
  computer, loadQ8 5 there). Version 2 failed the gate: Infinite Bloom and Cavern Deep still
  sounded 30 s after the notes were let go (round trip counted as the taps alone), and its
  shimmer stood one step from unity at the corner of size 0, decay 100, shimmer 1. Version 3's
  own run passed every sound and the fade-away laws (one copy 510.5 KB, load 2.55 % of one
  core with eight notes in Infinite Bloom, loadQ8 7 there) and refused one gate only: in
  Default Hall a quarter of Damp Gain moved the check's mix by -40 dB, a hair under the
  wanted. Version 4 moves the corner and widens the shelf, and needs its own run of
  `python modules/kit/check.py modules/atelier.eff.big-reverb`. The declared `loadQ8 32`
  stays a high-side guess. With every knob at once at the top a held pure tone may build
  past +9 dB over the input - the output limit holds it under 16; read that warning as the
  room doing its job on a 30 s tail.

## View, look, load

- View: 256-entry history from the latest rising zero crossing (64 points) plus a peak meter at
  64, from the final output.
- Look: warm dark brown/copper, cream accents, cap knobs, serif letters; own face and emblem.
  Face is 1000x520 with the ten original knobs in a 5x2 grid; the five new rows live on the
  "Motion & Air" panel page, which the contract allows. Lightpad field drives `size` across and
  `decay` up. `main` marks size, decay, density, dampgain, predelay, early, late and mix.

## Face

A valley at sunset. Every 90 ms a new ridge rises in front: the reverb alone just then, low tones by the road and high ones outside, left and right.
It rolls away as time passes, so a long tail fills the valley to the horizon, and a neon gate stands on the road where the tail has died away: drag it
nearer or further for Decay. The plain before the first ridge is the Pre-delay, and the car stands at its edge; two palms set the valley's width
(Size), the sun its Mix, a star the Shimmer, a neon sign shows what is kept of every pitch (Low, Damping), and the duck puts its head under while you
play (Duck). The module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

It reads the numbers that "What it tells its face" lists.

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## Changes, 31 Dec 2026

- The wet was 10 dB under the dry and a hall rang only 1.1 s. Decay is now RT60 itself, walking
  evenly from 0.3 s to 30 s, and the wet was raised inside so at mix 0.4 it sits about 6 dB under
  the dry on a pad; the dry stays at full level up to mix 0.5. Default Hall rings 3 s, the
  cathedral 7.5 s, the plate 2 s.
- Damping lived only inside the recirculation, where the quiet wet buried it. The same shelf now
  also shapes the whole wet output, so Damp Gain and Damp Freq run from airy to very dark.
- Early, width and density got real range: early to 2.5x, width to a side louder than the center,
  density from sparse echoes to a smooth wash without changing level.
- A sound on one side now feeds both: cross-feed grows with width and never falls below a
  quarter, so the other side keeps a tail.
- New rows: motion (0 still, 0.5 as before, 1 lush - pianos can stay in tune), low cut into the
  reverb, duck (up to 15 dB, 10 ms down, 300 ms back) and shimmer (an octave of the tail, fed
  back softly, always fading), plus the standard level row at the very end.
- AGM_QUIET now fades the wet over ten milliseconds before it clears, instead of cutting it.
- Fourteen sounds (nine new); the first keeps a single knob. Version 2.

### Found by the check afterwards

- The gate refused version 2: Infinite Bloom and Cavern Deep still sounded 30 s after the notes
  were let go. The decay law counted the loop's round trip as the four output taps alone
  (43.2 room units); a round also walks each stage's two allpass delays, so the true trip is
  105.3 units, 2.44 times longer - and every tail rang 2.44 times its knob, about 47 s for
  Cavern Deep. The law now uses the true trip, so the knob's seconds are real: Default Hall
  3 s, Warm Cathedral 7.5 s, Bright Plate 2 s, Cavern Deep 17.3 s, and every sound is more
  than 80 dB down in every band within 30 s of the song stopping.
- Past density 75 the trip also takes in the allpasses' runaway group delay, so decay and
  density both at their tops still fade inside the knob's time. No sound lives there (the
  densest, Slap Chamber, sits at 70), so every sound keeps exactly the decay it was given.
- The shimmer's feedback drops from 0.5 to 0.35 of `(1 - loopGain)`. Its octave ladder gains
  `0.5*(1 + decay^2)` a step before the fix - 0.998 at the corner of size 0, decay 100,
  shimmer 1, a shimmer that would never end. At 0.35 the ladder stays under 0.7 at every
  setting, and is still a touch stronger than version 2 at every normal room, because the
  loop it rides is tamer now. It still fades away.

### Found by the check afterwards

- The gate refused version 3 on Damp Gain alone: a quarter of the knob moved the check's mix
  by -40 dB, a hair under what it wants. The shelf had been made honest - it shapes the whole
  wet - but its corner still sat at 12.4 kHz, above almost everything real material has, so
  each quarter's 5.5 dB moved only the empty top octave (our own drums, bass, pads and mix
  had already measured the pair at -50 dB). The corner now defaults to 3 kHz, where voices,
  snares and pad harmonics live, and the shelf is wide (Q 0.5, from 0.707), so the damping
  begins about an octave below its corner: a quarter now moves a band the music owns, about
  -20 to -30 dB of change by hand where -40 stood. Only Default Hall used the old corner;
  every other sound sets its own, so no other sound moved. Damp Gain's default stays -6.4 dB,
  a warm hall whose tail dies about two and a half times faster above the corner than below.
- The loudness notes (each sound +0.1 to +4 dB over what comes in) are the room blooming on
  the check's own material - the wet level this task asks for. The app's script sets `level`
  per sound afterwards, so they stand.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Mix, Level, Decay, Density and the other gains walk frame by frame, and Size moves every place in the lines by half a frame a frame at most: turned fast it swoops, as a tape does, and never crackles.

## What it tells its face (2 January 2027)

For a face that is drawn, `render` writes the reverb alone to `view` from 128 on while somebody looks: 20 bands on each side, from 40 Hz to
16 kHz, each nearly half an octave wide, in dB. "Alone" is what Mix at its most would let through, before Mix and Level. `src/seen.h` lists
the places, the bands and the scale. The bands are 40 small filters that run only while the face is on screen; the check's load number did
not move beyond what it varies by from run to run.

The sound did not change: `python modules/kit/same.py modules/atelier.eff.big-reverb --from 899c810` says it is the same to the last bit
in all nine ways of playing it. The numbers are held against a sound whose answer is known by `modules/kit/test_seen.py`: 200 Hz and 3 kHz stand in
bands 5 and 14 with a valley between them, whatever Mix lets through.
