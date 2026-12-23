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
player's song started with the effect, half a second and one frame (of 88.2 kHz) before a take's first frame, so the
judge plays the rack that much silence first and starts its song with it (the code reader's rack-q4 and q5: Comp
Chan's control voltage settles in that silence, PhaseArray's waves start there, and the counters that had seemed to
start a frame before the song start with it). The Delay hears only its left input unless SumInput is on (then
the two sides' mean), and its swung side sits at 0.5099 of the time up to a quarter of a second, coming back to a half by
two thirds of a second (13 note lengths, to the frame); its rounds come round a frame later than its first echo (its
group nulls at -55.9 dB, was -46.0; long notes still fall 2 to 6 frames early, not yet understood). EQ, EQ-6F and
PitchEQ, fitted as poles on their saw takes (-95 to -121 dB): their shelves are of the first order, tuned at Freq with
the corners either side by the square root of the gain; EQ-6F's cuts are cookbook sections at Q 0.7, one or two; and
one law takes the file's Q to the cookbook's for every bell, Q (0.69643 + 0.02624 Q^-1.8397), with EQ's L and H bells
at 1.7631. EQ-6F nulls at -70.3 dB (was -58.9, worst -49 from -8), EQ at -65.7 (was -47.1), PitchEQ at -64.4. Open:
the bells above a few kHz (-38 to -52), and EQ-Filter's 18 dB high-pass, which no plain form fits. The FXverb is now the original's own network, as the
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
song's start; it counts in 32-bit numbers that round down, as the FXverb's sine does, which runs it 1.6 to 2.9 mHz
slow by an amount that goes by the bits of its step (measured at five pitches; the group nulls at -72.1 dB, was -35.0); its Drive's curve is softer than tanh (u - 0.20 u^3 for small u) and flat at 1 from
u = 1.75 (three level ramps), and its triangle stands 0.771 of a turn on from its sine (judge -25 -> -35 dB); the frequency shifter moves a tone by C4 x (2^(st/12) - 1) Hz either way. Its quarter turn, read as
poles and zeros from a saw at 0 st (-81 dB), is two rows of three all-passes in z^-2, one row a frame later than the
other (a half-band pair): a true quarter turn only from about 3 kHz up and 24 degrees at C4, which is why a low
tone keeps a strong mirror line. Its wave stands an eighth of a turn in at song time 0, so at 0 st the output is half
of each row (those takes null at -84 dB). Open: the wave's speed is off by a few hundredths of a Hz at some Pitches
(+0.036 at +1 st), as if the original rounds somewhere; it costs the +-1 st takes most (-10 and -16 dB).

The Chorus is as the code reader read it (rack-q1, statements 16 and 17), which is the law the saw edges had shown:
one mono line read by Lagrange's cubic at four delays round 15 ms, a quarter turn apart on one sine at Freq on the
song's clock, swinging 15 ms x Depth^3 behind a 1 Hz one-pole, and each line's centre gliding straight to a new goal
every three turns. The goals are the original's own random counter (two starts had gone before the lab's takes, so
their stream begins at its 16th number, which is why a later 30 s render had other goals). Two sums of the lines go
left and right as Spread says, each beside half its own side. Its sines null at -84 to -97 dB, the clicks at -59 to
-70 and the saws at -56 to -60 (median -86.6; it was -37.2), and ours give the reader's check numbers to five places.

The Flanger is as the code reader read it (rack-q6, statements 1 to 3); our own saw-edge measurements had found its
shape. Each side's delay goes a share 8 Freq / rate of the way a frame to a raised cosine, Pos + Depth x 10 ms x (0.5 +
0.5 cos), whose turn counts from the effect's making, all in 32-bit numbers that round down (which holds the delay a
few frames short at a slow Freq) and drop to the next smaller 32-bit number every second block; it is read two
frames further back, with Lagrange's cubic. Into the line goes knee(g x what came out + k x the input) less its own 40 Hz low pass, g and
k the original's quick roots of Feedback and of 1 - 0.95 sqrt(Feedback); each side hears both lines and its own
line's input two frames late. The group nulls at -68.6 dB (it was -26.5), every take but one under -60.

Drive and BitCrusher are as the code reader read them (rack-q1, statements 8 to 11). Both take a band between two
one-pole filters (LPFreq, then HPFreq fed by it), put it through their rough part, a one-pole Tone, mix it with the
rest of the input by Dirty and Clean and end in a one-pole low cut (2.5 Hz; 2 Hz for BitCrusher). Drive's sound is
0.98387 of the recordings' unit inside; OpAmp runs straight to a soft knee at 0.995, HalfRect the same above and a
knee down to -0.0995 below, Ota is tanh with an offset of 0.09 for its even overtones, and Diode is two diodes in a
loop found by at most five Newton steps (the steps that stop short of the bend are part of its sound). Its group nulls
at -75.5 dB (median; it was -31.5). BitCrusher lays knee(Drive x band) on 2^Bits steps and holds it on one counter
for both sides that adds twice Freq (by the original's own cubic for 2^x) a frame and rounds down, from the song's
start (1 / 88200 rounded down first, then the product, so 5.308 kHz holds where it should): median -70.7 (was -27.3);
Bits 4 to 8 stay near -50. DirtyDAC (statements 12 and 13)
holds nothing: two Butterworth low-passes at Frequency x (1.5 - AntiAlias), then its high part (three high-passes at
0.7 x Frequency) times a triangle turning at Frequency is added back (the faint mirror lines), and Bits lays a smooth
quarter-step wave and a hiss that follows the level, drawn from the original's random counter, over the sound, in
the inner unit. Its triangle's step glides from 0.0001 a 64th of what is left every 64 frames, in 32-bit numbers
rounding down, and so stops 1.3e-7 of a turn short for good: median -93.0 dB (was -77.1, -46 before the reader). The Enhancer (statements 14 and 15) high-passes at Frequency, folds the part that
stands above k times its own 88.2 Hz level (k = 12, -4, -20, -36 for the four Modes), high-passes again and adds
0.98872 x Amount of that: its ramps null at -60 to -89 dB, its saws only at -24 to -46 (the original's top over 22
kHz, which the recordings do not have; statement 2).

RingModAnalog, EnvShaper and DirtyDelay are as the code reader read them (rack-q6, statements 4 to 11). The ring is
Parker's four diodes as two half parabolas around a carrier of (Drive^3 + 0.025) / 2, its own leak taken away, its
wave a hair under C4 counting in 32 bits from the effect's making, Tone a high shelf at three times the wave's pitch
with a make-up gain: -69.6 dB (it was +3.2; the bright Tone +100 saw stays at -32, the saw's missing top). EnvShaper
is four followers of the left input, two quick and two slow, and a cubed gain from how far each pair is apart: -84.6
(it was -24.3). DirtyDelay (with rack-q7) is a plain line at the effect's rate with DirtyDAC's dirt (its triangle
starting over at every block of 64 frames) in the loop and on each side's tap, and a swing that drops a last bit every
second block for good, so its echoes creep earlier (about 2 frames a second, up to 18): -77.1 (it was -11.0), every
take under -60. Those blocks are cut by the song's ticks and by the host's buffers; the lab asked for its silent lead-in
and its take in two calls, which counts the buffers anew, and `rack_host_buffers` lets the judge say so.

Amber Formants is as the code reader read it (rack-q3): eight small sections of Chamberlin's filter, each saturating
in both its sums (a soft cubic, flat at 3) and in its damping (Drive's Diode curve, so a loud band damps its own
ringing), each hearing the one before it a frame late. A high-pass at Freq1 feeds bands 1 to 3, two band-pass sections
each, and band 4, one section fed the high-pass's high turned over; Notch is eight notch sections in a row, two at each
Freq. Res sets the damping (2 - 2.04 Res) and the bands' gain (2 (1 - 2/3 Res)^2). The group nulls at -72.1 dB (median;
it was -56.3 with our pole fits, -16 before), the loudest takes at -50 to -60, and ours give the reader's check
numbers to the seventh place.

PatternDelay's taps, read from a click's first echo against the click: each is Chamberlin's filter times 0.5, its
Blend running unfiltered, low-pass, band-pass, high-pass and at 100 % the input less the band; its damping 2.104 (1 -
Res^0.808), its tuning a little higher as Res rises. The taps hear the left input only, and Pan is a straight line
with twice the level on one side at its ends. Its repeat's filters are RBJ high- and low-passes at Q 0.7, a frame
later than its steps. The group nulls at -64.2 dB (median; it was -28.8 before the repeat was rewired), the worst
take -28.8 (StepLength 1/32).

Comp Chan and Comp Bus are now as the code reader read them (rack-q4): circuits, solved frame by frame. Comp Chan
is a field-effect transistor pulling the sound down behind a resistor (each frame solved by Newton), its gate a control
voltage that the amplified output charges through a diode on each side onto one capacitor, against a resistor back to
a rest that Q and Ratio's network set; Asym is not read by the original at all, and the original's 32-bit rounding
lets the voltage slide, which a stand-in of one number per Ratio follows. Comp Bus hears its sound after a 2.34 Hz
low cut and already turned down by its own gain, takes it through the reader's ratio law (one shape for Ratio 2, 4
and 10, AnalogLimit a floor at -16 V) to a voltage that two diodes and a shared Attack resistor pull a capacitor to
(Auto: two capacitors in a row), 7.46 dB a volt. Both give the reader's check numbers; Comp Chan's group nulls at
-50.9 dB (was -20.6), Comp Bus's at -74.3 (was -29.6). Comp VCA's ramps say InGain lifts only what its curve hears (a quiet sound comes out as it went in) and that it takes
less than 1 - 1 / Ratio of each dB over Threshold (0.49 at Ratio 2, 0.66 at 4, 0.75 at 10); its group nulls at -43 dB
(was -19).

Filter Mod is as the code reader read it (rack-q5): one section of Amber Formants (a Chamberlin filter that
saturates in both sums and Diode-damps), its cutoff from the original's pow2 and its damping from the original's quick
square root (a true root leaves Res 1 at -14 dB), the input itself pushing the cutoff in Hz (FM), a 10 Hz low cut
last; its follower a small circuit, two diodes charging a capacitor and a smoothing 3.85 times Attack behind it, the
cutoff following the log2 of that, so that silence pulls it down 10 x EnvDepth octaves. The group nulls at -78.9 dB
(was -45). PhaseArray (rack-q5) is four of the original's quick sines, each pushed by one side's input, at places from
Pitch by Mode and Spread, shared out by Stack (over the quick root of Stack) and Width, all as loud as a follower with
fixed times (its Attack, Release and DepthComp reach nothing); the waves start at 0 when the effect is made and count
in 32-bit numbers that round down, their steps worked out the same way with a true power of two. 15 of 16 takes null
at -68 dB or better (median -70.0; it was +2.8).

TinCanVerb's click answers, deconvolved by the dry take, give it away as Jezar's Freeverb (public domain): each side
alone, eight combs with a one-pole in each loop, then four Schroeder all-passes, Freeverb's lengths (+23 on the
right) times 6 at Size 100 and the cube of Size below it. Pinch shortens the combs; Squeeze draws the combs toward
31.75 ms and the all-passes toward 9.1 ms. All 28 takes with sound null under -63 dB.

## Tests

`test/racktest.c` (run by `sh apple/Core/test/run.sh`): every one of the 29 kinds at its defaults at 44.1, 88.2 and
96 kHz gives numbers only, the same frames in blocks of any size and after `rack_reset`, and falls quiet after silence;
then the measured laws: EQ-Filter's low-pass, the Delay's echo times to the frame and its left-only input, the NoiseGate's
opening level, the FXverb's
check numbers, the code reader's check numbers for Amber Chorus, Drive and the Enhancer's four Modes, Chorus's taps, Drive's rails, BitCrusher's holds, DirtyDAC's low-pass, the Enhancer's lift in Modes I and II, the reader's check numbers for Amber Formants, RingMod's Drive curve, the reader's check numbers for Filter Mod,
PhaseArray, Comp Chan, Comp Bus, the Flanger, RingModAnalog, EnvShaper and DirtyDelay, the shifter's quarter
turn and TinCanVerb's first answer to the frame. `test/solotest.c` plays RACK behind SOLO: a made-up preset's
effects read whole, Gain at -6.02 dB halving the sound, and every cut of the file read or refused. A setting past its
control's way is read as the way's end. Known: switching a place's power acts at once, and a place switched off keeps
its echoes for when it comes back. SOLO plays RACK since 22 Dec; TRIO doesn't yet. Not built into an app yet.
