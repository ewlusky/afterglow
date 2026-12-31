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

## What every module promises

- It takes notes with bend, press and slide, or control moves, or sound. It always knows the beat, the key and the present chord.
- It gives notes, control moves or sound, and a picture for lights.
- It has three faces: a panel on the screen, 25 squares on a Lightpad, lights on the keys. Without its hardware the panel can still be played.
- It keeps its settings in the scene, and using it twice gives two separate copies.
- It answers the first touch, springs back when let go unless Hold is on, and goes quiet when told to.

The order is always: touch, chords, arp, sound, its own effects, its level, effects on everything, the room. A loop records touches at the start of that line.

## Slice 1: Steer

*Built on 31 December 2026, not yet tried on a real Lightpad.* A Lightpad, or a pad on the glass, moves knobs in place of playing notes. Loop something on the pad, tap its side button, and the loop goes on
under it. It needs no track, so the four players stay as they are. How it looks and why is in [steer/](steer/README.md).

- **Where it is.** Behind a pad's notes lies the chord pad or Steer: a choice for each pad, kept with the song (`SongBody.steers`; none in an older song). With Steer a tap on the side button goes there and
  back, and the player's two sounds change on the glass. Held, the button records into the pad's own player.
- **What it moves.** Sideways, up and press are three lanes for each pad (`GLOW_LANE_HAND`), and cables lead from them to the knobs of any module or effect (`Cables.From.steer`). Cables add up, stop at the knob's
  ends and never write to its own place, so a song saved in the middle of a slide keeps the knob where the hand put it.
- **The finger.** Where it lands is the middle: nothing moves. From there to the edge is the whole way. The first finger leads; another waits and has to land again. Lifted, all glides back in about a tenth
  of a second. With Hold sideways and up stay, press never does; every page says so at the top, and a tap there lets go. So do another song and a pad that is unplugged.
- **The files.** `apple/Core/glow_steer.c` is what the Lightpad and the glass both play, `Kit/GlowSteer.swift` its face for Swift, `Look/SteerLight.swift` the weave that is drawn, `Atelier/SteerPad.swift` the pad on the glass and the panel of its knobs. Tests:
  `steertest.c`, `agmtest.c`, `DeskTests.swift`.

**Not built:** the player's own three knobs as ends for cables (that needs the engine), and Steer's moves in loops.

**It is right when** ten minutes of playing on the iPad, a slow-motion clip from touch to sound and the load in Atelier's sounds panel say so.

## Slice 2: a sound in every slot, without 16 tracks

*Planned and written on 31 December 2026. All of it is on main: the engine (#288), the loops (#290) and Atelier's screens (#292).* The first idea was a track for each slot, 16 in place of 4. That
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

## Slice 7: scenes, on paper

*Written on 31 December 2026. No code yet. What is marked "read" stands in the code; the rest is a plan.*

**A scene is a song.** There is no second kind of file: whatever Atelier keeps as a song is what a scene holds, and a **set** is a list of songs in the order of the evening. A tap on
the next one says "from the next bar on".

| It holds | It does not hold |
|---|---|
| Four players: two sounds each, their knobs, level, pan, mute | Which Lightpad or keyboard sits in which seat: that is the stage |
| The chains of effects, the cables, which pads steer | The volume of the iPad and its output |
| Loops, letters, the arrangement | What is held at this moment: Hold, a punch-in, a turned-over pad |
| Speed, key, chords, arps | The packs' recordings: only their names |

**Why a song can't do this today (read).** Opening one stops the loops, lets every note go, puts the new settings in one by one from the screen's thread and only then decodes the
sounds (`SongKeeper`, `StageDesk.wear`, `GlowStage.wear`). One hears a stop, silence, and the new sounds as they come in.

**Two ways to do it**

| | One engine, made ready ahead | Two engines, mixed for a while |
|---|---|---|
| How | The next song's sounds go into free slots while this one plays. On the bar the audio thread changes everything in one block, as a letter does now for the sounds of a jam (`JAM_GS`) | The next song is opened in an engine of its own. On the bar the fingers go to it, and the old one rings out |
| Memory | The new sounds only | The new sounds, and about 56 MB for the engine |
| Load | One set of effects, and held notes | Both setups for as long as the old one rings |
| Rings as it was | Notes. Echo and room only if the old chains keep running for a while | Everything |
| Work | Middle: places for a second set of chains, and one command that takes a whole song | Large: the build has six copies of the engine and the stage uses four of them. Pads, cables, pictures and settings all hold on to one engine |

**Proposal: the first way,** with a second set of places for the chains, so that echoes fade by themselves. The second way is for later, if ears say that the first is not enough.

**The switch, step by step**

1. **Ready.** A tap on the next scene reads its file and decodes its sounds into free slots, on a thread of its own. The present scene's sounds and the next one's are both safe from being
   thrown out. The button fills while this goes on. Another tap calls it off.
2. **Waiting.** When all is there it waits for the bar's end, or for the letter's end if one holds the button, as with letters. Sounds that are not ready in time never hold up the music: it
   takes the next bar. A take that is running is finished first.
3. **The bar.** In one block between two steps of the engine: loops, letters, settings, sounds, speed and key. The first letter starts at its top. The scene that was left is on the shelf
   already; what was changed since is put away after the switch, so that writing a file delays nothing.
4. **After.** The old chains run until they are silent, at most 8 seconds, and then their places and slots are free.

**What rings**

| At the bar | What it does |
|---|---|
| A note under a finger or a pedal | Goes on in its old sound until it is let go. The next touch plays the new scene |
| A loop's note | Is let go at the bar and rings out as it would by itself |
| The old scene's loops | End at the bar. None goes on under the new scene |
| A chord held by HOLD, and an arp | End at the bar |
| A punch-in held down | Lets go at the bar: it works on everything, so it would bend the new scene |
| Steer and cables | Steer lets go. The old module's knobs stay where they are while it rings |
| Echo and room | Fade by themselves in the old chains. The one room that all players share stays, and takes its new size over half a second |

**When it can't be done.** Two setups may not fit: the sounds may take 256 MB to 2 GB, by the iPad's free memory. Then the button says so before one relies on it, and offers the ordinary way with its short
silence. An effect or a sound that is missing is named while it gets ready, not on the bar.

**To find out first, each in a small trial without a screen**

1. Does a held note keep its old sound, level and knobs when its player gets a new one? Letters rely on it for the sound; level and the three knobs belong to the player.
2. How long does the block of the switch take with full loops? Loading a whole song into the engine (up to 545 KB) must not happen there: read it into a second store first, then swap.
3. How much do two full setups take on the iPad mini? The Sounds page says it from the next build on: open the largest song, then the second largest.

**It is right when** fifty switches in a recording show no gap, no click and no late block, with notes held, loops full, and echoes ringing; a switch called off changes nothing; an app ended at any moment
of it opens with one whole song; and an old song opens as it was.

**Who does what:** the engine's command, the second places and the trials belong to the Hub; loops, letters and the set's screen touch files that somebody else looks after, so they are agreed on first.

## The slices after it

Each is something to play, with a check that is not an opinion.

| Slice | What one can do | Shown right by |
|---|---|---|
| 2. A sound in every slot | Each instrument flips between two sounds ([the plan](#slice-2-a-sound-in-every-slot-without-16-tracks)) | Old songs open unchanged. Flips with notes held on all four at once leave nothing stuck |
| 3. Letters | A, B, C and on, up to 32 bars, each with its own length; loops move with the key | Tests that fail today pass: 2 bars after 4, a 12-bar take, a key change. Every way into a letter plays the same notes at the same times |
| 4. Arrangement | Build a song of jams, blend them, and play the parts by hand over it | The same notes at the same times as letters launched by hand |
| 5. One instrument alone | Effects and punch-ins on one instrument, wheels that bend another's notes, one sound used twice | An effect on one instrument leaves the others the same to the last bit |
| 6. Lighter sounds | Loops printed to audio, sound spread over the iPad's cores | A full scene plays 45 minutes with no late block |
| 7. Scenes | Switch the whole setup in time ([the plan](#slice-7-scenes-on-paper)) | Fifty switches in a recording show no gap or click |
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
- **7:** [the plan](#slice-7-scenes-on-paper). The engine's two spare copies are used for pictures and levelling. Whether two scenes fit in memory has to be measured on the iPad.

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
