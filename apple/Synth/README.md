# ATELIER Synth (work in progress)

A synthesizer of our own for the iPhone and iPad: an app, and in it a plug-in (AUv3) for AUM, GarageBand, Logic and other
hosts. So far the skeleton stands and is played end to end: a finger or a host's note goes through the plug-in to the
core and is heard. The sound is one plain tone with an envelope; oscillators, filters, modulation and effects come next,
each into a place that is already tested. Nothing here has run on a real iPhone or iPad, or in a real host.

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

- **A parameter's number and key** (`201`, `amp.attack`), and the place of a choice in its list. `synth_params.ids`
  remembers all there ever were: the generator refuses to give a number again, move a key, narrow a range or put a choice between
  two others. One that goes is written down under `retired`.
- **A value is the thing itself**: decibels, seconds, semitones; in a patch a choice is written by its name. A share of
  the range (0 to 1) would sound different in old projects the day a range grows.
- **The plug-in's component**, `aumu syn1 EvLu`.

## Adding a parameter

1. Write it into `synth_params.json`, with a number from its group's range, and run `gen_params.mjs`.
2. Make it do something in `synth.c`. The bench turns every knob and fails on one that nothing hears.
3. That is all: the host's tree, patches and the proof screen read the table.

If the sound is meant to change, `build/synth-plain/synthtest golden apple/Core/synth/test/golden.txt new` prints the
script with its new hashes.

## Tests

- `sh apple/Core/synth/test/run.sh` (also `asan`, `tsan`, `arm64`), anywhere with clang and Node: the bench, and
  `golden.txt`, a script of notes, bends, automation and settings that every build must play to the last bit.
- `Synth/KitTests/` on a Mac (`xcodebuild test -scheme SynthApp`): the same script through the Audio Unit's render block
  with everything in the host's own list, a project saved and opened again at another rate, and the plug-in found and run
  by iOS in its own process, played and saved.
- `.github/workflows/synth.yml` runs all of it. `testflight.yml` does not send this app anywhere yet.

## Not there yet

Pressure and slide are heard by the core and move nothing until there is a modulation matrix. MPE is the usual lower zone
(channels 2 to 16 are fingers); a controller that asks for an upper zone is played as if it had not. The app takes no MIDI
of its own (Core MIDI), does not play in the background, keeps no patches and has no icon. Apple's `auval`, the check a
Mac host makes before it opens a plug-in, has not been run.
