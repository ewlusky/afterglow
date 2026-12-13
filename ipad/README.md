# The iPad apps

Two separate apps for the iPad share this repo's sound engine (`app/ag_engine.c`, `app/ag_play.c`): the same C that
runs inside the FM-1, compiled to WebAssembly and played in an AudioWorklet.

- **ATELIER** (`atelier/`) – after ROLI Studio. A sound with three named macros and an XY pad (TONE across, SPACE up),
  then Studio's modules in Studio's order: Smart Chords, the three-layer Euclidean arp, four touch-effect pads. Played
  on a 5 x 5 grid (Studio's note-grid colours) that reads strike, press, glide and slide from a finger or an Apple
  Pencil, from a ROLI Lightpad, or from a MIDI keyboard. Test build 0.2: the built-in sounds plus a person's own,
  added from zip files on the iPad (MY SOUNDS).
- **AFTERGLOW for iPad** – after NOISE (grid, song view, loops). Not started.

Plan: https://claude.ai/artifact/Vs2eNCQr9TJmFjBYY1XvG6

## Layout

| Path | What |
| --- | --- |
| `core/glue.c` | the engine's exported functions for a page (settings, MIDI, names, grid notes, chords, a snapshot) |
| `core/worklet.js` | the AudioWorklet that plays the engine |
| `core/engine.js` | the page's side: a second copy for names and grid notes, settings sent to both, a ScriptProcessor fallback |
| `core/surface.js` | the touch grid: MPE from fingers and an Apple Pencil (strike, press, glide, slide) |
| `core/zip.js` | a zip reader that reads only the entries it needs (a 350 MB pack is never read whole) |
| `core/packs.js` | what a zip of sounds holds: NOISE packs, rendered drum kits (renders.json), any .sfz |
| `core/library.js` | a person's own sounds on the device (IndexedDB), decoded into a slot of the engine when chosen |
| `core/flac.js` | a FLAC decoder in plain JavaScript: for a browser whose own decoder refuses FLAC |
| `atelier/` | ATELIER's page |
| `build.sh` | builds `dist/` (clang + wasm-ld, wasm32, freestanding; no libc, no maths library) |
| `test/engine.mjs` | the WebAssembly engine under Node |
| `test/smoke.mjs` | ATELIER in headless Chromium: plays, chords, arp, FX, kits, pictures at iPad sizes |
| `test/packs.mjs` | reading packs under Node (made-up packs from `test/fixtures.mjs`, laid out as the real ones) |
| `test/slots.mjs` | sounds in the engine's slots: pitch, loops, one-shots, stereo, velocity layers, memory |
| `test/flac.mjs` | flac.js against files ffmpeg made from made-up signals (`test/flac/`): every sample, every subframe kind |
| `test/mine.mjs` | MY SOUNDS in headless Chromium: zips added, sounds played, kept after a reload, a pack removed (NOFLAC=1: as a browser that refuses FLAC) |
| `tools/packcheck.mjs` | the same code over real packs on a computer: what each gives, the storage and memory it needs |

## Build and test

```sh
sh ipad/build.sh
node ipad/test/engine.mjs
node ipad/test/packs.mjs
node ipad/test/slots.mjs
node ipad/test/flac.mjs
python3 -m http.server -d ipad/dist 8099 &
node ipad/test/smoke.mjs            # FALLBACK=1 tests the page without AudioWorklet
node ipad/test/mine.mjs             # (and here)
```

The built `dist/atelier/` is what goes on evanlusky.com/atelier/.

## Sounds

Public builds carry only the engine's own synthesised sounds. A person's own sounds come from their own files: in
ATELIER, MY SOUNDS > ADD SOUNDS takes zips from the Files app (a NOISE pack as the NOISE app keeps it, a folder of
rendered drum kits with a `renders.json`, or any zip of `.sfz` instruments with their samples). The zips are read on
the iPad, their samples kept in the page's own storage there, and nothing is uploaded. No ROLI audio is ever in this
repo, a build or a release; the tests use made-up packs of sines and clicks.

How a sound plays: its zones (keys, velocity layers, loops, a kit's pads with names and colours) go into one of the
engine's 24 slots (iPad build only, `-DAG_PCM`), its samples as 16-bit PCM at their own rate, stereo kept, read with
Hermite interpolation. A slot holds 512 zones; a sound's samples stay under 128 MB (past that: mono, then the firm
layer), and the slots together under 256 MB (the oldest one no track plays makes room). Loudness is matched to the
built-in sounds (BS.1770 momentary maximum: -11 LUFS melodic, -12 kits). The five dimensions and three macros (TONE,
SWELL, RELEASE; a kit's TONE, PUNCH, LENGTH) are wired as ROLI's own presets mostly wire them.
