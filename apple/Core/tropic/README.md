# TROPIC: an engine for presets of the Equator2 kind

A `.equatorpreset` file's text goes in as it is, and the sound comes out: wavetable, sampler, noise and granular
sources, two filters, the modulation matrix with its touches, envelopes, LFOs, drawn multi-mods and macros, and the
preset's effects. The engine is Solstice (github.com/sabbour/solstice, MIT, Copyright (c) 2026 Ahmed Sabbour, its
LICENSE in `engine/`), with our fixes in it: each found by recording made-up presets in a licensed copy of the
original player and holding the engine against the takes. The fixes, the takes and the lab that makes them are in
the owner's private folder (`engines/equator2.md` and `research/roli/tools/tropic-lab` there;
[HANDOFF.md](../../../HANDOFF.md#the-private-folder) says what that folder is). No preset, sample, wavetable or recording
of anyone's is in here. (Equator2 is ROLI's instrument; this project is not ROLI's and is not endorsed by ROLI.)

Not in an app yet: `apple/project.yml` does not build it, and the TestFlight workflow leaves this folder out of "what
changed in the apps" until it does (`.github/workflows/testflight.yml`; take that line out when an app compiles TROPIC).

| File | What |
|---|---|
| `tropic.h` | the interface, plain C: open a preset from its text, notes and MPE touches at their frames, macros, tempo, render, close |
| `tropic.cpp` | the face over the engine (ours, MIT): a fixed event queue, sets and wavetables taken from the host, nothing allocated while rendering |
| `engine/` | Solstice's engine sources with our fixes in them, its LICENSE, the table of where each control starts (`Baseline.cpp`), and two stand-ins of ours (`AssetDecoder.h`, `juce_dsp/juce_dsp.h`: no JUCE code). `SOURCE.md` names Solstice's commit and every fix |
| `test/` | `sh apple/Core/tropic/test/run.sh`: `face_test.c` on seven made-up presets (`test/made`), plain and then with the sanitizers; `count.cpp` counts allocations |

`engine/` is written by the lab's export (`face/export.sh` there) and not edited here: a change to the sound is made
as a fix in the lab, proved on its takes, and exported again. Solstice's readers of locked files and its plug-in parts
are not in it.

## Sounds come from the host

Nothing is read from disk. A preset names each sample set and each wavetable by its id; at `tropic_open` the engine
asks the host for it through `tropic_assets` (`find_set` for a set: its key map and decoded audio, floats or 16 bits;
`find_table` for a wavetable: cycles of 2,048 samples of 16 bits), copies what it needs, and refuses the preset, with
the reason, if the host has nothing for an id. GlowCore's pack reader gives both by id (`glow_samples_open`,
`glow_table_open`). The five plain wavetables (sine, sawtooth, square, triangle, pulse) the engine knows by itself.

## Building it

C++17, with `-ffp-contract=off` as every native build here (a fused multiply-add changes the sound). The units are
those `test/run.sh` lists; `EffectRackModulation.cpp` brings in `EffectRack.cpp`. It builds against Apple's C++
library (libc++) and GNU's alike: Solstice read a preset's numbers with `std::from_chars` for a double, which Apple's
library lacks on the systems the apps run on, so the fix marked `portable` reads them through `strtod` (the same
numbers to the last bit on every made-up preset the lab has). The engine draws no random numbers from the C++ library
while it plays (only a new preset's id does), so the two libraries play alike; Apple's maths library may still differ
from GNU's in the last bit of a sine or a power.

`tropic_render` takes no lock, makes no allocation, writes no log and lets no exception out; the test counts every
allocation while eight notes play with presses, slides, bends and macros, and finds none. What eight held notes cost
at 48 kHz in buffers of 256, as the test prints it: about 5 to 8 % of one core on the plain made-up presets, 25 to 30 %
on the two made as busy as real sounds (wired as densely: two to four sources, 30 to 55 routes).
A touch (press, slide, bend) moves to each new value along a straight line of about 18 ms, as the original's do, so
the filter and the pitch that follow it are worked out every sample while it moves: with every finger of eight moving,
a slide or a bend costs about 3 % of one core more than before, a press nothing measurable.

## How close it is

It is held against the original by a judge on the owner's PC, where the recordings are. The four real sounds judged so
far that need no sample files pass most of their checks; the newest numbers, and what is still off, are in the private
folder (`HANDOFF-PRIVATE.md`, "Equator2 (TROPIC)"). How sampled sounds compare has only begun to be looked at.
