# atelier.eff.grain-delay - Grain Delay (module spec, version 4)

- **Kind:** effect (sound input -> sound output), family `echo`.
- **Folder:** `modules/atelier.eff.grain-delay/` (`module.json`, `sounds.json`, `SPEC.md`,
  `src/module.c`, `art/face.svg`, `art/emblem.svg`, `test/check_files.py`).
- **Provenance:** Paladin's adaptation for Atelier, 30 Dec 2026. No third-party code, samples or
  presets. C11, standard library only; `module.c` includes `agm.h` from the module kit on main.
  The laws and constants follow `GrainDelayState`, `grainTiming` and `DelayLine` from
  `EffectRack.cpp` in TROPIC, part of Solstice (MIT, Copyright (c) 2026 Ahmed Sabbour), with our
  fixes, re-expressed with real row units.

## What it does

Grain Delay triggers pairs of short grains at a rhythmic rate from a stereo delay line. Each
grain has its own random read position, speed (pitch and detune), pan/width and triangular
window; density sets grain length, tilt the attack share, spread the position jitter, feedback
recirculates the softened signal through a DC blocker and soft clip. Time can be free or
tempo-synced. Five presets, pink-panel look, face/emblem art and a scope view.

## Parameters (real units)

| key | index | name | unit | range | curve | default | source mapping / meaning |
|---|---|---|---|---|---|---|---|
| `time` | 0 | Time | `s` | 0.1..2 | lin | 0.32 | Source normalized `(time-0.1)/1.9`; free `seconds=0.1+1.9*v` (0.1..2 s). In sync mode the beat step nearest to this time (within 2 s) is used (review fix); measured at 120 bpm, knob 0.30/0.64/0.98/1.32/2.00 s arrives at 0.30/0.63/0.96/1.31/1.97 s. |
| `rate` | 1 | Rate | `hz` | 0..50 | lin | 10 | Source normalized `rate/50`; free `hz=50*v`. In sync mode the beat step nearest to `1/hz` is used (result Hz = 1/step, at most 50; default 10 Hz at 120 bpm snaps to 10.667 Hz, one pair per 0.09375 s). |
| `density` | 2 | Density | `percent` | 0..100 | lin | 60 | `density=pct/100`; `intervals=0.1+3.9*density`; grain length `duration=intervals/max(1,hz)`. |
| `tilt` | 3 | Tilt | `percent` | 0..100 | lin | 50 | `tilt=pct/100`; `attack=max(0.001, duration*tilt)`. |
| `spread` | 4 | Spread | `percent` | 0..100 | lin | 50 | `spread=pct/100`; grain start scatter factor `0.5*seconds/(frames/sr)*spread`. |
| `detune` | 5 | Detune | `ratio` | 1..2 | lin | 1 | Source `detune=1+norm`; speed range `[1/detune, detune]` around pitch. |
| `pitch` | 6 | Pitch | `semis` | -12..12 | lin | 12 | Source `pitch_norm=(semis+12)/24`; `semitones=24*v-12`; approximate exponential `p=(128+x)/(128-x)` six squarings, `x=(semitones/12)*ln2`, `pitch=p*440` (default +12 semis -> 880.005962 Hz, source approximation drift). |
| `width` | 7 | Width | `percent` | 0..100 | lin | 40 | `width=pct/100` scales random grain pan. |
| `dry` | 8 | Dry | `norm` | 0..1 | lin | 1 | Dry gain through the source `mixerGain` 128-point table (1 -> 1.0). |
| `wet` | 9 | Wet | `norm` | 0..1 | lin | 0.4 | Wet gain through `mixerGain` (0.4 -> 0.247501). |
| `feedback` | 10 | Feedback | `norm` | 0..1 | lin | 0.15 | Loop feedback; module cap `min(0.8, v)` (source 1 never fades; only values above 0.8 change; presets max 0.25). |
| `sync` | 11 | Sync | `bool` | 0..1 | lin | 0 | 0 free timing; 1 tempo-synced: takes the beat step nearest to the Time knob within 2 s and the step nearest to 1/Rate, at host tempo (floor 30 bpm, fallback 120). Free mode output is unchanged bit for bit. |

`mixerGain(v)` is the source table: 128 points `(10^(-0.6*(1-t)) - 10^-0.6)/(1 - 10^-0.6)`
linearly interpolated at `v*127`.

## Version 2

Twelve sounds instead of five, and six rows at the end. At their defaults the sound is that of version 1.

| # | key | name | what it does |
|---|---|---|---|
| 12 | `forward` | Forwards | The share of grains that play forwards. The grains of version 1 all read backwards. A forward grain starts far enough back never to pass what has been written. |
| 13 | `chord` | Chord | Each grain takes a note by chance: octaves, fifths, a major or a minor chord, on top of Pitch. |
| 14 | `freeze` | Freeze | The line hears nothing new and writes its own last piece again (Time, at least half a second), until it is let go. Fades in 30 ms; it holds its level. |
| 15 | `low` | Low Cut | On the grains only; off at 20. |
| 16 | `bright` | Bright | Low pass on the grains only; off at 15000. |
| 17 | `level` | Level | Output, 0 leaves it as it is. |

The numbers further down were taken from version 1.

## Timing, grains and audio path

- `grainTiming` (source): free `seconds=0.1+1.9*time`, `hz=50*rate`; sync uses
  `division(index) = (240/bpm) * ldexp({1,4/3,1.5}[index%3], index/3 - 7)`:
  review fix: sync picks `seconds = max(0.1, nearest(bpm, seconds_free, 2.0))` and
  `hz = min(50, 1/nearest(bpm, 1/hz_free, 1e9))` where `nearest` scans the 28 `division(bpm,i)`
  steps and takes the one minimizing `|log(step/wanted)|`, not longer than the cap.
  `intervals=0.1+3.9*density`; `duration=intervals/max(1,hz)`.
- Prepare timing: tempo valid positive finite else 120, floored at 30 bpm; skipped when tempo
  unchanged or free mode already prepared. `next=seconds*sr`; first time sets `delay=next`,
  otherwise if `next!=target` a 0.1 s straight slide (`slideLeft=max(1,0.1*sr)`,
  `slideStep=(next-delay)/slideLeft`) is scheduled; `target=next`;
  `period = hz>0 ? max(1, floor(sr/hz)-1) : 0`; `countdown=min(countdown, period)`;
  `gain = hz>0 ? min(1, (2/hz)*(1/duration)) : 0`; `frames=floor(target)`;
  `duration=min(frames/sr, duration)`; `attack=max(0.001, duration*tilt)`;
  `peak=1+int(attack*sr)`; `end=peak+1+int(max(0.001, duration-attack)*sr)`;
  `start=min(frames-0.001*frames, sr*duration)`; `range=frames-start`;
  `spread=frames>0 ? (0.5*seconds/(frames/sr))*spread_norm : 0`.
- 48-bit LCG RNG (seed 1, `rng = (rng*0x5DEECE66D + 11) & 0xFFFFFFFFFFFF`,
  `random=min(1-float_eps, float(rng>>16)*2^-32)`).
- Launch at countdown 0: shared `jitter=0.001*random()`; for sides 0,1:
  `position=start+range*min(1, jitter+0.999*spread*random())` (module fix: clamped to
  `[0, delay]` so a new grain stays in written history while time slides);
  `speed=pitch*(low+(detune-low)*random())/440` with `low=1/detune`;
  `pan=width*random()`, `angle=halfPi*(side==0?pan:1-pan)`;
  `panGain(a)=gain*(1 - a^2*(scale - (scale/12)*a^2))` with
  `scale=1/((pi^2/4)*(1-pi^2/48))`; grain stores left=panGain(angle), right=panGain(halfPi-angle),
  step=speed, age=0, peak, end; at most 100 grains.
- Per frame: trigger when `period>0 && countdown==0`; decrement countdown; for each active grain
  triangular window (`age/peak` rising, `(end-age)/(end-peak)` falling);
  `offset=delay-position`; if `offset>=0`, `tap=blockOffset+1+offset`, adds
  `(2*window*left)*lineRead(0,tap)` and right similarly; `position-=step`; remove when
  `++age==end` (swap with last). Then slide `delay` if active; every 512 frames reset
  `blockOffset` and subtract 512 from all active positions; clamp blocks at 512.
- Ring DelayLine: capacity frames `cap`; stereo float ring after header; write finiteSample at
  `write` and advance (valid up to cap); read clamps frames to `[1, cap-2]`, linear interpolates
  between `write-offset` and previous, 0 before written (`valid`).
- Input sum: `sum = finiteSample(input + feedback*output)`;
  `filtered = finiteSample(sum - prevIn + dcPole*prevOut)`, `dcPole=exp(-100*pi/sr)`;
  `prevIn=sum`, `prevOut=filtered`; soft clip `x=clamp(filtered*8/15,-1,1)`,
  `next=x*(1.875 + x^2*(-1.25+0.375*x^2))`; written to line.
- Output: `limit(finiteSample(dry*input + wet*output))`; at `dry=1, wet=0`, finite inputs within
  ±15.999 copied bit for bit (including signed zero). `AGM_QUIET` snaps rows, clears `valid`,
  write, grains, countdown, slide, block offset, previous states, RNG seed=1 and scope; delay
  jumps to target. `open` relies on zeroed memory; no allocation/memory calls.

## Memory and module additions

- `sizeof(gd_state)` = 6264 bytes; ring capacity after the sync review fix:
  `ceil(sr*2 + 6*(sr*2.002+2)) + 512 + 3` frames (longest Time 2 s, longest grain 2.002 s;
  still capped under 32 MB as a guard). 44.1 kHz: 618,457 frames, copy 4,953,920 bytes (about
  4.7 MB); 48 kHz: 673,103 frames, copy 5,391,088 bytes (5,264.7 KB); 96 kHz: 1,345,679 frames,
  copy 10,771,696 bytes (about 10.3 MB). No 96 kHz clamping: full capacity at all three rates.
- Module additions: real-unit rows; 20 ms row smoothing per 32-frame block (snap on open, first
  render, `AGM_QUIET`); timing recomputed while rows settle (setting tempo=0 forces the source's
  `set` behaviour); new-grain position clamp to `[0,delay]` during time slides; feedback cap
  `min(0.8, v)` (source 1 never fades; only >0.8 changes, presets max 0.25); input sanitize;
  ±15.999 guard; dry=1/wet=0 bit-exact under 16.
- **View:** 256-entry x 4-frame history from latest rising zero crossing (64 points) plus peak
  meter at 64. **Look:** deep navy/pink, dot knobs, plain letters; own face 1000x560 (6x2 grid)
  and emblem. Panel sections Cloud, Pitch, Mix; Lightpad field drives `time` across and `pitch`
  up. `main` marks time, rate, density, tilt, spread, pitch, dry, wet.
- Declared `loadQ8 = 16` is a provisional guess; measure on iPad mini 7 at 48 kHz, 128-frame
  host buffer before default-on. No listening test yet.

## Local probe (30 Dec 2026)

Built with MSVC (`cl /O2`) against `module.c`:

- State 6264 bytes; copy 4,953,920 bytes at 44.1 kHz, 5,391,088 at 48 kHz (5,264.7 KB),
  10,771,696 at 96 kHz; cap 618,457 / 673,103 / 1,345,679 frames at 44.1/48/96 kHz.
- Defaults: target/delay 15360 frames (0.32 s), period 4799, gain 0.819672, start 11712, range
  3647, peak 5857, end 11714, dry 1.0, wet 0.247501, feedback 0.15, pitch 880.005962 Hz
  (approx +12 semis), detune 1, dcPole 0.993476387.
- Sync default at bpm 120: nearest step to 0.32 s is 0.3333 s -> target 16000 frames; nearest
  step to 1/10 s is 0.09375 s -> period 4499, gain 0.819672.
- `dry=1, wet=0`: 4096 frames bit-exact (exact=1) incl ±15.999, +0/-0, 1e-38, -1e-42; NaN/Inf ->
  0; ±20 -> ±15.999.
- Extreme all rows max (feedback cap .8, ±4.0 sine + NaN/Inf): finite peak 4.0000; post-QUIET
  1000 frames peak 0.
- Feedback row 1 -> 0.800; 1 s of 0.1 noise then 2 s silence drops 9.1 dB at 2 s (the kit's
  30 s never-fades check passes all presets).

## Common test result (module kit on main `5ddd7b1`, 30 Dec 2026)

Run `python modules/kit/check.py modules/atelier.eff.grain-delay` with Python 3.13 + `ziglang`
0.17.1 (main includes PR #249 sine checks and PR #252 never-fades test):

```
== atelier.eff.grain-delay
      one copy: 5264.7 KB
      load: 0.70 % of one core of THIS computer with eight notes, in "Low Drone" (loadQ8 2 here; not the iPad's number)
PASSED: 5 sounds, 0 problems, 0 warnings
OK: 0 problems, 0 warnings
```

Timing noise may change the named sound and percent slightly between runs. `test/check_files.py`:
5 sounds, 0 problem(s). Module-factory checker: 13 modules, 0 problems.

## Moved by something else

A cable can swing a knob over its whole travel many times a second. Mix and Level walk frame by frame. Time moves only the grains still to come: a grain that sounds keeps its own place and its pitch.

## Face

A sea of what was played: it enters on the left and rolls off to the right, two seconds of it. A newt in a teacup sits at Time and fishes grains out
of it: a bubble for each, over the place its sound comes from, as high as it is pitched and as big as it is loud. Its net reaches as far as Spread,
and it flies a kite (Pitch). In the deep: a school of fish (Rate), a puffer (Density), a whirlpool (Feedback), a shell with a pearl for each note
(Chord), a lump of ice that stops the sea (Freeze) and two bottles (Dry, Wet). The module draws all of it itself (`src/drawn.h`, with the pencil in
`src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

It reads the numbers that "What it tells a face that draws its grains" lists.

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## What it tells a face that draws its grains (2 January 2027)

`render` writes fifteen places to `view` from 128 on while somebody looks, one grain to a place, seven numbers each: which grain it is (it
changes exactly when another grain takes the place), how long ago what it plays was played, its pitch, how loud it is in what comes out,
its side, which way it plays, and how far through it is. `src/seen.h` lists them with their scales. A grain keeps its place while it
sounds; with Rate and Density at their most about ten sound at once, so fifteen places hold them all. 65 to 127, the 63
splinters of the face it had before, are no longer written.

Each grain now carries a number of its own, counted from 1, which only the picture reads. The sound did not change:
`python modules/kit/same.py modules/atelier.eff.grain-delay --from 899c810` says it is the same to the last bit in all nine ways of
playing it. The numbers are held against what the knobs give by `modules/kit/test_seen.py`: each grain says the pitch and the way its rows give it.
