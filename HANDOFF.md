# Handoff: where the project stands

State of 30 December 2026. For whoever picks the work up, a person or an AI, with no history here. "The owner" is the owner of this
repo. Where this page and the code differ, the code is right; where it and an older note differ, this page is newer.

## The short version

- **Cacophony** (iPhone) and **Atelier** (iPad) are native apps in private testing on TestFlight. Every merge to `main` that changes an
  app sends the next build.
- **Cacophony is an alpha.** Work on it rests until it has been played on a real iPhone. The work goes on in Atelier.
- **Atelier takes modules:** synths, drum machines and effects that come as a folder of their own, each with its own face. How to make one is in
  [modules/](modules/README.md), how one comes in is in [modules/INTAKE.md](modules/INTAKE.md). Chops and the punch-ins are in.
- **Presets of a person's own** for Strobe2, Cypher2 and Equator 1 and 2 play in both apps, on three engines: SOLO, TRIO and TROPIC.
- **ATELIER Synth,** a synthesizer of its own, is built and tested and waits for its entry in App Store Connect.
- **AFTERGLOW for the FM-1** is at 0.10, not released.
- **Nothing has been confirmed on a real iPhone or iPad yet:** sound delay, load, Bluetooth, the real instruments on iOS. That comes before
  everything else.
- **Where it goes:** Atelier becomes a modular instrument for playing live. The design, with the first slice ready to build, is
  [docs/modular-atelier.md](docs/modular-atelier.md).
- What is being worked on now is in the open pull requests. What waits for a test or a decision is in [parked/](parked/README.md).

[The apps](#the-apps) · [The preset engines](#the-preset-engines) · [ATELIER Synth](#atelier-synth) · [The FM-1](#the-fm-1) ·
[The private folder](#the-private-folder) · [Building, testing, sending](#building-testing-sending) · [What comes next](#what-comes-next) ·
[Waiting on the owner](#waiting-on-the-owner) · [Dates](#dates) · [Rules](#rules-that-hold-for-everyone)

## The apps

Swift on a core in plain C: [apple/README.md](apple/README.md) has the folders and how things work, [docs/](docs/README.md) why they are so.
In the code Cacophony has its old name, AFTERGLOW (its scheme in Xcode is Afterglow).

**What works,** shown by tests, in simulators and with pretend instruments: the touch grid with all five dimensions of touch, 31 built-in
sounds (three of them kits), 19 scales, four tracks with twelve loops each that are kept when the app closes, "Keep that" (a loop of what was
just played), loops that move with the key (drums stay), in Atelier loops by letter (whole jams of 1 to 32 bars with their own sounds, built into a song of blocks and played by hand: `app/ag_letters.h`, `apple/Arrange`), many songs, Undo and Redo, mixer, chords, arpeggiator, effects, packs as zips, search and favourites for sounds. Atelier has the stage for a
Lightpad, LUMI keys and a second Lightpad, each with its own sound, seven touch layouts, and sixteen punch-in pads (stops, rolls, reverses and more, on all that plays; held on the
Effects page, or given to a player, whose loop then records them: `app/ag_punch.h`, `apple/Atelier/PunchPage.swift`). Both record what is heard to a sound
file. The instruments' drivers have run on real ones, by cable from a Windows PC.

**Cacophony's tests:** every page has a tap test; the head of `taps/CacophonyTaps.swift` lists which. `testASongIsTheSameAfterARestart` reads 330 things
off the pages, ends the app, opens it and reads them again, and `testASongIsTheSameAfterAnother` does it with a second song in between: nothing differed.
On purpose not kept with a song: the "Smoother room" switch, which is a trial, and whether the drummer was playing.

**What a player would miss,** checked in the code:

- **Both:** snap to the beat; more than the grid on a real
  Lightpad (a kit shows its drums); settings for the touch's sensitivity; a way to load a Scala tuning (`apple/Kit/GlowTouch.swift` can);
  the apps as plug-ins; Ableton Link.
- **Cacophony:** the seven touch layouts.
- **Atelier:** a drummer (the engine's, `app/ag_groove.h`; Cacophony's Beat page plays it, `apple/App/Beat.swift`).
- **Atelier:** pages on the Lightpad; five controls named by each sound; a chord's own shape when it is
  played from pads or keys (the wheel has it); shaping each layer of the arpeggiator; chord and arpeggio lights on the LUMI keys.
- **Atelier's bench** ([docs/bench.md](docs/bench.md)): modules are moved from their menus, not dragged; the arp's steps are shown, not edited.

**How both apps draw** (`apple/Look`): `Shapes.swift` has the few shapes and `Light.metal` paints them; pads are `PadLight.swift`, the 14 effects'
drawings `EffectScene.swift`, a sound's landscape `TerrainLight.swift`, chords made by hand `ChordHand.swift`. The owner chose these from mockups on
26 December: depth or a little glow instead of flat shapes, a colour says what a part is, the effects between cute and weird. Ask before one is taken away.

**Atelier's readout** (2 January 2027; the owner chose it from five): the bar in the middle of the top, on every page. What is turned anywhere is said there,
with a line that draws what it does to the sound before and after, and so are the player's messages; at rest it shows whose sound is in front. That is why a
control has a small drawing or a sign beside it and no words or number. `Look/Trace.swift` has the lines, `TraceViews.swift` draws them, `Atelier/Told.swift`
says what of the settings was changed, and `StageDesk.tell` is the one way in: a new control that goes through `desk.turn` is said without any work.
Its letters are `Look/Fonts/AfterglowTrace-*.ttf`, the signs `Look/Signs.swift`, both our own. What a page is for is still read aloud by VoiceOver (`StageGuide.line`).
In Cacophony nothing changed.

**Nobody has listened yet** to the glide and to how built-in sounds answer to pressure: they were measured. Nor to the punch-ins inside
Atelier, and no real Lightpad or Pencil has played them.
The rest is in ["Not checked yet"](apple/README.md#not-checked-yet); the trials that need real instruments are in
[docs/hardware-trials.md](docs/hardware-trials.md).

**The owner played Atelier on the iPad mini on 2 January 2027** and was not happy with it: shallow, flat, one colour, knobs that all look alike, and a Sound page
that shows little of what the hands do. What came of that day:

- The Sound page and the keys are being built again from a draft of Duet's that the owner liked ([issue 363](https://github.com/ewlusky/afterglow/issues/363)).
  Nobody builds a second one; the engine's side of it is reviewed there.
- The piano under the chords stays where it is: nineteen white keys from C, the same under every chord the wheel makes (`ChordKeys.board` with `stays`, in Atelier
  only; Cacophony's is as it was). They are narrow on an iPad mini, 18 to 23 points: made to be seen first, and a tap on one is harder than it was.
- A pack is added from a button beside the field that finds a sound, on every view of the sounds, not only among a person's own. The files come up over any page
  (`desk.addingPack` in `StageFrame.swift`), and `desk.addPack()` is the one call for a settings button that is still to come.
- Still open from that day: the Apple Pencil as the fourth player, the arp's order and octaves, a settings button at the upper right, icons in place of sentences,
  the loops, and what did not fit the screen.

## The preset engines

Each loads a preset file as it is and plays it as an MPE instrument. In the apps such a preset is a sound like any other, out of a zip
(`apple/Core/glow_tropic.c`, and `glow_synth.c` for SOLO and TRIO).

| Engine | Plays | How far |
|---|---|---|
| [SOLO](apple/Core/solo/README.md) | `.Strobe2` | more than nine checks in ten pass on the sounds judged |
| [TRIO](apple/Core/trio/README.md) | `.Cypher2` | the same; its effects and arpeggiator are still to be judged |
| [TROPIC](apple/Core/tropic/README.md) | `.equatorpreset`, 1 and 2 | of 277 sampled library sounds 259 are within 1 dB of ROLI's own recordings and 272 within 2; of 72 Equator 1 presets 50 are close on every count. Of a library of 3,994 presets 3,988 play; samples of the other six are missing |
| [RACK](apple/Core/rack/README.md) | the 29 effects behind SOLO and TRIO | done |

- SOLO, TRIO and RACK are this project's own code. TROPIC is [Solstice](https://github.com/sabbour/solstice) (MIT, by Ahmed Sabbour) with this
  project's fixes. **`apple/Core/tropic/engine` is written by a script on the owner's PC:** an edit there is lost with its next run.
- **How an engine sounds cannot be changed with this repo alone.** Its laws, the judge, the recordings and the list of what is still off are in
  [the private folder](#the-private-folder). The tests here only show that an engine still does what it did.
- What TROPIC cannot play of a preset is left out and the rest plays (`tropic_left_out` says how many routes). Still off in Equator 1 presets: how far Slide
  opens a sound, very short decays, the bitcrusher's Reduce near the top, combs fed back all the way.
- The apps tell SOLO and TRIO the tempo but not where the song stands (`solo_song`, `trio_song` are never called), so an effect in step
  with the beat starts from wherever the engine was opened.

## ATELIER Synth

Two oscillators, a filter, two envelopes, two LFOs, 32 modulation routes, seven effects, 16 voices with MPE touch: an app and a plug-in.
[apple/Synth/README.md](apple/Synth/README.md) has how it works, [docs/synth-notes.md](docs/synth-notes.md) what was decided. On a Mac
`sh apple/Synth/mac.sh` builds it into the Applications folder of your home. Its way to TestFlight, with the steps for the entry the owner
has to make, is in [apple/README.md](apple/README.md#to-a-device-through-testflight).

**Before its first release:** record automation in Logic, open the project with a build that has one more parameter, and see whether the
recorded lane moved. If it did, the parameter list has to be fixed before anyone has projects.

## The FM-1

[app/README.md](app/README.md) is the manual. Version 0.10 is on the owner's site as a development build. What a release needs is in
`parked/fm1-release`. `.github/workflows/fm1-build.yml` alone builds the package (it comes out of the job's log, base64 after `@@FILE`, with its SHA-256); `node tools/fm1-native.mjs` in
[ewlusky/evanlusky.com](https://github.com/ewlusky/evanlusky.com) puts a new one on the site.

## The private folder

Part of the project is not in this public repo: a plain folder named **`afterglow-private`** on the owner's Windows PC. There is one copy and it
is on no server.

| In it | For |
|---|---|
| `README.md`, `HANDOFF-PRIVATE.md` | the way in: what to read for which work, where the engines stand, the next step for each |
| `engines/`, `judge/`, `scoreboard/` | the laws of SOLO, TRIO and TROPIC, the judge, the catalogue of sounds |
| `research/`, `memory/`, `notes/`, `lib/`, `history/` | studies, the labs' scripts, working notes, the git history of `noisier-handoff`, which it replaced |

Only the sound of SOLO, TRIO, TROPIC and RACK needs it; everything else goes on without. An AI that works with the owner's PC asks the owner to
connect the folder and reads its `README.md` first; one without the PC asks for the one file it needs. Nothing goes from there into this
repo without being read for that first. A comment here that names `noisier-handoff` and a path means the same path in that folder.

## Building, testing, sending

```sh
sh tools/check.sh             # the tests that run on Linux, with no account and no pack: eight to eleven minutes
sh tools/check.sh engine      # one of them (its first lines have the names)
python3 tools/same_code.py    # for a change that should change nothing a player hears: is the code still the same?
python3 modules/kit/same.py modules/<id> --from main    # the same question for one module whose code did change: is the sound the same to the last bit?
```

On Ubuntu they need `apt install clang lld ffmpeg python3-numpy` and Node; the sanitizers (`run.sh asan` and so on) also need
`libclang-rt-18-dev`, without which a run ends in a linker error. The apps need a Mac with Xcode 27
(["Building it on a Mac"](apple/README.md#building-it-on-a-mac)); without one, GitHub builds and tests them on a push.

- **Name a branch `claude/...`.** Only `main` and those get all the builds. On `ewl/...` the FM-1 package is not built, on any other name
  neither the apps nor the synth are.
- **A merge to `main` reaches the owner's phone.** `apple.yml` tests it; if something in an app changed, `testflight.yml` signs both apps and
  sends them. The first lines of the commits are the notes the owner reads there, so write them in plain words. Merge when `apple` (or
  `synth`) has run and is green; a pass on the owner's MacBook can stand for GitHub's Mac job ([CLAUDE.md](CLAUDE.md) says when). Naps and
  Duet merge without asking (the owner, 30 December 2026).
- **A red Mac job may only mean that no Mac came.** [docs/ci-and-builds.md](docs/ci-and-builds.md) has the traps of GitHub's Macs,
  TestFlight and work without a Mac.

## Who owns which files

Two sessions work here side by side, and both merge to `main` when the checks are green. If you need a change in the other's files, open an issue
whose title starts with "For Duet:" or "For Naps:".

- **Duet** (from 29 December 2026): Cacophony (`apple/App`, `taps/CacophonyTaps.swift`), and the loops: `app/ag_loops.h`,
  `apple/Kit/GlowLoops.swift`, `apple/Atelier/LoopsPage.swift` and a new `apple/Arrange`.
- **Naps:** everything else, with the module kit in `modules/`. A module's own folder belongs to whoever makes the module.

## What comes next

In this order. A **PC** marks what waits for work that is on the owner's Windows PC and not pushed: ask for it to be pushed before touching the same files.

1. **Hear and touch both apps on real devices.** The owner plays on an iPad mini (A17 Pro) with two Lightpads and LUMI keys; Cacophony only has to work on the iPhone 18 Pro Max. Everything else is
   worth more once this is known. On the same day: the load of SOLO, TRIO and TROPIC, which Atelier's page of your own sounds shows with the blocks that came too late, and the owner's own Strobe2 and Cypher2
   presets, which were not part of the tests of the last clean-up (18 old experiments came out of those engines).
2. **One way to paint the Lightpad (PC).** The chord pad and Steer open the pad's picture mode through `glow_roli.c`. The work there on pads as key caps needs the same calls. One version only.
3. **Steer** ([what it does](docs/modular-atelier.md#slice-1-steer)) is built: try it on a real Lightpad.
4. **A bus for each player** in `app/ag_engine.c`, which adds the players' voices up before the effects they share. It gives three things: punch-ins and effects on one instrument
   ([the four steps](docs/modular-atelier.md#punch-ins-on-one-instrument)) and a sound file for each player beside the whole one (`GlowTake`).
5. **The Equator test by subject (PC).** `apple/Core/tropic/test/face_test.c` is one file of 2,601 lines. An edit of `SourceProcessor.cpp` that is not committed goes in first.
6. **ATELIER Synth on TestFlight,** then the test in Logic.
7. **Pages on the Lightpad** (loops, mixer, chords), after the three hardware trials.
8. **Large sampled sounds from the disk for the player's own engine** ([docs/cards/sample-streaming.md](docs/cards/sample-streaming.md)). TROPIC has it, for sets of 16 MB and more.
9. **The two apps as plug-ins** ([docs/cards/ios-auv3.md](docs/cards/ios-auv3.md) says what is owed), and the rest of what a player would miss.

**A module can draw its own face** ([modules/CONTRACT.md](modules/CONTRACT.md), "A face the module draws"; the app's side in [docs/bench.md](docs/bench.md)). The effects' new faces are to be made
that way: the drawings and how they look are Duet's, the code that moves them is ours. The example (`atelier.eff.example`, in debug builds) is tested in the core, in the kit and in Swift,
and on the owner's MacBook with real touches (2 January 2027, in the simulator: 60 frames a second, about 1.5 ms to paint a frame, 5 MB). Nobody has yet timed it on a real iPad, and the
example is small: time a face of several hundred shapes before many are built that large.
Four effects already tell such a face true numbers, each in its `src/seen.h`: Simple Delay (the line itself, so every echo on its way can be drawn), Noise Gate, Big Reverb (20 bands a side)
and Grain Delay (fifteen grains). For that `view` grew to 256 numbers. `python3 modules/kit/same.py modules/<id> --from main` plays a module as it is and as it was and says whether the sound
is the same to the last bit; use it for every change of this kind. `python3 modules/kit/seen.py modules/<id> 128 8` prints what an effect writes, and `modules/kit/test_seen.py` holds the four
effects' numbers against sounds whose answer is known (CI runs it, and since then the modules' own tests as well).

**Atelier has a wiring table,** the page Wires, last in the header: instruments, sounds and effects stand on it as things, a fiber of light is pulled from one to another, there are
no ports, and the two things decide what the link means. [parked/README.md](parked/README.md#the-wiring-tables-rules) tells the rules, the page, and what a song keeps of the table
(the whole table as the hands left it, and where each thing lies). It is plain Swift that imports nothing of Apple's and is tested on Linux (`apple/Atelier/Wiring*.swift`,
`apple/KitTests/Wiring*Tests.swift`), all but the screen itself (`WiringPage.swift`) and the desk's few lines for it. The shapes on it are stand-ins still (`WiringDraw`): how the table looks is Duet's
and is on its way into the app (below), and the code that moves it is ours. A Mac has drawn the page (`screens.yml` with the state
`seated-wires`, [docs/ci-and-builds.md](docs/ci-and-builds.md#pictures-of-the-screens)), and a simulator's fingers have carried modules on to it, pulled fibers from their corners up
to the instruments and closed the app over it (`taps/AtelierTaps.swift`, the three tests of the wiring table: they read the table in its words and know where a module was let
go, not where the instruments stand; the list's measures and the size of a thing are written into them, so they change when those do). No person's hand has touched it, and
every number of how it moves (`Tabletop.Feel` in `WiringMoves.swift`) is a guess.
Those tests end the app without a warning, and so they found what no other test did: the loops' letters keep every player's sounds too (`desk.jams.v1`, `JamDesk.keep`), a start
goes by theirs, and they were written only while something played or when the app left the screen. A sound picked in silence was gone after such an end. The desk now keeps the
letters with the rest, a moment after a sound comes or goes (`StageDesk.look` and `keepNow`). A change to the arrangement made in silence still waits for the next note or for
the app to leave the screen.
**The table's look comes from a draft of it,** a page outside this repository on which its look and feel are decided (Duet's). The app follows the draft by a port that tests hold against the draft's own files, so that nobody has to judge by eye whether the Swift draws the same:
- `parked/wiring-table/draft/` holds the draft's drawing code as its maker hands it over (`parked/README.md` says what each file is). Never edit it here: a shape or the light is
  changed in the draft, its files are brought here anew, `node apple/tools/table/gold.mjs --write` writes what they draw now (`apple/tools/table/wire.expect`, `light.expect`), and
  the Swift is made to follow until its tests pass. (Done once: the fourth instrument became the Pencil on a sheet of glass, and the tests named the seven drawings that no longer
  agreed.) `gold.mjs` says how the expectations read and why its six lives have the numbers they have. `table.yml` runs it and the draft's own checks when the draft's files change.
- `apple/Atelier/WiringWire.swift` and `WiringShapes.swift` are the wireframe kit and the thirty shapes, `WiringLight.swift` is a frame as the list of corners and triangles the GPU
  gets, and how a wireframe is painted into it. They are plain Swift, held number for number against the draft on Linux: `WiringWireTests.swift` (every shape in six lives and three
  places, 270 drawings, and what the kit can do that no shape asks of it yet) and `WiringLightTests.swift` (every call of the light corner by corner; painted things and three whole
  cards by sums that see one corner move). The loop in which the draft's table paints a thing is taken out of its `table.js` and run as it stands: the painter's judge is the draft's
  own line, not a copy of it.
- `WiringLight.metal` and `WiringSurface.swift` draw that list: the draft's shader by hand, which nothing but a Mac runs. So there is one card of every shape and of what the light is
  made of, in Swift (`WiringCard.swift`) and for the draft's own files (`apple/tools/table/card.html`, in any browser, opened from the repository). `screens.yml` with the state
  `tablecard:12:whole` prints the app's card as it is, not shrunk; `node apple/tools/table/shot.mjs` takes the draft's picture, and `apple/tools/table/compare.py` holds the two against
  each other and says how to read what it prints. To read a later comparison by: the first one (an iPad mini's simulator against WebGL in software, 3 million pixels) had 91 in 100
  pixels the same to the last step, 99.25 within 2 steps of 255 and 99.99 within 8, and the light of each of 72 parts of the card within half a hundredth of the draft's. The two
  hundred pixels farther apart lay on rims (of a flat face, of the quad a line is drawn in), where two rasterizers may differ by a pixel; no part of the picture was off as a whole.
- The mark that says "this can be dragged" was an amber bead and is being drawn anew in the draft. The app draws none until it is handed over: `WireShape.grip` says where it sits.
- Not yet: the page itself. Next, in this order: the draft's sky, ground and sun and its camera under the page (its table is a scene that recedes to a horizon, not shapes on a flat
  sheet, so `Tabletop`'s flat camera gives way, and the tap tests' measures with it), its rope for the fibers and the light that runs along one, its springs in place of
  `Tabletop.Feel`, the list with wireframes in it, and which shape and colour each module has (`cat.js`). The draft's `table.js` is a page's code: it has to be run under Node with a
  stand-in for the page before it can judge a whole frame. The draft's maker has written down what the camera changes and every number of the feel (issue 344, 2 January 2027). The
  rules, what a song keeps and the desk stay as they are.

Still to do: a fiber that steers a knob cannot be made on the table (the cables on a module's back do that, and the table shows a song's). Ask the owner before the back of a
module is taken away for it.

Two branches are not merged and have no pull request: `claude/modular-screens` (panels that can be arranged, and saved arrangements) and `claude/chords-by-hand` (kinds and inversions of chords, and a piano that
names what you build). Both are behind `main`. Look at them before drawing Atelier's modules or chords again. The first one changes the same four pages as the punch-ins (`EffectsPage.swift`,
`SoundsPanel.swift`, `SoundPage.swift`, `StageDesk.swift`).

Small things that would mislead: `build.sh` (line 23) calls the FM-1's package 0.3 unless `AFTERGLOW_FM1_VERSION` says otherwise, though the
firmware is at 0.10. Names such as `rack-q8` or `cypher2-q6` in comments are questions of the engines' lab, answered in the private folder.

## Waiting on the owner

- **Both apps on the real iPhone and iPad:** play them, and say what is right and what is wrong. In Atelier the punch-ins too: Effects, then the pads.
  Since 30 December also the effects' drawings, the landscape on the Sound page, and a chord made by hand while the arp goes on and off.
- **The chord pad with a real Lightpad and LUMI keys:** a tap on the pad's side button turns it over. Do the colours come at the right moment, and do the four quadrants sit well under the fingers?
- **The Wires page in Atelier:** drop modules on the table, pull fibers between things, throw them about, and say what is right and what is wrong: what a link means, how far a thing
  slides, how a fiber hangs. Its plain shapes are not the look.
- **Steer with a real Lightpad:** choose it in a pad's menu, pick a knob for each way, and say whether the reach, the way back and Hold feel right.
- **The work on the PC that is not pushed:** the Lightpad as key caps, and the edit of `SourceProcessor.cpp`.
- **The App Store Connect entry for ATELIER Synth,** then which of its 23 sounds to keep.
- **Three hardware trials** with a Lightpad and LUMI keys on a cable, a few minutes each ([docs/hardware-trials.md](docs/hardware-trials.md)).
- **Playing AFTERGLOW 0.10 on the FM-1,** and whether it may be released.
- **Packs with open samples:** [what to do when one arrives](tools/openpacks/README.md#when-a-pack-arrives).

## Dates

| When | What | What to do |
|---|---|---|
| January 2027 | a dated task for the preset engines | see "Dates" in the private folder's `HANDOFF-PRIVATE.md`, soon |
| 90 days after the last build | the newest TestFlight build stops opening | send a new one. Nothing does this by itself |
| about December 2027 | the Apple Developer membership is due | the owner's Apple account has the date |

## Rules that hold for everyone

[CLAUDE.md](CLAUDE.md) has the rules of the code. Beyond them:

- Nothing is sent to anyone outside, and nothing is released, without the owner's yes.
- This repo and evanlusky.com are public, with their logs and pull requests: no pack, preset, recording or anything made from them, no key or
  token, and nothing personal goes in.
- Nothing plays out loud on the owner's computers unannounced, and what is opened there is closed again.
- Never write firmware to a Lightpad. Our program lives in its working memory and is gone when it is unplugged.
- An outside check decides whether work is right, never the one who did it: a test that can fail, a recording, a real instrument, a person's ears.
- Bring this page up to date before you stop: what changed for the next one, not what was done.
