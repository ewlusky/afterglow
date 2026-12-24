# The arpeggiator and step sequencer (`band/band_arp.c`)

Strobe2 and Cypher2 presets have an "Arpeggiator page": an arpeggiator that turns held keys into a rhythm of notes, and
a step sequencer (the "lane") that runs beside it on the same clock and gives a value for modulation. The interface is
`band_arp.h`; `band_arp.c` is plain C11 (no libc beyond `<math.h>` and `<string.h>`, no allocation, no globals). The
check is `../test/arp_check.c` (38 cases), run by `sh apple/Core/test/run.sh`. `band_arp.c` was first written by a
cheaper model from this page alone and passed the check, which was fixed before it saw it.

Strobe2 and Cypher2 are synthesizers by FXpansion, later part of ROLI. This project is not made, approved or supported
by them; the names only say which presets these rules serve. The rules come from the maker's public manual and are
written in our own words.

What the maker's manual says is marked **manual**. Where it leaves a choice open we have made one, marked **ours**:
those will be measured against the original later and may change, but the check holds you to them now. What was
measured on the original (32 made-up arpeggiator takes, 22 Dec 2026) is marked **measured**; where it differs from the
manual, the measurement wins.

## The arpeggio (the list of notes it plays)

- **manual** Priority sets the order of the held keys: the named key is placed at the END of the list.
  **measured** Not so for four of the six: Lowest and Highest, Hardest and Softest put the named key FIRST.
  - Lowest: the lowest key first, so the list rises (60 64 67).
  - Highest: the highest key first, so the list falls (67 64 60).
  - Newest: the most recently pressed key last: the list is the order of pressing (measured).
  - Oldest: the earliest pressed key last: the reverse of the order of pressing (measured).
  - Hardest: the hardest strike first (falling strike). Softest: the softest strike first (rising strike).
  - **ours** Equal strikes keep the order of pressing.
- **manual** Range 1..4: the list is repeated over rising octaves. **ours** Range 2 = the list, then the same list 12
  keys up (60 64 67 72 76 79 for Lowest, measured for ranges 2 and 3); keys above 127 are left out. The repeat keeps
  the base list's order (Highest range 2 = 67 64 60 79 76 72).
- **manual** Mode:
  - Fwd: from the first note of the list to the last, then again from the first.
  - FwdRev: forwards, then backwards, then again. **ours** The ends are not played twice: 60 64 67 64 60 64 67 ...
    (a list of 1 plays its note each step; a list of 2 alternates).
  - Rnd: a note of the list chosen at random each step. **ours** From the generator seeded by `band_arp_init`; the
    same seed gives the same notes. Any note may come twice in a row.
  - Manual: each step's lane value picks the note: index = floor(value x n), at most n - 1, where n is the list's
    length and value is the lane's step value at that step (not slewed).

## The clock

- `s->step` seconds per step (the caller works it out from ArpRate and the tempo).
- With retrigger on: when a key is pressed while no arpeggio is running, the arpeggio starts at the start of the
  next `band_arp_run`: its first note starts at t = 0 of that call, and steps follow every `step` seconds from there
  (measured: the first note comes with the key, not on a beat of the song).
- **measured** With retrigger off the clock is not started again: the first note waits for the clock's next step
  (the lane runs on too). In the original the clock's phase is the player's own, so it cannot be matched from outside.
- **manual** Swing delays the off-beat steps. **measured** It is the 1st, 3rd, 5th ... note of the arpeggio that is
  late, by d = swing x step / 2 (31 ms at 1/16, 120 BPM, swing 50 %; 62 ms at 100 %); the 2nd, 4th ... start on the
  grid. Each note lasts gate x its own swung step: a late note gate x (step - d), the next one gate x (step + d).
  The lane and the choice of note keep to the grid.
- **manual** Gate is the length of each note as a share of a step. **ours** A note lasts gate x step seconds, counted
  from its own start. Gate below 0.01 counts as 0.01. At gate 1 (100 %) a note ends at the same moment
  the next note starts, and the end comes after the next start in the list of events (so a voice can glide, legato).
  If the next note is the same key, its end comes first instead. **measured** Gate over 100 % (some presets hold
  such values) lets notes overlap: each sounds to its own end while the next ones play (two voices at once at
  150 %). Kept to at most 4 steps here.
- A note's strike is the strike of the held key it comes from.

## Keys

- **manual** With input off (or power off) keys go straight to the voices: `band_arp_key` returns 1 and keeps nothing.
- A key pressed joins the list from the next step on. A key pressed twice counts once (the newest press counts for
  Newest/Oldest and its strike for Hardest/Softest).
- **ours** Changing the list keeps the place: the next note is at the place after the one reached, in the new list,
  or at its first place if that is past the end (Fwd; FwdRev turns there instead).
- Without hold, a key released leaves the list from the next step; the note already sounding plays out its gate. When
  the last key is released the arpeggio stops: nothing more starts. **measured** The notes sounding still play out
  their gate: with the gate at 110, 210, 310 and 400 % one held key sounds as one note that ends gate x step after the
  last step's start, past the key's release (Strobe2, lab group `arpslots`, 23 Dec).
- **measured** A step that falls on the very moment the last key goes up is not played: the key goes up first and the
  step finds no key (Strobe2, code reader rack-q15, 14 arpeggio sounds; AR Tricky Tripster 5D plays 12 notes in its
  first phrase, none at the key-up at 3.2 s). **ours** A step or a note's end less than 1e-7 s before the end of a
  call waits for the next call, so the countdown's rounding cannot put a step just before the key-up.
- **manual** With hold, releases are ignored and the arpeggio goes on. **ours** When every key is physically up and a
  new key is pressed, the held list is replaced by that key (and the keys pressed with it, before the next run).
  **measured** And the arpeggio starts again from that key, as from no keys (its first note comes with the key).
- **ours** When hold goes from on to off (seen at the start of a run), every key that is physically up leaves the list
  at once. Keys still down stay, and the arpeggio goes on with them; the note sounding plays out its gate. If no key is
  left, it is as when the last key is released: nothing more starts, and the notes sounding play out their gate.
  (The manual says only that hold ignores note-offs; this is what most arpeggiators do, to be checked against the
  original when it can be measured.)

## The lane (step sequencer)

- **manual** It runs whenever the page's power is on, from the same clock, whether keys are held or not; its value
  goes to modulation, never to notes (except in Manual mode). `length` steps, then it starts again from step 1.
- **ours** It moves on one step at each tick of the clock. Before the first tick it stands at step 1 (`lane[0]`). The
  clock ticks every `step` seconds after `band_arp_init` (not at 0), also while no arpeggio runs. An arpeggio's start
  is a tick, and the clock counts its steps from there.
- **manual** Retrigger: the lane goes back to step 1 when an arpeggio starts from no keys (input on). **measured** With
  input off too: a key going down while no key is down starts the clock and the lane again from that moment (step 1
  at once, the next step a whole step later). Seen on real presets whose lane drives the sound with the arpeggio off. **measured** A
  step value v with a pitch slot of +12 st plays v x 12 semitones (k/12 gives k semitones).
- **manual** Arp Resets Seq: the lane goes back to step 1 on the arpeggio's first note. **ours, measured** Every time
  the arpeggio plays the first place of its list, not only when it starts.
- **manual, measured** Seq Resets Arp: when the lane reaches step 1, the arpeggio goes back to the first place of its
  list.
- **measured** The arpeggio follows the song's tempo, not ArpTempo. Rnd repeats the same notes each time it is played
  (the original's generator is its own; ours differs note for note).
- **ours** Order within a step: the lane moves (or is reset), then Seq Resets Arp acts, then the note is chosen, then
  Arp Resets Seq acts.
- **manual** Slew glides between the lane's values. **measured** With slew 0 the value jumps at the step. With slew s
  the value moves in a straight line from where it is to the new step's value over s / 2 x step seconds (Strobe2 lab
  take `lane slew 50`; Cypher2's step page reads the same).

## What the check holds you to

Every rule above marked manual or ours, on made-up key patterns, with calls of different lengths giving the same notes
to within 1 microsecond. Nothing else: names inside `band_arp` and how you use `reserve` are yours.
