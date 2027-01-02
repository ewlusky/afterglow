# Weft

**Two sounds lie across each other like the threads of a cloth, and a finger is where they cross.** Sideways it travels through the first, up and
down through the second. Where it stops, that moment goes on for as long as you like.

## What the fingers do

- **On a Lightpad** the whole pad is the cloth: sideways is Across, up is Up, and press smooths the sound (Hold). The notes come from another Block, the
  note grid or a loop.
- **Every finger of a chord has a place of its own:** slide moves that note alone through the second thread, as far as Reach says.
- **Strike** sets loudness and brightness. **Press** makes a held note louder and opens its tone. **Bend** glides. **Lift** lets go, fast or gently.

## The threads

Each is 3.7 seconds long, and made by the module itself when it opens. Any of them can be the first or the second, also the same one twice.

| Thread | From its beginning to its end |
|---|---|
| Choir | ah, aw, oh, oo, ee, eh and back to ah |
| Bowed | a bow that goes from over the fingerboard, soft, to the bridge, glassy |
| Glass | rubbed glasses: a few partials that swell and go, each in its own time |
| Pipes | organ stops, pulled and pushed in again |
| Bells | nine bells, low to high and back, each from its strike to its ringing |
| Storm | wind that whistles on the note, up and down, and lets go of it |
| Voltage | a pulse that gets thin, and is then torn |
| Rain | drops on strings, few and then many |

## The rows

| Row | What it does |
|---|---|
| Across, Up | The place in the first and in the second thread. |
| Blend | Only the first at 0, only the second at 1. |
| Hold | How many pieces lie on each other. At 0 you hear them one by one, at 1 they melt into a held sound. |
| First, Second | Which threads. A switch fades over with the next pieces. |
| Tone | How open the filter is. It follows the key. |
| Scatter | Pieces come from round about the place, at uneven times and a little out of tune. |
| Grain | How long a piece is. |
| Weave | The threads go over and under each other once a beat, in the song's time. |
| Drift | Each note wanders by itself round its place. |
| Reach | How far slide moves a note through the second thread. It is heard only with slide, so the check, which plays without it, warns. |
| First Tune, Second Tune | Each thread in semitones. |
| Attack, Release, Width, Level | As everywhere. |

**Control outputs:** Loudness, and Over and Under (-1: the first thread is on top, 1: the second), which also runs with Weave at 0.

## How it is made

- **The threads of partials** (Choir, Bowed, Glass, Pipes, Voltage) are single cycles of 56 partials at most, sixty along the thread, each fading into the next. Every
  partial's phase strays a little, so they are never quite still. Bells and Rain are struck resonances, Storm is filtered noise.
- **The pieces** lie in a round window and start on a whole cycle beside the note's own, so those of a pitched thread lie exactly on each other and hold still without beating.
- **A place in a thread** is counted from near the piece itself, and each thread has its own cycle, so low notes stay in tune to the end of a thread and a tuned thread holds still.
  Where a high note would run out of thread, its pieces are shorter.
- **High notes** read the same thread at a half, a quarter or an eighth of its rate, so nothing folds back.
- **The loudness:** each note measures itself and divides by that, quickly when a piece comes and slowly when it goes, so that gaps stay gaps.
- No recordings, no waves and no code from elsewhere. The vowels' numbers are published averages (Peterson and Barney, 1952). Chance is seeded per note.

## Measured, 1 January 2027, on a PC

- Opening a copy takes about 13 ms and 5.2 MB.
- Every thread is within 2 cents of its note. Two places an eighth of a thread apart differ by 4 to 12 dB in their colour (third octaves), and two places anywhere by 7 to 12 dB.
- Swinging Across or Up, and switching threads, adds no clicks: above 9 kHz there is no more than 3 dB over the loudest still place. (Over a chord held at one dull place a sweep
  does bring more, 6 dB on a MacBook: it passes through brighter places.)

## Face

Embroidery on felt. The threads that hang down are the first sound from its beginning to its end, the ones that run across the second; each shines as
bright as the sound is there, and glints where a piece was just cut from it. A button is sewn on where they cross: one drags it (Across, Up) and the
sound travels, the threads are pulled along and tremble as loud as it sounds, and a small yellow bead shows where the newest note really is. The
spools choose the two sounds (tap), a zip lets the sound out (Tone), one ball of yarn grows as the other is used up (Blend). Below is how the pieces
are sewn together: swatches that overlap (Hold), stitches short or long (Grain), buttons strewn about (Scatter), two cords (Weave) and a butterfly
(Drift). The module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

It reads the numbers under "For a face: `view`".

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## For a face: `view`

| Numbers | What |
|---|---|
| 0 to 47 | along the first thread: how bright it is there, and a glint where a piece was just cut from it |
| 48 to 95 | the same for the second thread |
| 96, 97 | where they cross: the newest held note's place, 0 to 1 across and up |
| 98, 99, 100 | loudness, and how much of it is the first and the second thread |
| 101 | over and under: 0 the first is on top, 1 the second, 0.5 with Weave at 0 |

## Not tried

The app does not read a module's `lightpad` face yet, so the cloth on a Lightpad waits for that. Steering Across and Up by hand with a cable works.
Nobody has heard it yet, and it has not been on an iPad: `loadQ8` is a guess, three times and more what the check measures on a PC.
Recordings from a pack, and the player's own, would be a next step.
