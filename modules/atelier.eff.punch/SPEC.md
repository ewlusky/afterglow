# Punch-ins

Sixteen pads that do something to whatever is playing, for as long as they are held: rolls, stops, reverses, cuts, echoes. It is an effect: sound
goes in and comes out, and the pads are notes, so a Lightpad plays them and a loop records them.

It is good for the live moment. One hand takes the music apart, and when the pad lets go the music is where it would have been.

## What the hands do

The pads are the notes 36 to 51, from bottom left to top right, and they come round every sixteen keys.

| | | | |
|---|---|---|---|
| **Thin** leaves the top | **Close** leaves the bottom | **Crush** fewer samples and steps | **Echo** what plays while it is held rings on |
| **Shuffle** eighths trade places | **Glitch** ratchets, turns, jumps | **Gate** cuts in rhythm | **Freeze** slows to a stand, at its pitch |
| **Stop** the tape brakes | **Reverse** each beat backwards | **Scratch** a hand on the record | **Half** half speed, caught up each bar |
| **Roll** the last hit again | **Triplet** the same in threes | **Gallop** in a figure | **Build** faster and thinner for eight beats |

| Touch | Does |
|---|---|
| **a light touch** | the effect as it is meant to be |
| **press**, or **slide** up | takes it further. The first twelve go in four steps, such as eighths, sixteenths, 32nds, 64ths; the top four go smoothly |
| **bend** | bends what a roll repeats |
| **lift** | a quick one (above 0.75) throws the last eighth into the echo |
| strike | nothing: when, not how hard, is what counts |

The same pads are on the screen. An Apple Pencil's force leans in, tilting it adds Grit, and rolling it sends the repeats up or down (once the app reads
that part).

- **In time by itself.** Repeats, turns and cuts fall on the song's bar, whenever the finger came. A finger up to 0.09 beats early catches its beat.
  While the song stands, the first touch is the clock.
- **One of the first eleven, without Gate, plays at a time:** the newest. Let go, and the one before has it again. Gate and the top row go on top.
- **Pads let go** is a choice, and the right column of the Lightpad: with the finger; on the beat or on the bar, whichever comes after the finger
  left; or when the pad is touched again. A pad that stayed also goes when the song stops.
- **Shuffle and Glitch** follow Dice: the same number deals the same every two bars.

## Knobs

Dice, Lean (how soon leaning in counts), Tight (how much of each repeat sounds), Climb (semitones a bar that a roll rises or falls), Mix (how much of the
music gives way), Grit (a tape driven too hard, only on what the pads play), Flick, the echo's time and how often it comes again, how deep
Crush goes, and the filters' edge. Twelve settings of them stand in `sounds.json`.

Outputs besides the sound: a pulse at each cut, to duck something with, and how far the hands lean in.

## The face

Sixteen blocks of cast resin in a dark slab. In each its effect is carved: how the sound lies over a bar while it is held, in three terraces (the
shapes are the last column of the list in `test/make.py`). A held pad lights from below, as bright as its effect is in (`view` 0 to 15).

The bowl beside them is the bar, once round from the top: the ring stands further out where it was louder (`view` 16 to 79), the hand is the place
in the bar (80), and the heart lights at each cut (81). Each held pad also lights its own sixteenth of the bowl's rim in its colour. The six caps light up as their knobs go up.

46 pictures lie on it. The large ones are the pads' lights, a twenty-fifth of the face each, and only the lit ones are drawn; nothing see-through
covers the whole face. The pictures were modelled and rendered for this module from that list. The words use the open font Oxanium (SIL Open Font License), as pixels.

## How it works

A ring keeps the last 5.4 seconds of what comes in. Up to four heads play from it, each fading in and out; a cut is a crossfade of 1 to 5 ms, short where a
hit begins. A repeat looks for the hit nearest to its line and starts there. Freeze lays grains where they fit the one before (WSOLA, Verhelst and
Moulines). The filters are trapezoidal state-variable ones after Andrew Simper. One copy is 4.5 MB at 48 kHz.

**While nothing is held and no echo rings, the output is the input, the same to the last bit.**

## Where it comes from

The names and the idea are PIKOVIBE's, firmware for the FM-1 and the VIBE FM by the same owner (ewlusky/pikovibe, MIT), where the pads cut a marked drum
break. The first twelve pads were `app/ag_punch.h` of this repository, on the app's whole mix; here each copy has its own memory. `src/db_dice.h` is
`app/db_dice.h`, unchanged. Everything else, with the drawing, was made for this module. No recordings.

## Known limits

- **Nobody has listened to it yet, and no real Lightpad has played it.** Timing, levels and clicks were measured.
- **The face was only seen in a browser on a computer,** not in the app or on an iPad.
- `loadQ8` is a guess. The check measures 2 to 4 % of one core on an x86 cloud machine.
- Where the music has no hits (a pad, a drone), rolls start on the line itself.
- A loop that records a pad with "When touched" switches it on in one round and off in the next.
- One copy works on one player or on everything, as the player chooses in the app. For two players at once it takes two copies.

## Tests

`python3 modules/kit/check.py modules/atelier.eff.punch` for what every module needs. `python3 test/run.py` here for the rest: home to the last bit after every
pad at three rates, repeats within 2.5 ms of the grid, how pads let go, the echo's time and end, every knob, no clicks on a steady tone, dice that come round, two
wild hands. `test/make.py` writes `module.json` and `sounds.json`: change them there. The pictures in `art` are not made by it.
