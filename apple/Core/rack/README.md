# RACK: the effects behind a ".Strobe2" or ".Cypher2" voice

A preset of the ".Strobe2" or ".Cypher2" kind names six effects, in two chains of three (A = places 1 to 3, B = places 4
to 6), out of 29 kinds, with every control's setting and which of the synth's modulation slots move it. RACK reads that
part of the preset as it stands and plays it on one stereo bus for all voices. SOLO (`../solo`) and the Cypher2 engine
both use it. Plain C, all memory taken in `rack_new`, nothing allocated while it plays.

Strobe2 and Cypher2 are synthesizers by FXpansion, later part of ROLI. This project is not made, approved or supported
by them; the names are used only to say which files RACK reads. Each kind is written from the maker's public manual
(its effects chapter), from published designs named in the source, and from measurements of how a licensed copy
answers made-up presets. No code, preset or recording of theirs is in here.

## The one thing to know when using it

The original runs its effects at **twice the output rate**, before the way down: make the rack with
`rack_new(2 * output rate)` and give it the voices' sum at that rate. (Measured: the EQ-Filter low-pass nulls to
-103.6 dB against ours at 88.2 kHz, -62 dB at 44.1 kHz.)

## Interface

`rack_new(rate)`, `rack_load(r, xml, len)` (the preset's EffectNodes), `rack_tempo`, `rack_song(r, beat)` (where the
host's song stands; the rack counts on by its tempo, from 0 at `rack_new`), `rack_set(r, &rack_ctl)` (the
synth's own power, per-place power and chain mixes, and what each of its slots gives for the newest voice) once a block,
`rack_render(r, al, ar, bl, br, outl, outr, frames)`, `rack_quiet`. Controls are worked out every 16 frames inside.

| File | What |
|---|---|
| `rack.h`, `rack_int.h` | The interface; the small parts every kind shares. |
| `rack.c` | Places, chains, slots on effect controls, loading. |
| `rack_text.c` | A control's text (`-6 dB`, `1/8 note`, `250 Hz`) into its value; the EffectNodes reader. |
| `rack_eq.c` | Gain, EQ-Filter, EQ, EQ-6F, PitchEQ, Amber Formants. |
| `rack_delay.c` | Delay, DirtyDelay, PatternDelay. |
| `rack_mod.c` | Amber Chorus, Chorus, Flanger, Phaser, PhaseArray, FreqShift, RingMod, RingModAnalog, Filter Mod. |
| `rack_dirt.c` | Drive, BitCrusher, DirtyDAC, Enhancer. |
| `rack_dyn.c` | Comp Chan, Comp Bus, Comp VCA, NoiseGate, EnvShaper. |
| `rack_verb.c` | FXverb, TinCanVerb. |
| `tools/rack_render.c` | A preset and a sound file through the preset's effects, for the judge and the bench. |

## How a kind is proved

On the owner's PC, the studio lab plays one effect at a time in a made-up voice (850 takes) and records the same input
dry. The judge feeds that dry take through RACK at twice the rate and prints the null, lag, level, spectrum and envelope
differences against the original's take. A constant still guessed is marked `LAW` in the source. What has been measured,
kind by kind, is kept in the owner's private notes. Measured on 22 Dec: WetMix runs in a straight line from dry to wet
in most kinds, while the Delay and TinCanVerb keep both at full up to the middle (`both_full`); the Phaser (50 takes,
the original's null under -49 dB but for the highest corner and Res 95 %) is described in `rack_mod.c`; in the lab the
player's song stands at beat 1 at a take's first frame.

## Tests

`test/solotest.c` (run by `sh apple/Core/test/run.sh`): a made-up preset's effects are read whole, Gain at -6.02 dB
halves the sound, the sound is the same however the blocks are cut, a delay rings out into `rack_quiet`, and every cut
of the file is read or refused (solotest's damaged-numbers check runs the effects too). A setting past its control's
way is read as the way's end. Known: switching a place's power acts at once, and a place switched off keeps its
echoes for when it comes back. SOLO plays RACK since 22 Dec; TRIO doesn't yet. Not built into an app yet.
