# SOLO: our own engine for `.Strobe2` presets

SOLO plays preset files of the `.Strobe2` kind exactly as they are written: every control the file holds is read and
honoured, and the aim is that a preset sounds as it does in the original instrument. It is a one-oscillator
analogue-style voice (a main oscillator with sync, a sub oscillator with four waves, noise, three tone tilts), a
four-stage pole-mixing filter with 22 modes, an overdriven amp, three envelopes, an LFO, a ramp, two touch curves and
a matrix of sixteen modulation slots.

**How it was made.** No code and no preset of anyone's is in here. The engine is written from the maker's public
manual and from measurements: the owner's licensed copy of the original plays made-up presets (one control changed
at a time), those recordings stay on the owner's PC, and a judge holds SOLO against them. Every constant that came
from a measurement is marked `LAW` in the code, with what was measured. The laws, the judge, and how the lab works
are written down in the owner's notes repo (`engines/strobe2-laws.md`, `engines/README.md`,
`research/roli/tools/solo-lab`).

| File | What it is |
| --- | --- |
| `solo.h` | the interface: load a preset's text, MPE notes and touch, render |
| `solo_patch.c`, `solo_params.h` | the reader: every control name, its unit, its range; slots and touch curves |
| `solo.c`, `solo_int.h` | voices, modulation, oscillators, filter, amp, the way down from twice the rate |
| `solo_dsp.h` | the small parts: envelopes, the filter's stages, curves |
| `tools/solo_render.c` | `solo_render PRESET EVENTS OUT.f32 [rate] [seconds]`, for the bench and the judge |
| `test/` | `sh apple/Core/solo/test/run.sh [plain|asan]`: made-up presets only |

**State (22 Dec 2026).** Matched to the original within about 0.1 dB on the lab's made-up presets: oscillators,
shapes, sync, tone, stack, pitch, amp and its overdrive, pan, envelopes; the filter's 22 modes at rest, its resonance
up to 95 %, drive from -40 to +24 dB, leak. Open: resonance past 100 %, very hard drive, the slow low cuts after the
filter, the LFO, slots and touch curves (being measured), glide, unison, the arpeggiator. The effects come from the
shared effects module (`apple/Core/rack`, its own branch) and are not in here yet.

**Not in the apps.** Nothing in `apple/project.yml` builds this folder yet, so it changes no app, no TestFlight
build, no `engine.wasm` and no FM-1 package.

Strobe2 is a trademark of its owners; this project is not affiliated with them. The name is used only to say which
preset files SOLO reads.
