# TRIO: an engine for presets of the Cypher2 kind

Plain freestanding C (no Apple header), MIT. Three oscillators whose waves morph, frequency modulation through zero,
sync, ring, two shaper-and-filter paths and a matrix of 24 modulation slots, reading a `.Cypher2` preset's text as it
is (`trio_patch.c`). Written from the maker's public manual and from measurements of how a licensed copy answers
made-up presets; the specification and every statement it rests on are in the owner's private folder
(`engines/cypher2-spec.md` there; [HANDOFF.md](../../../HANDOFF.md#the-private-folder) says what that folder is). No code,
preset or recording of anyone's is in here.

Not in an app yet: `apple/project.yml` does not build it, and the TestFlight workflow leaves this folder out of "what
changed in the apps" until it does (`.github/workflows/testflight.yml`; take that line out when an app compiles TRIO).

| File | What |
|---|---|
| `trio.h` | the interface: load a preset, notes and MPE touches, render (with the preset's effects, or the two buses before them) |
| `trio.c` | voices, oscillators to amp, the way down from twice the rate (an elliptic half-band) |
| `trio_osc.h` | the oscillator: a rounded step for every corner of the wave, the morph and the sine bend |
| `trio_move.h` | envelopes, LFOs, ramps, curves, Maths (the same laws as the Strobe2 kind; to be shared) |
| `trio_dirt.h` | analogue noise: the hum and hiss Level, Hum Hiss and Tone let into the pitch, the oscillators and the amp |
| `trio_dice.h` | the random sources: five generators a voice (Rand, MRand, VMRand, Noise, Drift) and their pink sum |
| `trio_patch.c`, `trio_params.h` | the 297 controls, their texts and units; slots, sources and depths |
| `../band/band_seq.c` | the step page beside the synth: Step Seq's notes, its lanes (the StepSeq sources), its clock (`../band/sequencer.md`); compile it with TRIO |
| `tools/trio_render.c` | a preset and a list of events into a raw file, for the bench and the judge, in the lab's buffers and calls |
| `tools/trio_read.c` | what the reader made of a preset |
| `test/` | `sh apple/Core/trio/test/run.sh`: checks on made-up presets and made-up pages (plain, then with the sanitizers) |

A constant of the instrument is marked `LAW` in the source with how it was found: "measured" (on the lab's takes of
made-up presets, with the take named) or "guess" (from the manual's words, or from the Strobe2 kind, until measured).
The effects after the voices are the shared rack's (`apple/Core/rack`, built apart): `trio_render` plays them at the
voices' rate, before the way down, fed bus A and bus B, with one voice's slots (`fx_voice`: while the step page is on,
voice 1 and then the voice of each arpeggio step from the first place of its list; with it off, the newest note; rack-q8
statement 6) and the preset's FX power, chain mixes and Parallel switch (statement 49); `trio_render_buses` gives the
two buses before them. `trio_render` hands the engine a macro turned after the start from the next 512-frame buffer,
as the player does once the lab waits for each macro to land, and reads the judge's `part` and `unheard` lines: where
each of the lab's calls begins, and the second the player runs unheard after a macro set while nothing sounds.

The judge that holds TRIO against the original runs on the owner's PC, where the recordings are (they never leave it):
the lab's made-up presets and their takes, rendered by `tools/trio_render.c` and compared take by take.
