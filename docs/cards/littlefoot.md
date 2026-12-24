---
card: littlefoot
read-when: writing, changing or reviewing a LittleFoot program (pad/AfterglowGrid.littlefoot, a LUMI program), or its loader and the messages it trades with the app
verified: 22 Dec 2026. Language claims run in ROLI's own compiler and VM (docs/cards/judge/littlefoot.sh, all PASS); the rest read in ROLI's source, pointers by check_pointers.py
---
# LittleFoot looks like C and is not

It runs on the instrument itself, 25 pictures a second. The compiler is one file, and it is the only full description of
the language. Before a program goes to a device: `sh docs/cards/judge/littlefoot.sh`, then `PAD=1 sh build.sh check` in afterglow.

## Where the same line means something else (each proven by the judge)
1. **A shift takes the rest of the line.** `x >> 8 & 0xFF` is `x >> (8 & 0xFF)`: the right side of a shift is a whole expression.
   @src roli_blocks_basics littlefoot/roli_LittleFootCompiler.h#L800 "parseExpression(), type"
   ROLI's own Ableton program falls into it: @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/Ableton~Live~Control.littlefoot#L424 "clipInfo[index] >> 8 & 0xFF"
   Always write `(x >> 8) & 0xFF`.
2. **`&&` `||` `&` `|` `^` have one precedence**, left to right: `a || b && c` is `(a || b) && c`. Bracket every mix.
   @src roli_blocks_basics littlefoot/roli_LittleFootCompiler.h#L767 "Token::logicalAnd, Token::logicalOr, Token::bitwiseOr,"
3. **`&&` and `||` run both sides.** `i < n && list[i] > 0` still reads `list[i]`. Guard with an `if` of its own.
4. **Whole numbers are compared by subtracting**, so numbers far apart come out wrong: `0x7fffffff > -2` is false.
   Colours with full alpha are negative: test them with `==`, never `<`.
   @src roli_blocks_basics littlefoot/roli_LittleFootCompiler.h#L2019 "cg.emit (OpCode::sub_int32);"
5. **A division by zero ends the function there**, silently; the program runs on at the next callback.
   @src roli_blocks_basics littlefoot/roli_LittleFootRunner.h#L761 "ErrorCode::divisionByZero"
   So does a function that takes too long (looked at every 64 steps): @src roli_blocks_basics littlefoot/roli_LittleFootRunner.h#L668 "hasTimedOut()"
`littlefoot_traps.py` finds 1, 2 and the plain cases of 3 by reading. Ours are clean (AfterglowGrid, and AfterglowKeys of afterglow
PR 45); in ROLI's 33 it finds just the two lines of the Ableton program.

## What the compiler refuses
`|=` `&=` `^=`, `>>>`, `switch`, arrays inside a function, `%` on float variables, float to int without `int ()`.
Whole numbers become floats in sums and assignments, but NOT as arguments: `max (1, 2.0)` finds no function.

## Room
Lightpad and LUMI: program and heap together 7200 bytes, stack 800. @src roli_blocks_basics protocol/roli_BlocksProtocolDefinitions.h#L390 "padBlockProgramAndHeapSize = 7200"
Ours stands at 6955 of 7200 (heap 520) since afterglow PR 52, 245 free (it was 7153): `sh pad/lfc/build.sh` in afterglow says. What costs: 0 and 1 are one byte, to 127
two, to 32767 three, larger or negative five. `const` is free, and a global takes none of these bytes: it lies in the stack's 800 (tried 22 Dec: 0 and 2 globals, the same total). So count down to 0 and use small ids.
@src roli_blocks_basics littlefoot/roli_LittleFootCompiler.h#L1209 "emitPush"

## Touch, as ROLI's own programs do it
- Edges are hard to reach with a finger. ROLI stretches: a pad's width is taken from 2.1, not 2.0.
  @src roli_blocks_basics littlefoot/scripts/LittleFootLibrary/NoteGridBase.littlefoot#L550 "2.1 / float (NoteGridBase_size)"
  A fader or XY pad on our own screens deserves the same: full at 3 to 4 % before the edge.
- ROLI's own programs do not agree on that edge (read whole 23 Dec 2026: Drum Block, XYZ Pad, Mixer Block, Fader
  Block; Control Grid in part). The XYZ Pad gives a whole control to 0.07 to 1.93 of the pad's 0 to 2, so 3.5 % at
  each side counts as the end; it follows the first finger only.
  @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/XYZ~Pad.littlefoot#L47 "outputCC (x, xCC, 7.0, 193.0, false);"
  The Mixer and the Fader Block want the finger at the very bottom edge for a fader's lowest value.
  @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/Mixer~Block.littlefoot#L71 "clamp (sliderMin, sliderMax, float (y * 14))"
  How far out the middle of a finger gets on a real pad is measured by `rolitap slide` (one finger once round the
  edge; parked/lightpad-slide, waiting for a real pad). Until its numbers are read, a host's own screen maps 70
  to 1930 of its 0 to 2000 onto a whole fader or field.
- Layouts ROLI shipped on the 15 x 15 lights: the Mixer has four strips of three lights with a dark one between, a
  3 x 3 button over each fader (toggle, gate or trigger), and draws a fader in 11 steps while its controller value
  stays fine. The Fader Block has four banks of four; the side button turns the bank; snapped pads each show the bank
  of their place and tell each other a moved fader.
  @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/Fader~Block.littlefoot#L137 "bank = (bank + 1) % 4;"
  @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/Fader~Block.littlefoot#L236 "sendMessageToBlock (id, sliderChangeMessage"
- A slip not to copy: the Mixer notes on touch-down whether a finger began on a button or a fader, but its move
  handler does not ask, so a finger that began on a button and slides down drags the fader beneath.
  @src roli_blocks_basics littlefoot/scripts/Factory~Scripts/Mixer~Block.littlefoot#L176 "if (! isTouchingButton (y))"
- The Drum Block adds nothing to NoteGridBase that our grid lacks; the drum grid Studio sends to a pad is the same
  base with a colour for each pad read from the heap.
- The firmware can glide by itself: `sendPitchBend (channel, bend, rate)`, missing from the function page, used for glide lock.
  @src roli_blocks_basics littlefoot/scripts/LittleFootLibrary/NoteGridBase.littlefoot#L701 "sendPitchBend (NoteGridBase_glideLockChannel, int (NoteGridBase_glideLockTarget)"
- A LUMI program that wants the keys itself: keyStrike, keyPress, keyLift, keyMove.
  @src roli_blocks_basics littlefoot/scripts/Example~Scripts/ROLIPianoExample.littlefoot#L134 "void keyStrike (int keyIndex, int z, int velocity)"

## A page of controls on the pad: buttons, note pads, faders, XY pads
Dynamic Controls 2.1.0 (Andreas Swoboda and Anthony Alfimov, MIT: its code may be taken, with credit) is a whole
program for this; nothing of ours draws a fader on the pad's 15 x 15 lights. Read 22 Dec 2026: its touch, MIDI and
drawing code. Not read: its settings block, the generated scripts of the full file, the LE edition. Not run or
compiled here.
- Sixteen controls in 320 bytes of heap, one byte a field (two values, pressure, four edges, channel, two CC numbers,
  type, mode), four bytes for the colour and four for the fingers on it.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L135 "#heapsize: 320"
- Which control a finger is on: the list is walked from the top control down and stops at the first hit (with layering
  on, it goes on to those beneath). A control keeps its fingers as bits. A button fires only when no finger was on it;
  a fader or XY pad follows only its finger with the highest number, so two fingers never pull one fader two ways.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L320 "start counting ctrls from the top"
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L327 "bool isHighestTouch"
- The ends of a fader can be reached: the finger's place is read from 0.6 of a light inside the first light to 0.4
  inside the last (the same care as ROLI's 2.1 above).
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L272 "float(pixelMin) + 0.6"
- A momentary control sends 0 when its last finger leaves. A latched one keeps its value, and only latched ones take
  a CC from outside: that is how the lights follow the app without fighting a finger.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L393 "B_MOMENTARY"
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L500 "if (getControlMode(i) == B_LATCH)"
- Pressure goes out as a CC of its own and whitens the control, so the player sees it is felt.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L193 "generates highlight colour from pressure value"
- At start it turns the firmware's duplicate-note filter off and gamma correction on.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L533 "useMPEDuplicateFilter(false);"
- Its makers' own warning: many layered controls, or many CC streams coming in at once, can slow or freeze it.
  @src dynamic-controls Dynamic~Controls~NoScripts.littlefoot#L21 "A large number of overlapping controls might slow down or freeze"
  Their page adds that a Block holds one layout at a time (swonic.com/dynamic-controls) `[unverified here]`.
For us: AfterglowGrid has no room for it (6955 of 7200 above), so it is a program of its own, as AfterglowKeys is; or
the same rules on the app's side over 'MODE' 1, where the pad shows a 5 x 5 the app draws and sends its touches home.
@src afterglow pad/test.sh#L36 "MODE 1: the host's 5 x 5 over a 4 x 4 grid"
Buttons and a five-step fader fit 'MODE' 1 today; a fader fifteen lights long needs the program. Its size on the pad
is `[not measured]`: its variables come from Dashboard's settings block, and compiling it with lfc has not been tried.

## Pictures that stay in time without traffic
Send a loop's position and its step per frame once, as two 16-bit numbers, and let the program count. ROLI adds a tenth of
a turn against the lag of Bluetooth and the LEDs, "tweaked by eye":
@src roli_blocks_basics visualisers/roli_DrumPadLEDProgram.cpp#L130 "Compensate for bluetooth latency & led resolution"
Our loop rings on the pad can do the same instead of a heap write a frame.

## The loader's rules
Send again after 250 ms, about 200 bytes under way at most: @src roli_blocks_basics littlefoot/roli_LittleFootRemoteHeap.h#L182 "milliseconds (250)"
@src roli_blocks_basics littlefoot/roli_LittleFootRemoteHeap.h#L190 "getTotalSizeOfMessagesSent() > 200"
A program's messages to the app are not acknowledged: whatever must not be lost (a lift) needs a second way home.
`setLocalConfigActiveState (item, active, saveToFlash)` offers a value kept out of flash; what it does to the value
itself is not tried here. @src roli_blocks_basics roli_LittleFootFunctions.dox#L783 "bool saveToFlash"
Never "save as default": that writes flash.
