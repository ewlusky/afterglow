# The engine in the apps: why it is as it is

The engine is `app/ag_engine.c` and `app/ag_play.c`, the same C for the FM-1, the web pages and the native apps. Since 22 December 2026 new work
goes into the native apps only, behind flags in `apple/Core/glow_build.h`, so the web engine (`engine.wasm`) and the FM-1's package
stay what they were. How each part works stands in the code and the READMEs; this page keeps the reasons, the measurements and the
traps.

**The FM-1 package's hash moves with any edit of `app/`,** even one that changes no code: the build's own number and the checksums, 22
bytes in all. Compare the bytes before saying that it changed.

## Several instruments at once (PR 42)

Every MPE instrument counts its fingers from channel 2, so a Lightpad and a LUMI together bent each other's notes. Now each named source
(`glow_midi_from(..., src, ...)`; 0 is "unnamed" and never moved) gets an engine channel of its own while it holds a note. Bend, press and
slide that came before the note wait for it. A note-off for a note that a source no longer holds is dropped: a key lifted late used to
release another instrument's note.

Still open: the engine learns ONE bend range (RPN 0) for all instruments. One that says 24 halves the screen's glides.

## Glide and slide in a straight line (PR 50)

Bend and slide go to each new place over 20 ms (`FINGER_S`). Without it a glide moved in steps of up to 229 cents, now 8. It costs about
10 ms of delay on a moving finger. 20 ms is a choice for a player's ears; nobody has listened yet.

## The room (PR 51)

The plain reverb is grainy at its start: 148 ms until it is as dense as noise, where a good recipe needs 8 ms. `GS_ROOM_DENSE` puts four
steps of diffusion before it: 12 ms. It is a switch, and it stays off: the owner heard both on 25 December 2026 and liked it better off ("Smoother room": on the iPhone's Song page, on the iPad in the panel of the key and the speed). At 96 kHz the
room's lines do not fit `AG_ROOM_N` and the room is half as long.

## A note that gives way to another (PR 76)

Three faults, in every build: a note cut off for another clicks on smooth sounds; a chord struck while another track holds every voice
takes its own notes; a one-voice bass struck again while its last note rings clicks. In the apps `GS_VOICE_SPARE` = 4 voices are kept back:
the note that gives way keeps its voice and fades within 32 ms while the new one starts in a voice kept back. So 20 notes sound at once
in the apps, not 24. The FM-1 and the pages keep the old way.

- A saw hides a cut in its own steps, so measure the energy above 4 kHz too, not only the largest step.
- After a change to voices, read every look-up that can meet a voice on its way out. A storm of made-up keys held to invariants
  (`stealtest storm FROM COUNT`) finds what directed checks miss. `bench/stealmut.py` tests the test with 19 planted mistakes.
- Not done: retrigger, highest and lowest key for one-voice sounds; a 28-voice build to give the four back.
- What a voice manager has to decide, twelve things, against our engine and the three preset engines: [cards/voice-manager.md](cards/voice-manager.md).

## Leaning in (PR 107)

Twelve of the 28 pitched built-in sounds hardly answered to pressing. The law is `lean_step` in `app/ag_engine.c`, the sounds' routes are
`LEAN` in `app/ag_sounds.h`, and `GLOW_APPS_PRESS 0` in `glowcore.h` takes it all out again.

- **A resting finger is not at 0.** Glass gives about 0.55 until the app can tell two sizes apart, a medium tap on a Lightpad about 0.31, a
  LUMI key 0. A route on plain pressure therefore colours every note. So what counts is how far a finger goes beyond its own weight 120 ms after
  it landed; the first 12 % above that is nobody's intent.
- Mostly the press brings the held note up under the strike (8 to 12 dB), with a little filter or FM. That is what struck sounds do in most
  MPE libraries, and what makers of expressive instruments write.
- Traps: `D_DRIVE` on a sound without drive jumps in level. An `if` put behind another branch's `else` broke pack sounds' one-sided slide, and
  only `packtest` saw it: run the whole `run.sh`.

## Twelve loops a track, and "Keep that" (PR 87, 91, 96)

`AG_LOOP_SLOTS`, in the apps only. The API is in `app/ag_play.h` and `apple/Kit/GlowStage.swift`.

- A track has one loop that plays and twelve places. `PE_QUEUE` brings a place in on the next bar line, inside the block. With the clock stopped it
  comes in at once. A tap is `128 + slot`: the engine judges "asked again" in the order the taps came, because a picture of its state
  is up to 1/30 s old and gets two quick taps wrong.
- One loop is laid at a time. REC for another track closes the first on its bar line and begins the other there; asked again, it is called off.
- **"Keep that"** (`PE_KEEP`) makes a loop of what was just played. The phrase is everything since the last rest of a bar or more, from the bar
  line before its first touch; 1, 2, 4 or 8 bars, or as many as asked. It goes to the playing place if that is empty, otherwise the next empty
  one, never over a loop. Undo takes it back.
  - It remembers 16,384 events a track (every small bend, press and slide is one). When that is full it thins the older movements out, and keeps the notes.
  - With no loop and the clock stopped nobody hears a click, so the phrase has a speed of its own: `kp_speed` finds it from when the touches
    began (40 to 240 bpm, touches within 70 ms are one), the tempo becomes that, and `PE_STAY` goes back to the one before with the loop fitted
    to its bars. The player then sets the tempo itself, which the screens' copy of the settings does not know: `lp_bpm_n` counts it, and
    `GlowStage` and the iPhone's model take it over. Known to be weak: swung eighths while the app stands at 120 (33 of 54 right; at 100
    all rhythms of `bench/jamtest.c` together 639 of 648).
- **Undo and Redo** (`PE_STEP`) are one line of changes for all tracks and places: a loop or layer laid, kept, taken off or cleared, all of them
  cleared too. What is out of the loops waits with its memory in the history (`hist` in `app/ag_loops.h`, 64 entries); when memory is short the
  oldest go first. Loading a song empties it. `PE_UNDO` is still a track's own "last layer off", and can itself be undone. Whoever adds a
  way to change a loop also writes it into the history (`hi_open`, then `hi_came` or `hi_went`): `bench/jamtest.c` goes back and forth
  over random changes and compares the songs byte for byte.
- **A touch a little early** counts: up to a sixteenth before the count-in ends (or REC is handed over) it is beat one, as for "Keep that".
- **A muted track** goes on silently (`LN.on == 2`), so a long note is there at once when it is let back in. A kit's hits are not brought back.
- **A layer left open** folds its rounds together when it runs out of them (`laps_fold`); it closes by itself only when the memory is full.
- The loops' memory in the apps is 1,024 pieces, 512 KB, for all 48 places and the history.
- A place queued on the track that is being laid waits until the take has closed, and no beats are counted for it.
- The engine's picture for a screen is read by fixed places. New numbers go at its END; `StageTests` catches a move.
- **Loops through a restart.** The FM-1 and the pages keep the one loop that plays on each track (`agp_keep_*`). The apps keep all 48 places and
  which one each track is at (`agp_song_*`, version 2 of the same bytes; it reads version 1 too). A take or layer that is still being laid is
  left out until it closes. `lp_rev` counts every change to a closed loop: whoever adds a way to change one adds `LP_CHANGED()`, or that change
  is not saved (`bench/songtest.c` finds a missing one).

### What only the apps' loops do (`GS_LOOPS_FULL`)

A switch that `GlowHost` turns on. The pages, the FM-1 and the golden scripts have it off and are as they were. Checked by `bench/jamtest.c`.

- **The first beat of a new loop** is heard the first time round. A take closes a little after its line (REC is seen a block late, and people tap late).
  What lies between is played at once if that is 40 ms or less (`lp_flam`); later than that a stroke would be a stumble, so only notes held for a beat or more begin.
- **A touch held for the whole round** sounds all the way round: its end goes just before its beginning (`take_whole`, `lay_round`).
- **Another sound** on a track whose loop plays: what is down in the loop begins again in the new sound, in the same block (`lp_renew`). Not a kit's hits.
- **An early quick tap** keeps the length it was held, up to a sixteenth, counted from the line (`early_len`).
- **The loops go with the key.** Only the pitch a note is played at is moved (`lp_tr` less the layer's `tr0`); glides, presses, slides and lifts are played as they were recorded,
  and what was laid is never rewritten, so back in its key a loop is byte for byte what it was. The key goes the short way round, counted from the key of the first loop. A kit's loops stay.
  Another scale moves nothing: that would mean choosing new notes.
- **A song's file** has its notes in the key it is in, and says that key (word 5 of its head; 0 in older files). When a song is opened or an app starts, its key
  reaches the engine after its loops, and must not move them: `GS_LOOPS_FULL` is 2 until the settings are there (`GlowLoops.replace`, `GlowHost.loopsFollowKey`).

**Emulsion and Wobbler** clicked when they came on, because their delay line was empty. With `GS_FX_LINE` it listens while they are off (`fxmd_listen`; `apple/Core/test/clicktest.c`).

## Chords at the output

The output ends in a soft knee. One note stays under it; four struck together came to two to five times full scale, and what was heard was up to
45 % distortion, most of it where the chord starts ("like something exploded"). `headroom_sub` in `app/ag_engine.c` (`AG_HEADROOM`,
`GS_HEADROOM`) turns the mix down before the peak arrives, in the block it is found in, so nothing is later for it, and the knee starts higher.
Only the native apps have it, switched on by `GlowHost`; the pages, the FM-1 and the golden scripts are as they were.

- The judge is `apple/Core/test/knocktest.c`: each sound far below full scale against itself at the apps' level. Whatever a slowly moving gain
  does not explain is distortion. Four notes: 22 of 28 sounds above 6 % without it, 3.7 % at most with it.
- The price is loudness: a struck chord is up to 6 dB softer than it was in its first half second (pads and basses 0 to 3), since it no longer is a square wave.
- `HR_TOP` 0.9, 1.0 and 1.1 were measured. Higher is louder and rougher (1.5 dB and about twice the distortion from end to end).
- A sound that breaks up can also be a block that came too late. Atelier's page of your own sounds counts those since the app opened: if it says
  "never", the fault is in the sound.

## A cleaner sawtooth

Built, measured and not merged: [parked/clean-saw](../parked/README.md#the-clean-sawtooth). Don't build it again.

## The preset engines

SOLO, TRIO, TROPIC and RACK are apart from this engine; both apps play them in their slots. What they are and what is needed:
[HANDOFF.md](../HANDOFF.md#the-preset-engines).
