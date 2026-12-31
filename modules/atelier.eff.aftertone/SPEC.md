# Aftertone

Strings that nobody plays: a bank of twelve tuned strings stands beside the song and rings along with whatever
comes in, softly and for a long time — the free strings of a sitar, a piano with its pedal down. It is the song's
own harmony made audible behind the playing, always in tune because it is strung to the chord that sounds now.

## What the fingers do

There are no notes; every knob answers while the music runs.

- **Mix** — how much of the strings is heard. At 0 the sound passes through untouched, to the last bit (with Level at 0). Up to
  the middle the strings join the song, which stays as loud as it was; from there the song steps back, and at 1 the strings are alone.
- **Ring** — how long a string sings, 1 to 20 seconds to fall by 60 dB. That is the string itself: the dampers of Bright take their
  share on top, so dark and high strings are shorter, and the highest never sing longer than about 14000 of their own swings. Nothing rings forever.
- **Bright** — the strings' material, 300 Hz to 12 kHz: felt-muted to steel. A dull string's voice is also
  shorter, as on a real one.
- **Buzz** — the rounded bridge of a sitar or a tanpura. The string leans on it as it swings, so its overtones bloom the harder it
  rings and fall away as it dies. At 0 it is a plain string.
- **Hear** — how hard the strings listen to what comes in. At 0 they hear nothing and the bank is silent.
- **Low Note** and **Octaves** — where the bank stands (the key number of its lowest string, 24 to 60) and how
  far it spreads, 1 to 4 octaves. The strings are the notes of the chord that sounds now — the song's key when no
  chord does.
- **Width** — how far the strings spread over left and right, the deepest on the left, like a keyboard stood up.

- **Level** — the loudness of the whole, song and strings, -24 to 12 dB.

Mix, Ring, Bright and Buzz are the four main knobs.

The Lightpad's whole surface is one field: slide right for more of the strings in the mix, up to make them listen
harder, press to let them ring longer. A Pencil's pressure leans on Hear, its tilt on Bright, its roll on Width,
and the player may assign others.

## How the sound is made

Each string is a delay line one period long, played to by the sound that comes in, with two gentle one-pole
dampers (sitting at 1.6 x Bright) and a soft edge in its loop:

    place = one period - the dampers' phase + the sag's           so the pitch is exact
    read  = line(place - Buzz x 0.09 x place x where the string is now)
    v     = soft((dampers(read) - its sag under 1.5 Hz) x g)      g = 10^(-3 / (Ring x f))
    line <- Hear x kick x (what came in, mono, freed of DC) + v   kick = sqrt(1 - (g x the dampers' own loss)^2)
    out  += v x pan, and the song beside it at Mix

A string that rings long gathers more of what comes in. `kick` pays that back, so a turn of Ring or Bright changes how long the
strings sing and hardly how loud they are, and the soft edge is left to loud playing.

The soft edge is `x - x*x*x/6.75` between +-1.5 and flat outside: what rings on never passes +-1. Alone (Mix 1) the strings are
about 1 to 5 dB quieter than a full mix that plays into them, and 1 to 10 dB quieter than bare drums, which give them less to answer.

Where the string is now, for Buzz, is taken from its last two places: a later value leaned the whole wave to one side. The little that
is left is let go of under 1.5 Hz, and the place pays back what that does to the pitch.

Tuning: the twelve strings take the notes of the harmony, spread evenly from the Low Note up through the
Octaves. Where the harmony is thinner than the bank, strings share a pitch a few cents apart and ring against
each other, like the paired courses of a mandolin. When the chord moves, every string's reading place fades over
to its new note in about 20 ms, one move at a time — no click, and the ringing that was in the string rings on
inside it. The line is read a little early because the dampers' phase belongs to the loop's length; the exact
discrete-pole phase is used, so every string is in tune at every brightness.

`AGM_QUIET` stops the strings being played to at once, ducks their voice in about 2 ms and empties every line —
and the strings then stay deaf for the next 0.3 s, so nothing can ring them back while they stop: not music that
keeps coming, and not the little DC the input's own removal filter still holds after the sound stops. Silent, exactly,
within 960 frames at any rate, whatever the input does. At Mix 0 nothing is filtered: the dry sound is handed
through bit for bit.

## Where it comes from

Everything here is written for Aftertone except `src/parts.h`, which began as the kit's `atelier.eff.start`
(MIT, Evan): the walking knobs, the delay lines that move without clicks, the one-pole filters, the mix that
leaves the sound alone at 0 and the out-guard are the kit's, little changed — its own words invite this. Added
for Aftertone: `tame()`, the lean of a string in `pt_place`, the mix that keeps the song whole up to the middle, and `pt_show` draws the
wave higher up in `view` (0..11 is the strings). The ideas are
the sympathetic strings of a sitar and the piano's sustain pedal, and the loop-damping of a plucked string as in
Karplus-Strong physical models — taken as idea and formula only, from no code: no GPL, no borrowed lines. The
face is my own drawing. No recordings, no waves from elsewhere, no other maker's names or presets.

## What it looks like

A rosewood soundboard: twelve strings between a gold bridge and a walnut one, over a round mouth, with the
knobs as wooden plates along the headstock. What moves: each string swells into the blur of a
swinging string and glows, softly from the first touch and wide when it rings hard (two pictures for each, shown by the strings' own
levels in `view`), and the shadow of the whole voice runs along
the bottom as a thin line. On a Lightpad the pad glows in five columns, the bass strings on the left.

## What is unfinished

- Nobody has heard it yet. It was measured, not listened to: loudness, tuning (the ground notes within a cent), clicks and bursts while
  a knob is swung by something else.
- `loadQ8` is a guess; the check measures 4 on a PC.
