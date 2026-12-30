# The look of both apps

Approved by the owner on 22 December 2026 and on main since PR 74. The code is `apple/Look`, compiled into both apps: plain Swift makes a list
of shapes (tested on Linux), one shader (`Light.metal`) draws them. Who draws what is in [apple/README.md](../apple/README.md).

## The rules

1. At rest everything is matte ink, pads and keys a little lighter at the top so that they stand off the page. Only what sounds glows.
   Cacophony's ink is `InkCase.matte`; Atelier's is `InkCase.glass`, a dark blue console with cut corners (since 26 December 2026, [bench.md](bench.md)).
2. Colour is the instrument, shape is the sound. Left pad sun, keys sky, right pad orchid, extra iris; on the iPhone the same four are the four
   instruments. Cream is the home note, a value, or the whole mix. Red is recording and nothing else.
3. Every sound has a picture computed from its own recording by our engine: time runs from the top down both sides, the left side is the left
   ear, low tones sit in the middle, high ones at the rim, a bigger dot is stronger. What all sounds share is turned down (half of the
   library's mean is subtracted), or they look alike.
4. White is what a touch, a knob or an effect ADDS: the measured difference between two recordings. On a sound's page an empty ring is what it
   takes away, the picture goes with a knob while it is turned, and a line says what it did ("Grit here makes it louder and brighter").
5. One plain line says what to do now. When something is happening it comes first and larger ("Recording, 3 bars left").
6. Pads: a bigger dot is closer to home. A touch is halftone light, the notes a chord adds are rings, a lift is a ring that opens, a slide
   leaves a short trail. The pad that plays is lit as a whole under that light, more the harder it is pressed (`PadLamp`), and one a loop plays
   less. The note map stays readable while playing.
7. Record has three shapes, not only three colours: a ring with a red dot, a number, a red disc with a square.
8. The count-in lights the pads as digits without hiding the notes.
9. On the stage, sideways is pan, closer and bigger is louder. Drag a player to mix it, hold it to mute.
10. Loops: place on the ring is time, dot size is loudness, white is now.
11. The sound picks its touch layout. The name beside the pad opens all seven; a layout picked by hand stays with that sound.
12. Chords stand on the circle of fifths or as the seven of the key, by their steps. The one touched last is outlined, and its shape can be changed
    beside them: for that chord alone, kept for each instrument (`ChordBook`). Under the seven are eight strings tuned to the chord held
    (`ChordStrings`): the faster the finger, the harder they sound.
13. What is pressed gives way a little, a chord blooms, a page fades in. Nothing of it waits before a note, and with Reduce Motion nothing moves.
14. "Show me" plays a sound's touches by itself, with one line for each.
15. A sound is found by typing (its name, its pack, its kind), by its heart, or among those last stayed with. What is heard when the page of
    sounds closes is kept; on the iPhone "Put back" brings the one from before.
16. The arp's rings turn under one line that stands still, each by its own steps: a large dot is heard as it comes under it.
17. Scales stand in three groups, and the one tapped is played up once while nothing else plays.

## Values

| | deep | rest | main | high | hot |
|---|---|---|---|---|---|
| sun | #4A2C08 | #B96F12 | #F7A92B | #FFD56B | #FFF3D0 |
| sky | #0A3745 | #1B86A6 | #45CEF2 | #A5F0FF | #EDFCFF |
| orchid | #43122F | #93286B | #D0429B | #FF9FD6 | #FFF0FA |
| iris | #24174F | #5534C4 | #8160FF | #B9A6FF | #F1EDFF |

Ground #0B0A0D (iPhone), #121016 (iPad). Cream #F4ECDD. Red #FF3A2B. Type: Instrument Sans, 13 px and up; it has no flat and no sharp, so
`apple/tools/accidentals.py` adds ours. Targets 44 pt. Text contrast 4.5 to 1 or better, 3 to 1 for large text. Orchid was made deeper so
that it stays apart from sky and iris for colour-blind players. `apple/tools/icons.py` draws both icons.

## Traps

- A build has ONE spare copy of the engine. The sound pictures and the levelling of a pack's synth sounds both borrow it: open it only for the job,
  under `GlowEngine.spare`.
- Metal has a type named `half`, so no field may be called that. A `UIResponder` already has `next`.
- Without the colour `LaunchGround` in an app's Assets.xcassets iOS opens it on white.

## Drawn once and not built

How much each touch does, for each sound, as a setting; an arp ring's swing and note length (the engine has neither);
modulation routes (the study of how others show them: [cards/mod-routing.md](cards/mod-routing.md)); a loop's length changed on the loop itself;
recording how a finger moves an effect; four saved spots, A to D. Letting go of a key: only the slow sounds answer to it.

Not judged by anyone yet: the screens under real fingers, on a real phone, iPad or Lightpad.
