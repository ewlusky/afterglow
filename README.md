# AFTERGLOW

*What still glows after NOISE went dark.*

AFTERGLOW is a firmware for the Mvave FM-1 that plays the way ROLI's NOISE app played a Lightpad: four tracks, each a
sound with two colours of its own, the pad lit in those colours with the root white and the scale showing, and every
finger free to glide, press and slide. It takes what NOISE and ROLI Studio did well and rebuilds it on the FM-1's own
chip: a small synth engine with a touch matrix for every sound, three named macros a sound, kits, echo and room, and
ROLI Studio's fourteen touch effects.

Status: **0.3, in development.** Not yet released. 0.2 added sample banks (your own sounds next to the built-in ones);
0.3 adds the FX page: Studio's touch effects, punched in from the FM-1's top row of keys.

## Playing it

| Control | What it does |
| --- | --- |
| Pad, keys | play the selected track (the keys with their velocity and pressure; a kit from its first drum) |
| SEL, ENV, LFO, EDIT | select track 1 to 4 (the pad's side button steps them too) |
| FX tapped | the FX page (from any page), or back: see below |
| FX + a track's button | mute it, or bring it back |
| PRESET | the selected track's sound (31: keys, plucks, basses, leads, pads, effects, 3 kits) |
| SELECT | the track (on the FX page: the effect; on SETUP: the row; on PAD LINK: the pad) |
| K1 K2 K3 K4 | SOUND page: the sound's three macros (named for what they do) and SPACE |
| ALGO, or HOME tapped | the knobs' page: SOUND, MIX (LEVEL, PAN, OCTAVE, TEMPO), KEY (KEY, SCALE, PAD NOTES, PAD FEEL), FX |
| OCT- / OCT+ | the keys and the pad an octave down or up (both: the middle); FX + OCT: the key |
| ARP | tapped: notes ring on until the next tap; held: while it is held |
| PLAY | the selected track plays a phrase of its sound, round and round: a way to hear a sound without a pad |
| GLO | PAD LINK (Bluetooth or the USB port behind a powered hub), then SETUP, then back |
| HOME held | PAD CHECK: what the pad is and the five values of the last touch |
| SAVE | keeps the settings (on PAD LINK: links the pad picked) |

The pad: a ROLI Lightpad Block (M) over Bluetooth MIDI, or on the USB port behind a powered hub. AFTERGLOW sets it up
each time it links (MPE, bend range, slide, sensitivities, key, scale, grid) and loads its own program, AFTERGLOW GRID,
into the pad's memory (never saved on the pad, never its firmware: unplugged, the pad runs its own program again).
Any other MPE controller plays it too; a keyboard on MIDI channel 1 plays the selected track with its wheels and pedal.

With nothing in the headphone jack the FM-1's speaker plays one channel, so AFTERGLOW sends it a mono mix.

## Effects: the FX page

ROLI Studio's touch effects (its Fused presets), rebuilt from Studio's own recipes: each comes on while it is touched
and leaves its own tail when let go, as in Studio. Seven slots hold one each. Tap FX: the top row of keys (C#5 to G5)
are the seven slots, and the twenty keys below go on playing.

| On the FX page | What it does |
| --- | --- |
| a top-row key held | its slot's effect on; let go, its tail (a filter closes in 11 ms, the dub delay rings for 8 s) |
| K1 K2 K3 | the slot touched last: its effect's two named macros (X, Y) and its depth (Z) |
| K4 | LATCH: right, the effect stays on without a key; left, off again (never saved) |
| SELECT | the slot's effect, its macros as that effect comes |
| FX tapped | back to the knobs' page before |

The fourteen: LOW & HIGH (low-pass to the left, high-pass to the right), LOW-PASS, HIGH-PASS, WOBBLE (an LFO on the
cutoff, in time), CRUSH LOW and CRUSH HIGH (fewer bits, a lower rate, a filter), SOFT DRIVE and HARD DRIVE (their level
held as the drive rises), EMULSION (two moving delays, a little drive), WOBBLER (wow, the tape dipping now and then),
DUB DELAY (a touch opens it, the repeats build), FRAGMENTS (beat repeats and tape stops, at random), STRANGE DREAM (the
tape stopping over and over, into a delay) and VARIVERB (the room opened wide, held for 9.75 s). When two engaged slots
want the same kind of processor (two filters, say) the newest touch has it. The screen shows the slot's X and Y as a
dot (more of what the names say to the right and up), Z as a bar, and the seven slots lit as they play; the top row's
lights do the same. Every effect is checked on the bench to be heard, every macro to move it, and every tail to end.
On a real FM-1, CHOIR (the heaviest voice) with ten keys held runs at 64 % load; one effect adds 3 to 6 %, all seven
latched together 16 % (82 % at the peak), with no dropout. On the pad, an FX screen of its own comes once a Lightpad
session has shaped it.

## Sounds

Every sound is synthesised on the FM-1: two oscillators (a wave, a wavetable or an FM pair) with a sub and noise, a
filter with drive, two envelopes, an LFO and a matrix that the five dimensions of touch (strike, press, glide, slide,
lift) and the three macros play. They are loudness-matched on the bench (-11 LUFS momentary for a note, kits -12 for a
groove), and every macro and touch is checked to be heard (`sh build.sh check`).

No ROLI audio is in this repository or in any build of it.

## Your own sounds: a sample bank

The FM-1 keeps one sample bank in the flash its firmware leaves free (about 377 KB): up to 16 sounds of your own after
the 31 built-in ones, chosen with PRESET like any other, played with the same touch, macros and colours. A bank is
made on your computer from sounds you own, such as your NOISE packs (any `.sfz` too), by `tools/bank/agbank.mjs`:

- `node tools/bank/agbank.mjs list FOLDER` lists the NOISE packs' sounds under a folder and which have their samples;
- `node tools/bank/agbank.mjs build bank.json my.agb` makes a bank of the sounds `bank.json` names (the file's
  header says how), fitted to the flash: a few zones an instrument, each a short attack and a seamless loop with the
  natural decay carried by the envelope, and kits as one-shots with NOISE's own pad colours, all coded with QOA's
  3.2 bits a sample;
- `info` says what a bank holds, `wav` writes its samples as the FM-1 plays them, to listen to first.

To write it, open `tools/bank/send.html` in Chrome or Edge (straight from the disk), press Connect, choose the `.agb`
and press Write: over USB MIDI, every 512 bytes answered and the whole checked before the FM-1 keeps it (about 35 KB
a second, so a full bank in 11 seconds; the sound may stutter while the flash is written). The protocol is in
`app/app.c`, the page's half in `tools/bank/agb.mjs`. The bank stays when AFTERGLOW is reinstalled or updated; another
firmware may write over that flash, and then AFTERGLOW simply has no bank until you write it again. A bank stays on the
computer that made it and the FM-1 it was written to: nothing of it belongs in a repository or a build. SETUP's SAMPLE
BANK row shows the one there.

## Building

- `sh build.sh check`: the engine and the player on the bench (a C compiler and Node: a made-up test bank is coded by
  `tools/bank`, then decoded and played by the engine). `PAD=1` adds the pad's program, compiled and run in ROLI's own
  LittleFoot VM (g++ and git).
- `sh build.sh host`: the app in fm1-base's host simulator, its scripts in `app/tests`.
- `sh build.sh package`: the FM-1 package (JieLi's toolchain; `.github/workflows/fm1-build.yml` does it on GitHub).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and felucca-bsp by Leo Kuroshita
(MPL-2.0), with Henri David's Bluetooth stack. The pad's protocol follows ROLI's roli_blocks_basics (ISC). The player,
the pad's setup and the wavetables come from [FINGERPAINT](https://github.com/ewlusky/fingerpaint), by the same author.

## Licence

MIT, see [LICENSE](LICENSE).
