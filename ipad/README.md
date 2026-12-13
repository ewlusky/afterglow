# The iPad apps

Two separate apps for the iPad share this repo's sound engine (`app/ag_engine.c`, `app/ag_play.c`): the same C that
runs inside the FM-1, compiled to WebAssembly and played in an AudioWorklet.

- **ATELIER** (`atelier/`) – after ROLI Studio. A sound with three named macros and an XY pad (TONE across, SPACE up),
  then Studio's modules in Studio's order: Smart Chords, the three-layer Euclidean arp, four touch-effect pads. Played
  on a 5 x 5 grid (Studio's note-grid colours) that reads strike, press, glide and slide from a finger or an Apple
  Pencil, from a ROLI Lightpad, or from a MIDI keyboard. Test build 0.1: built-in sounds only.
- **AFTERGLOW for iPad** – after NOISE (grid, song view, loops). Not started.

Plan: https://claude.ai/artifact/Vs2eNCQr9TJmFjBYY1XvG6

## Layout

| Path | What |
| --- | --- |
| `core/glue.c` | the engine's exported functions for a page (settings, MIDI, names, grid notes, chords, a snapshot) |
| `core/worklet.js` | the AudioWorklet that plays the engine |
| `core/engine.js` | the page's side: a second copy for names and grid notes, settings sent to both, a ScriptProcessor fallback |
| `core/surface.js` | the touch grid: MPE from fingers and an Apple Pencil (strike, press, glide, slide) |
| `atelier/` | ATELIER's page |
| `build.sh` | builds `dist/` (clang + wasm-ld, wasm32, freestanding; no libc, no maths library) |
| `test/engine.mjs` | the WebAssembly engine under Node |
| `test/smoke.mjs` | ATELIER in headless Chromium: plays, chords, arp, FX, kits, pictures at iPad sizes |

## Build and test

```sh
sh ipad/build.sh
node ipad/test/engine.mjs
python3 -m http.server -d ipad/dist 8099 &
node ipad/test/smoke.mjs            # FALLBACK=1 tests the page without AudioWorklet
```

The built `dist/atelier/` is what goes on evanlusky.com/atelier/.

## Sounds

Public builds carry only the engine's own synthesised sounds. Evan's ROLI sounds (NOISE packs, Studio Drums kits) are
never in this repo, a build or a release: a later version imports them from his own files into the iPad's storage.
