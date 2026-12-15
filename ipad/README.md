# The iPad apps

Two separate apps for the iPad share this repo's sound engine (`app/ag_engine.c`, `app/ag_play.c`): the same C that
runs inside the FM-1, compiled to WebAssembly and played in an AudioWorklet.

- **ATELIER** (`atelier/`) – after ROLI Studio. A sound with three named macros and an XY pad (TONE across, SPACE up),
  then Studio's modules in Studio's order: Smart Chords, the three-layer Euclidean arp, four touch-effect pads. Played
  on a 5 x 5 grid (Studio's note-grid colours) that reads strike, press, glide and slide from a finger or an Apple
  Pencil, from a ROLI Lightpad, or from a MIDI keyboard. Since 0.2 a person's own sounds too, added from zip files
  on the iPad (MY SOUNDS). Test build 0.3: DRUMS beside the PLAYER, after Studio Drums (below); 0.3.1: a Lightpad lit
  with the grid, its side button switching PLAYER and DRUMS (below); 0.3.4: the sound back on the next tap after
  iPadOS paused it (a lock, a call, another app).
- **AFTERGLOW for iPad** (`afterglow/`) – after NOISE. NOISE's 5 x 5 grid in the sound's two colours (roots white,
  notes out of the key dark slate but playable; a kit on a 4 x 4 in its own colours), four tracks side by side, and a
  loop on each laid with one tap of the track's square: the same loops as AFTERGLOW on the FM-1 (`app/ag_loops.h`).
  Test build 0.2: a Lightpad lit with the grid, NOISE's way, its side button stepping the tracks (below); 0.3: the
  loops kept through a reload; 0.3.1: the sound back on the next tap after iPadOS paused it; 0.4: an iPhone (below).

Plan: https://claude.ai/artifact/Vs2eNCQr9TJmFjBYY1XvG6

## AFTERGLOW on an iPhone (0.4)

The same page, laid out for a phone (`afterglow.css`, the last block; a screen up to 520 px wide, or up to 520 px tall
on its side). Upright: the selected track's sound, the four tracks (number, name, the loop's square, its line in two
halves), the transport (PLAY, REC, UNDO, where the song is, MIX), then the grid as wide as the screen with its switches
in two rows. On its side: the song beside the grid, the grid as tall as the screen, its switches in a column. **MIX**
swaps the grid for the mixer: each track's three macros, its level, M and the clear, with the key, the scale, the
tempo, the volume, the click, BOUNCE and CLEAR ALL. A finger still on the grid is let go when MIX takes it away.

It needs no install: open the page in Safari, then Share, Add to Home Screen, and it opens full screen (the start
card says so in Safari). Safari has no Web MIDI, so a Lightpad or a keyboard is played from the MIDIWeb Browser app,
as on the iPad. The screen's own edges (the island, the home bar) are the CSS variables `--sat`, `--sar`, `--sab`
and `--sal`, so `test/phone.mjs` can give a desktop browser an iPhone's.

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
| `core/bounce.js` | BOUNCE: what plays (kept by `engine.js` as it plays, from the worklet or the fallback) into a 16-bit WAV, saved through the share sheet or downloaded |
| `core/lightpad.js` | a ROLI Lightpad driven as the FM-1 drives it (the FM-1's `app/ag_pad.c` + `app/ag_grid.c` in the engine): SysEx through Web MIDI, the page's grid painted on it, its side button; the MIDI hookup both pages share |
| `atelier/` | ATELIER's page (`atelier.js`; `drums.js`: DRUMS) |
| `afterglow/` | AFTERGLOW for iPad's page (`afterglow.js`); on an iPhone too since 0.4 |
| `build.sh` | builds `dist/` (clang + wasm-ld, wasm32, freestanding; no libc, no maths library) |
| `test/engine.mjs` | the WebAssembly engine under Node |
| `test/smoke.mjs` | ATELIER in headless Chromium: plays, chords, arp, FX, kits, a paused sound back on a tap, pictures at iPad sizes |
| `test/packs.mjs` | reading packs under Node (made-up packs from `test/fixtures.mjs`, laid out as the real ones) |
| `test/slots.mjs` | sounds in the engine's slots: pitch, loops, one-shots, stereo, velocity layers, memory |
| `test/flac.mjs` | flac.js against files ffmpeg made from made-up signals (`test/flac/`): every sample, every subframe kind |
| `test/mine.mjs` | MY SOUNDS in headless Chromium: zips added, sounds played, kept after a reload, a pack removed (NOFLAC=1: as a browser that refuses FLAC; NOFLAC=empty: one that hands back an empty sound for it, as WebKit can); one's own kits in DRUMS |
| `test/drums.mjs` | DRUMS in the engine under Node: a part of another kit on a pad, PITCH, DECAY, TONE, LEVEL, the hats' choke, the groove's timing, faders, swing, FILL |
| `test/loops.mjs` | the loops in the iPad build under Node, as the song view drives them: the snapshot's loop part, the click, count-in, a take closed on the bar line, playback, layers, UNDO, REC held, mute, a second track, stop and play, clear |
| `test/afterglow.mjs` | AFTERGLOW for iPad in headless Chromium: the grid's colours, a kit's 4 x 4, a loop laid and played back, layers, UNDO, mute, a second track, stop, clear, the switches, sounds, macros, levels, a reload, MY SOUNDS on two tracks, pictures at iPad sizes |
| `test/phone.mjs` | AFTERGLOW at iPhone sizes in headless Chromium, upright and on its side, with an iPhone's own edges: the start card, nothing off the screen, over another part or cut, pads big enough, MIX and back, the phone turned; on the biggest both ways up a pad, a loop, the mixer, the sounds; the Home Screen hint in Safari only |
| `test/fakepad.mjs` | a pretend Lightpad for the tests: settings, API mode, packets written and acknowledged, our program answering once it is all there, its side button; notes anything saved on it |
| `test/lightpad.mjs` | the Lightpad driver under Node against the pretend pad: set up, program in, the grid painted (and the next one), the side button, key/scale/SCALE ONLY/octave, a page hidden and back, a pad that answers nothing or takes no program |
| `test/lightpadpage.mjs` | both pages in headless Chromium with made-up Web MIDI and the pretend pad: LIGHTPAD ✓, the pad holding the screen's grid, the side button (tracks; PLAYER and DRUMS), its notes, no SysEx allowed |
| `test/bounce.mjs` | BOUNCE in both pages in headless Chromium: start, a pad, stop, save (downloaded; and through a made-up share sheet, closed once); the WAV's format, length, the pad in it, only dither before it |
| `test/drumspage.mjs` | DRUMS in headless Chromium: the switch, pads, part swap, knobs, parts browser, GROOVE page, PLAY, FILL, the groove under the keys, kept after a reload |
| `test/decode.mjs` | the apps' decoding in a browser (the browser's own decoder at the file's rate, checked against the file's header; flac.js when it gets a FLAC wrong) against made-up FLACs and WAVs: length, rate, channels, every sample |
| `test/probe.mjs` | a browser's timing as numbers (no checks): timers, frames, the engine's snapshots, a finger to its note |
| `test/browser.mjs` | which browser the page tests run in (BROWSER=webkit: WebKit, Safari's engine) and their fingers (Chromium's own touch input, or made in the page as an iPad sends them: FINGERS=page tries that in Chromium) |
| `tools/packcheck.mjs` | the same code over real packs on a computer: what each gives, the storage and memory it needs |

## Build and test

```sh
sh ipad/build.sh
node ipad/test/engine.mjs
node ipad/test/packs.mjs
node ipad/test/slots.mjs
node ipad/test/flac.mjs
node ipad/test/drums.mjs
node ipad/test/loops.mjs
node ipad/test/lightpad.mjs
python3 -m http.server -d ipad/dist 8099 &
node ipad/test/smoke.mjs            # FALLBACK=1 tests the page without AudioWorklet
node ipad/test/mine.mjs             # (and here)
node ipad/test/drumspage.mjs        # (and here)
node ipad/test/afterglow.mjs        # (and here)
node ipad/test/phone.mjs
node ipad/test/lightpadpage.mjs
node ipad/test/bounce.mjs           # FALLBACK=1 too
node ipad/test/decode.mjs
```

Every page test also runs in WebKit, Safari's engine: `BROWSER=webkit node ipad/test/smoke.mjs` (after `npx playwright
install webkit`). CI does that on a Mac (the `webkit` job in `.github/workflows/ipad.yml`), the nearest thing to an iPad
short of one.

The built `dist/atelier/` is what goes on evanlusky.com/atelier/, `dist/afterglow/` on evanlusky.com/afterglow/.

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

## DRUMS (0.3)

After Studio Drums: the header's PLAYER | DRUMS switches what the screen plays. The Player keeps its sounds, chords
and arp on the engine's track 0; DRUMS plays a kit on track 1, so the two play together. The kits moved from the
Player's browser to DRUMS (a kit the Player had is moved there once).

- **PADS.** Sixteen pads, each a *part*: any drum of any kit there is (the three built-in kits and every kit of one's
  own). A pad's colour is its kind (kicks pink, snares purple, hats orange, toms blue, percussion green), found from
  the drum's name. A pad touched is the one the page shows: ◀ ▶ swap it for the next drum of its kind through every
  kit, PARTS lists them all by kind, and four knobs shape it: PITCH (±12 semitones), DECAY (shorter: a fade after the
  hit; longer: the tail lifted, as a transient shaper's sustain), TONE (a DJ filter: darker to the left, thinner to
  the right) and LEVEL. A double tap puts a knob back. In the engine (`-DAG_PARTS`): a pad's part is a pad of another
  sound, played through the pad's own pitch, decay, filter and level; a closed hat chokes the open ones.
- **GROOVE.** A drummer on the tempo (`app/ag_groove.h`, `-DAG_GROOVE`): five styles (BREAK, STEADY, FUNK, HALF,
  TRESILLO) as weights for each kind of drum on each of 32 sixteenths; four faders for how busy each group is (KICK,
  SNARE and claps, HATS with the open hat and cymbals, PERC with the toms), SWING, VARY (how much it changes from bar
  to bar, the same each time round four bars) and the pads it plays. FILL, held, rolls the snare to the toms; the bar
  after it opens with a crash. It runs on the loops' clock (`app/ag_loops.h`), so a groove and the keys keep time
  together, and the PLAYER shows ■ GROOVE to stop it.

## BOUNCE (AFTERGLOW for iPad 0.2.1, ATELIER 0.3.2)

A tap starts it, a tap stops it, a tap saves it: what plays goes into a 16-bit stereo WAV at the iPad's own rate
(48 kHz), named after the app and the time. An iPad offers the share sheet (Save to Files, AirDrop, another app); a
computer downloads it; if the share sheet is closed the take is kept for another tap. The worklet sends the output a
quarter of a second at a time while it runs (the fallback keeps it directly), dithered to 16 bits on the page; at most
10 minutes (about 115 MB in memory), then it says FULL.

## A Lightpad on the iPad (AFTERGLOW for iPad 0.2, ATELIER 0.3.1)

In the MIDIWeb Browser app (Web MIDI with SysEx; Safari has none) a Lightpad is driven by the FM-1's own driver,
compiled into the iPad engine and run by the page's copy of it (`g_pad_*` in `core/glue.c`, `core/lightpad.js`):

- `app/ag_pad.c` sets the pad up and keeps it in step: MPE on channels 2-16, glide range 48, slide on CC 74 measured
  from where the finger lands, the feel, and its own key, scale, octave and grid (5 x 5, or 4 x 4 for a kit) the same
  as the screen's, so its notes are the screen's notes.
- `app/ag_grid.c` puts AFTERGLOW GRID (`pad/AfterglowGrid.littlefoot`) into the pad's memory, never its firmware and
  never as its default program (the pad runs its own again when it is let go), then the page paints its grid on it:
  the screen's own colours (a person's own sounds in their pack's colours), a new track sweeping in from its side.
- The side button: AFTERGLOW for iPad's next track; ATELIER's PLAYER and DRUMS. A pad that takes no program still
  plays, and its side button (which then steps its own grid) still steps the tracks.
- The header says LIGHTPAD … while it is set up, LIGHTPAD ✓ when it shows the grid, LIGHTPAD when it only plays (no
  SysEx allowed, or no answer). A page hidden more than 3 s links again (the pad lets our program go 5 s after the
  last ping, and the page's timers stop while it is hidden).
- Not yet tried with the real pad from an iPad: Bluetooth (and USB through a camera adapter) are the open questions.
  The FM-1 runs the same driver over USB.

## AFTERGLOW for iPad (0.1)

After NOISE, played the way NOISE played, with AFTERGLOW's engine and its loops. The grid plays the selected track;
the song view beside it (above it, upright) shows the four tracks.

- **The grid.** 5 x 5 in fourths from the key's root (or only the scale's notes: SCALE ONLY). A pad's colour is the
  sound's two colours round the octave (NOISE: the gradient at the note's place in the octave), the root white, a note
  out of the key dark slate (NOISE's `0x373744`) and still playable. A kit plays on a 4 x 4 in its pads' own colours,
  with their names. What a track plays lights its pads, a loop's notes too. The one-tap switches below it: OCT − / +
  (the track's octave), SCALE ONLY, CHORDS (Smart Chords), ARP (the three-layer arp), SUSTAIN (held).
- **The tracks.** Each: its number and sound (tap: the grid plays it; the header's ◀ ▶ and the sound's name choose
  its sound, built-in or one's own), its loop's square, its line (bars and layers), its sound's three macros (drag
  across; a double tap: the middle), its level (a fader with a meter in it; a double tap: 0.8), M (mute) and ✕ (two
  taps: the loop goes). Defaults as the FM-1's: AFTERGLOW, WARM PAD, SUB PRESS, GLOW 808.
- **A loop.** The track's square is the FM-1's REC button for that track (it also selects it): a tap on an empty one
  gives a bar of count-in (a red dot with the beats to go), then the take (a red ring); a tap closes it on the bar line
  nearest (1 to 8 bars; later loops 1, 2, 4 or 8 times the first one's bars, so they line up); a tap on a loop lays a
  layer over it (red ring round the pie) until the next tap; held a second, the last layer goes (a white ring fills
  while it is held). While a loop plays its square is a pie going round in the track's colour, its bars in the middle
  and a dot a layer; stopped, it is filled. The loops keep the touches, so they play through Smart Chords and the arp
  and follow the tempo.
- **The transport.** PLAY (the loops stop, or play from the top; no loop yet: the selected sound's phrase), REC (the
  selected track's, held a second: undo), UNDO, the bar and beat (or the count-in), CLICK (RECORDING, ALWAYS, COUNT-IN,
  OFF: no count-in), CLEAR ALL (two taps). The player's messages show under it (as the FM-1's screen says them).
- The loops live in memory: they go with a reload (keeping and exporting them comes later). The settings (sounds,
  macros, levels, mutes, octaves, switches, key, tempo, click) are kept.
- MY SOUNDS is ATELIER's: the same storage on the same site, so a pack added in either is in both.
- The page's own copy of the engine never plays, so it never takes PE_SELECT: `g_view` (`agp_view`, iPad build only)
  tells it the track the grid shows, so a kit's 4 x 4 and a melodic 5 x 5 come out right.
- Found with it: a loop whose last block of a time round ended right on its end (at 48 kHz and 128 frames, every time
  at 100 or 120 BPM) went silent from its second time round, on the FM-1 too (there now and then). `lp_block` now goes
  round on `b == L`; `bench/looptest.c` and `test/loops.mjs` check it.
