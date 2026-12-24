---
card: music
read-when: scales, keys, chords, voicings, arpeggiators, rhythm generators, quantisers, generative/random melody, or "make it sound musical by default"
verified: 17 and 22 Dec 2026 (pointers by check_pointers.py; chord numbers by docs/cards/judge/voice_leading.py)
---
# Music-making machinery: ours, and the best MIT ideas to deepen it

## What we already have (do not rebuild; extend)
- Studio-style chain per track: touch -> Smart Chords -> 3-layer Euclidean arp:
  @src afterglow app/ag_play.h#L20 "Smart Chords and the arp: ROLI Studio's two note modules"
  Diatonic chord per degree, strum, add-bass, auto-invert (voice leading). How they are played: app/README.md.

## Ideas that would make it deeper (a project with an @src is MIT; where there is none, the text gives the licence or only the idea is meant)
- **Weighted scales (Marbles)**: each scale degree carries a weight; one knob sets a threshold so only the most
  important degrees remain (root+fifth -> triad -> pentatonic -> full scale). A "complexity" control for melodies
  and for which pads light up in hide mode.
  @src eurorack marbles/random/quantizer.h#L43 "struct Degree {" with @src eurorack marbles/random/quantizer.h#L45 "uint8_t weight;"
  and the thresholding @src eurorack marbles/random/quantizer.cc#L76 "if (scale.degree[i].weight >= thresholds_[t]) {"
- **Voicings with purposeful detune**: plaits' chord table stores 4-note voicings as semitone floats, with the octave
  and fifth "chords" slightly detuned (0.01) so unisons beat: @src eurorack plaits/dsp/chords/chord_bank.cc#L47 "// Minor 7th"
- **Arp in the voice**: @src eurorack plaits/dsp/engine2/arpeggiator.h#L44 "class Arpeggiator"
  Synth One's arp is deliberately small (Up, UpDown, Down): @src AudioKitSynthOne AudioKitSynthOne/DSP/Sequencer/S1ArpModes.hpp#L10 "Up = 0,"
  Ours (Euclidean layers) is already richer; the lesson is the default: few modes, good ones.
- **Rhythm/tempo maths**: chowdsp_rhythm is BSD (note lengths, tempo sync) in chowdsp_utils/modules/music/.
- **Drum maps (Grids)**: the X/Y "map of drum patterns" is loved, but grids is AVR code = GPL: describe the idea, write
  our own pattern table, never copy the table.
- **Tuning**: Surge's tuning-library (MTS-ESP, .scl/.kbm) is a submodule of surge (MIT per its own repo, not checked
  here: check the licence file before use).

- **Four-part voice leading (the idea of KordsKontrol, a Lightpad program by another ROLI owner; the idea only).**
  Ours takes the nearest inversion by total distance: @src afterglow app/ag_mods.h#L153 "static void voice_lead(int t, int *v, int m)"
  That one adds what a harmony teacher marks. A fourth voice doubles the root, a perfect fifth, or a minor third. The bass
  sits 3 to 12 semitones under the rest, and neighbours above it at most 12 apart. Every spacing is then ranked: worst,
  two voices moving in parallel fifths or octaves; then voices crossing where another just was; then arriving on a fifth
  or octave from the same direction; then a leap over 8 semitones. Least total motion only breaks ties.
  Measured (`python3 docs/cards/judge/voice_leading.py`, 4000 random changes in C major):
  | rule | changes with a parallel fifth or octave | semitones a voice | notes used |
  |---|---|---|---|
  | root position | 73.1 % | 4.57 | 60..77 |
  | ours, 3 notes | 23.6 % | 1.59 | 59..79 |
  | ranked rules, 4 parts | 0.0 % | 2.51 | 48..98 |
  Its fault is the last column: nothing holds it in its register, so it climbs. Take the ranking, keep our
  nine-semitone leash. Here: a VOICES 4 choice beside AUTO INVERT in ag_mods.h; pop and house want the parallels, so
  it is a choice and not the new default. (Built: VOICES FOUR, invert = 2.)
- **Chords that slide into the next chord (built: SLIDE, 0..100, in ag_mods.h).** Old and new chord are paired low to high; each new
  note starts at its partner and eases home on a half sine, in a time that comes from how softly you play and how long since the last chord.
  The pairs are those of least total motion that never cross, and where the new chord has more notes two of them part from one old note.
  The time is held under 0.8 of the gap to the chord before, so a chord is there before the next at the pace played. And the slide is
  not a bend: the engine starts the new note ON the old voice (ag_note_on_from: its oscillators, filter and level go on, a pitch offset
  of its own eases out), because the bend is the finger's and a finger that glides would fight it. A sampled sound cannot go on, so the
  old one fades under the new.
- **A different ornament for each voice of a chord** (the idea of MPE For All, a Live device; the idea only): bends, a scoop, vibrato, trills, grace slides, each voice its own. Not built. The top voice alone
  with a slow narrow vibrato while the others stand still is the cheap, musical half of it; SLIDE already gives each voice a pitch offset of its own.

## Musical defaults that tests can hold (proposed checks)
- Every chord a Smart Chords key produces is in the key (unit test over 12 keys x all scales).
- Auto-invert keeps the top-voice movement <= 4 semitones between successive diatonic chords (measure).
- The arp's output lands on the grid within one quantum at any host tempo 40-240 BPM (golden test).
