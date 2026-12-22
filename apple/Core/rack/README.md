# RACK: the effects behind a ".Strobe2" or ".Cypher2" voice

A preset of the ".Strobe2" or ".Cypher2" kind names six effects, in two chains of three (A = places 1 to 3, B = places 4
to 6), out of 29 kinds, with every control's setting and which of the synth's modulation slots move it. RACK reads that
part of the preset as it stands and plays it on one stereo bus for all voices. SOLO (`../solo`) and the Cypher2 engine
both use it. Plain C, all memory taken in `rack_new`, nothing allocated while it plays.

Strobe2 and Cypher2 are synthesizers by FXpansion, later part of ROLI. This project is not made, approved or supported
by them; the names are used only to say which files RACK reads. Each kind is written from the maker's public manual
(its effects chapter), from published designs named in the source, and from measurements of how a licensed copy
answers made-up presets. No code, preset or recording of theirs is in here.

## The one thing to know when using it

The original runs its effects at **twice the output rate**, before the way down: make the rack with
`rack_new(2 * output rate)` and give it the voices' sum at that rate. (Measured: the EQ-Filter low-pass nulls to
-103.6 dB against ours at 88.2 kHz, -62 dB at 44.1 kHz.)

## Interface

`rack_new(rate)`, `rack_load(r, xml, len)` (the preset's EffectNodes), `rack_tempo`, `rack_song(r, beat)` (where the
host's song stands; the rack counts on by its tempo, from 0 at `rack_new`), `rack_set(r, &rack_ctl)` (the
synth's own power, per-place power and chain mixes, and what each of its slots gives for the newest voice) once a block,
`rack_render(r, al, ar, bl, br, outl, outr, frames)`, `rack_quiet`. Controls are worked out every 16 frames inside.

| File | What |
|---|---|
| `rack.h`, `rack_int.h` | The interface; the small parts every kind shares. |
| `rack.c` | Places, chains, slots on effect controls, loading. |
| `rack_text.c` | A control's text (`-6 dB`, `1/8 note`, `250 Hz`) into its value; the EffectNodes reader. |
| `rack_eq.c` | Gain, EQ-Filter, EQ, EQ-6F, PitchEQ, Amber Formants. |
| `rack_delay.c` | Delay, DirtyDelay, PatternDelay. |
| `rack_mod.c` | Amber Chorus, Chorus, Flanger, Phaser, PhaseArray, FreqShift, RingMod, RingModAnalog. |
| `rack_dirt.c` | Drive, BitCrusher, DirtyDAC, Enhancer, Filter Mod. |
| `rack_dyn.c` | Comp Chan, Comp Bus, Comp VCA, NoiseGate, EnvShaper. |
| `rack_verb.c` | FXverb, TinCanVerb. |
| `tools/rack_render.c` | A preset and a sound file through the preset's effects, for the judge and the bench. |

## How a kind is proved

On the owner's PC, the studio lab plays one effect at a time in a made-up voice (850 takes) and records the same input
dry. The judge feeds that dry take through RACK at twice the rate, comes down again through the original's own half-band filter (the one both engines use), and prints the null, lag, level, spectrum and envelope
differences against the original's take. A constant still guessed is marked `LAW` in the source. What has been measured,
kind by kind, is kept in the owner's private notes. Measured on 22 Dec: WetMix runs in a straight line from dry to wet
in most kinds, while the Delay and TinCanVerb keep both at full up to the middle (`both_full`); the Phaser (50 takes,
the original's null under -49 dB but for the highest corner and Res 95 %) is described in `rack_mod.c`; in the lab the
player's song stands at beat 1 at a take's first frame. The Delay hears only its left input unless SumInput is on (then
the two sides' mean), and its swung side sits at 0.5099 of the time up to a quarter of a second, coming back to a half by
two thirds of a second (13 note lengths, to the frame). The FXverb is now the original's own network, as the
lab's code reader wrote it down and its check numbers confirm (ours give every one to six places): a soft clip after
each gain; an early part of two 16-tap lines that hear themselves; four fixed all-passes in front that never move on in
memory and so are only a gain (why Density never spreads the click); a ring of four lines, each two all-passes and a
plain delay, damped by two RBJ shelves after lines 2 and 4; and one sine, counted up in 32-bit floats that round down
(1.49472 Hz from the song's start), swinging the eight all-passes by 2 % of their lengths, block by block. Its 58
repeatable takes null at -41.6 dB (median; it was about -1 with our own built network), levels within 0.04 dB but one
noise take that no render repeats; blocks that also end at the song's ticks, as the original's do, are worth 4.5 dB of it.

Amber Chorus is now as the code reader read it (rack-q1, statements 3 to 7): one mono line read by Lagrange's cubic, each delay through a 4.8 Hz high-pass, the year's Tone when Bright is off and a 4.5 kHz running-sum low-pass, each year with its own input gain, feedback, left shares, delay smoothing and wave (1975's a triangle through a resistor into two diodes, 1981 two sines through a cube, 1984 one straight triangle, 1985 and 1986 two sines added). Its turns count from the song's start in 32-bit numbers that round down, and up to 1984 a still wave (Speed 0) loses half a last bit a step. All 69 takes null at -71 dB or better (median -75.5; it was -13.2 with the shapes read from saw takes), and ours give the reader's check numbers to five places. The NoiseGate
opens where its key's peak reaches 0.3318 x Threshold + 0.1 dB (a third of the written scale), and its gain and its
detector both fall 54.4 dB in the written Release. The ring modulator's wave is at 0.5 and set out 0.917 s before the
song's start, 3 degrees behind; its Drive's curve is softer than tanh (u - 0.20 u^3 for small u) and flat at 1 from
u = 1.75 (three level ramps), and its triangle stands 0.771 of a turn on from its sine (judge -25 -> -35 dB); the frequency shifter moves a tone by C4 x (2^(st/12) - 1) Hz either way. Its quarter turn, read as
poles and zeros from a saw at 0 st (-81 dB), is two rows of three all-passes in z^-2, one row a frame later than the
other (a half-band pair): a true quarter turn only from about 3 kHz up and 24 degrees at C4, which is why a low
tone keeps a strong mirror line. Its wave stands an eighth of a turn in at song time 0, so at 0 st the output is half
of each row (those takes null at -84 dB). Open: the wave's speed is off by a few hundredths of a Hz at some Pitches
(+0.036 at +1 st), as if the original rounds somewhere; it costs the +-1 st takes most (-10 and -16 dB).

The Chorus is read the same way, more finely: each falling edge of the saw is a click, deconvolved by the dry
take's own edge, so every 30 ms shows four lines round 15 ms beside half the input. The four share one sine at Freq,
a quarter turn apart, swinging 0.93 ms x (Depth / 50)^3 on the song's clock, and each drifts on a straight glide to a
new goal every three turns, never under 15 ms less twice the swing. The goals fall evenly between -1 and 1 (a 30 s take
at 5 Hz shows 200 of them and the glides straight to 0.013); the short takes share their first goals but a later 30 s
render does not, so they are the original's own random numbers: the first four of each line are as the short takes
have them, later ones come from our own generator. One fit puts every line within 0.015 ms over three Freqs; the group
nulls at -37 dB (Depth 0 exact).

The Flanger, read the same way, has a line for each side. Each line's delay follows a raised cosine, Pos + (Depth /
50) x 2.52 x (1 + cos) ms, on the song's clock, through a one-pole low pass whose time is an eighth of a turn: from 0
at the song's start it takes a few turns to reach its sweep (a slow Freq takes seconds), and then runs 0.786 of the
wave's swing and 38 degrees behind it at every Freq. Into a line goes its input and what comes out of it, each
through a low cut at 42.18 Hz; a round gives back the square root of Feedback, and the input is turned down as
Feedback grows. Each side hears its own line's input one frame of 44.1 kHz late at half (the dry sound, and a second
copy of its own line) and both lines at 0.245; Mode -ve makes the rounds negative and turns the lines over. The
group nulls at -24.9 dB (it was +1.7), every level within 0.35 dB.

Drive, from its 46 takes (sines that swell and saws, each way from 0 to 50 dB): the band times the Drive through the
way's curve, then Tone, then a one-pole low cut at 4.21 Hz that takes out the curve's DC (without it the saws null 12
dB worse and the sound lingers after the note). Diode is a pair of diodes, OpAmp runs clean to rails at +-1.012,
HalfRect runs clean to the same top rail and is held at -0.1 below (a loud sound turns square), and Ota is 1.025 tanh
with a small offset (0.09) that gives it its even overtones. The group nulls at -31.5 dB (it was -14.5). BitCrusher
shares the low cut and holds at twice its Freq: at 800 Hz a sine's mirror lines stand about 1600, 3200 and 4800 Hz and
none about 800 (its group nulls at -27.3 dB, spectra within 0.6 dB; where its holds fall is not yet read). DirtyDAC,
for all its name, does not hold the sound at its Frequency: it lays it on the steps of Bits and sends it through two
Butterworth low-pass stages at Frequency x (1.5 - AntiAlias), which fit its saws within 0.003 over the whole band; only
faint mirror lines of overtones above half the Frequency are left out (its group nulls at -46 dB, was -29). The
Enhancer adds Amount (as a factor, so something even at 0 dB) times a two-pole high-pass at 2.474 x Frequency, Q
1.011, times 0.968: one shape over Frequency 1 to 9 kHz and every Amount, read from the take's own spectrum against
the dry one. Its group nulls at -38 dB (was -25; the worst take from -0.9 to -18).

Amber Formants' bands were read from the cross-spectra of its saw takes as poles and zeros: after one high-pass at
Freq1 (Q 1), each band is a resonant high-pass (bilinear) into Chamberlin's resonant low-pass read a frame late, the
two sections spread apart and damped near critically at Res 0 and meeting at the band's frequency by Res 85 (a table
of five measured Res). Every single-band take from Res 0 to 85 now nulls at -54 to -61 dB (the group's median went
from -16 to -56). Not yet: the original saturates inside (a loud sine is held near 0.78 with a little third
overtone), the four bands together do not add up as four single bands, and Notch passes a whole turn of phase per
notch; these wait on a reading of the original's code.

Comp VCA's ramps say InGain lifts only what its curve hears (a quiet sound comes out as it went in) and that it takes
less than 1 - 1 / Ratio of each dB over Threshold (0.49 at Ratio 2, 0.66 at 4, 0.75 at 10); its group nulls at -43 dB
(was -19).

Filter Mod's filter, fitted as poles on saw takes at five Pitches and five Res (-57 to -70 dB), is a Chamberlin
state-variable filter at the effect's rate (its low-pass a frame late) behind a 10 Hz low cut, tuned so that the
low-pass is a quarter turn behind at the cutoff (sharp by 0.2 % at C5 to 3.9 % at C8), its damping 1.988 - 1.965
sqrt(Res); Band is the band state unscaled. The group's median went from -25 to -45 dB. Open (asked of the code
reader): its envelope follower, which moves the cutoff in a log way and far down for quiet sound, FM, the two drives
and the limit at Res 1.

TinCanVerb's click answers, deconvolved by the dry take, give it away as Jezar's Freeverb (public domain): each side
alone, eight combs with a one-pole in each loop, then four Schroeder all-passes, Freeverb's lengths (+23 on the
right) times 6 at Size 100 and the cube of Size below it. Pinch shortens the combs; Squeeze draws the combs toward
31.75 ms and the all-passes toward 9.1 ms. All 28 takes with sound null under -63 dB.

## Tests

`test/racktest.c` (run by `sh apple/Core/test/run.sh`): every one of the 29 kinds at its defaults at 44.1, 88.2 and
96 kHz gives numbers only, the same frames in blocks of any size and after `rack_reset`, and falls quiet after silence;
then the measured laws: EQ-Filter's low-pass, the Delay's echo times to the frame and its left-only input, the NoiseGate's
opening level, the FXverb's
check numbers, the Flanger's and Chorus's taps, Drive's rails, BitCrusher's holds, DirtyDAC's low-pass, the Enhancer's high-pass, Amber Formants' band, RingMod's Drive curve, Filter Mod's low-pass, the shifter's quarter
turn and TinCanVerb's first answer to the frame. `test/solotest.c` plays RACK behind SOLO: a made-up preset's
effects read whole, Gain at -6.02 dB halving the sound, and every cut of the file read or refused. A setting past its
control's way is read as the way's end. Known: switching a place's power acts at once, and a place switched off keeps
its echoes for when it comes back. SOLO plays RACK since 22 Dec; TRIO doesn't yet. Not built into an app yet.
