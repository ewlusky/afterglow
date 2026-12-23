# ATELIER Synth (work in progress)

A synthesizer of our own for the iPhone and iPad: an app, and in it a plug-in (AUv3) for AUM, GarageBand, Logic and other
hosts. A finger or a host's note goes through the plug-in to the core and is heard: two oscillators (sine, triangle, saw,
pulse, each with its pitch, width and level), a sub and noise, through a filter with drive, under one envelope. More
envelopes, modulation and effects come next, each into a place that is already tested. Nothing here has run on a real iPhone or iPad, or in a real host.

| Folder | What |
|---|---|
| `../Core/synth/` | **SynthCore**, the synth in plain C: up to 16 voices, MPE, no lock, no memory asked for and no system call while it plays, and its own maths, so the same source makes the same sound to the last bit on every chip. `include/synthcore.h` is its whole face and says who may call what. |
| `../Core/synth/synth_params.json` | The one list of parameters. `node apple/Core/synth/tools/gen_params.mjs` makes the C tables from it. |
| `AU/` | The one C function where Apple's audio meets the core. All that runs on the audio thread. |
| `Kit/` | **SynthKit**, Swift, for the app and the plug-in alike: `SynthParam` and `SynthEngine` (the core's table and settings), `SynthPatch` (a sound as a small JSON file), `SynthAudioUnit`, `SynthHost` (the app's own sound), `SynthView` (the proof screen). |
| `Extension/`, `App/` | The plug-in, and the app that carries it. |
| `targets.yml` | Their Xcode targets, which `../project.yml` includes. |

## What is settled for good

A person's projects and patches hold on to these, so they never change:

- **A parameter's number and key** (`201`, `amp.attack`), its unit, its start (a patch from before the parameter was
  there opens with it) and the place of a choice in its list. `synth_params.ids` remembers all there ever were, and the
  generator refuses to give a number again, move a key, narrow a range or put a choice between two others. One that goes
  is written down under `retired`. Until a first build has reached anyone, a line may still be taken out of
  `synth_params.ids` by hand.
- **A value is the thing itself**: decibels, seconds, semitones; in a patch a choice is written by its name. A share of
  the range (0 to 1) would sound different in old projects the day a range grows.
- **The plug-in's component**, `aumu syn1 EvLu`.

**To be settled before the first release.** Patches and the sound a project saves come back by key. Recorded automation may
not: JUCE's authors found that Logic and GarageBand remember an AUv3's parameters by their place in the list, so one more
parameter in the middle, or one less, would move a recorded lane to its neighbour. Record a lane in Logic, open the
project with a build that has one parameter more, and then choose: a list that is complete from the start, spare places,
or new ones only at the end. After the first release a parameter that goes stays in the host's list and does nothing.

## Adding a parameter

1. Write it into `synth_params.json`, with a number from its group's range, and run `gen_params.mjs`.
2. Make it do something in `synth.c`. The bench turns every knob and fails on one that nothing hears.
3. That is all: the host's tree, patches and the proof screen read the table. `golden.txt` must still play as before with
   the new parameter at its start, or old patches would sound different.

If the sound is meant to change, `build/synth-plain/synthtest golden apple/Core/synth/test/golden.txt new` prints the
script with its new hashes.

## The oscillators

A voice is worked out at twice the host's rate (at 88.2 kHz and more, at the host's own), and all voices together are
brought down once. In between, each jump and corner of a wave is rounded by a curve of six samples, and what the rounding
takes from the top is given back by five taps (`synth_osc.h` says how, and whose method it is). `test/osctest.c` holds what
comes out of `synth_render` against each wave's Fourier series, from the lowest A of a piano to the highest key there is.
The marks were set before anything was measured, by where a false tone lies and not by the loudest one alone. A saw, at worst:

| | up to 5 kHz | 5 to 10 | 10 to 16 | 16 to 20 | overtones |
|---|---|---|---|---|---|
| mark | -100 dB | -95 | -90 | -80 | within 0.1 dB |
| host at 48 kHz | -132 | -133 | -118 | -106 | 0.034 |
| host at 44.1 kHz | -139 | -124 | -107 | -98 | 0.034 |

The narrowest pulse, whose own first overtone is weak, is allowed 12 dB more and stays at -84 or under.
`build/synth-plain/osctest table` prints every wave and key. All waves start at nothing and go up together, so two of them
add up and never cancel, and none has a constant part, which a driven filter would hear as a lean to one side.

## The filter

Five types: a ladder of four stages (Low 24) and a state-variable filter (Low 12, Band, High, Notch), with a drive in front
of either. Each is solved on every sample without a delay in its loop, so the cutoff may move as fast as it likes. From
97 % of resonance on it sings, at the pitch the cutoff says and at an even level, and with "Follows the keys" at 100 % the
keys play it. Off is where it starts, and Off changes no bit. `synth_filt.h` says how it works and whose methods it uses.
`test/filttest.c` has the thirteen marks, twelve of them set before there was a filter to measure. The ones one hears:

| | mark | measured |
|---|---|---|
| its shape against the analogue filter's formula, to 10 kHz | 1 dB | 0.76 |
| it sings in tune, 50 Hz to 8 kHz | 3 cents | 0.22 |
| overtones of a driven tone against the circuit's equations, integrated 64 times finer | 0.5 dB | 0.32 |
| false tones of a saw up to C7, driven by 12 dB, filter wide open, to 5 / 10 / 16 / 20 kHz | -90 / -80 / -65 / -60 dB | -91 / -86 / -77 / -74 |
| the same at 36 dB, the end of the knob | -70 / -60 / -50 / -40 | -71 / -66 / -61 / -59 |
| the biggest step when a knob or the type changes under a note, against the sound's own | 1.5 | 1.26 |
| what sixteen notes take, against the same without a filter | 2 times | 1.7 |

At the end of the drive two limits were set after measuring, and say so in the test: 2 dB more to 5 kHz where the host runs
at 44.1 kHz, and 12 and 5 dB more in the first two bands with 60 % of resonance. `build/synth-plain/filttest table` prints
every type and key.

Four voices go through the filter side by side, in the processor's own vectors (`four` in `synth_filt.h`). A voice must
never be able to tell which others lie beside it, or a render cut elsewhere would sound different in the last bit: so
nothing in there may depend on another number of the same vector, and `beside` in the test looks at that.

## Tests

- `sh apple/Core/synth/test/run.sh` (also `asan`, `tsan`, `arm64`), anywhere with clang and Node: the bench, the
  oscillators, the filter, and `golden.txt`, a script of notes, bends, automation and settings that every build must play to the last
  bit.
- `Synth/KitTests/` on a Mac (`xcodebuild test -scheme SynthApp`): the same script through the Audio Unit's render block
  with everything in the host's own list, a project saved and opened again at another rate, and the plug-in found and run
  by iOS in its own process, played and saved.
- `.github/workflows/synth.yml` runs all of it. `testflight.yml` does not send this app anywhere yet.

## What iOS does with a parameter

The host's tree keeps each value itself, and what the engine changes on its own is not seen there: `AUParameter.value`
goes on giving what was last set through the tree (seen in the simulator of Xcode 27; Apple's header only says that the
engine is asked for a value "known to be stale"). So whatever changes a parameter from within the core, as a bend range by
MIDI does, is told to the tree from outside the audio thread: `SynthAudioUnit.catchUp()`.

## Not there yet

Pressure and slide are heard by the core and move nothing until there is a modulation matrix. MPE is the usual lower zone
(channels 2 to 16 are fingers); the notes of an upper zone are played too, as fingers of the lower one, but its own bend
range and its first channel's bend and pedal are not known. The app takes no MIDI of its own (Core MIDI), does not play in
the background, keeps no patches and has no icon. Apple's `auval`, the check a Mac host makes before it opens a plug-in,
has not been run. A host sees the bend range that a controller sent only once the plug-in's screen is open or the project
is saved.
