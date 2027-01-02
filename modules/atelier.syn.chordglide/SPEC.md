# Murmuration

**Chords that fly.** Play a chord, then the next one: nothing is struck again. Every voice slides to a note of the new chord by its own
way, opens up while it travels and settles when it arrives. The name is that of a flock of starlings that turns as one.

It plays from anything that plays chords: fingers on a pad or keys, the chord pads, the chord page, a loop.

## What the fingers do

- **Strike** sets loudness and brightness. In a chord that flies, a voice goes over to the strike of its new finger on the way.
- **Press** brightens, makes louder and deepens the vibrato. **Slide** opens (up) or closes (down) the tone. **Bend** glides.
- All three work on each finger by itself, during a flight and after it.
- **Lift** lets go: fast is short, gentle is long.

## What counts as the next chord

- Notes that land within 40 ms of each other are one chord. The first sounds at once; while the others land, the ways are worked out anew.
- The voices that are free go to the new notes: those let go less than **Memory** ago. It makes no difference whether the old chord ends
  before the new one starts or up to 40 ms after it.
- More notes than free voices: the new ones fade in on the way. Fewer: the voices left over fade out.
- **A finger added to a chord that is held** leaves the others where they are, and its note fades in. Three notes or more that come together are a new chord: it takes the voices of the old
  one with it even if your fingers are still on that, as far as they lie within 7.5 semitones of a new note. A bass note held far below stays.
- **With Whole Chord on**, every new chord takes all voices with it, also those of fingers that are still down. If it has fewer notes, several voices
  meet on one. When it is let go, they go back to the fingers still down. This is the way to play over each other on keys.

## The rows

| Row | What it does |
|---|---|
| Time | How long a flight takes. Turned during a flight, it changes the speed of the rest. |
| Glow | How much a voice opens up while it travels: brighter, wider, a little louder. |
| Tone | How open the filter is. It follows the key. |
| Wave | From a soft sine that gets glassy when the tone opens, over a saw, to a hollow square. |
| Trail | The voices set off one after the other: above 0 the lowest first, below 0 the highest. At 100 the last sets off when the first arrives. |
| Lean | Below 0 a voice hurries at the start, above 0 at the end. |
| Ways | Near: the shortest way for all together, and lines never cross. Cross: low goes to high. Wander: another pairing for each chord, the same one when a song is played again. |
| Body | A wooden, throaty body round the sound: three fixed resonances. |
| Air, Ring, Sub, Spread | Breath; how sharply the filter rings; an octave below; how far the two waves of a voice stand apart. |
| Vibrato | Comes in when a voice has arrived, and goes when it leaves. |
| In Time, Beats | With In Time on, a flight takes this many beats of the song, and Time has no say. |
| Memory | How long after letting go a chord can still fly to the next one. At 0 only if they meet. |
| Whole Chord | See above. |
| Attack, Release, Width, Level | As everywhere. |

Time, Glow, Trail, Lean, Ways, In Time, Beats, Memory and Whole Chord are only heard from the second chord on. The check plays one chord, so it warns
about them.

## How it is made

- **Ways:** the two chords are sorted, and a small table finds the pairing with the least movement in all (an alignment, as in comparing two words).
- **Flight:** the path with the least jerk, as a hand moves (Flash and Hogan, 1985). A voice that is sent elsewhere in mid-flight keeps its speed for about a tenth of a
  second, so there is no corner.
- **Voice:** two waves, one an octave below, breath, a resonant low-pass of second order, the body. Each voice measures its strength and divides by it, so the tone
  changes the colour and hardly the loudness.
- No recordings, no waves and no code from elsewhere. Chance is seeded.

## Measured, 1 January 2027, on a PC

- `test/flights.c` plays 31 cases of chords in every order and 120,000 random notes: every voice arrives, none is lost or hangs, no pitch jumps.
- In flight there is no more above 9 kHz than in the same chords held (within 2.5 dB, Glow at 0), and the loudness stays within 3 dB or so.
- All sounds lie within 3 dB of each other.

## Face

An evening over telegraph wires. Every voice is a bird: where it sits along the wire is its note, low to the left. The next chord sends each one to
its new place along a dotted arc, and the flock far off turns with them. The sun opens rings with Glow, the near hill has the shape of the sound's
wave (Wave). Below: a lighthouse that opens its beam (Tone), a clock tower whose hand goes round once in every flight (Time, or Beats when the bell on
its roof rings: tap the bell), a tree in the wind (Lean), a signpost (Ways), a row of swifts that set off one after the other (Trail), a wooden
birdhouse (Body) and a scarecrow (Whole chord). The module draws all of it itself (`src/drawn.h`, with the pencil in `src/ink.h`). Names and numbers beside the controls
go when `INK_WORDS` in `src/ink.h` is 0: the bar at the top of the app says them then.

It reads the numbers under "For a face: `view`".

Nothing of the face is read by the sound: `kit/same.py` says that it is the same as before, to the last bit.

## For a face: `view`

| Numbers | What |
|---|---|
| 0 to 47 | the voices on a line of pitch, key 24 left to key 108 right: a hill for each, higher when loud, wider while it travels |
| 48 to 79, 80 to 111 | the same line a little while ago, and longer ago: two veils that follow |
| 112, 113, 114, 115 | loudness, motion, breath, 1 while a chord lands |
| 116 to 127 | twelve birds, one for each of the first twelve voices: 0 is sitting, and a voice that is held lifts its bird as high as its note (0.08 to 1) |
| 160 to 219 | the same twelve voices, five numbers each: where it is, where it came from and where it goes on the line of pitch, how loud, how much it is on its way |

## Not tried

Nobody has heard it yet, and it has not been on an iPad: `loadQ8` is a guess: an M5 Pro needs 0.6 % of a core for eight notes, a PC 3.5 %.
