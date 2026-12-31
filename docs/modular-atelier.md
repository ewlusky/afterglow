# Atelier as a modular live instrument: the design

What the owner wants Atelier to become, worked out at the end of December 2026. **Built: the punch-ins, the letters and the arrangement (slices 3 and 4).** The owner has approved the
direction and the look. Line numbers are from the merge of the punch-ins: look again.

Up to four instruments (two Lightpads, the LUMI keys, the screen), each with two slots, over loops launched by letter. Everything you play, hear or
steer with is a module, so the app grows one module at a time. It is for playing live: looping, improvising, punching effects in. It is not a recorder of songs
in the way of a DAW.

## The instrument

- **Slots 1 and 2.** Each instrument holds two modules and flips between them. Notes that are held finish in the slot they began in.
- **Modules.** A slot holds a sound, a drum kit, punch-ins, or a pad that steers another instrument. Chords, arps and effects hang on a sound, on an
  instrument or on everything.
- **Letters.** A letter is a whole jam: every instrument's loop, up to 32 bars, with the sounds, levels, chords and arps they had. A tapped letter brings it in on the beat.
- **Arrangement.** Jams are blocks: tap or drag them into an order, choose for each instrument whose part it plays, blend one block into the next, put an effect on one.
- **Perform.** Start any instrument's part from any jam on the beat, punch in effects, bend it all, and keep what was played as blocks.
- **Backing.** Drums, bass, a pad and chords that read the loops and follow how hard and how busily one plays.
- **Scene.** All of it saved and loaded as one, usually one for each song, and switched between songs without a silence.

## The look

A rack of framed modules. The owner called it "the perfect blend of styles". The drawings are the owner's; what they settle:

- The iPad's rack has 4 by 2 places, an iPhone's 2 by 2. A small module takes one, a medium one two side by side, a large one four. Arrows in a corner open one module over
  the whole rack and close it again.
- While playing nothing can be moved. "Arrange" unlocks it, and the music and the keys go on. Drag to an empty place to move, onto a module to trade places. (Players of
  other modular apps complain most of modules dragged by accident.)
- A module's name swaps it for another without arranging. Its bar shows which player it is for, in that player's colour. Taking a module out never silences it.
- Note colours are one setting that the screen, the pads and the keys all follow: one colour (as today), roots that stand out in a second colour, or a rainbow in which
  a note keeps its colour in every key, darker low and paler high.
- Seen by nobody on real hardware: these hues on a Lightpad or a LUMI.

## Choices already made

| Choice | Why |
|---|---|
| Slots are 1 and 2; letters are only for loops | A and B would mean two things on one screen |
| Loops, letters and the arrangement are kept as they are made. Knobs, levels and effects go back to the saved scene with one tap | No loop is lost on stage, and a wrecked sound is fine again tomorrow |
| A letter brings back the same loops however one got to it; an empty place in it is silent | Else the A after a B could differ from the first A |
| A new letter starts as a copy of the one before | One changes a part instead of starting from silence |
| A sound's knob also changes the loops played with it | Loops keep touches, not audio |
| A tapped letter comes in on the next bar; held, it waits for the present one to end | The first is quick, the second keeps long phrases whole |
| When the key changes the loops move too, except drums | The owner's word (27 December). Not built |
| Backing by rules and a bank of patterns, not by a live AI model | See [Backing](#backing) |
| A tap on the Lightpad's side button flips the slot. Holding it starts a recording, and a tap ends the take | The owner's word (29 December): one flips more often than one records. Built with the chord pad, which is what a tap flips to |

**Open for the owner:** whether to build Steer now.

## What every module promises

- It takes notes with bend, press and slide, or control moves, or sound. It always knows the beat, the key and the present chord.
- It gives notes, control moves or sound, and a picture for lights.
- It has three faces: a panel on the screen, 25 squares on a Lightpad, lights on the keys. Without its hardware the panel can still be played.
- It keeps its settings in the scene, and using it twice gives two separate copies.
- It answers the first touch, springs back when let go unless Hold is on, and goes quiet when told to.

The order is always: touch, chords, arp, sound, its own effects, its level, effects on everything, the room. A loop records touches at the start of that line.

## Slice 1: Steer

A Lightpad has its sound in slot 1 and Steer in slot 2. Loop something on the pad, flip, and the loop goes on under it. Sideways and up move two knobs of another instrument's
sound; a firm press switches an effect on for everything; letting go puts it all back, unless Hold is on. It can point at the keys, the other pad or the screen, and it works on the
glass without a Lightpad. It needs no track, so the four players and saved songs stay as they are.

Rules: it never steers another Steer. The first touch changes nothing; from there to the edge covers the rest of the knob's range. The first finger leads and others wait.

1. **Settle the Lightpad calls first.** There is Lightpad work on the owner's PC that is not pushed and may open the same calls ([HANDOFF.md](../HANDOFF.md#what-comes-next)). One version only.
2. **The pad's picture mode.** `agrid_mode(1)`, `agrid_screen` and `agrid_touch_get` in `app/ag_grid.h`: the pad draws 25 colours (5 by 5) and sends every touch as x, y 0 to 2000 and z 0 to 1000. No
   native app uses it. It has to come out through `apple/Core/glow_roli.c` (names in `glow_rename.h`) and `GlowMIDI.swift`. The FM-1 firmware has an example: `gw_ps_fx` in `app/app.c`.
3. **`Steer.swift`, new: an offset over a base.** Only the base may be read back and saved. `StageDesk.read()` and `keepSoon()` (line 157 on) store any knob 0.6 s after it moves, so a steered knob would
   be saved as if it had been set.
4. **A slot for each Lightpad,** in a file of its own, saved with the song as an added field in `SongBody.swift`. `GlowStage.sideButton` (line 522) records today; it becomes tap to flip, hold to
   record.
5. **The effect.** `PE_FX` passes no pressure (`app/ag_play.c`, line 657), so it is on or off at a threshold.

**Traps.** Touches of the picture mode are read by a 10 ms timer on the main thread from a queue of 32 that drops lifts when it is full. No lift comes when a pad is unplugged, and the mode is not
restored after it links again. So: pad gone, silent or linked again means that Steer lets go and the mode is sent once more.

**It is right when** a pretend pad draws a path and the knobs follow it without a jump and return; a flip with fingers down, a touch that lands during the flip, a lost lift, a cable pulled
mid-slide and Record while steering leave nothing stuck; a song saved mid-slide opens at the base; every golden sound is the same to the last bit; and on the iPad ten
minutes of playing, a slow-motion clip from touch to sound and the load in Atelier's sounds panel say so.

## Slice 2: a sound in every slot, without 16 tracks

*Planned and written on 31 December 2026. The engine's part is on main (#288); the loops (#290) and Atelier's screens (#292) are pull requests.* The first idea was a track for each slot, 16 in place of 4. That
touches about 60 places and every saved song. This gets the same result for the player and leaves the four tracks alone.

**What one hears:** an instrument plays slot 1. One flips, and new notes sound as slot 2. Notes that are held finish as they began, and the loop laid in slot 1
goes on as it was. What is laid now over the loop belongs to slot 2, and stays there however often one flips. One can flip in the middle of a take.

**How:** a track gets a second sound beside its first, and a flag for which one the fingers play. Every note in a loop remembers the slot it was played in.

| Piece | Work | Where |
|---|---|---|
| The second sound | `ag_prm.tr[t]` stays slot 1. Beside it, native only, stand slot 2's sound, its three macros, level and pan, and the flag | `app/ag_engine.h`, for `AG_LOOP_SLOTS` alone, so the FM-1 and the pages stay the same |
| A note takes its slot | The engine looks a track's sound up when a note starts, by `track_sound` in two places. There it asks for the slot too, and the voice keeps it for its knobs and level | `app/ag_engine.c` |
| A sound that is a module | Both modules are open and rendered. A note, its bend and its end go to the copy it began in | `app/ag_engine.c`, `host_at` |
| A loop's note keeps its slot | One bit in the kind of the note's start, not one a layer: a take can flip half way. So undo, joining layers and "Keep that" carry it by themselves. A layer keeps its key for each slot, because one can be a kit and the other not | `app/ag_loops.h` |
| Songs | A song without a second sound is the same bytes as before. The second sounds are an added field, and an older song opens with slot 2 empty. An older app refuses loops that have a note of slot 2 | `ag_loops.h`, `GlowStage.swift` (`Second`) |
| Letters | A letter brings back both sounds | `ipad/core/glue.c` (`GJ_TWO`), `GlowLoops.swift` |
| The flip | A tap on the Lightpad's side button, and one over the seat on the screen | `AtelierApp.swift`, `TwoPlaces.swift` |

**As it is settled**

1. The side button's tap flips. While slot 2 is empty it opens the chord pad, so the chord pad is one tap away for whoever has no second sound. With a second sound the button over the seat on
   the screen opens it, and a tap on the side button always goes back from it. Holding the button records. The owner may still say otherwise.
2. Mute, the player's four effects and its arp are shared by both slots. The chain of effects too, for a start.
3. Cables: a player's lanes (how loud, how hard) go on meaning the player, whichever slot sounds. A cable into slot 2's module needs a seat of its own.
4. An effect module goes only into slot 1 for now, and the Drums generator plays slot 1.
5. A second heavy module in each slot doubles what is rendered. The load line on the Sounds page says what an iPad mini carries. An idle module can rest when it has been silent for
   a while and nothing in a loop calls it.

**It is right when** every golden sound is the same to the last bit with slot 2 empty; flips on all four players at once with notes held leave nothing stuck; a loop
of slot 1 sounds the same while the fingers play slot 2; a song saved with both opens with both; and an old song opens unchanged.

## The slices after it

Each is something to play, with a check that is not an opinion.

| Slice | What one can do | Shown right by |
|---|---|---|
| 2. A sound in every slot | Each instrument flips between two sounds ([the plan](#slice-2-a-sound-in-every-slot-without-16-tracks)) | Old songs open unchanged. Flips with notes held on all four at once leave nothing stuck |
| 3. Letters | A, B, C and on, up to 32 bars, each with its own length; loops move with the key | Tests that fail today pass: 2 bars after 4, a 12-bar take, a key change. Every way into a letter plays the same notes at the same times |
| 4. Arrangement | Build a song of jams, blend them, and play the parts by hand over it | The same notes at the same times as letters launched by hand |
| 5. One instrument alone | Effects and punch-ins on one instrument, wheels that bend another's notes, one sound used twice | An effect on one instrument leaves the others the same to the last bit |
| 6. Lighter sounds | Loops printed to audio, sound spread over the iPad's cores | A full scene plays 45 minutes with no late block |
| 7. Scenes | Switch the whole setup in time | Fifty switches in a recording show no gap or click |
| 8. Drums that follow | A drummer that reads the loops | It fits them better than shuffled ones; a loop that does not change never changes its mind |
| 9. Bass, pad and chords | The rest of the band | The chord test below, in all twelve keys |
| 10. A new synth (parked) | A wavetable sound module, maybe from ATELIER Synth | Waves and filters measured against theory |
| 11. Screen and Pencil | A lead voice under the Pencil | Slow-motion clips, with a palm resting on the glass |

**What was found in the code:**

- **2:** a track number is cut with `& 3` in about 60 places, there are the macros' addresses too, and a loop's file packs four positions into one word (`ag_loops.h`, `agp_song_read`). `GlowStage.update()`
  sends every instrument back to its seat's track on any change of the list, even a battery reading. The fourth track is not spare: instruments without a seat and saved songs use it.
- **3 and 4 are built** (`app/ag_letters.h` has the rules and the words a block is told in, `app/ag_loops.h` the work, `app/ag_ride.h` the blends' and the bend's sound, `apple/Arrange` the screens; `lettertest.c`, `ridetest.c` and `jamtest.c` in `apple/Core/test` the checks). The clock counts from the letter's top and a loop's place is
  that count round its own length. A letter asked for during a take waits for it. The loops have 2 MB: 32 bars of five fingers that never rest take 11 % of it. "The same audio" cannot be tested between two rounds of a
  loop, because voices carry random state: compare notes and times.
- **5:** the engine adds the players' voices up before the effects they share. The four steps to a bus for each player are [below](#punch-ins-on-one-instrument). An imported sound exists once, so the
  same one cannot be on two instruments. RACK's 29 effects can be made many times and are the way to effects of one instrument.
- **6:** all sound is made on one core. Four heavy Equator-like test sounds took up to two thirds of one 2.1 GHz server core.
- **7:** the scene that comes next needs a sound engine of its own; the two spare copies are used for pictures and levelling. Whether two scenes fit in memory has to be measured on the iPad.

## Punch-ins on one instrument

Today they work on the whole mix (`app/ag_punch.h`). `pn_sub(l, r, n)` takes any stereo pair; what is missing is a bus for each player in `app/ag_engine.c`. The same bus gives
[a sound file for each player](../HANDOFF.md#what-comes-next) and effects on one instrument.

1. Give each track a stereo buffer for each 32 frames, and add the four into the mix where `B_L` and `B_R` are used now. The golden sounds must stay the same to the last bit.
2. Call `pn_sub` on the chosen track's buffer before that. Its sends (delay, room) have to be taken after it, or the dry sound leaks through.
3. Make the ring and the heads in `ag_punch.h` a struct, one for each place in use (about 1.5 MB each). For one place at a time the struct can wait.
4. Add a setting for the target (all, or player 1 to 4), then the choice on the page.

## Loops, letters, scenes: details

- A loop belongs to the instrument and slot it was played in. Flip, and it keeps its sound.
- A letter has one place for each instrument, which can hold a loop from each slot, and one for the backing. A shorter loop repeats and starts again with the letter: 3 bars in a letter of 8 go 3, 3, 2.
- A tap up to a sixteenth late joins at once, from where the letter would be by then. At a change loop notes let go and ring out, and notes under the fingers go on.
- One instrument alone can play another letter's part until the next change of letter, with that letter's sound.
- A take goes into the letter that is playing, which does not change until the take is closed. A longer take makes the letter longer. With Steer in the slot, Record takes the instrument that is steered.
- In a song, starting a part by hand takes over from it, and "Back to the song" picks it up again on the bar.
- A block's effect and its blend work on everything that sounds. On one instrument they wait for the choice of a target on the punch-ins' page.
- The next scene loads while this one plays and starts at the end of the bar at its own tempo. Notes that are held ring in the old one until they are let go.
- A cable that comes out ends its notes and moves the module to the screen; plugged in again, it gets its slot back.

## Backing

Rules and a bank of tagged patterns, as most games with music that follows the player do ([a review](https://arxiv.org/pdf/2512.12834)). A small live model on an iPhone took about a second to react and
ran hot; its author calls it ["buffered, not responsive or live"](https://github.com/mattmireles/magenta-realtime-2-iphone).

1. When a loop closes, find a chord for each half bar and show the names; a tap corrects one. Suggest a key, never set it.
2. Drums pick a pattern whose kick meets the low notes and which leaves room where the player is busy. Bass follows the roots. Pad and chords play a third only if the player did.
3. How hard and how often one played over the last two bars sets how full it gets. When the next letter is known a bar ahead, a fill leads into it.
4. The player's controls: Follow, Energy, Hold pattern, Drop out.

**Measured:** on 709 songs of the POP909 set with their piano parts looped, simple rules named the right root about 85 % of the time, as often as the two published sets of answers agree with each
other. From the tune alone it was a third. So with no chords in the loops the backing stays on the key's note and does not guess.

What there is to build on: the drummer in `app/ag_groove.h` (five styles, four faders, fills, swing; no native screen asks for it) and `app/db_dice.h`, which deals the same changes again every few bars. The owner's
own FM-1 projects hold more that would suit: an improviser, song forms, bass lines and fills.

## Limits that will not go away

- Lightpads snapped together arrive as one device. Two pads and the keys each get a cable, into a powered hub.
- Bluetooth adds delay, about 30 ms with Blocks in one review: fine for steering, not for drums.
- The iPad mini with the A17 Pro takes the Pencil Pro and the USB-C Pencil, and only the Pro feels pressure. The owner has the Pro. A palm on the glass can cancel touches of fingers, so Pencil and fingers get separate areas.
