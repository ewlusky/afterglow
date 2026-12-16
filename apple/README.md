# AFTERGLOW and ATELIER as native apps (work in progress)

The start of the native iPhone and iPad apps. So far there is only **GlowCore**: plain C that sits between the sound
engine in `app/` and a native host (an Audio Unit, Core MIDI, a screen). There is no Swift, no Xcode project, no Audio
Unit and no MIDI code yet, and nothing here has been built with Apple's tools.

## What GlowCore does

- **Two copies of the engine in one program.** The engine keeps its state in globals, so `tools/gen.sh` compiles its
  six files once per copy with every external name renamed (`glow_rename.h`, `copies/`). One copy plays on the audio
  thread, the other answers the screens (names, colours, grid notes). Nothing of the engine is shared between threads.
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

- `run.sh asan`, `tsan` and `arm64` have not been run on the core as it is here.
- Apple's toolchain: the section names and the `section$start$` labels that `tools/gen.sh` writes into `copies/` for
  Mach-O are written from the documentation and have never been compiled.
- How a 32-frame quantum sounds next to the page's 128 (`glowtest diff` measures it).
