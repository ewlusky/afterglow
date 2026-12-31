# Larynx

**A wordless singing voice.** Every note is a throat: a glottal pulse with breath in it, sung
through a mouth of five resonances that moves between vowels — a hum, a wail, a whisper, a growl,
one singer or a small choir. Nothing else in Atelier puts vowels under your fingers.

## What the fingers do

- **Strike** decides how the note begins. A soft strike is a hum: it swells in on the attack
  curve, the mouth nearly shut, little closure buzz. A hard strike is a consonant: a short burst
  of noise through the mouth, a fast open, and more of the glottal edge.
- **Press** is how hard it sings. The mouth opens (the first resonance and its weight rise), the
  voice brightens (the source tilt opens and the high resonances ring), the vibrato deepens, and
  at the top a gentle saturation makes it a little rough.
- **Slide** moves the mouth: ±1 of slide is about three and a half of the eight vowel places
  along the loop, on top of where the Vowel knob stands.
- **Bend** glides the pitch, in about 10 ms, so a finger's glissando is smooth and in tune.
- **Lift** decides how it ends. Lifted hard, the release shortens; let go gently, it fades on the
  Release knob's time. Either way the last of the tail is shut off quickly, so a note always ends.

## How the sound is made

Source-filter synthesis, one throat per note (up to three per note when the Choir knob is up):

1. **The glottal source.** A phase per throat runs at `440 * 2^((key + bend - 69) / 12)` (clamped
   under 10 kHz), with per-period jitter (`±1.8% * Rough`), a ~5 Hz vibrato whose depth comes from
   the Vibrato knob and press, and a −10 / +7 cent pair of extra throats for the choir. The phase
   drives a piecewise-smooth flow pulse: smoothstep rise over the first 70% of the open phase,
   hold, then a squared fall over its last 12% — the sharp shut is what carries the buzz, and
   because the pulse is C¹ everywhere it adds no foldover of its own. Rough also weakens every
   other pulse (vocal fry) and trembles the note at 26 Hz (growl).
2. **Breath and consonants.** Seeded noise (xorshift, seeded per note from a constant and the
   note count, so the same events give the same sound) is added to the source before the mouth:
   as breath, and as a decaying burst (`strike²`) that makes a hard strike begin like a "k".
3. **The tilt.** `s = src - lowpass(src)` with a walked one-pole: partial differentiation, so the
   spectrum falls about 6 dB/octave above the cutoff, which press opens from about 360 Hz to
   about 1.5 kHz. This also removes every DC.
4. **The mouth.** Five band-pass biquads in parallel (RBJ, constant 0 dB peak gain, so they
   cannot feed back or howl), one per formant, summed with weights. F1–F3 come from the vowel
   loop; F4, F5 sit at 3250/3850 Hz and are pushed up and rung harder by the Metal knob. A high
   note lifts F1 toward its pitch (`F1 = max(F1, f0 * 1.15)`), as a soprano does, so the top of
   the keyboard keeps its body and its fundamental.
5. **The vowel loop.** Eight stations — AH AE EH EE ER OO OH AW — with formant frequencies and
   weights from the classic phonetic measurements (Peterson & Barney style averages). The Vowel
   knob and slide pick a place on the loop; the two nearest stations are crossed over with a
   smoothstep, and the frequencies walk there over ~20 ms, coefficients rebuilt once per 32
   frames. The ends of the knob meet (0 and 1 are the same AH), and the walk takes the short way
   round, so a steered finger can sweep the whole travel with something to hear at every point.
6. **The end.** Envelope per note (attack scaled by strike, release scaled by lift, a fast last
   breath below 0.004 so nothing rings past 30 s), a cubic soften at high press (clamped, so it
   can only soften, never invert the wave), `AGM_QUIET` fades in ~3 ms and then empties every
   resonator, so the copy is truly silent.

One hard note peaks near 0.1; eight together stay under 1.0. Cost per note per sample is about
130 flops at full choir (three sources, five biquads), a few dozen for one throat, which suits a
tablet with eight notes held; `loadQ8` is a hand-counted guess.

## Where it comes from

- This folder began as `kit/new.py`'s copy of `atelier.syn.example` (MIT, Copyright (c) 2026
  Evan (ewlusky)). What is left of it: the shape of the file — the voice array with its stealing,
  the once-per-32-frames walk to a target (`walkf`), the envelope lerped across the block, the
  render loop and the `say` skeleton, the Loudness control output. All of the sound above is new.
- The vowel formant numbers are the well-known published averages of speech acoustics
  (Peterson & Barney style tables): numbers from the scientific literature, no code.
- The biquad is the standard RBJ "cookbook" band-pass, written out myself. The glottal pulse is
  my own piecewise polynomial in the shape published glottal-flow models describe (LF, Klatt):
  ideas, no code. The soprano F1-lift and the fry/growl roughness are likewise described in the
  literature and written from scratch.
- No recordings, no waves from elsewhere, no other maker's code or names. The art is my own
  drawing. Chance is seeded per note and never from outside.

## What it looks like

A dark singing mask. The mouth in the middle is drawn by the module: an amber lens (`mirror`
curve on the first 64 `view` numbers) that opens with the loudness and the press, and morphs
between a wide grin and a small round O as the vowel moves from spread to rounded — the mouth can
be seen to move. Under the face, thirty-two bars show the five resonances as a voice print. On
the right a vowel wheel: the Vowel knob sweeps an arc past eight small mouth-glyphs (AH to AW and
round), with the Throat dial below it. Colours are oxblood and cream, serif letters.

## What is unfinished

The check has now read this folder once — on the kit's side, not mine — and refused it over one
port: a control output whose name ("Mouth: vowel place") was longer than the sixteen characters
a knob's name may have. It is "Mouth place" now. That refusal stopped the check before it ever
compiled the code, so nothing here has ever been run: no compiler, no sound, no wav, no
`kit/face.py` page, and no ears. Re-reading since then found and fixed one thing the check would
have caught loudly: the formant biquads' signs were flipped against the cookbook, which made every
resonance unstable — the voice would have howled and blown up in a few samples.

The numbers I could not measure, and how I guessed them, stand in NOTES.md and report.md: the
exact loudness of one hard note and of eight, whether the widest vibrato trips the tuning
warning, whether Focus at its top whistles with high Metal, and the real load. If the check's
numbers come back, the first places to touch are `G0` (level), the vibrato depth factor (tuning
warning) and the Q cap in `bq` (whistle risk).
