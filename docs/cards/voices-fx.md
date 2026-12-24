---
card: voices-fx
read-when: adding a new sound engine (FM, drums, physical model, chords) or an effect (reverb, chorus, delay, gate) to AFTERGLOW/ATELIER; looking for code we may copy
verified: 17, 22 and 23 Dec 2026 (pointers by check_pointers.py; licence lines read in each file header)
---
# Instrument and effect recipes we may copy: Mutable Instruments (MIT)

Why this card first: of the twenty large open projects looked at, eurorack's STM32 projects are the only large body of finished, musical,
CPU-frugal DSP that is MIT, so it can go into afterglow (MIT) and the App Store builds with credit. Same author wrote
stmlib. They run at 48 kHz, our native rate: @src eurorack plaits/dsp/dsp.h#L36 "static const float kSampleRate = 48000.0f;"
Licence split: @src eurorack README.md#L38 "Code (STM32F projects): MIT license." but
@src eurorack README.md#L36 "Code (AVR projects): GPL3.0." (grids, the famous drum-map sequencer, is AVR: GPL, ideas only).
Each file says MIT in its header; check the header, not the folder.

## Engines worth porting (plaits: 22 *_engine.h files in plaits/dsp/engine and engine2)
- **DX7-compatible 6-op FM** that loads real DX7 voices: @src eurorack plaits/dsp/engine2/six_op_engine.h#L87 "class SixOpEngine"
  Patch unpacking from the 128-byte packed voice of a 32-voice bulk dump:
  @src eurorack plaits/dsp/fm/patch.h#L43 "The layout conveniently matches the 156 bytes SysEx format."
  @src eurorack plaits/dsp/fm/patch.h#L127 "algorithm = data[110] & 0x1f;"
  @src eurorack plaits/dsp/fm/patch.h#L142 "name[i] = data[118 + i] & 0x7f;"
  A script checked 20 real banks against this layout: all 20 pass (header, checksum, names). So "load any DX7 bank" is a real feature,
  not a guess.
  How the chip itself does it, when a voice must match a real one: the envelope is exponential down and nearly linear up, and an attack
  starts by jumping 40 dB. @src music-synthesizer-for-android app/src/main/jni/env.cc#L37 "jumptarget = 1716"
  A sine of six powers whose error stays in the low harmonics: @src music-synthesizer-for-android wiki/SinePoly.wiki#L31 "1.2333439964934032"
- **Drums**: @src eurorack plaits/dsp/drums/analog_bass_drum.h#L44 "class AnalogBassDrum" , synthetic kick/snare,
  @src eurorack plaits/dsp/drums/hi_hat.h#L168 "class HiHat" (808-style metallic square bank). Drop-in for ATELIER DRUMS'
  synthesized kits, no samples needed (keeps ROLI audio out by construction).
- **Modal / string physical models**: @src eurorack plaits/dsp/physical_modelling/modal_voice.h#L40 "class ModalVoice" and
  rings' resonator @src eurorack rings/dsp/resonator.h#L44 "class Resonator" . Mallets, bells, plucked strings that
  respond to strike (excitation level) and press (damping) per note: a natural 5D (MPE) instrument.
- **Low-pass gate** (vactrol-style pluck): @src eurorack plaits/dsp/fx/low_pass_gate.h#L40 "class LowPassGate {"
- **Chords**: 4-note voicings as semitone offsets, with a deliberately detuned "octave" and "fifth":
  @src eurorack plaits/dsp/chords/chord_bank.cc#L47 "// Minor 7th"
- **Arpeggiator** (plaits 1.2): @src eurorack plaits/dsp/engine2/arpeggiator.h#L44 "class Arpeggiator"

## Effects
- **Reverb**: Griesinger/Dattorro plate, 4 input allpasses then a loop of 2 x (2 AP + delay), LFO-modulated:
  @src eurorack rings/dsp/fx/reverb.h#L52 "This is the Griesinger topology described in the Dattorro paper"
  Memory is 16-bit (uint16 buffer, 32768 words) to fit the STM32; native can store float and double the lengths.
  Delay lengths in the Reserve<> list are prime-ish sample counts at 48 kHz: reuse as-is at 48 kHz, scale by sr/48000.
- **Our room is thin at the start; measured 22 Dec 2026** (docs/cards/judge/room.c gives the engine one click, room.py counts how dense
  the answer is: 1 is as smooth as noise, near 0 is separate echoes, heard as grain on drums):
  | 48 kHz | RT60 | 10 ms | 20 ms | 40 ms | 80 ms | 160 ms | 0.9 first at |
  |---|---|---|---|---|---|---|---|
  | our room, SPACE in the middle | 1.49 s | 0.13 | 0.18 | 0.33 | 0.64 | 1.02 | 148 ms |
  | our dense room (the switch, below) | 1.51 s | 0.84 | 1.06 | 0.87 | 0.96 | 1.03 | 12 ms |
  | Signalsmith's recipe, 50 ms, 8 channels | 1.24 s | 1.07 | 0.89 | 1.06 | 1.01 | 0.99 | 8 ms |
  | noise that dies away | 1.30 s | 1.02 | 1.04 | 1.00 | 0.97 | 1.02 | 0 ms |
  The tail is built alike (8 delays, Householder): @src afterglow app/ag_engine.c#L1636 "(rv_lp[a] - sum) * g + inx"
  What we lack is what comes before it. Ours feeds one signal, through two short allpasses, into all eight delays. The recipe
  sends eight channels through four steps, each: delays spread over a range that halves, some signs flipped, a Hadamard mix.
  @src signalsmith-reverb reverb-example-code.h#L146 "Hadamard<double, channels>::inPlace"
  @src signalsmith-reverb reverb-example-code.h#L104 "Householder<double, channels>::inPlace"
  **Built 22 Dec 2026 as a switch** (afterglow PR 51, merged: `GS_ROOM_DENSE`, native builds only, off until set; the apps have a switch, "Smoother room"):
  Targets set before measuring, all met at SPACE 0.2, 0.5 and 1.0: dense within 20 ms, RT60 within 5 %, level within 1 dB, first
  sound at most 5 ms later, off = bit-identical. afterglow `bench/roomtest.c` holds them. What the measure taught: "0.9 first at"
  alone is too kind. With a first step of 8, 12, 20 or 28 ms the answer was dense at once and thin again between 20 and 50 ms (lowest
  0.60 to 0.80; a guess at why: the gap between the diffuser's burst and the lines' second pass); 16 ms stays at 0.82 or more. Judge a diffuser by its lowest density to
  200 ms too. Costs 64 KB a copy of the engine. Not yet judged by ear, and a measure is not a listener.
  Found on the way: at 96 kHz the room's lines do not fit AG_ROOM_N and the room is half as long (RT60 0.74 s for 1.49 s).
  Even at 48 kHz they are fitted (by 0.968), so a bigger AG_ROOM_N alone would move every golden: a fix has to keep that
  factor. The echo's line (AG_ECHO_N) is fitted the same way, by halving its time [read in the code, not measured]. The
  app asks the phone for 48 kHz, so this waits for a host or an interface that runs faster.
- **A room written from nothing, and what its sixteen marks taught** (23 Dec 2026, afterglow `apple/Core/synth/synth_fx.c`, our own MIT code,
  marks in `test/fxtest.c`): four spreading steps, sixteen lines, Hadamard. 1.4 % off its decay in rooms of 6 to 50 m, density 0.88 or
  more from 25 ms on, with a chorus and a delay about 2 % of a cloud core, no C library's maths. Learned:
  a great room answers, falls silent and answers again unless its shortest line stays under 18 ms;
  a small one (12 m) rings by 5 dB over noise with nothing moving: turn PAIRS of lines into each other slowly, faster the smaller the
  room. That takes the ringing to 3 dB and, unlike lines that change their length, puts a held tone out of tune by 0.2 cent only;
  make it as loud as the sound at its INPUT: at the output, another size makes what still rings jump;
  what is random must also be cut at random: only two synths fed the same thousands of random events, one rendered in crumbs, showed
  that a filter's rest was forgotten at the end of a buffer instead of at its own frame.
- **Very big, slow spaces** (MIT): twelve delays in three blocks of four crossed left to right, the pitch wobble on the INPUT and not in
  the tail, run at a fraction of the rate. @src airwindows plugins/LinuxVST/src/Galactic3/Galactic3Proc.cpp#L32 "delayI = 3407.0*size"
- **A last clipper that is a wire until it clips** (MIT): only the samples entering and leaving a clip are bent, by one 44.1 kHz sample.
  @src airwindows plugins/LinuxVST/src/ClipOnly2/ClipOnly2Proc.cpp#L41 "wasPosClipL == true"
  Ours bends everything a little all the time (f_tanh at 1.1), part of its sound; for a clean master option.
- **Ensemble / chorus** (string-machine shimmer): @src eurorack plaits/dsp/fx/ensemble.h#L42 "class Ensemble"
- clouds adds a granular processor, pitch shifter and diffuser (clouds/dsp/fx/).
- Our FX pad already rebuilds Studio's 14 Fused effects (afterglow app/ag_fx_dsp.h).
  Use these MIT pieces to raise quality there (e.g. the reverb tail), measured A/B with docs/cards/judge, not by ear alone.

- DaisySP (read 22 Dec 2026) is mostly these same plaits models rewritten to run sample by sample: start from eurorack.
- Parameter crossfade at equal energy without a sine: @src signalsmith-dsp mix.h#L207 "cheapEnergyCrossfade"

## How to port (rules)
1. Copy the file with its MIT header intact, into afterglow under a third_party-style path, and add the credit line
   to the README. C++ -> our freestanding C: no libc, no new/virtual; float only on the FM-1 path.
2. Write a bench test first that renders a fixed note and stores RMS/peak/DC/NaN (bench/ pattern in afterglow).
3. Keep engine.wasm and the FM-1 package unchanged unless the PR says they move (afterglow CLAUDE.md).
4. Never port from grids, surge, vital, sst-*, chowdsp GPL modules or anything AVR: describe, then write our own.
