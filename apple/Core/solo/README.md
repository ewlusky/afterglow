# SOLO: an engine that plays ".Strobe2" presets as they are

SOLO is our own one-oscillator analogue-style synthesizer in plain C. It reads a preset file of the ".Strobe2" kind
(an XML list of controls, sixteen modulation slots, five touch curves, two drawn curves, key tables, effects and an
arpeggiator) and plays it as an MPE instrument. It is rebuilt, part by part, from the maker's public manual and from
measurements of how a licensed copy of Studio Player answers made-up presets. No code, preset, recording or table
measured from the maker's sound is in here.

Strobe2 is a synthesizer by FXpansion, later part of ROLI. This project is not made, approved or supported by them; the
name is used only to say which files SOLO reads.

| File | What |
|---|---|
| `solo.h` | The interface: `solo_new(rate)`, `solo_load(s, xml, len)`, MPE notes and touches, five macros, `solo_render`, and `solo_host_call` for a host that knows its calls (the effects never run a block past one). |
| `solo_params.h` | Every control of a preset: its name in the file, what its text means, its value in a new voice. |
| `solo_patch.c` | A preset's text into numbers: controls, slots and what each slot moves, touch curves, effects as text, drawn curves, key tables, arpeggiator steps. |
| `solo_dsp.h` | The parts of a voice: rounded steps for the waves, envelopes, LFO, ramp, touch curves, the filter. |
| `solo.c` | Voices, what moves them, the sound, the effects (RACK, `../rack`, at twice the rate), and the way down. |
| `tools/solo_render.c` | A preset and a list of events into a file of samples, for the judge and the bench; it calls the engine as the lab's player did (each part a call, then a second at a time). |

## How a constant gets its value

A number that belongs to the original instrument is marked `LAW` beside it, with what it was read from. The laws that
are settled, with the lab group each was read from, are written in the owner's private repo
(noisier-handoff `engines/strobe2-laws.md`); the judge that holds SOLO against Studio Player runs only on the owner's PC,
where the recordings are (noisier-handoff `research/roli/tools/solo-lab/`). A law changes when a measurement says so,
never by ear.

## Tests

`sh apple/Core/test/run.sh plain` (and `asan`, `arm64`) builds `test/solotest.c` with SOLO and RACK and plays a preset
made up in that file: it is read whole, every sample is a number, the sound is the same in any size of block and on any
run, a note ends in silence, every cut of the file is read or refused, and a preset with damaged numbers ("nan",
"1e999", a setting far past its control's way) still plays numbers. A number gone bad anyway silences the engine and
starts it clean.

## Not done yet

The arpeggiator and the step sequencer, analogue dirt, resonance past 100 %, and the laws still marked open in
`engines/strobe2-laws.md`. Two small faults are known: a note arriving inside a control period moves every voice's
time on by up to 7 frames, and a voice held for more than six hours overflows its sample count. Not built into an app
yet.
