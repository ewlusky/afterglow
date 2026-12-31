# Tine

Struck and plucked metal for ten fingers: thumb pianos, music boxes, small gongs, chimes, plates,
toy pianos, bowls and bells — all one engine. Good for plucked melody with a hanging shimmer of
colour behind it: every finger strikes, presses, slides, bends and lets go of a metal thing of its
own. Made by GLM (Z.ai), December 2026.

## Changes, 31 Dec 2026 (version 2)

- Ten to twelve modes for each metal in the place of four to eight, and the high ones ring long enough to be heard.
- A hard strike is a short one: it wakes the high modes, while a thumb or a felt wakes the low ones.
- Modes lie left and right by turns and each ghost sits across from its mode; it was nearly mono. In mono the sides cancel and the middle stays.
- Slide leans the ringing modes by about an octave of slope either way; press swells and holds what rings.
- A new knob, **Rings** (`buzz`, index 11): the little rings round an mbira's tines. **Body** is now a box with three resonances as well as the thump.
- Several sounds are moved apart: the bowls, the ghost music box, the boxwood kalimba. Names and all other rows stay.

## The touch

- **Strike** is the whole character of the hit: loudness, how many high modes wake, and how bright
  the nail's click is.
- **Press** blooms a detuned ghost against the ringing modes — the beat you hear in gongs and
  mbiras — opens the tone a little, stirs the wobble, and, on a kalimba, leans on the tine so the
  pitch sharpens slightly. It does something in every sound.
- **Slide** leans the tone the way plucking place does: toward the bridge brighter, toward the
  tip duller.
- **Bend** moves the whole bank of modes; it walks there in about 20 ms, so tuning gestures sing
  instead of stepping.
- **Lift** is caught or released: with Catch up, a slow lift muffles the note and a quick one lets
  it ring. Striking a tine that still rings adds energy and keeps its phase, as a real one does.

## The knobs

**Metal** (Kalimba, Music Box, Gong, Chime, Plate, Toy Piano, Bowl, Bell: the bank of modes, the
beat of the ghost, the wobble rate), **Tone**, **Ring**, **Shimmer**, **Attack** (ms: a pick to a
felt), **Catch**, **Body**, **Pitch**, **Space**, **Level**, **Wobble**, **Rings**. Metal, Attack, Body and
the strike half of Tone are set at the strike; Tone, Ring, Shimmer, Pitch, Space, Level and Wobble
move ringing notes smoothly. Nothing else is needed: no `save`/`restore`, because every sound is
knobs.

## How the sound is made

Modal synthesis. Each note is up to twelve damped sine modes with fixed frequency ratios,
amplitudes and decay times that imitate the shape of the thing: a bridge-loaded kalimba tine
rings at 1 : 2.4 : 6.3 : 9.8, a music-box comb is far more stretched, a gong's modes crowd close
and inharmonic, a bell carries a hum an octave below its prime. Decay lengthens as the note falls
(f to the power 0.55) and with Ring; every mode dies on its own clock. A one-pole low-passed
noise burst is the nail or the felt (Attack); two quick resonances near 106 and 191 Hz are the
body (Body); a detuned ghost bank beats against the real one (Shimmer, and press). All sines come
from one 2049-point table filled in `open` inside the copy's own memory: per frame there are only
table lookups, multiplies and one `floorf` per mode, so blocks of 32, 128 and 256 frames are the
same sound.

The twenty sounds: three kalimbas (plain, soft-boxwood, buzzing mbira), three combs (music box,
bright carousel, haunted long-ringing), three gongs and bowls (small gong, temple bowl, singing
bowl, dark low Zen River), three chimes and bells (wind chime, tubular, hand bell, ice, deep
dive), three plates (steel drum, brake drum, prayer plates), and two toy pianos (plain, broken).
Each metal is normalized to about the same peak, so they are all about as loud as each other.

## The face and the pad (version 3)

A dark pool with fifteen tempered tines before it. Over the pool stands the thing that is struck, and it changes with Metal: a thumb piano,
a music box, a gong, chimes, a plate, a toy piano, a bowl, a bell. A tap on it takes the next metal.

- **The tines** play C3 to C5, white keys. They carry the heat colours of titanium, from straw at the low end to green at the high one. A tine swings and
  glows as long as its key rings, whoever played it. A black key shakes the tine beside it, and keys above and below come back by octaves.
- **The pool** gets a ring from every strike, which runs outward and fades.
- **Eight knobs** like small gongs: Tone, Ring, Attack, Body on the left, Shimmer, Wobble, Rings, Level on the right. Each glows as far as it is turned.

On the Lightpad, 25 squares are a C-major kalimba from C3 at the bottom left to F6 at the top right, and a square glows while its note rings.

| `view` | what |
|---|---|
| 0 to 63 | the newest note's wave, ghost and all |
| 64, 65 | how loud, and the last strike as it fades |
| 66 to 80 | the fifteen tines |
| 81 to 92 | the rings on the pool, from the inside out |
| 93 to 100 | how loud, on the metal chosen; the other seven are 0 |

The pictures were modelled and rendered for this module (Blender).

**Repaired in version 3:** after `AGM_QUIET` some notes left a trace that never ended, and as long as one voice sounds the fade of `AGM_QUIET` goes on. So
every later note was damped at once. A mode below 2e-5 is now 0. Nothing else in the sound has changed: the twenty sounds, played in new copies, are the same to the
last bit.

## Where it comes from

The shapes of the partials are common knowledge in the physics of struck metal — Fletcher and
Rossing's *The Physics of Musical Instruments* is the standard map; the numbers here were rounded
by hand from those shapes, not taken from any sample or preset. The code and the pictures were
made for this module; nothing was copied, and the engine shares nothing with the kit's example
but the shape of its calls.

## Known limits

- Nobody has listened to it yet: it was tuned by the check's numbers (peaks, endings, silences,
  smoothness), not by ear. The materials' partials want a musician's pass.
- `loadQ8` is a guess on the high side; nobody has measured it on an iPad.
- Wobble rate follows the metal; there is no knob for it. Catch is global, not per note, and
  there is no damper pedal.
- The pad is a fixed C-major layout and does not follow the song's key.

# Notes on the guide

Every place where the guide (README.md, CONTRACT.md, agm.h, the kit) was unclear, missing
something or contradicted itself, and what I guessed. Written while making this module.

1. **How loud is loud.** CONTRACT.md ("Sound in and out") wants one hard note at "about 0.12 to
   0.3" and eight hard notes at or under 1.0; the README's table says "about 0.12 or a little
   more". Eight is a hard check, the single note is guidance, and my engine adds energy on
   re-strikes, so the two pull apart. I normalized every metal to about the same peak and aimed
   near 0.1, just under the guidance, to stay safe on the hard rule. Guessed that "about" covers it.
2. **What a knob move does to notes already ringing.** Nothing in README, CONTRACT or agm.h says.
   The example's `ratio` changes sounding notes. Guess (a physical reading): you cannot change
   what a struck tine is made of, but you can lean on it — Metal, Attack, Body and the strike-time
   half of Tone apply at the next strike; Tone, Ring, Shimmer, Pitch, Space, Level and Wobble move
   ringing notes smoothly. A side effect: the Metal knob does nothing at all to a held note, which
   also makes it trivially click-free.
3. **`main` rows.** CONTRACT says "at most eight" and never that any are required; check.py *fails*
   a module with none ("mark the best knobs to play with as main"). I marked four. The contract
   should say at least one.
4. **"Put every row on some page".** The check only warns when a row is on no page of the panel. I
   followed the contract and put all eleven on pages anyway.
5. **AGM_QUIET's 960 frames.** "silent within 960 frames" with no rate named; 960 frames is 20 ms
   at 48 kHz but 10 ms at 96 kHz, and a copy's rate can be any of the three. Guess: the promise is
   meant at the worst rate, so my fade has a time constant of about 1.2 ms, which lands well
   inside both. (The check only tries it at 48 kHz.)
6. **The 30-second end against held notes.** "When no note is held and the song has stopped, the
   sound ends within 30 seconds" — but AGM_STOP leaves held notes held, and the contract never
   says a note-off must damp anything. My longest natural tail (Ring 6 on a low bowl note) is over
   30 s on its own. Guess: the promise is about notes that were let go, as the check tests it, so
   every note-off adds a release damper of at most about 2 s whatever Catch says.
7. **Events that arrive with the note.** "those events follow at once, before the next render"
   does not say whether a press that lands with the note-on counts as already there or as
   arriving. I start every note neutral and let press's ghost and brightness bloom in over about
   10 ms either way, so both readings sound the same and nothing clicks.
8. **Bend of any size.** agm.h says "semitones away from the key, any size", and the check bends
   ±48 semitones on keys up to 127, where a music-box top mode would sit far above Nyquist. The
   guide never says whether to wrap or to clamp. Guess: clamp each note to 9 kHz and divide down
   the loudness of modes that would alias, so they go quiet instead of ringing at wrong pitches.
9. **Which corner of the Lightpad is the bottom.** Squares are listed "from top left to bottom
   right", but nothing says where a range should start. Guess: like a piano, low notes at the
   bottom left reading up — C3 sits on square 20 and F6 on square 4.
10. **The pad against the song's key.** AGM_KEY and AGM_CHORD arrive, and note squares are fixed
    numbers in module.json, but nothing says the pad should follow the key. Guess: a fixed
    C-major layout, key and chord ignored; the app's own note grid is separate.
11. **The check's chord is the pad's first eight squares.** host.c builds its eight hard notes
    from the first eight note squares (top row first). CONTRACT and README never say this; I found
    it reading the kit, and it means the loudness test plays the top of my instrument. It belongs
    in the guide.
12. **The phrase's length.** CONTRACT says "up to 64" notes; only the check adds that `at + len`
    must stay within 32 beats. I kept well inside both, but the 32-beat ceiling is in the guide
    nowhere.
13. **`loadQ8`.** "The check measures on your computer", but the field is what one copy costs on
    an iPad, and the check never compares the two numbers. I followed "write a guess on the high
    side" (18) and left `loadFrom` as `"guess"`.
14. **Chance.** "Chance takes its seed from a knob or a constant", and this module has no knob for
    it. Guess: seed per note, from the note id and a counter inside the copy — a constant-derived
    sequence, so the same events give the same sound, which is the rule behind the rule.
15. **A second NOTE_ON for an id still held.** The contract says an id is the note's own until its
    note off, so this should not happen, and no test sends it. If a host did, a second voice with
    the same id would never find its note off and would ring past 30 s. Guess: re-strike the same
    voice instead of starting a second.
16. **The smoothness tests cover only the first three sounds.** CONTRACT says every knob except
    bool and enum "has to move without clicks", but check.py's click test runs on sounds 0 to 2
    only. I smoothed every knob in code rather than trust the coverage.
17. **`sound` by name.** "for whatever is not a knob, such as which recordings to use" left me
    unsure whether non-knob sound state is encouraged or merely allowed. Guess: everything the
    player can name is a knob (the example does the same), so `sound` is 0 and every sound in
    sounds.json is fully visible on the panel.

**Repaired in version 4:** with Rings at 0 the strike stayed stored in the rattle, and turning Rings up later let it out at once. Now a rattle at rest is empty.
