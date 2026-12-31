# Larynx

**A singer without words.** Every note is a throat: folds that open and shut, breath, and a mouth of five resonances that moves between
vowels. One singer or a small choir, from a hum to a growl.

## What the fingers do

- **Strike** begins the syllable. Soft is a hum, hard is brighter and starts with a short consonant.
- **Press** sings harder: louder, brighter, folds that shut faster, a deeper vibrato.
- **Slide** moves the mouth towards "ee" (up) or "oo" (down), from wherever the Vowel knob stands. All the way is all the way there.
- **Bend** glides the pitch.
- **Lift** ends the note: let go fast and it is short, gently and it takes the whole of Release and a little more.

## The rows

| Row | What it does |
|---|---|
| Vowel | Eight places in a ring: ah, ae, eh, ee, er, oo, oh, aw, and back to ah. 0 and 1 are the same "ah", and a jump over the end takes the short way. |
| Throat | How big the singer is. 0.5 is half as long as a man's, 2 is twice as long: a giant. |
| Breath | Air among the voice; at the top only air is left, a whisper. |
| Rough | The folds lose count: every other beat is weaker, their time wanders, and the note trembles 27 times a second. |
| Vibrato | Up to 0.7 of a semitone, coming in over the first third of a second. |
| Focus | How sharply the resonances ring. At the top single partials whistle out, as in overtone singing. |
| Choir | Two more singers, eleven cents under and nine over, left and right, each side with a slightly different mouth. |
| Metal | Lifts the two highest resonances and makes them ring long. |
| Attack, Release, Width, Level | As everywhere. |

Vowel is not heard when it is turned from one end to the other, because both ends are "ah". The check turns it just so and warns; every
place between is heard.

## How the sound is made

Once per 32 frames each voice works out where it is going; inside the 32 frames everything walks there evenly.

1. **The folds.** The change of the air stream: it swells, turns and is cut off when the folds meet. The cut is rounded over two samples
   against foldover. A harder note keeps them shut longer. A one-pole low-pass sets how bright the source is.
2. **Breath.** Noise, stronger while the folds are open, and the short burst of a hard strike, through the same mouth.
3. **The mouth.** Five resonances one after the other. In that order the strength of each formant follows from where they lie, as in a real
   throat, and need not be set by hand. A high note takes the first resonance up with it, as a soprano's jaw does.
4. **The ring.** A hard note is lifted above 2 kHz, as a trained voice is.
5. **The loudness.** Each voice measures its own strength and divides by it, so that the vowel changes the colour and not the loudness, and
   every key is about as loud as the next. Low notes stand 1 to 5 dB above high ones.

A voice that must go at once for a new note fades out by itself, in about 20 ms.

## Measured, 31 Dec 2026

The three first formants stand where Peterson and Barney measured them for men in 1952 (AH AE EH EE ER OO AW; they left out OH, which stands
between its neighbours). How far the second and third lie under the first, at key 45 and a middling strike, in dB:

| | ah | ae | eh | ee | er | oo | aw |
|---|---|---|---|---|---|---|---|
| here | -6 -34 | -9 -19 | -14 -22 | -27 -27 | -10 -18 | -17 -49 | -7 -45 |
| published | -4 -27 | -11 -21 | -15 -22 | -20 -24 | -10 -15 | -16 -40 | -7 -34 |

A hard strike lifts them, up to 8 dB for the third.

## Where it comes from

- The first version, its idea, its rows and its face came in as a module written by an AI on the kit's example (MIT, Evan). The voice was
  rebuilt before it went in: in the first one "ee" sounded like "oo", and Throat made a singer smaller when turned up.
- The formant numbers are published averages from the literature on speech. The shape of the folds' air stream and the resonances in a row are
  textbook ideas, written here from scratch.
- No recordings, no waves and no code from elsewhere. Chance is seeded per note.

## The face

A singing mask. The module draws the opening of the mouth: wide for "ee", round for "oo", further open for "ah" and with press. Under it,
the five resonances from 160 Hz to 6.4 kHz. The vowels stand round the big knob where the knob finds them.

## Not tried

Nobody has heard it yet, and it has not been on an iPad: `loadQ8` is a guess, twice what the check measured on a PC.
