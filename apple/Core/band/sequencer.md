# The step page (band_seq.c)

Presets of the Cypher2 kind carry a page beside the synth (`ArpNode`, class `VArpeggiator3`) that is an arpeggiator, a
step sequencer and three lanes of values. One per instrument, not per voice. `band_arp.c` is its arpeggiator (built
for the Strobe2 kind, whose page is the same code); this file is the rest. Every rule below comes from a code reading
of the player (trio-lab `questions/cypher2-q6-answer.md`, statements in brackets) and was held against the lab's
made-up presets (groups `steps`, `steps2`, `steps3`); the checks are in `apple/Core/trio/test/seqtest.c`. No preset of
anyone's is in this repository.

## What a preset writes

- In the synth's own list: `GlobalArpPower` (0 = the page is off: keys go straight to the voices, the lanes stand).
- In `ArpNode`: the controls below, as text (`1/16 note`, `5 Hz`, `1/8t note`, `50 %`, `on`, `Step Seq`, `Lowest`,
  `Blues6 Min`, `D` ...). `Control_ModN` is a slot on a page control (kept by the reader, not played yet).
- In its `node_internal_state`: `Main_Mem_M` (M 0..7, SeqMem 1..8 picks one) = 32 steps of six bytes
  `[b0,b1,b2,b3,b4,b5]`, and `Sub_K_Mem_M` (lane K+1) = 32 bytes as 64 hex digits. A memory equal to the empty one is not
  written: the empty step is `[7F,01,80,7F,7F,7F]`, an empty lane byte is taken as 7F (open: q8).

## A step's six bytes (1, 2)

b0 is the main lane's value in Arpeggi and Off; b1 the gate mode; b2 - 128 the interval in semitones; b3 the strike:
floor(127 (SeqVelocity + byte(b3) - 0.5)), plus the key's strike - 64 with SeqVelocityKey, at most 127; 0 or less is
silence. b4 and b5 do nothing. byte(b) is b / 255, but 7F is exactly a half.

## Gates and dice (3, 4)

With V = SeqVar: 0 shut, 1 open, 2 open when V > 0.5, 3 open when u + V > 1 (u the page's next draw), 4 open every
m-th time round, m = floor(5 V + 1), counted for each of the 32 places from the first, 5 open if the step before was
open, 6 open if it was not. Every step's result is the next one's "before". With no key held nothing is asked and
"before" stays. The page has one counter, 4277009102 at the load: a draw is floor(c / 512) / 8388608, then
c = c x 196314163 + 907633515 (low 32 bits). PRB draws once for each PRB step that comes up with a key held. The
arpeggiator's Rnd draws from the same counter in the original; `band_arp` keeps its own (started alike), which is
the same as long as a page runs only one of the two, as it does in Step Seq or Arpeggi.

## The clock (5, 6, 7, 8)

The page counts steps from the load, keys or not, at ArpRate and the song's tempo; a step sounds on the sample where
the count passes the next whole number (the step at the load included). With ArpRetrig on, the first key down from none
sets the count, the three lanes and the ALT counts back, so step 1 sounds at once, with the input off too (Studio's
own recordings of real presets with ArpInputEnable off: every part of a take runs its lanes from that part's first
key, never from the load; two such sounds came 6.5 to 2.2 and 17 to 7 dB nearer in loudness, no lab group moved).
ArpSequenceLength steps (0 stops it). SeqStepShift moves the place read, wrapped into 1..32 (not into the length);
SeqTimeShift moves every step by that share of a step (after a restart it can delay step 1, not bring it before the
key). A note lasts SeqDuration steps (0..2) by its own clock; its end is sent at the start of the block it falls in, before any start there. A note of the
same key and channel that still sounds when the next starts ends first (as the arpeggiator's do), so its late end does
not cut the new one. Strobe2's page starts one step and 576 frames later than this (`band_arp`, measured there);
Cypher2's `steps` takes play every note on the step this clock gives. GateSequenceLength,
ArpSwing, ArpGateTime, ArpTempo, ArpRun, SeqPitchKey, SeqDurationKey, ScaleTranspose and SeqNTrig do nothing here
(the Strobe2 kind's ArpSwing and ArpGateTime do act: that is `band_arp`).

## From key to note (9, 10, 13)

With the input on and SeqMode not Off a key joins the page's list and does not sound itself; Step Seq plays one key of
the list, the one ArpPriority names (Newest, Oldest, Highest, Lowest, Hardest, Softest), chosen at each step. Hold 1
keeps released keys until a key goes down from none. raw = key + interval + SeqPitch. Scale SeqScale (1..8) moves it by
its key minus ScaleTransposeFrom (12 less from 7 up), always, Chromatic too; any other type then takes the nearest
note of the scale at distance 0, 1, 2 ..., the lower first, passing over the note it played last while the raw note
differs from the last raw note (the raw note before the move is what is kept: that is what the reader's table gives).
The four types whose names are swapped: Blues6 Min is 0 3 5 7 10, Blues Pent 0 3 5 6 7 10, Pent Minor 0 2 4 7 9,
Pent Major 0 3 5 7 10. Into 0..127 by octaves. A note follows the touch of the finger whose key it comes from.

## The lanes (11, 12)

Each of the three lanes counts from the load (or from the first key with ArpRetrig), in every mode, at SeqNRate over
SeqNLength steps, with its own step and time shift and memory; its value is byte(b), gliding in a straight line over the
first SeqNSlew / 2 of the step from the step's own start. The main lane (StepSeq) is b0 in Arpeggi and Off, and in Step
Seq interval / 48 + 0.5, moving only while a key is held; it glides with ArpSequenceSlew. In Arpeggi and Off, with keys
in the list, the end of the arpeggio (held keys x ArpRange notes) sets it back to step 1 when ArpResetSeq is on. All
four are worked out once a block, for the block's end.

The Sel controls add a lane's value w: SeqVar and SeqVelocity w - 0.5 (held to -1..1), SeqDuration w - 0.5 (-1..2),
SeqPitch floor(48 (w - 0.5) + 0.5), SeqScale round(8 (w - 0.5)) (1..8), SeqStepShift round(32 (w - 0.5)), SeqTimeShift
w - 0.5 (-1..1); SeqMem round(8 (w - 0.5)), which the code reader confirmed (q8). SeqTimeShiftSel is read when the next step is worked
out, not at that step's own time (it decides when that is). The scales' "last note" moves on a step whose strike gives
no note too (as built; not yet held against a take).

## Slots on the page's own controls (q8 statements 5 to 8, read; the lab's `q8` takes)

185 of the 870 presets move a page control by a slot (`SeqMem_Mod5` and the like; SeqMem, the lanes' MemSelect,
SeqDuration and ArpRate most). The page reads one voice's slot values, the same voice the effects read (rack-q8
statement 6): while the page is on, the voice named, which is voice 1 from the load and then the voice of each arpeggio
step that plays the first note of its list (`band_seq_event.first`), read whether it sounds or not, as it last stood;
with GlobalArpPower off, the newest voice still sounding, ringing ones included, else voice 1. It is read once a
block, at its very start, before its keys and steps, so a block old: a step's own note cannot set the controls it
starts with. (The lab's `two fingers` effect takes: with the page on, a second finger leaves the effects where the
first put them, also once the first lets go; with it off they follow the second at once.) A control's place p runs 0..1 over its whole range (the
ranges are in `band_seq.c`), each slot adds its share times its value, the sum is held to 0..1, and a whole-number
control takes floor(v + 0.5). A rate (ArpRate, SeqNRate) is counted in octaves of speed from 1 note (0) to 1/32 note
(5) and brought to the nearest third of an octave, one of 16 lengths (the thirds being dotted and triplet): 20 % doubles
its speed. `band_seq_moved` does it; a slot on SeqMode is not played (3 presets); slots that add up to nothing leave a
control as written.

Measured on the lab's `q8` takes (SeqPitch 0 with a 25 % slot): a page control's `X_ModN` reads source N, where a
voice slot's `XModN` reads source N - 1 (with the macro on source 0 and source 1 at 0, the notes stay on the key; with
it on source 1 they climb 12 semitones). Every one of the climb's 53 notes lands on theirs: a step at the moment the
macro moves still plays the value before. Before any note the page reads voice 1's slots as the sources gave them at
the load: a slot on the constant 1 moves the very first step. Studio Player hands a macro on in whole percents, a half
going down (12.5 % plays as 12 %): the lab's judge does the same with its macro events, the engine does not.

## The arpeggio (Arpeggi with the input on; the lab's 27 `arp` takes)

The page plays it itself (`arp_note`), on its own clock and counter, not through `band_arp`. The held keys go in
ArpPriority's order: Lowest rising, Highest falling, Newest in the order they went down, Oldest the other way, Hardest
and Softest by strike (equal strikes in the order they went down); then the same again 12 keys up for each octave of
ArpRange, keys past 127 left out. Its place moves on one a step and is held to the arpeggio as it stands at that step,
so a key that comes or goes changes the length and not the place: with three keys a millisecond apart, the first step
plays the first key alone and the second step the arpeggio's second note. ArpMode: Fwd forwards; FwdRev there and back
without playing an end twice; Rnd at a place drawn from the page's counter on every step, keys or not (statement 4),
except the step a key plays at once by ArpRetrig, which draws nothing and plays the first; Manual at the main lane's step
value times the arpeggio's length. Each note has its key's strike and channel and lasts SeqDuration steps by its own
clock; ArpGateTime, ArpSwing and ArpTempo do nothing (statement 6, the gate, swing and tempo takes). The whole group
went from silent to 0.64 dB in level and 1.76 dB in spectrum; Step Seq's groups did not move.

## Not yet

ArpHold 2 (the page plays from a key it keeps per memory), a slot on SeqMode, SeqStepRecord, and the song position (the
count runs from the load). In Arpeggi neither SeqPitch nor the scales are put on the arpeggio's notes: no take has
tried them.
