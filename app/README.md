# AFTERGLOW for the FM-1: the manual

*What still glows after NOISE went dark.*

This is the firmware for the Mvave FM-1. The native apps and the synth have [pages of their own](../README.md). Paths below, such as `tools/bank`, start
at the top of the repo.

AFTERGLOW is a firmware for the Mvave FM-1 that plays the way ROLI's NOISE app played a Lightpad: four tracks, each a
sound with two colours of its own, the pad lit in those colours with the root white and the scale showing, and every
finger free to glide, press and slide. It takes what NOISE and ROLI Studio did well and rebuilds it on the FM-1's own
chip: a small synth engine with a touch matrix for every sound, three named macros a sound, kits, echo and room, ROLI
Studio's fourteen touch effects, and Studio's two note modules, Smart Chords and the three-layer arp.

Status: **0.10, in development.** Not yet released. 0.2 added sample banks (your own sounds next to the built-in ones);
0.3 the FX page (Studio's touch effects, punched in from the FM-1's top row of keys), Smart Chords on SEQ and Studio's
three-layer arp on ARP; 0.4 a loop on every track, laid with REC and played with PLAY, in bars that line up, and 0.4.1
the speaker's voice; 0.5 the pad's own screens (its side button held), TRACKS first; 0.6 CHORDS: the key's chords in
seven columns and a strip of strings to strum; 0.7 ARP: the arp's three layers as lanes of steps, turned, thinned,
filled and muted by touch while they play; 0.8 FX: four of the effects as XY zones, a quarter of the pad each; 0.9
keeps the loops through a power-off (SAVE held); 0.10 makes the bank on the FM-1 from a USB stick, and leaves any
device that is not a Lightpad (a LUMI keyboard) as it is.

## Playing it

| Control | What it does |
| --- | --- |
| Pad, keys | play the selected track (the keys with their velocity and pressure; a kit from its first drum) |
| SEL, ENV, LFO, EDIT | select track 1 to 4 (the pad's side button steps them too) |
| the pad's side button | tapped: the next track; held: the pad's five screens (see The pad's screens) |
| FX tapped | the FX page (from any page), or back: see below |
| FX + a track's button | mute it, or bring it back |
| PRESET | the selected track's sound (31: keys, plucks, basses, leads, pads, effects, 3 kits) |
| SELECT | the track (on the FX page: the effect; CHORDS: the chords' type; ARP: the preset; SETUP: the row; PAD LINK: the pad) |
| K1 K2 K3 K4 | SOUND page: the sound's three macros (named for what they do) and SPACE |
| ALGO, or HOME tapped | the knobs' page: SOUND, MIX (LEVEL, PAN, OCTAVE, TEMPO), KEY (KEY, SCALE, PAD NOTES, PAD FEEL), FX, CHORDS, ARP |
| OCT- / OCT+ | the keys and the pad an octave down or up (both: the middle); FX + OCT: the key |
| SEQ | tapped: the selected track's chords on or off; held: the CHORDS page (see below) |
| ARP | tapped: the selected track's arp on or off; held: the ARP page (see below) |
| REC | lays the selected track's loop, or a layer over it; held a second: the last layer off; FX + REC: the loop goes (see Loops) |
| PLAY | the loops stop, or play from the top; with no loop, the selected track plays a phrase of its sound, round and round (a way to hear a sound without a pad); FX + PLAY twice: every loop goes |
| GLO | PAD LINK (Bluetooth or the USB port behind a powered hub), then SETUP, then back |
| HOME held | PAD CHECK: what the pad is and the five values of the last touch |
| SAVE | tapped: keeps the settings; held: the loops too, through a power-off (see Loops). On PAD LINK: links the pad picked |

The pad: a ROLI Lightpad Block (M) over Bluetooth MIDI, or on the USB port behind a powered hub. AFTERGLOW sets it up
each time it links (MPE, bend range, slide, sensitivities, key, scale, grid) and loads its own program, AFTERGLOW GRID,
into the pad's memory (never saved on the pad, never its firmware: unplugged, the pad runs its own program again).
Only a Lightpad gets any of that: a device whose name doesn't say Lightpad is asked what it is first (ROLI's topology
request) and set up only if its serial says LPB or LPM. A LUMI keyboard (ROLI Piano M), which keeps the same setting
numbers as its transpose, mode and octave, is left as it is (PAD CHECK: NOT A LIGHTPAD), and so is a device that
never answers. Any other MPE controller plays it too; a keyboard on MIDI channel 1 plays the selected track with its
wheels and its sustain pedal.

With nothing in the headphone jack the FM-1's speaker plays one channel, so AFTERGLOW sends it a mono mix in the
speaker's own voice, the one PIKOVIBE, FMLOOP and FINGERPAINT use (`app/spk_voice.h`). The bass the speaker cannot
play is taken out, half of its 590 Hz bump goes, the rest is 7 dB louder, and a limiter keeps it under the top only near
the top of MASTER. Headphones in or out, one fades into the other over a few milliseconds. Headphones and a computer
recording the USB audio get the stereo mix as before.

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
latched together 16 % (82 % at the peak), with no dropout. On the pad, the FX screen plays slots 1, 3, 5 and 7 as
four XY zones (see The pad's screens).

## Chords and the arp

ROLI Studio's two note modules sit between a touch and the sound, one of each per track, and SAVE keeps them.

**Smart Chords** (SEQ tapped: on or off; held: the CHORDS page). Every note of the key plays the key's own chord on it,
stacked in thirds from the scale: in C minor, C plays C minor, D plays D diminished, E flat plays E flat major. A note
outside the key plays a dominant chord, the way out of it. SCALE has the nineteen a Lightpad knows; a scale of five
notes takes its chords from the one it comes from (JAPANESE: lydian), WHOLE TONE plays augmented chords, ARABIC A
diminished ones. INVERT turns each chord to the inversion nearest the one
before, so a run of chords moves by small steps instead of jumping; at 4 VOICES the root stays in the bass and three
voices over it move as a choir's do, seldom two in parallel fifths or octaves. The CHORDS page shows the key's seven chords as
columns with their numerals (i, iio, III, iv, v, VI, VII), lights the one played and names it (Cm7, Ebmaj9, G7sus4 ..).
A finger's glide, pressure and slide move every note of its chord. A kit plays no chords.

| On the CHORDS page | What it does |
| --- | --- |
| K1 | SIZE (Studio's complexity): FIFTH, TRIAD, SEVENTH, NINTH, ELEVENTH, or DYNAMIC (a soft touch a triad, harder a seventh, hardest a ninth) |
| K2 | STRUM: off in the middle; to the right the notes start one after another upwards, to the left downwards (up to 120 ms apart) |
| K3 | ADD BASS: the root an octave under the chord |
| K4 | INVERT: OFF, ON (Studio's auto invert, as it comes) or 4 VOICES |
| SELECT | the type: SMART (the key's own chords), or every note one shape: MAJOR, MINOR, DIM, HALF DIM, AUG, SUS2, SUS4 |

**The arp** (ARP tapped: on or off; held: the ARP page). The notes held, a chord's too, play on Studio's three layers at
once, each a Euclidean rhythm with a step length and a pattern of its own: the first layer at the notes, the second an
octave down, the third an octave up, each note held to its layer's next hit. Studio's ten presets: BASIC 16THS, BASIC
TRIPLETS, 2 PART 16THS, 2 PART DOTTED, 2 PART LINEAR, 2 PART DESCENDING, 3 PART LINEAR, MY TRIPLETS, TRIPLET MARCH and
WONKY RHYTHM (AFTERGLOW's own start). Every arp keeps to one clock at TEMPO, so two tracks' arps play in time. The ARP
page draws the three layers' steps, the hits in the track's colour and the step playing white. A kit's arp rolls its
drums; keys held when ARP is tapped move over to the arp (or back) without being struck again. PLAY's phrase plays the
sound plain.

| On the ARP page | What it does |
| --- | --- |
| K1 | PATTERN: each layer the preset's own, or one for all three: UP, DOWN, UP DOWN, DOWN UP, UP UP DOWN, DOWN DOWN UP, AS PLAYED, RANDOM, PERMUTE |
| K2 | DENSITY: fewer hits to the left, every step a hit to the right (50: the preset as made) |
| K3 | OCTAVES: the notes over 1 to 4 octaves |
| K4 | LATCH: the notes play on after the keys let go, until the next notes take their place |
| SELECT | the preset (its layers as it has them: what the pad's ARP screen did to them goes) |

Where the pad's picture is, the ARP page shows the three layers as rows of steps, the hits in the track's colour and the
step playing white; a layer muted on the pad's ARP screen is grey and says MUTED.

The presets, patterns and chord rules are Studio's own (its arpeggiator presets and its Smart Chords' behaviour, read on
the computer that has it); `bench/modtest.c` checks them on the bench: the chord every key gets, its name and numeral,
the voice leading, the strum's timing, every preset's three layers step for step, every pattern, latch, density, two
arps on one grid, and that every note ends. On a real FM-1 the ten voices bound what they cost: with CHOIR (the
heaviest voice), three chords held run at 65 % load, every preset of the arp at 61 to 66 %, the busiest arp (DENSITY
100, OCTAVES 4, TEMPO 180, three chords held) at 66 % (67 % at the peak), two tracks' arps at once the same, with no
dropout.

## Loops

Every track keeps a loop, laid from the keys or the pad. A loop keeps the touches, not the sound: each note, its strike,
every glide, press and slide, and how it let go. Played back, they go through the track's chords and arp as a hand's
do, so a loop laid plain takes on chords when SEQ is turned on, and an arp plays a loop's held notes. TEMPO moves the
loops with it.

| Control | What it does |
| --- | --- |
| REC on an empty track | a bar of clicks, then the take (with nothing playing yet); REC again closes it on the nearest bar line, 1 to 8 bars (pressed before that line, the take goes on to it). While other loops play, the take starts at once |
| REC on a track with a loop | a layer over it, from when REC comes up; REC again closes the layer (a layer with nothing played is not kept) |
| REC held a second | the last layer comes off (a take or a layer being laid is called off) |
| FX + REC | the selected track's loop goes |
| PLAY | the loops stop, or play from the top (with no loop: the phrase) |
| FX + PLAY, twice | every loop goes: the first asks, the second (within 2.5 s) clears |
| SAVE held (0.6 s) | the loops kept through a power-off, with the settings (see below) |

- The first loop sets the bars; every other one is 1, 2, 4 or 8 times as long, the nearest to how long it was laid, so
  they all come round together. Up to 8 layers a track; the four tracks share 64 KB of loop memory (8192 events), and a
  take or a layer that fills it closes.
- While the loops play, the arps step on their clock, so an arp over a loop plays alike each time round. A loop's notes
  start inside the audio block where they fall (to 32 samples), not at its edge: `bench/looptest.c` hears a kick come
  round 24 samples from where it should at worst.
- SETUP's CLICK: RECORDING (the default: a bar of clicks before the first loop, and the beats while one is laid),
  ALWAYS, COUNT-IN (only the bar before) or OFF (no count-in: the take starts with REC). The click is a dry tick: the
  effects and SPACE leave it alone.
- On the screen each track shows its loop's bars (×2 and on: its layers) and a little clock of how far round it is,
  red while it is laid; the status line shows the bar and the beat. REC is lit while a loop or a layer is laid and
  blinks through the count-in; PLAY is green while the loops or the phrase play.
- **Kept through a power-off (0.9).** Hold SAVE: the FM-1 says `KEEPING THE LOOPS`, the loops stop for a moment (a
  take or a layer being laid closes first, and is kept), go into the flash with the settings, and play on from the top:
  `LOOPS KEPT + SETTINGS`. Switched on again, they come back stopped (`LOOPS BACK`, `PLAY PLAYS THEM`). SAVE tapped
  keeps the settings alone, as before; SAVE held with no loop forgets the loops kept. The loops keep their place in the
  flash through installing another firmware and coming back (no install erases it). They share it with a sample bank:
  the bank comes first, so a bank big enough to reach them forgets them when it is written (`KEPT LOOPS GONE`), and
  with such a bank on the FM-1 loops that do not fit beside it are not kept (`NO ROOM: SAMPLE BANK`, the settings
  saved). Nothing else leaves the bank less room: a bank as big as the flash allows still fits. One copy is kept: a
  power cut in the second it takes to write them loses the loops kept (the ones before too).
- Kept as bytes (`agp_keep_*` in `app/ag_play.h`: each track's layers, laps and touches, checked whole when they come
  back; AFTERGLOW for iPad's build has the same calls). Over USB, `F0 7D 41 47 06 F7` keeps the
  loops without the settings and `07` forgets them (for tests and a computer's own tools): `app/tests/13_keep.txt`.
- A block of audio that ends right on a loop's end takes it round too. (Before, the loop went silent from its second
  time round when that happened: now and then on the FM-1, every time at 48 kHz on the iPad at 100 or 120 BPM. Found
  by AFTERGLOW for iPad's tests; `bench/looptest.c` checks it.)

## The pad's screens

Hold the Lightpad's side button for half a second and its top row lights five screen pads, as NOISE's did: PLAY (in
the selected track's colour), CHORDS (amber), ARP (sky blue), FX (pink) and TRACKS (white). The screen that is up
pulses. Let go of one to open it, or let go of the side button with a finger on it; let go of
the side button with no finger on one and the screen stays. Tapped, the side button is still the next track. While a
screen of AFTERGLOW's own is up the pad plays no notes: every touch goes to the FM-1 instead (a note held when the
screen changed still ends as a note, and a touch on a screen ends on it).

**PLAY** is the grid that plays. **CHORDS** is the key's chords, one column a degree, the way an Omnichord's buttons and
strum plate are laid out:

| On CHORDS | What it does |
| --- | --- |
| seven columns, left to right | the key's seven degrees (C minor: Cm, Ddim, Eb, Fm, Gm, Ab, Bb), each in its own colour: I red, ii orange, iii yellow, IV green, V blue, vi purple, vii pink |
| a column's bottom zone | its triad; the middle zone its seventh, the top its ninth (whiter as they go up). The key's own chords as SEQ makes them, whether SEQ is on or not, with SEQ's TYPE, STRUM, ADD BASS and AUTO INVERT; with ARP on, the arp plays them. A held zone lights up nearly white and the FM-1 names the chord (`v Gm7`) |
| pressing harder, moving up or down | the chord swells under the pressure; moving the finger up from where it landed turns it (slide), down turns it back |
| the strip along the bottom | strings: the tones of the last chord heard (on any track, a loop's too; none yet: the key's first chord) over two octaves from the key's note in middle C's octave, low on the left. A finger plucks the string it lands on and every string it sweeps across; each rings until the finger lets go (six at most a finger: then its oldest lets go). Pressing harder swells them |

A loop keeps what the screen played as it was played: a column's chord stays that chord, a string stays one note, even
when SEQ is changed later. On a kit the columns are grey and play nothing.

**ARP** is the selected track's arp, its three layers as lanes, top to bottom: the first, the second (an octave down)
and the third (an octave up). Each lane shows its layer's steps as dots, eight a row (16 steps: two rows; 24: three),
its hits in the sound's colours (the first lane its first colour, the second its second, the third the first, lighter),
the other steps dim and the step playing now white. The notes come from what plays the track (the pad's PLAY grid, the
FM-1's keys, a loop, LATCH) with ARP on; the screen shapes the rhythm while they play:

| On ARP | What it does |
| --- | --- |
| a finger on a lane | holds that layer (the lane whitens) and the FM-1 says it: `ARP LAYER 2`, `8 OF 16, TURNED 3` |
| moved sideways | turns its hits later or earlier, a step for every two LEDs: the dots follow the finger |
| moved up or down | a hit more for every LED up, one fewer for every LED down, spread evenly (Euclid's way), on top of DENSITY; from none to every step |
| a tap | mutes the layer (grey), or brings it back |
| held still a second | the layer as its preset has it again |

A finger's first move decides its way (sideways, or up and down) for the rest of that touch, so turning never changes
the hits by accident. SAVE keeps a track's lanes; another PRESET starts its layers afresh.

**FX** is four of the FX page's slots as XY zones, a quarter of the pad each (two by two pads; the middle row and column
stay dark, and a touch there is the nearest zone's edge): slot 1 top left, 3 top right, 5 bottom left, 7 bottom right,
which as AFTERGLOW comes are LOW & HIGH, CRUSH LOW, DUB DELAY and VARIVERB, a filter, a crusher, a delay and the room,
so all four can be on at once. Each zone is its effect's colour: dim at rest, bright while it is open, fading with its
tail; the pad where its X and Y are now is lit whiter.

| On FX | What it does |
| --- | --- |
| a finger in a zone | its effect opens where the finger is: X left to right, Y bottom to top (the slot's own X and Y: K1 and K2 on the FX page show where the finger left them, and the FX page's knobs edit that slot now). The FM-1 says it: `DUB DELAY`, `CUTOFF 50 RES/TIME 50` (or `X 50 Y 50` where the names don't fit) |
| moved | X and Y follow the finger; past the zone's edge they stay at the edge |
| pressing harder | its depth, on top of Z (K3), as a pad's pressure is in Studio |
| let go | its own tail: a filter closes in 11 ms, the dub delay rings for 8 s, Variverb nearly 10 |
| two taps | latch it where the finger leaves it (the zone pulses; the FM-1 says `LATCHED`); a touch on a latched zone moves it, and two more taps let it go |

SELECT on the FX page gives a slot another effect, and its zone takes that one's colour. SAVE keeps the zones' X and Y
(they are the slots' own), never a latch.

**TRACKS** is the loops at a glance, and by touch:

| On TRACKS | What it does |
| --- | --- |
| top row, a track's pad (1 to 4 from the left) | its loop in its colour, dimmer each quarter as it goes round; an outline when there is none, red blinking through the count-in, red pulsing while its first take is laid, orange pulsing under a new layer. A touch is REC on that track (it is selected); held a second, its last layer off |
| the three pads under it | its LEVEL as a bar: a finger on it sets the level and moves it (at the bottom: silent) |
| bottom row | its mute: in its colour, soft, while it plays; dark red when muted. A tap mutes it, or brings it back |
| right column, top | PLAY / STOP, as the PLAY button: green while the loops or the phrase play, a green outline while there are loops to play |
| right column, middle | the beat, white on the one |
| right column, bottom | CLEAR ALL: a tap asks (it blinks), a second within 2.5 s clears every loop |

The FM-1's picture of the pad shows a screen as the pad has it. The pad's program
(`pad/AfterglowGrid.littlefoot`, version 4) draws the 5 × 5 that AFTERGLOW writes into its memory (the five screen pads,
FX, TRACKS), or (CHORDS) the same
words as seven columns and a strip, or (ARP) as three lanes whose playheads it runs itself on its own clock from the
last words sent (each lane's step length and where it was, sent again every few seconds while the arp plays), and sends
each touch on it (down, moved past a small dead band, up: where, and how hard); `pad/test.sh` checks that in ROLI's own
VM, and `app/tests/9_screens.txt`, `10_chords.txt`, `11_arp.txt` and `12_fx.txt` play the screens in the simulator.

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

### From a USB stick (0.10)

The bank can also be made on the FM-1 itself, from a USB stick, with no computer at hand. Once, on the computer:

- `node tools/bank/agbank.mjs stick PACKS OUT [PACK ..]` makes a library file a pack, `OUT/AFTERGLOW/<pack>.agl`,
  from the NOISE packs under `PACKS` (or the ones named): every sound there that has its samples, each made at seven
  sizes (from 22 kHz with all its zones down to a small one), so the FM-1 can fit any 16 of them without coding a
  thing. `stickinfo` says what a library file holds.
- Copy the folder `AFTERGLOW` to the top of a stick formatted FAT32 or exFAT.

On the FM-1: the stick on the USB port with power, behind a powered hub or on an OTG Y-cable with a charger (the
FM-1's port gives none). SETUP, row USB STICK, KNOB 1: the STICK page. The port is the stick's while the page is open
(a pad on it gives way and links again after; no computer meanwhile). Every pack and its sounds are listed: SELECT
moves, KNOB 1 right puts a sound in (on a pack's row, all of its sounds), left takes it out; the foot says how much of
the room they take. SAVE makes the bank: each sound at the biggest of its sizes that lets them all fit, in the order
they were picked, copied a piece at a time (the old bank goes first, the header is written last and the whole is
checked, as from the computer). It fits beside loops kept with SAVE held when it can; when it can't, the foot says
the kept loops would go. HOME leaves; with no stick found in a minute the page closes by itself. The FM-1 makes exactly
the bank `agbank.mjs merge OUT.agb CAP LIB.agl N ..` makes on the computer, byte for byte (`build.sh host` checks it).
The library files are made from the sounds you own and stay on your computer and your stick, as a bank does.

## Building

- `sh build.sh check`: the engine, the player, the chords, the arp and the loops on the bench (a C compiler and Node: a made-up
  test bank is coded by `tools/bank`, then decoded and played by the engine). `PAD=1` adds the pad's program, compiled and run in ROLI's own
  LittleFoot VM (g++ and git).
- `sh build.sh host`: the app in fm1-base's host simulator, its scripts in `app/tests` (`bench/mkstick.c` makes the
  FAT32 and exFAT stick images that `15_stick.txt` plugs in).
- `sh build.sh package`: the FM-1 package (JieLi's toolchain; `.github/workflows/fm1-build.yml` does it on GitHub).

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and felucca-bsp by Leo Kuroshita
(MPL-2.0), with Henri David's Bluetooth stack. The pad's protocol follows ROLI's roli_blocks_basics (ISC). The player,
the pad's setup and the wavetables come from [FINGERPAINT](https://github.com/ewlusky/fingerpaint), by the same author.

## Licence

MIT, see [LICENSE](../LICENSE).
