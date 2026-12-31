# Pluck Wire

A plucked steel wire for the fingers: it rings where it is struck, goes dull where it is pressed, and the pluck point moves when the finger slides along it. Nothing else in Atelier answers a held finger by moving the pluck along a string.

## What the fingers do

- **Strike** sets the pluck: a hard strike is louder and brighter (more of the upper modes), a soft one quieter and rounder. It is fixed when the note begins.
- **Press** damps the wire while it is held: the decay of every mode gets shorter, so the sound goes dull and short. Pressing a lot makes it nearly mute.
- **Slide** moves the pluck point along the wire while the finger is there: the mix of modes changes. Sliding down (toward the nut) keeps the upper modes and sounds brighter; sliding up (toward the bridge) drops the even modes and sounds duller and fuller.
- **Bend** moves the pitch, as in any note.
- **Lift** lets the wire fall silent faster than it would ring on its own (a quarter of the Ring time).

## How the sound is made

Each note is six modes of a wire, each a turning pointer (a rotation per frame, so the sine costs no table or sine call per sample):

- Mode `k` runs at `f0 * k * sqrt((1 + B k^2) / (1 + B))`, with `B = 0.02 * Stiff^2`. The first mode is exactly the pitch; stiffness pushes the upper modes sharp, as in a real wire.
- Its share is `|sin(k * pi * p)| / k^e`, where `p` is the pluck point (0.1 to 0.5 of the length, from Pick and slide) and `e = 2.6 - 2 Tone - 0.8 Strike`, held between 0.2 and 3. The `sin` term is the pluck comb: at p = 0.5 the even modes vanish.
- Each mode falls away exponentially from its strike. The first mode's time constant is Ring (times 0.25 after lift, divided by `1 + 6 Press` while held). Mode `k` falls `1 / (1 + 0.6 (k - 1))` as fast as the first.
- Shares and levels are walked to their new values once per 32 frames, so turning a knob, sliding or pressing never clicks. Ring, Pick, Tone and Stiff are read once per 32 frames, so a held note hears them.
- Loudness: `0.08 * (0.35 + 0.65 Strike) * Level`, spread to the sides by Width.
- A voice ends when its first mode is below 0.00001 after its note off. Quiet silences in about 1 ms.

## Where it comes from

The code is my own, in MIT. Its shape (the voice table, the walk, the take-the-quietest rule, the `AGM_EXPORT` line, and the file layout) is copied from `atelier.syn.example` (MIT, same author). The sound model is the textbook plucked-string picture: modes with inharmonic stiffness and a pluck-position comb. No code, recordings or presets came from anywhere else. No waves in the folder.

## What it looks like

A dark wood-green stage with three wires across its top and a brass bridge line; the curve above the knobs draws the shape of the newest wire (its first three modes), and the round sound-hole at the right grows with the loudness. The knobs are bars, the labels monospaced. Layout: the example's grid, so the knobs, dials and values sit where the example's do.

## What is unfinished

- Not heard: I cannot listen. Everything about how it sounds is from the numbers only.
- Pick and Tone both change brightness strongly; Stiff changes it very little (about 25 Hz from 0 to 1). I have not decided whether Stiff should do more.
- Load was measured once on one computer, not on an iPad. `loadQ8` is three times that measurement, as the guide says.
- Muted Plink: the check reports that its sound falls 60 dB in 0.02 s, which is much faster than the Ring of 0.18 s it is set to. I have not explained this; it may be how the number is measured for very short sounds.
- The face has not been looked at: I drew the page with the kit's face tool but did not open it.
- Sound families: I used `strings` for the module and `pluck` and `pad` for the sounds; the guide does not say which families a sound may use.
