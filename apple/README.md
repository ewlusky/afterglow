# AFTERGLOW and ATELIER as native apps (work in progress)

The native iPhone and iPad apps: Swift on top of the same C engine the FM-1 and the web apps play. This is step 1, the
proof: the engine inside an Audio Unit inside an app, checked against the web engine to the last bit. There is no real
app yet, only a proof screen, and nothing here has run on a real iPhone or iPad.

| Folder | What |
|---|---|
| `Core/` | **GlowCore**: plain C between the engine in `app/` and a native host. No Apple header: built and tested on Linux too. |
| `AU/` | **GlowAU**: the few C functions where Apple's audio and MIDI types meet the engine. They are all that runs on the audio thread and on Core MIDI's thread: no Swift runs there. |
| `Kit/` | **GlowKit**, a Swift framework: `GlowEngine` (settings, notes, names), `GlowAudioUnit` (an instrument: MIDI in, stereo out), `GlowHost` (the audio session and the app's own AVAudioEngine), `GlowMIDI` (every Core MIDI source, cable or Bluetooth). |
| `KitTests/` | The Audio Unit's tests: the golden scripts through its render block, with MIDI in its own event list, and inside an AVAudioEngine. |
| `App/` | AFTERGLOW for the iPhone. For now the proof screen: the sounds, a grid for fingers, the MIDI sources, and what the hardware and the audio thread report. |
| `project.yml` | The Xcode project, made by [XcodeGen](https://github.com/yonaskolb/XcodeGen): `cd apple && xcodegen generate`. |

`.github/workflows/apple.yml` runs all of it on every push: the C tests on Linux and on a Mac, the Audio Unit's tests in
an iPhone simulator, and an unsigned build of the app for a real device. No signed build is ever uploaded.

## Building it on a Mac

```sh
brew install xcodegen
cd apple && xcodegen generate && open Afterglow.xcodeproj
```

The engine always runs at 48 kHz, as it does on the FM-1 and in the pages, so a sound is the same sound everywhere. In
the app, AVAudioEngine converts when the hardware runs at another rate. A host that runs the Audio Unit at another rate
gets a fresh engine at that rate.

## What GlowCore does

- **Two copies of the engine for each instrument.** The engine keeps its state in globals, so `tools/gen.sh` compiles its
  six files once per copy with every external name renamed (`glow_rename.h`, `copies/`). One copy plays on the audio
  thread, the other answers the screens (names, colours, grid notes). Nothing of the engine is shared between threads.
  The build holds two instruments now (`GLOW_ENGINES=2 sh apple/Core/tools/gen.sh` chose that).
- **An exact restart.** Each copy's writable state sits in its own sections, so opening an engine again gives the same
  sound to the last bit as a fresh program does.
- **Any block length from the host.** The engine always renders a fixed quantum (32 frames by default); whatever
  length the host asks for is served from that.
- **Messages without locks.** Four single-writer queues (screen, MIDI, pad, one spare) carry notes and settings to the
  audio thread with a time each; a snapshot for the meters and the clock comes back through a three-buffer mailbox.

`include/glowcore.h` is the whole public face and says which thread may call what.

## Checking it

```sh
sh ipad/build.sh                    # the page's engine (wasm): the judge
node apple/Core/test/golden.mjs     # the judge still gives the committed expectations
sh apple/Core/test/run.sh plain     # the native build against them (also: asan, tsan, arm64)
sh apple/Core/tools/gen.sh --check  # the generated files are what the sources make
```

`test/golden/*.txt` are scripts (notes, settings, loops, effects, drums; no recorded audio). `golden.mjs` plays them
through the page's engine and writes a hash of the sound at each checkpoint into `*.expect`. `run.sh` builds the native
core with clang and wants the same hashes at a quantum of 128 frames, however the host cuts its blocks and however the
messages arrive, then checks that the 32-frame quantum gives one sound in all those ways, then runs the unit and the
thread tests.

The build needs `-ffp-contract=off`: with fused multiply-adds (clang's default on arm64) the sound is no longer
bit-identical to the page's.

## Not checked yet

- Anything on a real iPhone or iPad: latency, load, Bluetooth, the Lightpad and the LUMI keys. That needs a signed
  build, which waits for the Apple Developer membership.
- The ROLI instruments' own protocol (the lights, the Lightpad's modes): the driver in `app/ag_pad.c` is in the engine
  but not yet wired to Core MIDI. For now a pad or keyboard plays through plain MIDI and MPE.
- How a 32-frame quantum sounds next to the page's 128 (`glowtest diff` measures it).
- Denormals on the audio thread, and the jitter of Bluetooth MIDI.
