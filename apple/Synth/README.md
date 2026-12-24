# ATELIER Synth (work in progress)

A synthesizer of our own for the iPhone and iPad: an app, and in it a plug-in (AUv3) for AUM, GarageBand, Logic and other
hosts. A finger, an instrument that is plugged in or a host's note goes to the core and is heard: two oscillators (sine,
triangle, saw, pulse and five that change shape, each with its pitch, width and level, and as up to eight copies of itself), a sub and noise, through a filter
with drive, under an envelope; and what moves them: a second envelope, two LFOs, the finger's own strike, press, slide and
lift, four macros, over 32 routes. It plays chords, or one note at a time, and glides from one to the next. Behind all that stand seven effects in any order: a drive, an equalizer, a phaser, a
chorus, a delay that keeps the host's time, a reverb and a compressor. One screen shows all of it as pictures that are
dragged, in any size a window can have. Nothing here has run on a real iPhone or iPad, or in a real host.

| Folder | What |
|---|---|
| `../Core/synth/` | **SynthCore**, the synth in plain C: up to 16 voices, MPE, no lock, no memory asked for and no system call while it plays, and its own maths, so the same source makes the same sound to the last bit on every chip. `include/synthcore.h` is its whole face and says who may call what. |
| `../Core/synth/synth_params.json` | The one list of parameters. `node apple/Core/synth/tools/gen_params.mjs` makes the C tables from it. |
| `AU/` | The two C functions where Apple's audio and Apple's MIDI meet the core: all that runs on the audio thread, and on Core MIDI's. |
| `Kit/` | **SynthKit**, Swift, for the app and the plug-in alike: `SynthParam`, `SynthRoute` and `SynthEngine` (the core's table and settings), `SynthPatch` (a sound as a small JSON file), `SynthShelf` (a person's own sounds), `SynthAudioUnit`, `SynthHost` (the app's own sound), `SynthMIDI` and `SynthHands` (the instruments that play it), and what brings the screen onto a device: `SynthView`, `SynthModel`, `SynthFaceView`, `FacePane`. |
| `Face/` | The screen itself, in Swift that imports nothing of Apple's but Foundation: where things lie, how they look, what a finger does, what the line at the top says. |
| `Extension/`, `App/` | The plug-in, and the app that carries it. |
| `targets.yml` | Their Xcode targets, which `../project.yml` includes. |
| `tools/` | The icon (`icon.py`: the filter's picture, and the light dot a finger takes hold of), and what decides whether a build is sent (`gate.sh`). |

## What is settled for good

A person's projects and patches hold on to these, so they never change:

- **A parameter's number and key** (`201`, `amp.attack`), its unit, its start (a patch from before the parameter was
  there opens with it) and the place of a choice in its list. `synth_params.ids` remembers all there ever were, and the
  generator refuses to give a number again, move a key, narrow a range or put a choice between two others. One that goes
  is written down under `retired`. Until a first build has reached anyone, a line may still be taken out of
  `synth_params.ids` by hand.
- **A source's and a target's key** (`press`, `filter1.cutoff`), and a target's unit and its own limits. The same ledger
  keeps them. Their places in the list are nobody's: a patch names them.
- **A value is the thing itself**: decibels, seconds, semitones; in a patch a choice is written by its name. A share of
  the range (0 to 1) would sound different in old projects the day a range grows.
- **The plug-in's component**, `aumu syn1 EvLu`.

**To be settled before the first release.** Patches and the sound a project saves come back by key. Recorded automation may
not: JUCE's authors found that Logic and GarageBand remember an AUv3's parameters by their place in the list, so one more
parameter in the middle, or one less, would move a recorded lane to its neighbour. Record a lane in Logic, open the
project with a build that has one parameter more, and then choose: a list that is complete from the start, spare places,
or new ones only at the end. After the first release a parameter that goes stays in the host's list and does nothing.

## Adding a parameter

1. Write it into `synth_params.json`, with a number from its group's range, and run `gen_params.mjs`.
2. Make it do something in `synth.c`. The bench turns every knob and fails on one that nothing hears.
3. Say in one sentence what it does (`FaceWords.help`): with that it stands on the screen, in the sheet of its group.
   `testEverySettingCanBeReached` fails on one that has no sentence or no place.
4. The host's tree and the patches read the table by themselves. `golden.txt` must still play as before with the new
   parameter at its start, or old patches would sound different.

If the sound is meant to change, `build/synth-plain/synthtest golden apple/Core/synth/test/golden.txt new` prints the
script with its new hashes.

## The oscillators

A voice is worked out at twice the host's rate (at 88.2 kHz and more, at the host's own), and all voices together are
brought down once. In between, each jump and corner of a wave is rounded by a curve of six samples, and what the rounding
takes from the top is given back by five taps (`synth_osc.h` says how, and whose method it is). `test/osctest.c` holds what
comes out of `synth_render` against each wave's Fourier series, from the lowest A of a piano to the highest key there is.
The marks were set before anything was measured, by where a false tone lies and not by the loudest one alone. A saw, at worst:

| | up to 5 kHz | 5 to 10 | 10 to 16 | 16 to 20 | overtones |
|---|---|---|---|---|---|
| mark | -100 dB | -95 | -90 | -80 | within 0.1 dB |
| host at 48 kHz | -132 | -133 | -118 | -106 | 0.034 |
| host at 44.1 kHz | -139 | -124 | -107 | -98 | 0.034 |

The narrowest pulse, whose own first overtone is weak, is allowed 12 dB more and stays at -84 or under.
`build/synth-plain/osctest table` prints every wave and key. Sine, triangle, saw, pulse and Sync start at nothing and go up
together, so two of them add up and never cancel, and no wave at all has a constant part, which a driven filter would hear as a
lean to one side.

## The waves one can move through

Five more waves have a way through them, and Morph is how far along it one is: a knob, or a route's target, for the press or the
slide of a finger.

| | from 0 % | to 100 % |
|---|---|---|
| Sync | a saw | the same saw torn off with every turn while it runs up to 16 times as fast (never over 18 kHz) |
| Fold | a soft sine | the sine folded into itself, sin(16 sin x) |
| Glass | a sine, a flute | a sine shaken by one seven times as fast, sin(x + 5 sin 7x): a struck bell |
| Organ | one stop | ten stops, pulled one after the other |
| Voice | oo | oh, ah, eh, ee |

Nothing in them is recorded and no file is read. Sync is worked out as it runs, like the plain waves. The other four are rows of
forms, made from their formulas when the first synth of a process is (`synth_wave.c`; some 30 ms and 7 MB for all synths
together), and `synth_wave.h` says how they stay clean. The formants of the Voice are those measured on men and women by Peterson
and Barney in 1952, and they stay where a throat has them whatever key is played, which is what makes it a voice and not a
sample played faster. `test/wavetest.c` works out every overtone a second way, and its marks were set before there was a wave to
measure:

| | mark | measured |
|---|---|---|
| false tones of Fold, Glass, Organ, Voice, to 5 / 10 / 16 / 20 kHz | -100 / -95 / -90 / -80 dB | -118 / -117 / -121 / -108 |
| the same for Sync, whose overtones hardly fall off | -88 / -83 / -78 / -68 | -126 / -116 / -93 / -85 |
| every overtone up to 20 kHz against its formula | 0.1 dB | 0.035 |
| between two of the forms that are kept, of the wave's height (Voice: a strong overtone between vowels and keys) | 0.01 (1.5 dB) | 0.008 (1.42 dB) |
| as loud as a saw, all the way through | 0.5 dB | 0.2 |
| a glide over octaves against sines that glide along | -45 dB | -61 |
| a voice's overtones at 44.1, 48 and 96 kHz against each other | 0.1 dB | 0.02 |
| what sixteen notes of two such waves take, against two saws | 3 times | 1.8 |

## A wave of one's own

The tenth shape, "Own", is whatever a person gives it, one wave for each oscillator, and Morph goes through its forms
(`synth_table.c`, `include/synth_table.h`):

- **A wavetable**: `.wav` with the mark of Serum's kind, Hive's or Surge's that says how long a form is, or with none, and then
  it is found out from how the forms close; `.wt` as Surge and Bitwig write it. Up to 256 forms of up to 2,048 samples; of more
  forms, some, equally far from each other.
- **One turn of a wave**, however long.
- **A recording of one note**, sung, plucked or bowed, in any kind of file that iOS opens (`Kit/SynthFiles.swift`). Its pitch is
  followed all the way (`synth_follow.c`, after YIN and pYIN), and up to 64 of its forms are taken from it, each as loud as
  the others: that a string dies away is for the envelope to say. A slide or a vibrato in the recording does no harm. Chords,
  drums and noise have no one note, and the synth says so.

What is kept is small, 16 bits a sample and 1 MB at most, and stands inside the sound itself (`waves` in a `.synthpatch`), so
that a host's project, a sound that is sent to somebody and an undo are whole without the file. What is played is made
from that again, to the last bit: each form once for every octave of notes, with no overtone that would fold. Another wave under a held note
fades over in 5 ms, and the synth gives the old one back when no note sounds from it any more. `test/tabletest.c` makes its
own files and its own recordings; no one's samples are in it, and its marks were set first:

| | mark | measured |
|---|---|---|
| false tones to 5 / 10 / 16 / 20 kHz, with every overtone up to the top | -100 / -95 / -90 / -80 dB | -140 / -120 / -121 / -115 |
| every overtone up to 20 kHz against the file's | 0.1 dB | 0.042 |
| the note of 200 random sounds: the right octave; within 5 cents | 194; 180 | 200; 198 |
| overtones of a voice, ah to ee with vibrato, against how it was made | 1 dB | 0.13 |
| of 102 wavetables that do not say how long their forms are, understood | 97 | 101 |
| 6,000 spoiled files | each has an answer | each has one |
| the biggest step when a wave is changed under a held note, against the two waves' own | 1.5 times | 1.0 |
| sixteen notes of the largest one, against Fold | 1.3 times | 1.14 |
| to make the largest one from what is kept | 0.5 s | 0.1 |

## Many copies of a wave

Either wave can be up to eight copies of itself. Three knobs: how many (Unison), how far they are out of tune (Spread: the outermost so
many cents above and below, the others evenly between), and how far they stand from left to right. Spread is a route's target, so
a finger's press can open one note into a swarm, or call a swarm together into one note. With one copy the wave is what it was,
to the last bit.

Three things that are often left to chance are settled here (`synth_many.h`):

- **How a note begins.** Copies that start at the same place start with a blow and copies that start anywhere are sometimes
  hollow: three of them can cancel the ground tone almost whole. So there are sixteen beginnings for each number of copies,
  worked out beforehand so that the first three overtones have their fair height, and each note takes one of them, or its mirror
  image, and turns it by chance.
- **How loud they are.** Any number at any spread is as loud as the one was, on the mean; so Unison is a colour, not a volume.
- **Left and right.** Each side has the same power, and each goes through a filter of its own, so a driven filter does not pull a
  wide sound together.

`test/manytest.c` has the twelve marks, set before the code (one was set anew after measuring, and the test says which and why):

| | mark | measured |
|---|---|---|
| any number of copies of any wave against one, how loud | 0.5 dB | 0.11 |
| 400 beginnings with no spread, the first overtone of six to eight copies; of two to five | 1, 3 dB | 0.8, 2.7 |
| once parted, 5 / 6 / 7 / 8 copies never come together again: at most, against all in phase | -2.5 / -4.5 / -5 / -6 dB | -2.9 / -4.9 / -5.4 / -6.3 |
| false tones, to 10 / 16 / 20 kHz | -90 / -80 / -70 dB | -124 / -104 / -86 |
| the biggest step when a knob is turned under a note, against those there are | 1.5 | 1.13 |
| a route to Spread against the knob | -100 dB | -240 |
| what sixteen notes of two filtered waves of eight copies take, against one of each | 4 times | 3.5 |

## The filter

Five types: a ladder of four stages (Low 24) and a state-variable filter (Low 12, Band, High, Notch), with a drive in front
of either. Each is solved on every sample without a delay in its loop, so the cutoff may move as fast as it likes. From
97 % of resonance on it sings, at the pitch the cutoff says and at an even level, and with "Follows the keys" at 100 % the
keys play it. Off is where it starts, and Off changes no bit. `synth_filt.h` says how it works and whose methods it uses.
`test/filttest.c` has the thirteen marks, twelve of them set before there was a filter to measure. The ones one hears:

| | mark | measured |
|---|---|---|
| its shape against the analogue filter's formula, to 10 kHz | 1 dB | 0.76 |
| it sings in tune, 50 Hz to 8 kHz | 3 cents | 0.22 |
| overtones of a driven tone against the circuit's equations, integrated 64 times finer | 0.5 dB | 0.32 |
| false tones of a saw up to C7, driven by 12 dB, filter wide open, to 5 / 10 / 16 / 20 kHz | -90 / -80 / -65 / -60 dB | -91 / -86 / -77 / -74 |
| the same at 36 dB, the end of the knob | -70 / -60 / -50 / -40 | -71 / -66 / -61 / -59 |
| the biggest step when a knob or the type changes under a note, against the sound's own | 1.5 | 1.26 |
| what sixteen notes take, against the same without a filter | 2 times | 1.7 |

At the end of the drive two limits were set after measuring, and say so in the test: 2 dB more to 5 kHz where the host runs
at 44.1 kHz, and 12 and 5 dB more in the first two bands with 60 % of resonance. `build/synth-plain/filttest table` prints
every type and key.

Four voices go through the filter side by side, in the processor's own vectors (`four` in `synth_filt.h`). A voice must
never be able to tell which others lie beside it, or a render cut elsewhere would sound different in the last bit: so
nothing in there may depend on another number of the same vector, and `beside` in the test looks at that.

## One note after another

"Notes" says what a second key does. *Many*: it sounds beside the first. *One*: it takes the voice over and is struck anew. *Tied*:
it takes the voice over, and as long as keys overlap (or the pedal holds) they are one breath, one curve of each envelope, with the first
one's strike. In both the key struck last is the one that sounds, and when it is lifted the one before it that is still down comes back:
that is how a trill is played on one held key. "Glide" is how long a note takes to get there from the one before, "Glides on" whether every
note does or only a tied one. What was decided, and why:

- **A glide takes its time however far it goes**, quick at first, as a charge does: the way every envelope here goes, and nothing is
  left of it when its time is over. It begins where the pitch is at that moment: in the middle of another glide, on a finger's bend.
- **With many notes each has a glide of its own**, from the note struck last. One chord melts into the next.
- **The keys of one chord are not tied to each other.** Nobody strikes four keys in the same millisecond. What comes within 25 ms of the
  first is a chord, or its notes would come sliding out of the first one.
- **The voice is handed over, not cut**: waves and filter run on, the envelopes rise from where they are, and what the two notes do not
  share, strike, key, dice and the place of an LFO that begins with each note, goes over in 5 ms. A note that has died away under its key
  is no note any more, and the next one is a new one.
- **The finger whose note sounds is the one that is listened to.** One that waits may press as it likes; when its key comes back, so do
  its press, slide and bend as they are by then.

`test/linetest.c` has the marks, set before the code but for the tenth:

| | mark | measured |
|---|---|---|
| a glide against its formula, 1 to 36 semitones in 30 ms to 2 s | 3 cents | 0.56 |
| after its time is over | 0.1 cents | 0.02 |
| 38,000 random keys and pedals on 15 channels, against a list kept by hand | the same key, and it alone | the same |
| tied: a key struck again by another finger, against one long note | the same bits | the same bits |
| one: both envelopes from where they are, against the formula | 0.1 % | 0.01 % |
| the biggest step when a note takes over, softer or harder, with routes, against those in the two notes | 1.5 | 1.46 |
| what all routes make of such a note, against a new one | 0.1 % of their depth | 0.04 % |

## The modulation

A route takes a source to a target, as deep as it says, in the target's own unit: a finger's press opens the filter by up
to 2.5 octaves. A second source may stand by the first and is multiplied with it: LFO 1 moves the pitch by half a
semitone, by the press. The sources: both envelopes, both LFOs, strike, lift, press, slide, bend, key, dice (another throw
for every note), the wheel and the four macros. The targets: pitch, level and pan of the whole voice; pitch, width, morph and level of
each oscillator; the levels of the sub and the noise; cutoff, resonance and drive; the rate of each LFO. What was decided,
and why:

- **A depth is never a share of anything.** "2.5 octaves" stays 2.5 octaves when a knob's range grows. For the same reason a target
  has limits of its own, which are not the knob's. Routes are added up first, and only the sum is kept within the limits.
- **The routes belong to the patch and are no parameters of a host's.** A host's list of 32 times six more knobs helps nobody
  and could never change again. What a host automates is the four macros.
- **One-sided or two-sided is written into every route**, so that no list of defaults has to be remembered. A slide read
  two-sided rests at 64, where controllers rest, at exactly nothing.
- **After the lift a finger's press and slide stay where they were.** What the finger does next belongs to its next note.
- **Everything moves in lines of 32 frames** (0.7 ms at 48 kHz), whose ends lie in the same places however a render is cut.
  A route that is made or taken away while notes sound comes and goes over 24 of them, 16 ms.
- With no route at all the sound is what it was before there were any, to the last bit.
- **An LFO can keep the time of the song** ("In time": eight bars to a thirty-second for once round). One that begins with each
  note takes its speed from the tempo and no more. One that runs free stands where the song stands (`synth_song`): bar five
  sounds as bar five whether the song was played from its beginning or from there, Steps and Drift too. What a tempo that climbs
  puts between the two is made good within a few milliseconds; where the song leaps, going round say, the LFO goes over in 50 ms.
  Where no song runs, in the app or in a host that stands still, the beat is the player's: it begins with the first note after a
  silence. An LFO whose rate is moved by a route goes its own way.

`test/modtest.c` has the marks, set before there was any modulation to measure, and more checks beside them. The ones one
hears:

| | mark | measured |
|---|---|---|
| a route against the knob moved by hand, what is left of the sound, 13 targets | -100 dB | -126 |
| two routes that cancel, one of them alone far over the target's end | -100 dB | nothing is left |
| a source against what the book says | 0.002 | 0.000000 |
| the LFOs' rate, 0.01 to 40 Hz | 0.01 % | 0.0004 % |
| the shapes at 5 Hz, and a sine at 40 Hz | 1 % | 0.33, 0.41 % |
| the biggest step when a route is made, unmade or turned under a note, against the sounds on the way | 1.5 | 1.45 |
| what sixteen notes take with sixteen routes, against the same without | 1.4 times | 1.1 to 1.3 |
| an LFO in time against the length of its note, 17 notes at three tempos | 0.0001 % | 0.00004 % |
| the same against the song's place, in ten minutes of a tempo that climbs | 0.0002 of a turn | 0.00005 |
| beat sixteen from the song's beginning or after a leap to it, what is left of the sound | -100 dB | nothing is left |
| the biggest step when a song starts, leaps or goes round, against none | 1.5 | 1.36 |

Two marks were put right after measuring, and the test says so. An envelope drawn in lines of 0.7 ms cuts its corners: a
fall of 100 ms is within 2 %, one of 20 ms within 5 %, and every moment is within 1 % of what the curve on paper is less
than a line away. And a step is held against the sounds on the way, not only those at both ends, because a resonance that
passes an overtone is louder there.

A new source or target goes into `synth_params.json`; `sources` or `stands` in `synth.c` gives it its meaning.

## The effects

Drive, equalizer, phaser, chorus, delay, reverb and compressor, in the order that the patch says, at the host's rate, and
behind them the master volume, so that a tail follows it. They are the synth's own, made after published work (`synth_fx.h`
names it), and like the rest of the core they play the same bits on every chip. What was decided, and why:

- **Mix.** Up to 50 % the sound stays as it is, to the last bit, and the effect comes up beside it; from there on the sound
  goes. At 0 an effect is not worked out at all, and one that has nothing left to say sleeps.
- **The chorus is set by how far it is out of tune**, in cents, not by milliseconds of depth: another rate then sounds as
  thick as before. (A copy wanders 15 ms each way at most, so a very slow chorus is less out of tune than its knob says: with
  "Rate" at 0.1 Hz no more than 10 cents.) What it changes goes through a low cut, so that a bass stays in its place.
- **The delay's lengths are whole frames**, so an echo is the sound itself and one at 100 % feedback stays itself. Another
  length does not glide, which would sing: the old echoes go while the new ones come, in 50 ms. It keeps time with the host
  (`synth_tempo`; the Audio Unit asks for it on every render), 120 beats a minute where the host does not say.
- **The reverb is a network of sixteen delays** as long as a room of so many metres makes them. Its decay is the time to fall
  by 60 dB, the same for every tone up to "Highs half as long from", where it is half that. "Motion" turns pairs of the
  network's lines into each other and leaves their lengths alone, so that a held tone breathes and is not put out of tune.
  What comes in is made so loud that half a second of sound fills the room to its own height, whatever its size and decay;
  what is already in there stays as it is when they change.
- **The order is seven numbers**, each effect's "Place" from 1 to 16, the lowest first, and where two are the same the list
  above decides. (Nine places more than there are effects: another effect later moves no old one.) A patch from before there
  were seven has the first order. Another order under a sound goes in 1.3 ms of quiet, only where it is one that is heard, and
  only at the joints between effects that are on.
- **The drive gives back what it takes in level**, so the knob is how rough it is and not how loud: a note is as loud at any
  "Amount". It works at four times the host's rate with the mean of its bend over three samples (`synth_tone.h` names the paper).
- **The equalizer has the analog curves up to the top**: the usual digital ones are squeezed near 20 kHz.
- **The phaser's notches stay notches at any feedback**, and it is as loud as the sound: what is heard is the inside of its
  loop and its end together, and its height is worked out for the settings, not set by a knob.
- **The compressor has no make-up knob.** What it takes from a sound as high as one note it gives back to all, so that quiet
  comes up, loud comes down, and a note stays. A strike that would come out over full scale is caught at once, whatever "Attack" is.
- **Nine routes reach them**: the mixes of drive, phaser, chorus, delay and reverb, the drive's amount, where the equalizer's
  middle lies, what the phaser wanders about, and the delay's feedback. There is one reverb and there are ten fingers, so it
  listens to the note struck last of those held, and stays with it when it is let go.
- `synth_tail` says how long all that rings on, and the host is told (`tailTime`).

`test/fxtest.c` has the sixteen marks, set before there was any effect to measure. The ones one hears:

| | mark | measured |
|---|---|---|
| an echo: its frame, its level | the very one, 0.001 dB | the very one, 0.00001 dB |
| the chorus's copies out of tune by what the knob says | 3 % | 1.3 % |
| false tones of a copy beside a tone at 1 / 5 / 10 / 15 kHz | -70 / -70 / -65 / -55 dB | -81 / -82 / -76 / -70 |
| the room's decay, 0.3 to 30 s in 6, 18 and 50 metres | 5 % | 1.4 % |
| how dense it is from 25 ms on (Abel and Huang's measure: 1 is noise), least and mean | 0.8, 0.95 | 0.88, 0.99 |
| its loudest single tone against what noise shows | 3 dB | 2.8 |
| left against right, for a sound in the middle (correlation) | 0.1 | 0.006 |
| out of tune with all of its motion | 0.5 cent | 0.2 |
| the biggest step when any knob is thrown from end to end under a sound, against the sounds on the way | 1.5 | 1.1 |
| what chorus, delay and reverb take, against sixteen notes | half | a quarter |

Two marks were set anew right after measuring, and the test says so. With no motion at all a room of 12 metres has single
tones that stand out by 5 dB: sixteen lines have too few tones of their own for so small a room, and that is what "Motion" is
for. And a room has no ceiling: a minute of loud noise in one that takes a minute to die away adds up to 9.6 dB more than half a
second of it, as it does on paper. The delay has one, at 2, so that endless echoes cannot grow.

`test/tonetest.c` has those of the four that came later, set before there were any too (three were set anew right after measuring,
and the test says which and why):

| | mark | measured |
|---|---|---|
| the drive's overtones against paper, 157 of them at 0 to 36 dB | 0.1 dB | 0.045 |
| its false tones at 24 dB of drive, for a tone at 1 / 5 / 10 kHz: Soft and Fold, the worse of the two | -90 / -80 / -70 dB | -146 / -105 / -97 |
| the same of Tube and Hard | -80 / -70 / -60 dB | -101 / -101 / -82 |
| a note's level at any amount of any kind | 1 dB | 0.01 |
| the equalizer against its analog model, 20 Hz to 20 kHz at 44.1 and 48 kHz; its middle at 18 dB | 0.6, 0.9 dB | 0.58, 0.86 |
| 315 notches of the phaser: how deep the shallowest is, and how far a sweep is off | 40 dB, 2 % | 79 dB, 0.7 % |
| the compressor against its curve; its attack and release | 0.25 dB, 5 % | 0.02 dB, 0.0 % |
| all seven in any order against the same by hand | the same bits | the same bits |
| each of the four turned off and on again with other settings, against one that was never on (a mark added when a review found a band of the equalizer still lifting with its knob at 0) | the same bits | the same bits |
| the biggest step when the order changes under a sound, against the sounds on the way | 1.5 | 1.09 |
| what the four take together, against sixteen notes | a fifth | 0.14 |

## Who plays it

Up to sixteen can play at once: the host is one hand, the screen another, and every instrument has one of its own
(`synth_midi_from`). A channel is a finger only within its hand, so a slide on one instrument never bends a note of the
other, and a pedal holds only its own player's notes. One wheel, and one bend range, serve them all.

In the app every instrument plays as soon as it is there: on a cable by itself, by Bluetooth once it has been chosen on
Apple's own list, behind the button with the keys. `SynthMIDI` connects each one, and what it sends goes from Core MIDI's
thread straight to the core (`synth_say`, no lock) and is heard from the next sound that is made. The screen shows whatever
is played, by whomever: its keys light, the tiles of strike, press, slide and bend move, and the line at the top says who has
come or gone. An instrument that goes, lets go of its notes. A keyboard without MPE is played as it is: its bend and its
pedal are for all its notes. If its keys tell how hard each of them is held ("polyphonic aftertouch"), that is the note's of
that key alone, like a finger's press; of that and the whole keyboard's pressure the larger counts.

A computer's keyboard plays the app too, as in GarageBand: the row from A on is the white keys, the row above it the black ones,
Z and X change the octave. It goes by where a letter lies, so it is the same in every country, and each letter is a finger
of its own. While a name or a number is written they are letters. In a host they are the host's. All of them are let go when
Command goes down or another window comes to the front, for then a Mac doesn't say any more that a letter came up.

Off the screen the app plays on for whoever plays an instrument, with the notes on another app's page perhaps, and rests ten
minutes after the last note; with no instrument it rests at once. In a host, instruments are the host's, and the plug-in has
no button for them.

## A person's own sounds
A sound is a file, `NAME.synthpatch`, in a folder that `SynthShelf` keeps; the name of the file is the name of the sound, so
that renaming, copying or deleting one in the Files app does what a person means by it. Beside the values and the routes it
says at what tempo it was kept, and from which of our own sounds it was made (`like`: its colour and its key come from there).
A file that is no sound to this version, a later one's perhaps, is left out of the list and never written over. Names that
differ only in capitals are one name. Nothing takes a name from one of ours: the next free one is "Slow Weather 2", also for a
file that somebody lays into the folder, which stays as it is and stands in the list under that name.

- On the screen: the list of sounds, "Keep this sound". A name that one of the person's own has already replaces it, and the
  button says so before. Keeping, replacing and removing can each be taken back.
- In a host: ours are its factory presets, each by a number that it keeps for good; the person's own are its user presets (`userPresets`,
  `saveUserPreset`, ...), numbered below 0 by their names. Both lists are the same folder as the screen's.
- In the app: the folder is the one that the Files app shows, and a `.synthpatch` that is opened from there or from a message is
  kept as one more, and plays. The app opens with the sound as it was left (`SynthHost`, in Application Support).

The plug-in has a folder of its own: iOS lets an app and its plug-in share one only through an App Group, which has to be made on
Apple's side first. Until then each has a list of its own, and a host's project carries whatever sound it plays.

The list has every sound whole, and one with two large waves of its own has 2 MB in them: a hundred of those would be more
than iOS lets a plug-in have. So the waves of the sounds in the list lie on the disk, in the folder for what can be made again,
and are read from there when they are played (`Kit/SynthRest.swift`). Nothing depends on those files: each sound has its waves
inside, and one that is missing or spoiled there is written anew. `KitTests/WaveTests.swift` weighs a list of such sounds.

## The screen

What it is made for: to see how a sound is made and what moves in it, and to change both with a finger on the picture itself.
There is no page of knobs. The look is that of the two apps (`../Look`: a few of its files are compiled in as they are):
the colour is the sound's, white is what a mover adds, what is not sounding is dark.

- **Drag a picture or a line** and it changes. Tap a line for its exact number; tap it twice and it is back at its start.
- **A mover in two touches.** Tap one of the sixteen in the row below, a finger's press say, and the same pictures and lines now
  say how far it moves them, in white. Dragged back to where it stands, there is no route any more. No cable, no matrix.
- **The sound's own picture** is measured, not drawn: a second synth plays one note of the patch where nobody hears it
  (`synth_picture.c`), its spectrum over three seconds becomes a ring of dots, and with a mover chosen the note is played once more
  with that mover all the way up, and what that adds is white. It takes a tenth of a second, off the main thread.
- **A wave is a picture too.** Dragged sideways it goes the way that wave has: Morph for the five that have one, Width for a
  pulse and a triangle, a hair out of tune for a sine and a saw; up and down is always its level. Where there is no room for ten
  small pictures there is one with its name, arrows to try them one by one, and a list.
- **A wave of one's own has its name over its picture**, and a tap there opens the person's files. A sound can be dropped on the
  wave too, from Files or any other app; what becomes of it is said in the line at the top, with the note that was found.
- **An LFO is put in time with the note beside its line.** It goes on about as fast as it went, and the line then has a stop for
  each note. Tapped again, it goes free with the speed it has.
- **A wave's copies are dots in a tile beside it**: further right or left as they stand, further up or down as they are out of tune. A
  tap is one copy more, a finger up or down turns their number, sideways it spreads them.
- **The effects are a row of seven small pictures**, in the order the sound goes through them. Dragged along the row, one changes
  its place; tapped, it stands large below: its picture (what the drive makes of a sine, the equalizer's curve, the phaser's
  notches, how loud the compressor lets a sound out: all from the core, `synth_picture.c`) and its three first settings.
- **Many, One or Tied stand as words** under the picture of a note, and the glide below them. The pitch, the level and the place of a whole
  note have no setting, only movers: their lines come once a mover is chosen, in the room of the curve, which no mover moves.
- **Every setting has a sentence**, under "More". One line at the top says what to do, or what a finger is doing.
- **Everything can be taken back.** A step takes back only what it had changed, so a knob that a host has turned since stays.

`FaceScene` is the whole screen as one thing, and knows nothing of the device: it is told its size, its fingers and the time.
`FaceLayout` says where everything lies: all five parts beside each other in a large window, pages on an iPhone, one flat
row in a plug-in's low window. `FaceDraw` and `FacePictures` fill a list of shapes and a list of words. `SynthFaceView` hands
the shapes to the GPU and the words to UIKit, says every part aloud for VoiceOver, and stands still while nothing moves.
That is why every size and every finger can be tested without a Mac (`KitTests/FaceTests.swift`), and why
`FACE_SHOTS=FOLDER sh apple/Synth/KitTests/linux.sh` writes the screen in eleven sizes as pictures that a browser opens.

In a host the tempo is the host's, and so is the song's place, which the Audio Unit asks for with every render
(`musicalContextBlock`, and `transportStateBlock` for whether it runs). In the app each sound brings its own, and a person sets
another at the note with a number beside it: dragged, written, or tapped. A tap counts when the finger comes, not when it
goes, and the tempo is that of a straight line through the last sixteen taps by least squares (`FaceTaps`): the mean of the gaps
between them would be only the last tap less the first, with both their faults. "For every sound" lets it stay while one goes
through the list, and the next time the app opens.

## Tests

- `sh apple/Core/synth/test/run.sh` (also `asan`, `tsan`, `arm64`), anywhere with clang and Node: the bench, the
  oscillators, the waves one can move through, those of one's own, unison, one note after another, the filter, the modulation, the effects, what they look like, and `golden.txt`, a script of notes, bends, automation, settings,
  routes and tempos that every build must play to the last bit.
- `sh apple/Synth/KitTests/linux.sh`, wherever there is a `swiftc`: a patch and its routes in Swift, the folder of a person's own sounds, their own waves, and the
  screen, on the real core. In eleven sizes, from an iPhone SE to a 13-inch iPad and a flat plug-in window, with every kind of sheet and card open:
  nothing a finger is meant for is smaller than 28 points or lies on something else, no word is cut off, under 13 points or
  weaker than 4.5 to 1 against its ground, and every parameter can be reached. Then what each finger does, up to the MIDI
  that comes out of a chord.
- `Synth/KitTests/` on a Mac (`xcodebuild test -scheme SynthApp`): the same script through the Audio Unit's render block
  with everything in the host's own list, a pretend instrument that comes, plays and goes through Core MIDI itself, a project
  saved and opened again at another rate, a host's lists of sounds, the app opened again with the sound it was left with, and
  the plug-in found and run by iOS in its own process, played, saved and its sounds kept. `ScreenTests.swift` has the screen on a device: the letters are as wide as the
  table says they are, the light has its shader, a number is written, a sound is kept, a file becomes a wave, VoiceOver finds a name for everything.
- `.github/workflows/synth.yml` runs all of it. What passes on `main` goes to the owner's own devices through
  `.github/workflows/synth-testflight.yml` ([how](../README.md#to-a-device-through-testflight)), once the app has its entry
  on App Store Connect. `tools/gatetest.sh` and `tools/asctest.mjs` try what that workflow does before it asks for a Mac.

## On a Mac

`sh apple/Synth/mac.sh` builds the synth as an app for the Mac it runs on, with Xcode and xcodegen, and puts it into the Applications
folder of one's own home, with its plug-in for GarageBand and Logic; run again, it puts the newer one in the older one's place
and the older one into the Trash. The person's own sounds are elsewhere and stay. It is the iPad's app, built for the Mac
(Catalyst) in the Mac's own size, in the sandbox, and signed for that one machine only: as an app for others it would need a
Developer ID. No workflow builds it.

## What iOS does with a parameter

The host's tree keeps each value itself, and what the engine changes on its own is not seen there: `AUParameter.value`
goes on giving what was last set through the tree (seen in the simulator of Xcode 27; Apple's header only says that the
engine is asked for a value "known to be stale"). So whatever changes a parameter from within the core, as a bend range by
MIDI does, is told to the tree from outside the audio thread: `SynthAudioUnit.catchUp()`.

## Not there yet

A delay before an envelope, curves for a route, a route to an envelope's times: each can come later, since each starts
at "changes nothing". MPE is the usual lower zone (channels 2 to 16 are fingers); the notes of an upper zone are played
too, as fingers of the lower one, but its own bend range and its first channel's bend and pedal are not known. A
keyboard that sends on another channel than the first counts as a finger. The app is no instrument for other apps (it
has no port of its own that they could play). The app and the plug-in do not share a person's own sounds yet. On an
iPhone the app stays upright. Apple's `auval`, the check a Mac host makes before it opens a plug-in, passed on 23 Dec
2026 on a MacBook with a build of the plug-in for the Mac (three times, and once with `-strict`); nobody has opened it
in a real host yet. A host sees the bend range that a controller sent only once the plug-in's screen is open or the
project is saved.
