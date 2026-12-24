# A touch layout for every kind of sound

Seven layouts, chosen by the kind of sound, for the screen and later for a real Lightpad. The code is `apple/Core/touch`
([layouts.md](../apple/Core/touch/layouts.md), [tunings.md](../apple/Core/touch/tunings.md)) and `apple/Kit/GlowTouch.swift`; this page says where the idea
came from and what is left of it.

![the seven layouts](touch-layouts.png)

| Sound | The upper twelve rows | The lower three |
|---|---|---|
| Keys | 5 x 4 pads, each row a fourth higher | a hold pedal to tap; the sound's first knob |
| Plucked | two harps of 8 strings, an octave apart, only the key's notes; drag to strum | first knob |
| Bass | four strings a fourth apart, 5 frets, pitch holds firmly | first knob, springs back when let go |
| Lead | two ribbons, an octave apart, only the key's notes, six rows of room for the slide | first knob, springs back |
| Pads | each row two notes of the scale higher: any three pads above each other are a chord of the key | first knob |
| Effects | ten notes; under them a square that moves the first two knobs | third knob |
| Drums | sixteen drums | first knob, springs back |

Springs rest in the middle, which is the sound as it was made, so leaning on a strip can never spoil a sound for good. A finger keeps what it landed on when the
sound changes: a chord rings on while you pick the next one.

## Where it comes from

Embodme's Erae Touch and Erae 2 are touch surfaces on which a sound brings its own playing surface with it. Reviewers single that out more than any feature of
their synth, and say that making layouts oneself is the hard part. So ours needs no making. This was read in December 2026 from public pages only (the manuals, the
release notes, eight reviews); nothing of Embodme's was installed or copied, and none of their texts, pictures or presets is here.

In order of what a player gets out of it:

| Idea | What theirs does | Ours |
|---|---|---|
| a layout for every sound | each preset carries one; you draw or edit it | seven, chosen by themselves; a player's own choice stays. **Done, on the glass** |
| slides that land in tune | pitch counts from the pad's middle, with an "in tune width" around it | in tune where the finger lands and in the middle of every other pad, with no snap and no wait. **Done** |
| strumming | a slide can start a new note on each key | a fast drag sounds every string it crossed, in order. **Done** |
| any scale in the world | scales of any size, Scala files | the same files read, and the layouts work with them. **Done**; not for kits, chords, the arp or other instruments |
| snap the start, keep the feeling | only where a gesture starts moves to the beat; its bends keep their timing. The pass you play sounds as played, the snapped one comes next time round | how a "snap" for our loops should work. Not built |
| a loop you can open and draw in | pitch, pressure and slide are lanes drawn by hand | lanes over our own loops, on the iPad first. Not built |
| an envelope and an LFO behind every knob | two dots under a knob show what moves it and how far | for the preset engines' screens. Not built |
| pressure that fades after a lift | over 10 ms to 4 s | one number a sound. Not built |
| an arp you lean on | its rate follows pressure | one more rate in our arp. Not built |

Left out on purpose: control voltages, a grid of MIDI routes, an editor for layouts. "Change this layout", starting from one that works, may come later.

## On a real Lightpad

The pad's program can draw only what it knows: the 5 x 5 grid, chord columns, arp lanes. A fourth way, "draw these 25 rectangles", takes 148 of its 7,200 bytes and
draws all seven layouts light for light in ROLI's own virtual machine. It has never been on a real pad and waits for a trial:
[parked/lightpad-rectangles](../parked/README.md#the-lightpads-rectangles), [hardware-trials.md](hardware-trials.md). Until then a real pad shows only Grid and Drums. A keyboard's
keys can't be laid out anew; its share of the idea is its lights.

## How it was judged

`apple/Core/test/layout_check.c` (40 cases) and `tune_check.c` (12) were written before the code, and faults planted in it one at a time to see whether they notice (56 and 39,
all caught). Which pad plays which note was held against ROLI's own open grid code in ROLI's virtual machine, the pitches against Surge's tuning-library (MIT). Nine more scales
brought us from ten to NOISE's nineteen; their notes are in ROLI's open `Scale.littlefoot` (ISC), and the Lightpad and the LUMI know them by number. How the layouts feel under a
finger is judged by nothing yet.

**Libraries looked at for chords and scales:** Tonic (AudioKit, MIT): not needed, though naming a chord from whatever keys are held is worth taking as an idea. Microtonality (AudioKit,
MIT): folds every scale into one octave, wrong for stretched ones. tuning-library (MIT): our judge, no line of it is in ours. SoundpipeAudioKit: 52 of its 124 C files say they come from
Csound, which has another licence; ideas only.
