---
card: voice-manager
read-when: an engine gets or changes its rules for which note gives way when more are asked for than there are voices, how that note ends, what a sound with one voice does (legato, struck again, which held key it goes back to), a key struck again, or the pedal; before touching voice_alloc, voice_start or the one-voice branch of ag_note_on in app/ag_engine.c; when SOLO, TRIO or TROPIC gets its mono, legato and stealing rules
verified: 23 Dec 2026. sst-voicemanager's four headers read whole at its pin (2,450 lines), of its 22 test files the ones cited; read, not built or run. Vital: voice_handler.cpp read whole, envelope.cpp where a voice is ended. Pointers by check_pointers.py. Our numbers are the output of afterglow bench/stealtest.c on its main once pull request 76 was in (not at this library's afterglow pin), pasted. Nobody has heard any of it. Not read: FluidSynth, Surge XT's own engine, anything on how loud a click must be to be heard.
---
# Which note gives way and how it ends: two voice managers held against our engine

sst-voicemanager is the Surge team's (MIT: may be taken from, with credit). Vital is GPL: what it does, in our words;
its pointers are there so a claim can be checked, never so a line can be taken.

## What a voice manager decides
1. **Two numbers, not one: the voices there are, and the notes that may sound.** sst keeps a pool of voices and a
   limit below it; a voice told to end still counts as used until the synth says it is gone, so for a moment more
   sound than the limit says. Vital makes 33 voices where 32 may be asked for; a new note takes a free voice even
   when as many sound as may, and what is over is ended at the next block.
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1007 "Cfg::maxVoiceCount - details.totalUsedVoices + pendingEnd"
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L997 "voices already ending in this group still count as used until they call back"
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1014 "Raw free can go negative under delayed termination"
   @src vital src/common/synth_constants.h#L34 "kMaxPolyphony = 33"
   @src vital src/synthesis/framework/voice_handler.cpp#L509 "voice_override_ == kKill && !legato_"
   @src vital src/synthesis/framework/voice_handler.cpp#L288 "setPolyphony(utils::iclamp(polyphony, 1, kMaxActivePolyphony));"
2. **The note that gives way is told to end. Nothing is started in its place.** sst calls the synth's own ending,
   and its tests hold a synth that takes its time over it: ten notes on a limit of four leave ten voices sounding,
   six of them marked to end. Vital's envelope runs down from where it stands in a twentieth of a second.
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1049 "responder.terminateVoice(stealVoice.activeVoiceCookie);"
   @src sst-voicemanager tests/stealing_groups.cpp#L117 "Delayed Termination"
   @src sst-voicemanager tests/stealing_groups.cpp#L134 "v.slatedForTerminate; }) == 6"
   @src vital src/synthesis/framework/common.h#L67 "kVoiceKillTime = 0.05f"
   @src vital src/synthesis/modulators/envelope.cpp#L91 "kill_value = start_value_ * (poly_float(1.0f) - attack_value)"
3. **Who gives way.** In both, a note already let go goes before any that is held, whatever else is set. Among the
   held, sst takes the oldest, the highest key or the lowest, as its group is set, and counts a note the pedal holds
   as held. Vital takes a pedal-held note before a finger-held one. A voice already ending is not asked twice.
   @src sst-voicemanager tests/stealing_priorities.cpp#L147 "Stealing Prefers Releasing Voices Before Gated"
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L354 "if (v.gated || v.gatedDueToSustain)"
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L425 "if (oldestNonGated >= 0)"
   @src sst-voicemanager include/sst/voicemanager/voicemanager.h#L203 "enum struct StealingPriorityMode"
   @src vital src/synthesis/framework/voice_handler.cpp#L519 "grabVoiceOfType(Voice::kSustained)"
   @src vital src/synthesis/framework/voice_handler.cpp#L578 "if (voice->state().event == kVoiceKill)"
4. **Voices started by one key end together** (layers, unison): they carry the number of the event that made them.
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1054 "This code makes sure if voices were launched from the same"
   @src sst-voicemanager tests/hierarchical_groups.cpp#L200 "multi-voice note stolen as a unit under a tight parent"
5. **Limits in groups, and groups in a tree.** Each group has its limit and a parent caps its children. The one that
   gives way is looked for in the deepest group that is full.
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1004 "The steal scope is the deepest full level"
6. **A limit lowered while notes sound ends the excess at once**, in both.
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1789 "Lowering the limit below the group's current active count steals the excess now"
   @src vital src/synthesis/framework/voice_handler.cpp#L774 "getVoiceToKill(polyphony)"
7. **A key struck again while its note still sounds** has three answers, set per group: another voice beside it;
   the same voice struck again in its place with what it had come to (a piano under its pedal); or its voices ended
   and fresh ones started.
   @src sst-voicemanager include/sst/voicemanager/voicemanager.h#L157 "retrigger a releasing or sustained voice in place, keeping its state"
8. **A sound with one voice is a list of features, not one switch.** A new key starts a new voice (retrigger), or
   moves the sounding one (legato), or moves it only while a key or the pedal still holds it (auto legato). When the
   sounding key is let go the voice goes back to the latest, the highest or the lowest key still held, keys under a
   finger before keys under the pedal. And which key wins while several are held is again latest, highest or lowest.
   @src sst-voicemanager include/sst/voicemanager/voicemanager.h#L181 "enum struct MonoPlayModeFeatures"
   @src sst-voicemanager include/sst/voicemanager/voicemanager.h#L217 "enum struct MonoPriorityMode"
   @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L574 "findBestKey(false);"
9. **Struck again while its last note rings out.** In retrigger the voice ringing out is ended and a new one
   starts. In legato the same voice goes on and none is made. Either way nothing is cut off, so long as the synth
   lets an ended voice fade (item 2).
   @src sst-voicemanager tests/mono_playback.cpp#L530 "Mono terminates a non-gated release voice"
   @src sst-voicemanager tests/legato_playback.cpp#L327 "Legato Mono Mode - Retrigger during Release"
10. **The new voice of a one-voice sound is handed what the one before knew.** Left alone that is the key it
    played; a synth can make it anything (a pitch on its way, a level). A new voice is also sent the channel's last
    bend and controllers again.
    @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1200 "responder.getContinuationData(v.activeVoiceCookie);"
    @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1241 "if (details.lastPBByChannel[channel] != 0)"
    @src sst-voicemanager tests/routing_params.cpp#L242 "CC and Pitch Bend Replay on New Voice Creation"
11. **MPE.** A finger's bend and pressure reach only the notes it still holds: a note let go keeps what it had, and
    the next note on that channel does not move it. Timbre is controller 74.
    @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L281 "vi.gated) // all keys and notes on a channel for midi PB"
    @src sst-voicemanager tests/mpe_tests.cpp#L62 "MPE After Release"
    @src sst-voicemanager include/sst/voicemanager/voicemanager.h#L225 "mpeTimbreCC{74}"
12. **A play mode changed while notes sound** ends that group's voices and forgets its held keys. Nothing is
    reconciled.
    @src sst-voicemanager include/sst/voicemanager/voicemanager_impl.h#L1846 "Changing the play mode or features of a group while voices are sounding"

## Our engine at this library's pin, held against that
- **One number only**: ten voices on the FM-1, 24 in the pages and the apps, and all may sound. A new note takes a
  free voice, else the quietest of those let go (sst: the oldest of them), else the oldest held, its own track's
  first. The pedal's notes count as held, as in sst.
  @src afterglow app/ag_engine.h#L22 "#define AG_VOICES  10"
  @src afterglow app/ag_engine.c#L616 "if (!V[i].gate) { float e"
  @src afterglow app/ag_engine.c#L618 "the oldest, of this track first"
  @src afterglow app/ag_play.c#L91 "if (sustain) { CT[s].sus = 1;"
- **The new note is started in the place of the one that gives way** (against item 2). The voice is wiped. It keeps
  the level its envelope had come to and where its waves stood, and its output starts again from nothing: so the
  note before is cut off within one frame, and the new one comes in at a level that was never its own.
  @src afterglow app/ag_engine.c#L638 "a stolen voice starts from where it was: no click"
  @src afterglow app/ag_engine.c#L641 "memset(v, 0, sizeof *v);"
  @src afterglow app/ag_engine.c#L652 "v->pha = ph[0]; v->pha2 = ph[1] + 0.37f;"
  @src afterglow app/ag_engine.c#L1048 "float g0 = v->g, dg = (g - g0)"
- A voice over a lowered limit is let go quickly (item 6: as both).
  @src afterglow app/ag_engine.c#L1511 "over the limit: let go, quickly"
- **One-voice sounds**: legato while a key is held, back to the latest key held (eight are remembered). No
  retrigger, no highest or lowest. Struck again while ringing out, the voice is started again in its own place, which
  is the same cut (against item 9).
  @src afterglow app/ag_engine.c#L733 "legato: the voice glides to the new note"
  @src afterglow app/ag_engine.c#L778 "back to the note held before, legato"
  @src afterglow app/ag_engine.c#L739 "still ringing out: struck again, gliding from where it was"
- A key struck again while the pedal holds its note: the note before is let go and rings out, a new one starts.
  @src afterglow app/ag_play.c#L106 "the same finger again, or the oldest touch given up"

## Three faults, measured on the engine as it was
`afterglow bench/stealtest.c` (part of `sh build.sh check`). Two measures of the moment a note gives way, both held
against what the two notes make by themselves (each rendered alone): the largest step between two frames, and the
energy above 4 kHz in the 43 ms around it. The marks: the step no more than 1.5 times, and the note that gave way
over within 40 ms (both set before the cure was first measured); above 4 kHz no more than 3 dB over, or else 70 dB
under the notes' level (set later, from the same sums done by an FFT on the held sounds, before the test's own
version was first run).
`stealtest list`, the rows where either measure finds the cut (of 23 held sounds and 5 with one voice; the two
heading lines shortened, the rows as printed):
```
sound         cut off in a frame fading in a voice kept back (and over after)
FM BASS       2.72               0.79 (27 ms)      above 4 kHz: +19.2 dB ( -39) cut off,  -0.1 dB ( -59) fading
BRASS SWELL   0.47               0.74 (32 ms)      above 4 kHz:  +4.0 dB ( -45) cut off,  -2.1 dB ( -52) fading
VOX           2.11               0.56 (32 ms)      above 4 kHz:  +1.8 dB ( -24) cut off,  -6.3 dB ( -32) fading
WARM PAD      8.15               0.66 (32 ms)      above 4 kHz: +53.4 dB ( -34) cut off,  +9.8 dB ( -78) fading
GLASS PAD     1.17               0.69 (32 ms)      above 4 kHz: +10.1 dB ( -42) cut off,  -7.6 dB ( -59) fading
STRINGS       4.91               0.60 (32 ms)      above 4 kHz: +12.8 dB ( -33) cut off,  -6.1 dB ( -51) fading
CHOIR         1.19               0.64 (32 ms)      above 4 kHz:  +7.2 dB ( -18) cut off,  -7.6 dB ( -32) fading
sound         in the same voice  in a voice kept back    (struck again 5 ms after it was let go)
SUB PRESS     7.75               0.71 (27 ms)      above 4 kHz: +35.3 dB ( -39) in the same voice,  +3.2 dB ( -71) in one kept back
REESE         1.57               0.42 (27 ms)      above 4 kHz: +23.3 dB ( -45) in the same voice, -10.6 dB ( -79) in one kept back
WOBBLE        0.93               0.92 (27 ms)      above 4 kHz:  +9.3 dB ( -49) in the same voice,  +2.7 dB ( -55) in one kept back
```
1. **A note that gives way clicks on smooth sounds** (the first seven rows). The second measure finds it on six
   held sounds, the first on four: a step is hidden by a bright sound's own steps, a burst above 4 kHz is not.
2. **A chord can take its own notes.** With every voice held, "its own track's oldest first" lets a chord struck on
   a track that held nothing take its first note for its second: of four struck while another track held every
   voice, one sounded (at 24 voices and at 10).
3. **A one-voice sound struck again while its last note rings out clicks** (the last three rows): every staccato
   bass line does it. SUB PRESS: 7.75 when struck 5 ms after the note before was let go, 4.41 after 20 ms, 1.65
   after 50 ms.

## The cure, in the native apps (`AG_SPARE`; on afterglow's main since its pull request 76, 23 Dec 2026)
Items 1, 2, 9 and 10 in about eighty lines of C, off until set (`ag_prm.spare`, `GS_VOICE_SPARE = 61`, 0 to 8; both
apps set 4 through `GlowHost.voicesKeptBack`, the size of a chord of four).
- No more than the limit less those kept back sound on. The note that gives way keeps its voice and lets go in it
  with 4 ms to a third of its level, and the new note starts in a free one with its own attack. Only when more notes
  come at once than are kept back is one started in another's place: that of the note furthest on its way out.
- A note younger than half a second is not asked to give way to its own track's next note before other tracks'
  older ones (fault 2).
- A one-voice sound struck again while ringing out gets a voice of its own and is handed the level the note before
  had come to and where its waves stood, which is all a voice restarted in its place kept. So the note is the one
  it was (52 dB under itself apart, at most) and only the cut is gone. Handed nothing, a slow one comes in at 0.06
  of its level: a made-up slow one-voice sound holds that.
- With none kept back the engine plays what a build without the flag plays, to the last bit, and without the flag
  it compiles to the same object code as before: the FM-1 and the pages do not move.
- With four kept back a passage that never runs out of voices plays what it played before, to the last bit:
  nothing changes for a player until a note has to give way (a check holds it, on four tracks with their tails).
- **4 ms was taken over from the engine's "over the limit" and then checked** (above 4 kHz, by an FFT outside the
  repo, at 4, 8, 12 and 20 ms on every held sound): at none of them is any sound but WARM PAD over what the two
  notes make, and WARM PAD's +9.8 dB at 4 ms is over next to nothing, 78 dB under its own level. Vital's 50 ms
  would be gentler, not cleaner, and holds a kept-back voice longer.
- The cost: twenty notes sound on at once in the apps where it was twenty-four. Counted once on the app core's
  seven golden scripts, in a copy of the engine with a counter added (outside the repo, 23 Dec 2026): in `player`,
  the busiest, the engine as it was starts a note in another's place 160 times; with four kept back never, and 181
  notes that were already ringing out give way by fading (at a median of 0.05 of their full level, the loudest at
  0.15). Of the other six, five never touch the setting and play the same to the last bit with four kept back;
  `sounds` strikes a one-voice sound again while it rings, 10 times. In the stage's ten minutes of three players
  (`glowtest.c`, `soak`): once as it was, never with four kept back, and 155 fade, the loudest at 0.009.
- The test is tested: `python3 bench/stealmut.py` puts 19 mistakes into a copy of the engine, one at a time, and
  each must fail a check (all 19 do). `build/stealtest hear DIR` writes the same notes before and after as sound
  files (a bass line, then a pad; a third file has each as it was and then as it is), for an ear: that judgement
  is still owed.

## A fault in the cure itself, and the test that finds its kind
Kept back, a voice sounds on for a moment while it is on its way out, and that is new to every place that looks a
voice up. One was missed: for "the voice of this one-voice sound" the engine took the first in its list, also one on
its way out. A second key within a thirtieth of a second of a note struck again, the first still down, was then a
note of its own, and when the keys were lifted one of the two was never let go. It was found by reading every
look-up before the change was pushed, then made to happen, then cured (`mono_voice`: the voice that is not on its
way out, and such a one only while there is no other). The golden script `player` met it too.
- **The rule, for any engine that lets a voice fade after its note is over** (SOLO, TRIO, TROPIC): a voice on its
  way out answers to no key and is nobody's current voice, and every look-up that can meet one says what it does
  with it.
- **The test that finds this kind is a storm, not a case** (`stealtest`'s last check; `stealtest storm FROM COUNT`
  tries other seeds). Keys made up from a seed on four tracks (two one-voice sounds, a pad far over the limit, a
  kit; gaps from none to a quarter second, holds from 6 ms to 0.9 s) are held, after every block, to what must be
  so whatever is played: no two voices answer to one key; a one-voice sound never has two voices that sound on;
  never more sound on than may; kept back, every key of a many-voiced sound has a voice when struck; and with every
  key up no note is held. Twelve seeds (1,761 keys) find the fault by themselves: 8 notes held for good. With the
  cure, 4,500 more seeds (671,881 keys, at 24 voices and at 10) break no rule.
- The case itself is held too, in 40 ways (every one-voice sound, four gaps up to 30 ms, the first key held or
  lifted: a note held for good in 9 of them before the cure), and once through the apps' own layer.

## Owed and not built, in the order it would pay
1. **An ear.** `stealtest hear` writes the files, nobody has
   listened. The cure is on afterglow's main since 23 Dec 2026 (pull request 76) and reaches the owner's devices with
   the TestFlight build after it.
2. **The four voices back**: 28 voices in the apps' build with 24 to sound on. The screen's snapshot and the golden
   pictures are sized by the voice count, so it is a change of its own.
3. **More notes at once than voices kept back** (the fifth of a chord of five) still start in another's place, a cut.
   Curing it means the new note waits for a fade, against the 5 ms from touch to sound.
4. **Retrigger, highest and lowest key for one-voice sounds**, when a Strobe2 or Cypher2 preset asks for them.
5. **Pedal-held before finger-held** (Vital, item 3). The engine cannot tell them apart; `ag_play.c` can (`sus`).
   Nothing measured says it is missed.
6. **Voices of one key ending together** (item 4), once an engine starts more than one voice for a key.
7. **The FM-1 and the pages keep all three faults** (new work goes to the native apps). On ten
   voices each one kept back is a tenth of the polyphony: decide by ear. Fault 3 has a cure that needs no voice,
   which sst's legato shows: go on in the same voice, nothing wiped, the envelopes started again from where they
   stand. `voice_start` wipes, so it needs a start of its own.
8. **A third view of a click**: the restoration literature finds one as an outlier in the prediction error of an
   autoregressive model of the sound (Godsill and Rayner, Digital Audio Restoration) `[named from memory, not re-read]`.

## The cases, ready as a list (sst-voicemanager tests/, 154 TEST_CASEs in 22 files; read, not run)
For SOLO, TRIO and TROPIC, when each gets its rules. A C++ engine can use the library as it is; a C engine takes the rules and writes these cases against itself.
priority_mono (23: which key a one-voice sound plays, legato and retrigger, with the pedal, a key ringing out does
not block, the same key again always wins), legato_playback (16, three of them empty and marked so), basic_poly (13:
on and off, the pedal across channels, all notes off, all sounds off), mono_playback (12: layers, two layers as a
duophonic sound, the pedal), stealing_groups (10), continuation_data (10: item 10), hierarchical_groups (9),
routing_params (8), auto_legato (8), mpe_tests (6), playmode_change (5), note_ids (5), stealing_priorities (4),
repeated_key_mode (4), piano_mode (4), multi_port (4), voice_ids (3), note_on_return (3), wildcard_note_off (2),
stealing_maxvoice (2), basic (2), midi1_to_vm (1).
@src sst-voicemanager tests/legato_playback.cpp#L829 "REQUIRE_INCOMPLETE_TEST"

## Judge
`sh build.sh check` in afterglow runs `stealtest` as the apps build the engine and with ten voices, and holds "none
kept back" against a build without the flag. `python3 bench/stealmut.py` after any change to voice_alloc,
voice_leave, voice_victim, mono_voice or the test, and `build/stealtest storm 100 3000` after any change to how a
voice is looked up. `python3 docs/cards/judge/check_pointers.py` for this card's pointers. None of these
is an ear.
