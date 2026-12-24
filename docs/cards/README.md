# Reference cards

What good open-source projects do, read in their code and held against ours. One card per kind of task, each opening with `read-when:`, written
for whoever does the work, a model above all. The numbers were measured and not rounded to please.

| You are about to... | Read |
|---|---|
| touch an oscillator, filter, saturator, smoother, coefficient or denormal guard | [dsp-core.md](dsp-core.md) |
| add a synth engine, drum voice, physical model, reverb, chorus or delay; or take code from somewhere | [voices-fx.md](voices-fx.md), and the licence column of [SOURCES.tsv](SOURCES.tsv) |
| work on the audio unit, anything on the audio thread, MIDI in and out, host sync | [ios-auv3.md](ios-auv3.md) |
| change the app round the engine (session, background, memory, files), or prepare an upload to Apple | [ios-app.md](ios-app.md) |
| write or change a program that runs on the Lightpad or the LUMI (`.littlefoot`), or its loader | [littlefoot.md](littlefoot.md) |
| draw with Metal: glow, trails, curves, scopes, frame timing | [metal-ui.md](metal-ui.md) |
| let a person send a modulation to a control: the drag, the meters, the table; or decide how a route is kept | [mod-routing.md](mod-routing.md) |
| decide which note gives way when the voices run out, what a one-voice sound does, a key struck again, the pedal | [voice-manager.md](voice-manager.md) |
| play samples from the disk, or fit big sounds in memory | [sample-streaming.md](sample-streaming.md) |
| work on scales, chords, arpeggios, rhythm, melody | [music.md](music.md) |

## How a claim is tied to its source

A claim that rests on code carries `@src ID PATH#Ln "anchor"`. `ID` is a row of [SOURCES.tsv](SOURCES.tsv): the project, the commit that was read, and what
its licence lets an MIT project take. What was not checked says so (`[unverified here]`, `proposed`, `not yet read`).

`sh docs/cards/judge/run.sh` checks the cards again: it measures our engine's own maths, reads every `@src` at its pinned commit from GitHub, compares the chord
rules, shows how stepped a finger's glide arrives, counts how dense the reverb is, and looks for lines in our pad programs that mean something else than in C. It
needs a C compiler, Python and the network, and takes about a minute. On 24 December 2026 all 209 pointers pass. **Two of the maths checks fail, and are known:**
long one-pole time constants drift past about 5 s, and the plain sawtooth's false tones at C6 miss the mark by 0.02 dB. [dsp-core.md](dsp-core.md) has the cures for the
first and why the second is not worth one. So the script ends with an error today. The marks were set before measuring and are not moved to make a run pass. `sh docs/cards/judge/littlefoot.sh` is apart,
because it builds ROLI's own compiler first.

To read a source at its commit: `git init x && git -C x fetch --depth 1 --filter=blob:limit=2m https://github.com/PROJECT COMMIT && git -C x checkout FETCH_HEAD`.

From projects under the GPL or AGPL we take ideas and measurements in our own words, never code.
