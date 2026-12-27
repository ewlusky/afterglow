# ATELIER Synth: calls, limits and traps

How it works and how it is tested is in [apple/Synth/README.md](../apple/Synth/README.md). This page keeps what was decided, what failed first, and what is not known.

## Decided, and open until a first build goes out

- A parameter keeps its value as it is (dB, seconds, a choice by name), never 0 to 1. The keys are in `synth_params.ids` and never move. 1200 to 1899 belong to the seven effects, a hundred for each.
- **A new parameter's start must change nothing,** or a project saved before it sounds different: `filter1.type` starts at Off. `golden.txt`'s old checkpoints prove it.
- 32 routes live in the patch and are never host parameters; a host automates the four macros. A route's depth is in its target's own unit, routes add up first, and the target's limits come after.
  A route with a name nobody knows is passed over whole.
- A finger's press and slide freeze when it lifts.
- The effects are the synth's own, not RACK's: RACK is made to play the effects that `.Strobe2` and `.Cypher2` presets name as the original does, oddities included, needs a C library's maths (not the
  same bits on every chip) and costs more than the synth's notes. Ours follow published work, named in `synth_fx.h`.
- A bank of its own sounds: 23 and a plain start, each with a number it keeps for good (`FaceSound.number`).
- Before the first release: **find out in Logic whether adding a parameter moves recorded automation.** JUCE's authors say that Logic and GarageBand recall an AUv3's parameters by place. Then choose: a
  fixed list, spares, or only ever adding at the end.

## What failed first

- **The filter's drive.** A `tanh` in every loop without care for aliasing made false tones at -38 dB and cost 3.4 times as much. What cured it: the drive once, in front, by its mean over three samples, and
  pressing down the oscillators' own false tones from 20 to 48 kHz before the bend. A midpoint between samples did nothing.
- **Four voices side by side** (clang's vector types, no intrinsics) brought the filter from 8.9 to 2.6 % of a core for 16 voices. No lane may depend on another, or cutting a render changes bits (test
  `beside`). `always_inline` is needed, or nothing is gained.
- **A clock common to all voices** (an LFO set to Free) must fall back to the voice's own as soon as a finger moves its rate, and stay there, or it jumps. A route that fades in under 16 ms clicks.
- **"All sound off"** (CC 120) must also stop what one effect still feeds the next. A rest (a filter gone quiet, a value set at once with nobody playing) must fall on its own frame, never on the end of a
  host's buffer. A band that rests must forget its place, or it comes back.
- **The room's loudness** is made at its input, or a new size makes what still rings jump. Great rooms need a longer first step, or they answer, fall silent and answer again.
- **Unison** by pure chance starts one note in ten hollow; so there are sixteen worked-out beginnings for each number of copies, and no two distances are alike.
- **A host resets and puts the next note on the very next frame:** carry a pending reset out before the events. A line that moves is worked out from its place, never added up, or a cut changes the last bit. And -0
  is not 0: the output adds 0 at the end.
- **`AUParameter.value` is cached by iOS.** A value the core changes itself has to be pushed into the tree (`catchUp()`).
- Waiting between samples, not work, is what costs on Apple's chip. `llvm-mca -mcpu=apple-m1` shows it on Linux.

## On a Mac

`sh apple/Synth/mac.sh` puts the app into the Applications folder of one's home; run again, it updates it. Traps on the way there:

- `SUPPORTS_MACCATALYST` must be in the generated project too, not only on the command line. The hardened runtime without a team stops the plug-in (error 4097). From a temporary folder the app never registers.
- SwiftUI's `defaultSize` fixes a Catalyst window to one size for ever: use `requestGeometryUpdate`. In `onAppear` the window's own frame is still zero, which is why the first window opens at the left edge
  ([the cure, untried](../parked/README.md)).
- macOS shows an iPad app at 77 % unless `TARGETED_DEVICE_FAMILY` has 6.
- `privacy.sh` refuses UserDefaults here: the app keeps an empty file instead.
- `auval -v aumu syn1 EvLu` passed on 23 December 2026, with one warning about `CurrentPreset`. List with `auval -l`, never `-a`, which opens every plug-in and hangs.

## Tests that found the real faults

`wild()` in `fxtest.c`: two synths fed the same random events, one whole and one in crumbs, compared bit for bit. Write that first for anything new. After it, breaking the code on purpose: 48 breaks for the modulation, 64 for
the effects, and every round found marks that did not look. A shortened test (`fxtest slow`) must never be the one the breaks are judged with. Before a push, run the quick checks of `synth.yml`: `gen_params.mjs --check`,
`privacy.sh`, `gatetest.sh`, `asctest.mjs`.

## Not known

- How it sounds. The 23 sounds, the waves and the effects were judged by spectra; no ear has judged them.
- A real iPad or iPhone; GarageBand, Logic or AUM and their transport; the Mac's light mode; whether a saved sound survives an update of the Mac app.
- Later, each starting at "changes nothing": a vowel filter, MIDI clock in the app, humming into the microphone as a wave, an App Group so that the app and the plug-in share a person's sounds (that needs a setting on Apple's site).

The synth's code is our own, written from published papers and articles, public manuals and our own measurements. Open projects were read for ideas only, and [docs/cards](cards/README.md) names them.
No code, preset or sound of anyone else's is in it.
