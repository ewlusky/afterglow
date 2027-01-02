# Changes in the module kit

## 2 January 2027

- **The effects get faces they draw themselves.** Simple Dist is the first: nine volcanoes that throw lava as high as it is loud in their
  part of the sound, and a dragon for Drive and Tone. Its `src/ink.h` is a small pencil over `agm.h` (sheets that cost no entry, flat
  pieces that leave no gap, runs of colours, a row's travel, one switch for the words beside the controls). Every drawn effect has the same copy.
- **Sixteen more modules draw their own faces**: Big Reverb, Chorus, Compressor, Drive Lab, Echo Machine, EQ, Filter, Flanger, Grain Delay, Noise Gate,
  Phaser, Room Reverb, Simple Delay, Utility Gain, and the instruments Murmuration and Weft. What each shows is under "Face" in its SPEC.md.
  The Flanger's shows its comb as light that runs off
  to either side, and tells its face each ear's delay and how loud the part is that it leaves dry, in place of 44 rings.
  Where a face needed to know more, `src/face.h` or `src/seen.h` writes it: mostly the level going in, for the EQ the light in its pipes, for
  Murmuration the place and the way of every voice. Grain Delay no longer writes the 63 splinters of its old face. `same.py` holds each of
  them against the commit before: the same to the last bit.
- **`view` has 256 numbers** (`AGM_VIEW`; it had 128). A face that is drawn can show far more than a listed one could, and the first such
  faces needed the room. Nothing else changes: a module that writes 128 still works, and `picture` and `curve` may now name any of the 256.
- **`kit/same.py` says whether a module still sounds the same to the last bit** after a change that should change nothing a player hears:
  it builds the module as it is and as it was in a commit, plays both through the same sixteen made-up seconds nine ways (blocks of 256, of
  32 and of mixed sizes; nobody looking, somebody looking, somebody looking now and then), and names the first tenth of a second that
  differs. It also says when what is heard depends on whether somebody looks at the face, which must never be.
- CONTRACT.md says what a level in `view` has to do: the screen looks far less often than `render` runs, so keep the highest and let it
  fall, or what came between two looks is never seen.
- Four effects tell a drawn face more, each in `src/seen.h` with every place and scale: Simple Delay (how late each echo comes, how much
  comes round, the level going in, and the line itself in 48 pieces a side), Noise Gate (the level as the gate hears it, what it keeps,
  where it opens and shuts), Big Reverb (the reverb alone in 20 bands a side), Grain Delay (fifteen grains, seven numbers each). None of
  them sounds different: `same.py` holds each against 899c810.
- **`kit/seen.py` prints what an effect tells its face** while a made-up sound goes through it, with knobs where you put them, and
  `kit/test_seen.py` holds the four effects' numbers against sounds whose answer is known: a short tone must lie in the delay's line
  where its age puts it, a growing tone must open the gate as it passes the threshold, two tones must stand in their two bands. CI runs
  it, and now the modules' own tests too (Chops, the punch-ins, Chord Glide): nothing ran those, and Chord Glide's had counted on 128
  numbers. A test that hands `render` a `view` clears it first, as every host does.

## 1 January 2027

- **A module can draw its own face.** With `look.face.draw` in module.json and a second name in the code (`AGM_FACE`), the module's own `draw` says
  sixty times a second what is seen: pictures, shapes, lines, words, sheets that move, windows, and handles that a finger takes. For faces that
  bend, travel and are taken by the hand, which a list of things could not say. CONTRACT.md, "A face the module draws", has the rules, `agm.h` the
  list, and `atelier.eff.example` is a small finished one. No finished module changes: a face of listed things works as before.
- `kit/face.py` shows such a face alive in the browser: the module runs there, the sound goes through unheard, and the handles can be dragged.
- The check runs a drawn face with sound, with less motion asked for, with a finger on each handle, and with everything at random.
- In such a face: ovals, rings and parts of them (`agm_oval`, `agm_arc`), a run of colour from the middle of an oval to its rim, many short
  strokes as one line (`AGM_PAIRS`), a number of the face's own in any unit the app writes (`agm_number`), words set at a point, an edge round
  letters (`AGM_EDGE`), and the song: whether it plays, its tempo and its place in beats. Up to 16,384 corners a frame and 256 KB kept.
- A drawn face has to be whole in its first frame, before anything has been heard: the check fails one that shows nothing then, and the page
  shows that frame with `?first`.
- The kit's page wrote a value that lies halfway between two (4.25 ms to one place) as the larger one, the app as the even one. The page now
  writes what the app writes, and one table of values is held against both.

## 31 December 2026, evening

- A pad can steer: a finger on it moves the knobs a player picks, in place of playing notes. No module needs a change for it. CONTRACT.md, under
  "Sockets", says what a knob goes through then.
- The check hears a knob that goes round, such as vowels that end where they began. It used to say that such a knob does nothing.
- The check has a line "still the example's" for what `new.py` put there and nobody has changed: `about`, the tag, the sounds, the face. In the page of
  `--numbers` the last column of an instrument's sounds says from when it counts: from the moment the key is let go.
- An AI that wrote an instrument from these pages alone, without being able to run anything, found more gaps. The check now names what is wrong with a
  socket. CONTRACT.md says how a cable's depth is counted, how fast a knob should follow, how long a socket's name may be, which way a field goes, when a
  phrase's keys are let go, and what a wide vibrato does to the tuning test.

## 31 December 2026, later

- A player can have two sounds and flip between them. No module needs a change for it. CONTRACT.md, "One copy, from start to end", says what a copy
  notices.

## 31 December 2026

- The check turns every knob again in a copy that already runs, and warns when only a new copy hears it.
- CONTRACT.md says what the check plays through an effect and what it measures, how each way to `draw` a `curve` looks, what a set of notes may
  hold, and which `main` knobs come first. README.md has two more things that go wrong the first time. An AI that wrote an effect from these
  pages alone found the gaps.
- `kit/new.py` makes a new module's folder from a small finished one, under your id and name. It passes the check at once.
- An effect now starts from an echo built of `parts.h`: knobs that walk, delay lines whose place can move, switches that don't click, a mix,
  a picture. The copy in your folder is yours, so a finished module never changes because the kit did. Nothing asks you to use it.
- `kit/check.py ... --numbers FILE.md` measures a module: loudness and brightness of each sound, an effect at ten frequencies, each knob at
  five places. No test program of your own is needed for that.
- `kit/check.py ... --report FILE.md` writes the page to send along: everything the check said and measured, and three lists to fill in.
- On a Mac the check now looks inside the object file too: a call that is not allowed, a global that changes and a name visible outside are found there
  without anything to install.
- `kit/check.py --all` checks a few modules at the same time.
- The check switches choices, switches and counts while a sound plays, and warns when that clicks.
- Effects have places of their own in Atelier: a chain of four for each player and one for everything. No player is given up for one any more.
  A module needs no change for it. In such a place it gets no notes (CONTRACT.md, "An effect").

## 30 December 2026, later

- The check warns when an effect still sounds 30 s after what came in has stopped and hardly gets quieter, with any knob at its top or bottom.
- The check plays one plain sine through every effect and warns when it starts much louder than it goes on, leans to one side, or gets an edge
  from a knob or the tempo that moves. The test sound it had before has edges of its own, which hid these. They are warnings.
- A face's knob may rise to the left: `flip`. And said clearly: a picture's opacity stops at 0 and 1, so `to` may lie outside.
- An effect's sound no longer fails for a peak over full scale. The check warns when it peaks more than 9 dB above what comes in.
- A face can draw its own controls: pictures and lamps that follow a knob (`row`, `at`), `value`, six ways to draw a `curve`, `glow`, `blend`,
  two more kinds of `letters`, and a `pad` that plays a note. Everything that worked before still does. The page of `face.py` is live.
- The check warns about an svg with filters, text, masks or style sheets, which iOS may not draw.
- The app's engine plays effects: on one player before its echo and room, or on everything. CONTRACT.md, "An effect", says what one hears.
  In Atelier they stand under "Effect modules" in the list of sounds. An effect may go over full scale: the check allows it 16, an instrument 4.
- The check measures tuning, strike, and whether a held note hears press, slide and the knobs. These are warnings, so nothing that passed fails now.
- New, for modules to carry already: `faces.pencil`, what an Apple Pencil Pro does. The app does not read it yet.
- Said more clearly: how to keep a face's drawing inside its frame and off the knobs' names, and how much sound a `curve` needs.
- Atelier draws a module's own face (`look.face`): beside its pages where there is room, and over the whole screen.
- Atelier shows a module's standard pages in its colours, as **Synth** on the bench. What a player turns is kept with the song by the rows' keys.
- A copy hears the song: `AGM_PLAY`, `AGM_BEAT`, `AGM_STOP`, `AGM_KEY` and `AGM_CHORD` come from the player.
- Atelier has a module's sounds in its list of sounds, under "Synths". `apple/tools/modules.py` builds a module in (INTAKE.md, step 8).
- The app's engine plays instruments: `apple/Core/glow_agm.c`. `apple/Core/test/run.sh` plays every sound of every module in it.
- New: the unit `count` for plain whole numbers, and `show` for a picture that starts hidden and lights up.
- Said more clearly: what a copy hears when it is made in the middle of a song, and how long `open` may take (the check warns).
- The check's warning about a knob that is not heard says that it listens to the first seconds only.

## 30 December 2026: version 1, first draft

The first kit: `agm.h`, the check, the face page, the example. The app can't load a module yet, so names may still change until
the first module plays in it. After that, whatever a finished module uses keeps working.
