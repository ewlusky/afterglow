# AFTERGLOW and ATELIER as native apps (work in progress)

On a device AFTERGLOW is called **Cacophony**. Where the project stands and what comes next: [HANDOFF.md](../HANDOFF.md).

The native iPhone and iPad apps: Swift on top of the same C engine the FM-1 and the web apps play. So far: the engine
inside an Audio Unit inside an app, checked against the web engine to the last bit, and a ROLI Lightpad and a LUMI
keyboard (the ROLI Piano M) driven through Core MIDI, checked against pretend instruments, and a reader of a person's
own sound packs, checked against the web apps' reader on made-up packs and on one person's twenty real ones: a zip in
the app's folder is a pack, and any of its sounds goes onto a track, also a pack's synth sounds that have no samples
(read as voices of the engine's own). AFTERGLOW's own screens are in: the pads, the loops, an instrument's
chords and its arp, the effects, the sounds, what a touch does to one, and the song. Nothing here has run on a real iPhone or iPad yet; the two
instruments' drivers have met the real ones from a PC, not yet through Core MIDI.

ATELIER has its first screen of its own, the stage: a keyboard with a pad on either side, each an instrument of its own
(its own sound, level and loop), all three played at once. An instrument plays the track of the seat it sits in,
whichever track is selected (`glow_source_track`), a Lightpad shows that track's grid from a driver in a view of its
own (`glow_open_views`, `glow_pad_new_at`), a LUMI that track's colours, and a seat nobody sits in is played on the
screen. Checked with pretend instruments only: three at once against the engine's own sound to the last bit, also over
ten minutes of three scripted players. Not yet with two real Lightpads; and blocks that are snapped together still come
in through one port and so play one track (`glow_source_channels` is there for giving each block channels of its own).

How long a note waits is counted in the core (`glow_waits`): from the time Core MIDI stamped on a note to the time the
frames it first sounds in are due out, for a cable's notes apart from Bluetooth's (`GlowMIDI` tells them apart by the
driver Core MIDI names). ATELIER's Instruments panel shows the median, the worst and how many waited longer than 5 ms, with the
output latency iOS reports added. The counting is tested; what the numbers are on a real iPad nobody has read yet.

| Folder | What |
|---|---|
| `Core/` | **GlowCore**: plain C between the engine in `app/` and a native host, what drives ROLI's instruments (`glow_roli.c`), and what reads a zip of sounds into the engine (`glow_zip.c`, `glow_audio.c`, `glow_packs.c`, and `glow_preset.c` for a pack's synth sounds). No Apple header: built and tested on Linux too. |
| `Core/solo/`, `Core/rack/` | **SOLO**, our own engine for presets of the ".Strobe2" kind, and **RACK**, the 29 effects that presets of the ".Strobe2" and ".Cypher2" kinds put behind their voices. Plain C, rebuilt from the makers' public manuals and from measurements of a licensed copy (each guessed constant is marked `LAW`); tested on the bench by `test/solotest.c` with a made-up preset. Both apps play them (`Core/glow_synth.c`). Their own READMEs say how they are judged. |
| `Core/trio/` | **TRIO**, an engine of our own for presets of the Cypher2 kind, measured against the original (its own README). Both apps play it (`Core/glow_synth.c`). |
| `Core/tropic/` | **TROPIC**, the engine for presets of the Equator2 kind: Solstice (MIT) with our fixes measured against the original, C++17 under a plain C face (`tropic.h`) that takes sample sets and wavetables from GlowCore's pack reader by id (its own README). In both apps: `glow_tropic.c` puts it in a slot. |
| `Core/touch/` | A touch layout for every kind of sound, and tunings from Scala's files (see "Touch layouts" below). The layouts are on ATELIER's screen; the tunings are on no screen yet. |
| `Core/synth/`, `Synth/` | **ATELIER Synth**, a synthesizer of its own beside the two apps, with a plug-in for other hosts. It shares no code with them, has its own workflows (`synth.yml`, and `synth-testflight.yml` to a device). [Its own README](Synth/README.md). |
| `AU/` | **GlowAU**: the few C functions where Apple's audio and MIDI types meet the engine. They are all that runs on the audio thread and on Core MIDI's thread: no Swift runs there. |
| `Kit/` | **GlowKit**, a Swift framework: `GlowEngine` (settings, notes, names, slots), `GlowAudioUnit` (an instrument: MIDI in, stereo out), `GlowHost` (the audio session and the app's own AVAudioEngine), `GlowMIDI` (every Core MIDI source, cable or Bluetooth; a Lightpad and a LUMI are set up and lit), `GlowSources` (the instruments behind a port, as the screens are told of them), `GlowStage` (three seats: who sits where and plays which track, remembered by the instrument's serial; the mixer with a pan for each track, the sounds and the loops' buttons, one for each track or one for the whole stage that means whoever played last; each seat's surface on the screen as a touch layout; the engine's picture for a screen, with each loop's bar, each block's battery, and what a REC for one track did while another's loop was being laid), `GlowLibrary` and `GlowSlots` (a folder of zips as a library of sounds, and which of them the engine holds), `GlowLoops` (the recorded loops, kept in a file, and another song's put in their place), `GlowTake` (what is heard, as a WAV). |
| `KitTests/` | The Audio Unit's tests: the golden scripts through its render block, with MIDI in its own event list, and inside an AVAudioEngine. A pretend Lightpad and a pretend LUMI behind Core MIDI ports, found and lit by `GlowMIDI`. And the library: the pack reader's own C test over made-up packs, and their sounds played through the unit. And an app's life (`LifecycleTests.swift`): iOS resets its audio, a host asks for another rate, the background, short memory, a zip cut short under the app. And the stage (`StageTests.swift`): who sits where, the mixer and the loops on an engine, one REC button for whoever played last, a touch layout on each seat with three fingers gliding at once, two pretend Lightpads and a LUMI each on a port of its own, and the three snapped together; it needs nothing of Apple's, so `sh apple/KitTests/linux.sh` runs it on Linux as well (with `TouchTests.swift`, `LookTests.swift` for what both apps draw and say, `DeskTests.swift` for ATELIER's screens without a screen: that everything fits in every window, that a layout plays the notes it shows, that settings stay, and `WiringTests.swift` and `WiringSongTests.swift` for the rules of its wiring table: what a fiber between two things means, and a saved song on it and back, and `WiringMovesTests.swift` for how that table moves: things dragged, thrown and bumped, fibers pulled out, linked and reeled back in), and `RoliTests.swift` puts the same three behind Core MIDI. |
| `Look/` | The look of both apps, compiled into each: colours and type, the pictures of the sounds, the loops as rings and tiles, the pads' light, the wheel of chords, an arp's rings and an effect's field (`HandViews.swift`), how an instrument's chords, arp and effects are read and set (`PlayerDials.swift`), a person's packs, each with its picture, on or off, and what kind of sound stands on which shelf (`Packs.swift`, `PacksView.swift`, and `PackKeeper.swift` over the library), and a person's songs: their files (`SongShelf.swift`) and one opened in place of another (`SongKeeper.swift`), and the recordings of what is heard, with their buttons and their list (`TakeViews.swift`). What is drawn is worked out in plain Swift as a list of shapes (`Shapes.swift`; tested by `KitTests/LookTests.swift`, on Linux too) and drawn by one shader (`Light.metal`). A sound's picture is measured from the sound itself (`Core/glow_picture.c`) on a spare engine nobody hears. The letters are Instrument Sans (`Fonts/OFL.txt`), to which `tools/accidentals.py` adds a flat and a sharp of our own: it has none. Both apps' icons are drawn by `tools/icons.py`. |
| `App/` | AFTERGLOW for the iPhone (and an iPad). `Model.swift` holds the state and talks to the engine; `Desk.swift` stands between it and what is lit, and `Guide.swift` has the one line that says what to do now. Its screens: `PlayScreen.swift` (the four instruments with their loops round them, the pads, Record near the thumb), and in the pads' place `HandsPage.swift` (an instrument's chords as a wheel, its arp as rings; both can be played), `EffectsPage.swift` (four effects on the whole mix, each a square to move a finger in), `BeatPage.swift` (a drummer for a kit: how busy each kind of drum is; `Beat.swift` tells the engine) and `LoopsPage.swift` (twelve loops for each instrument, a row for each part of the song); `SoundsPage.swift` (every sound by its picture, on thirteen shelves from Bass to Drums: the built-in ones, the synths', and those of a person's own packs that are turned on; and the packs themselves, each with its picture, on or off), `TouchPage.swift` (what a hand does to a sound, measured), `KnobsPage.swift` (every knob of a sound: a synth's own, and the twenty that every sound has, `GS_SHAPE`; `SoundKnobs.swift` has them as the song keeps them; and the four effects each player's sound goes through on its way to the mix: `Strip.swift`), `SongSheet.swift` and `InstrumentsView.swift`. `SongBody.swift` is what a song keeps beside its loops, and `Songs.swift` has the songs' screens. `Extras.swift` keeps what the song does not: how chords and arps are played, the effects, and the beat. `Shots.swift` poses them for pictures (debug builds only). |
| `Atelier/` | ATELIER for the iPad. `AtelierApp.swift` holds the model, `StageDesk.swift` stands between it and the screens (who stands in front, the settings, what is lit; `DeskShow.swift` is its "Show me", `DeskPose.swift` sets it up for the pictures that are taken of the app), and `StageGuide.swift` has the pages, where everything stands in a window of any size, and the one line that says what to do now. `StageFrame.swift` is what stays on every page: the pages' names, the key and the speed at the top; Undo, Keep that, Record, Play and Show me at the foot; the four players beside a page that is one player's. The pages: `StageView.swift` (four players on a floor, dragged to mix, held to mute; before them the pad, the keys and the pad of `Seats.swift`: what an instrument there plays, or a surface to play), `SoundPage.swift`, `ChordsPage.swift`, `EffectsPage.swift` (four effects on the whole mix, or the punch-ins of `PunchPage.swift`: sixteen pads that do something to all that plays while they are held, `../app/ag_punch.h`; a player can have them as its sound, and then its loop records them) and `LoopsPage.swift` (each player's twelve loops: the one it is at from end to end, all of them small beside it, and a number under each column that brings in a whole part of the song), and `WiringPage.swift`, "Wires": the players, what they play, the effects and Out as things on a table, with fibers between them that are pulled from a thing's corner, and the modules in a list at its left. It only hands the touches on and draws; what it does is plain code that is tested without a screen, `Wiring.swift` (the rules), `WiringMoves.swift` (how the table moves), `WiringSong.swift` (a song on to the table and back, and what a song keeps of the table besides), `WiringPlan.swift` (the page), `WiringList.swift` (the list and the hands), `WiringLife.swift` (when the song is written and read), and [parked/README.md](../parked/README.md) says what each of them holds to). How the table is to look comes from a draft of it, and is not on the page yet: `WiringWire.swift` and `WiringShapes.swift` (its thirty shapes as wireframes), `WiringLight.swift` (a frame of its light as a list), `WiringLight.metal` and `WiringSurface.swift` (the view that draws the list), `WiringCard.swift` (a card of all of it, for a picture). `tools/table` holds the judge that tests the plain ones against the draft's own files, which lie in `parked/wiring-table/draft`, and what holds a Mac's picture of the card against the draft's ([HANDOFF.md](../HANDOFF.md)). Over them: `SoundsPanel.swift` (every sound by its picture, and a person's own packs; under "Synths" the sounds of the modules that are built in: `tools/modules.py` lists their code in `Core/modules` and their drawings in `Atelier/ModuleArt.xcassets`, and `Kit/GlowInstrument.swift` reads what they say of themselves), `SongsPanel.swift` (a person's songs, each with the faces of its sounds) and `Panels.swift` (a pad's layouts, the key and the speed, the instruments and what the device reports). `Dials.swift` keeps every setting the stage does not (`Look/PlayerDials.swift`), `SongBody.swift` is what a song keeps beside its loops, `Layouts.swift` the touch layouts as shapes. `Bench.swift` and `BenchPage.swift` are the page of modules a person puts together, `BenchSynth.swift`, `SynthPages.swift` and `SynthFace.swift` a synth's own knobs there ([docs/bench.md](../docs/bench.md)). |
| `Arrange/` | ATELIER's jams: `Arrangement.swift` is the song of blocks, the take of what is played by hand and what is kept of both; `Arranging.swift` what the pages say and where things go; `JamDesk.swift` stands between them and the engine; `BuildView.swift` and `PerformView.swift` are the two pages beside the loops, `JamLook.swift` what both draw. |
| `project.yml` | The Xcode project, made by [XcodeGen](https://github.com/yonaskolb/XcodeGen): `cd apple && xcodegen generate`. |

`.github/workflows/apple.yml` runs all of it on every push: the C tests on Linux and on a Mac, the app's tests in an
iPhone simulator, and an unsigned build of both apps for a real device, checked for what App Store Connect refuses
(`tools/appcheck.sh`: icon, version, privacy manifest, and that no sound file is inside). `screens.yml`,
run by hand on the branch to be looked at, photographs both apps' screens in an iPad and two iPhone simulators, into its
log (`tools/shots.sh`).

## To a device, through TestFlight

`.github/workflows/testflight.yml` signs both apps and sends them to App Store Connect when `apple.yml` has passed on
`main` and something that is in an app has changed since the last build sent, or by hand (`gh workflow run
testflight.yml`), then waits for Apple's answer. A change to tests, tools, workflows or words alone sends nothing: the
first job, `gate`, says why. The build's notes ("What to Test" in TestFlight) are the titles of the commits since the
build before, so a pull request's title is what a tester reads: plain words pay. A build's number is the run's number
and attempt (3.1), and the run's title names the commit it built. The builds are marked for internal testing only: they
can reach nobody outside the owner's own team. No signed file is kept by GitHub, and the logs, which are public, show
errors only, without names or ids.

One Mac builds and sends both apps, and an app that cannot be built or sent does not hold the other back. GitHub is
short of Macs: a job that waits too long for one is given up, and its run turns red though nothing failed.
`.github/workflows/again.yml` starts such a job again, twice at most, for this workflow as for `apple.yml` and the
pages' tests. A second try's builds carry its own number (17.2 after 17.1). A run that failed is not taken as sent:
the next run that passes sends both apps, with everything since the last build that went out whole. On `main` a merge
does not stop the run of `apple.yml` before it (the next one waits its turn), so a build on its way is not lost to the
next merge.

There is no certificate to look after: with an App Store Connect team key (it must have Admin access; lower roles are
refused at "cloud signing"), Xcode has Apple sign in its cloud. The archive itself is made unsigned, so no development
certificate and no registered device is needed. Setting it up, once:

1. The key in the repository's environment `testflight`, which only `main` may use: secrets `ASC_KEY_P8` (the whole
   file, straight from disk: `gh secret set ASC_KEY_P8 --env testflight < AuthKey_….p8`), `ASC_KEY_ID`, `ASC_ISSUER_ID`
   and `ASC_TEAM_ID` (`node apple/tools/asc.mjs team | gh secret set ASC_TEAM_ID --env testflight`).
2. `node apple/tools/asc.mjs ids` registers the bundle ids; then the app entries (Apps, +, New App) by hand on App Store
   Connect, because Apple's API cannot make one; then `node apple/tools/asc.mjs tester EMAIL` makes the group that gets
   every build.

**The synth** has a workflow of its own, `synth-testflight.yml`, with the same key and the same rules: a commit on `main`
that `synth.yml` has passed is sent if something in the synth changed since the last build of it, and neither the synth nor
the two apps ever wait for each other. Before it asks for a Mac, `asc.mjs ready com.evanlusky.synth` registers the ids of the
app and its plug-in, looks for the app's entry, and puts the people who test the other apps into the synth's own group. While
there is no entry the run ends there and says so. To make the entry (only the account's owner can): App Store Connect, Apps,
+, New App; platform iOS; any name that is still free (it can be changed later); the bundle id `ATELIER Synth -
com.evanlusky.synth`; any word as SKU; full access. Then `gh workflow run synth-testflight.yml`, or the next change to the
synth, sends the first build.

What Apple knows of the builds, asked from a machine that has the key (`ASC_KEY_ID`, `ASC_ISSUER_ID` and the file's path
in `ASC_KEY_FILE`):

- `node apple/tools/asc.mjs apps`: each app's newest builds, whether the testers have each, until when it opens, and how
  often it was installed, opened and crashed (Apple brings these counts up to date in its own time). "VALID" alone only
  says that Apple could read a build.
- `node apple/tools/asc.mjs feedback [FOLDER]`: what testers sent from TestFlight, the newest first. A screenshot taken
  in the app can be shared as beta feedback with a few words, and after a crash TestFlight offers to share it: the
  pictures and the crash logs are saved into FOLDER. This tells of a tester's device, so it refuses to run in CI.

A TestFlight build opens for 90 days (`apps` says until when): after a quiet spell, run the workflow by hand.

## Building it on a Mac

```sh
brew install xcodegen
node apple/Core/test/packgold.mjs apple/Made/Packs   # made-up packs for the app's tests (needs Node; not needed to run the app)
cd apple && xcodegen generate && open Afterglow.xcodeproj
```

A new Mac needs these once, after Xcode from the App Store (Xcode 27.3 on macOS 27.3, tried on 23 Dec 2026):

```sh
sudo xcodebuild -license accept                   # until then git and clang refuse to run too
sudo xcodebuild -runFirstLaunch
xcodebuild -downloadPlatform iOS                  # the simulators, 9 GB
xcodebuild -downloadComponent MetalToolchain      # Look/Light.metal; Xcode comes without its compiler
brew install llvm lld                             # only for ipad/build.sh: Apple's clang makes no WebAssembly
```

Homebrew's LLVM stays out of the way until it is asked for:
`PATH="$(brew --prefix llvm)/bin:$(brew --prefix lld)/bin:$PATH" sh ipad/build.sh`. What CI's Mac job runs can be run here as
it stands in `.github/workflows/apple.yml` (job `mac-app`), without waiting for one of GitHub's Macs.
`KitTests/linux.sh` and `Core/test/run.sh` are run from a checkout with Unix line ends: on Windows, `git -c core.autocrlf=false archive` into WSL
(`run.sh` needs clang and Node there, no Swift). `KitTests/linux.sh` is for Linux only. Its tests are among the app's own on a Mac, all but ATELIER's (`DeskTests.swift`, `ArrangeTests.swift`, `WiringTests.swift`, `WiringSongTests.swift`, `WiringMovesTests.swift`, `WiringPlanTests.swift`, `WiringShelfTests.swift`, `WiringListTests.swift`, `WiringLifeTests.swift`, `WiringWireTests.swift`, `WiringLightTests.swift`).

The engine always runs at 48 kHz, as it does on the FM-1 and in the pages, so a sound is the same sound everywhere. In
the app, AVAudioEngine converts when the hardware runs at another rate. A host that runs the Audio Unit at another rate
has the engine start again at that rate, where it is: its settings are an engine's first ones again, a person's sounds
stay in their slots, and whoever holds the engine holds it still.

## What GlowCore does

- **Two copies of the engine for each instrument.** The engine keeps its state in globals, so `tools/gen.sh` compiles its
  six files once per copy with every external name renamed (`glow_rename.h`, `copies/`). One copy plays on the audio
  thread, the other answers the screens (names, colours, grid notes). Nothing of the engine is shared between threads.
  The build holds three instruments now, six copies (`GLOW_ENGINES=3 sh apple/Core/tools/gen.sh` chose that). An
  engine may have more screens' copies than one, a view each (`glow_open_views`): ATELIER's stage is one engine of
  three views and takes four of the six, which leaves two, one engine more.
- **An exact restart.** Each copy's writable state sits in its own sections, so opening an engine again gives the same
  sound to the last bit as a fresh program does.
- **Any block length from the host.** The engine always renders a fixed quantum (32 frames by default); whatever
  length the host asks for is served from that.
- **Messages without locks.** Four single-writer queues (screen, MIDI, pad, one spare) carry notes and settings to the
  audio thread with a time each; a snapshot for the meters and the clock comes back through a three-buffer mailbox.

- **A room that is dense from its first moment, as a switch** (`glow_set(g, GS_ROOM_DENSE, 0, 1)`; native builds only:
  `AG_ROOM_DENSE`). The engine's room answers a click with separate echoes for its first 150 ms, which is grain on
  drums and plucks. With the switch on, the sound reaches the room's eight lines through a diffuser (four steps of
  delays, turns and a mix of all channels), and the answer is as dense as noise after 12 ms, as long and as loud as
  before (`bench/roomtest.c`, in `sh build.sh check`). It is off until it is set, so the golden scripts and the pages'
  sound do not move. AFTERGLOW's song sheet has it as "Smoother room" (ATELIER's in the panel of the key and the speed), so
  it can be judged by ear: the owner liked it better off (25 December 2026), and off it stays.
- **Voices kept back, so that a note which gives way to another fades instead of being cut off**
  (`glow_set(g, GS_VOICE_SPARE, 0, 4)`; native builds only: `AG_SPARE`). When every voice is in use the engine starts
  a new note in another's voice, and the note that was there is cut off in one frame: on a smooth sound a click (on
  WARM PAD a step eight times what the two notes make by themselves). A bass with one voice does the same when it is
  struck again while its last note rings out. With n kept back no more than 24 - n sound on: the note that gives way
  lets go in its own voice in a few thousandths of a second while the new one starts in a free one, which is how Vital
  and the Surge team's voice manager do it. A one-voice sound struck again is handed what the note before had come to
  (its level, where its waves stood), so it is the note it was and only the cut is gone. And a chord no longer takes
  its own first notes for its last ones (of four struck while another track held every voice, one sounded).
  While no note has to give way the setting changes nothing, to the last bit.
  `bench/stealtest.c` (in `sh build.sh check`) measures all of it on every sound and on made-up pack sounds;
  `build/stealtest hear DIR` writes the same notes before and after as sound files, for an ear (a third file has
  each passage as it was and then as it is); `python3 bench/stealmut.py` is the test of that test (mistakes put into
  a copy of the engine, one at a time: each must fail a check). None is kept back until it is set, so the golden
  scripts and the pages' sound do not move; both apps keep four back (`GlowHost.voicesKeptBack`: an engine an app
  starts for its own sound), so twenty notes sound on at once where it was twenty-four. Nobody has heard it on a
  device yet.
- **Built-in sounds that answer to a finger that leans in, as a switch** (`glow_set(g, GS_PRESS, 0, 1)`; native builds
  only: `AG_PRESS`). A dozen of the 28 pitched built-in sounds hardly changed when a finger pressed harder: struck
  sounds had died away before it could. With the switch on, `LEAN` in `app/ag_sounds.h` gives each of the twelve up to
  four more routes: pressing holds the note up or brings it back, and opens it a little, each in its own way. What
  moves them is not the pressure itself but how far it goes above that of a finger which only rests
  (`app/ag_engine.c`, `lean_step`): a resting finger is never at 0 (a phone's glass reads 0.55, a light tap on a
  Lightpad 0.3, a chord the app plays 0.35; a large finger lying flat on glass 0.7 at most, `Look/FingerSize.swift`).
  So a sound that is played without leaning in is the sound it was, the other sixteen are so whatever the finger does,
  and without the switch all of them are, to the last bit (`test/glowtest.c`, `leaning`). Both apps set it (`GlowHost.leansIn`) and the pictures of the sounds are made with it;
  `GLOW_APPS_PRESS` in `Core/include/glowcore.h` at 0 takes it back in both places. Nobody has felt it on a device yet.

`include/glowcore.h` is the engine's public face and says which thread may call what.

## The Lightpad and the LUMI keyboard

Both speak ROLI's BLOCKS SysEx beside their notes. Core MIDI only carries bytes (`AU/glow_au.m`, `Kit/GlowMIDI.swift`);
what decides is C in `Core/glow_roli.c` (`include/glow_roli.h`), so it is the same in both apps and is tested on Linux:

- **A Lightpad** is driven as the FM-1 and the web apps drive it, by the engine's own driver (`app/ag_pad.c`,
  `app/ag_grid.c`): set to MPE, given the track's grid, key and scale, and our pad program is put into its memory (RAM
  only: never its firmware, never its default program; let go, it runs its own again). The screen's grid is painted on
  it in the sound's colours, and its side button steps the tracks. One Lightpad for each view of the engine: one in AFTERGLOW, two in ATELIER.
- **The chord pad** (ATELIER; `Core/glow_quads.c`, `include/glow_quads.h`, `app/ag_style.h`) alters the chords that the keys play. A tap
  on a Lightpad's side button turns the pad over to it, half a second is REC (`glow_pad_quads`, `glow_pad_turn`). Its quadrants: a colour
  (a joystick), a shape, six strings, an effect, and HOLD in the middle. `Kit/GlowQuads.swift` is the one thing that both a Lightpad and
  the glass play; `Look/QuadLight.swift` says where everything stands, and `Atelier/QuadPad.swift` is a view that needs nothing else of
  the stage. A loop keeps a chord's style as an event of its own (`LE_STYLE`), which the FM-1 and the web do not have: they refuse such a song.
- **Steer** (ATELIER; `Core/glow_steer.c`, `include/glow_steer.h`) lies behind a pad in the chord pad's place when one picks it (`glow_pad_steer`): its
  fingers move three lanes that cables come from, and no note plays. `Kit/GlowSteer.swift` is played by a Lightpad and the glass alike.
- **A packet is read to its end.** A block in API mode tells of every touch in ROLI's own words too (its protocol's
  messages 0x10 to 0x15, a button of its own as 0x20 and 0x21), beside whatever its program makes of the touch, and a
  packet is a run of messages. Both drivers used to stop at the first such word, so what stood behind it in the same
  packet was lost: a packet's acknowledgement (the screen then sent again a quarter of a second later), the side
  button, a setting told. They now read past it by its size in ROLI's protocol, as ROLI's own reader does. The pretend
  instruments can have a finger on them all the while, that word first in every packet they send, and link, load and
  answer as without. Whether a real one packs its messages so is not known: no log of ours has a finger on a pad.
- **A LUMI keyboard** lights AFTERGLOW's key and scale in the sound's colour, with the root white. A LUMI keeps what it
  is given, so it is first asked what it is (only a serial that starts LKB is touched) and what it has (all it tells
  of itself, then, one by one, what a real one leaves out of that: its mode, its modes' colour schemes, its bend
  range), and only what differs is written: on a keyboard that is already right, nothing. A setting on its way (a knob being turned) is not
  written until it stands still. The colours only show in a mode whose colour scheme is "User": a mode that has it is
  chosen, and a mode's scheme is changed only when none has. What the keyboard had when it first linked is kept in the
  app's settings (`lumi.found.<serial>`), so a person's own colours can be put back.
- **Its keys' bend and pressure.** Each of a LUMI's four modes has a switch for its keys' bend (a key pushed sideways
  bends its note, by a semitone as ROLI ships it) and one for their pressure, and with a switch off the keyboard sends
  none of it, whatever its MIDI mode (ROLI's account of the switches; both are off in its own table of defaults). A
  real one (17 December 2026) told the bend off in three of its modes, the one it was in among them: its keys would
  have bent nothing through AFTERGLOW, and nothing would have said why. So the mode the keyboard
  is in once it has linked (the one chosen for the colours, where one was chosen) gets both switched on: once, and only
  a switch the keyboard told. `glow_keys_touch` lets an app say otherwise (on, off, or as the keyboard has it). Its
  other modes keep theirs, its own mode button stays the person's, and what every mode had is kept with the rest
  (`lumi.found.<serial>`).
- **A light for every key** (`glow_keys_lights`, off until it has been tried on a real keyboard). Settings can only show
  a key and a scale. With this on, a small program of ours (`pad/AfterglowKeys.littlefoot`) goes into the LUMI's memory,
  as the Lightpad's does (RAM only), and draws the lights while ROLI's firmware goes on playing the keys: the scale in
  the sound's colour, the root white, a kit's drums each in their own, and whatever sounds lit by how loud it is, from
  the keys, a loop, the arp or a chord, another track's notes in that track's colour. None of the keyboard's light
  settings are written then. It needs firmware 1.3.0; an older one, or one that does not take the program, is lit through
  its settings as before. Let go, or the app gone for five seconds, it is as it was.
- Neither ever gets the other's messages. The same setting numbers mean other things on each (20 is the Lightpad's
  grid and the LUMI's mode, 5 the Lightpad's key and the LUMI's transpose), so each driver only talks to what it knows
  to be its own kind, by its port's name and, for the LUMI, by what it answers.

- **What is on a cable** (`glow_cable`). Blocks that are snapped together share one port, and a person can rename a
  block. So every port with one of ROLI's names is asked what is on it (their topology: each block's serial says what
  it is, and the number its messages carry), and the Lightpad and the LUMI there are each driven by their own number.
  Until a port has told, its name decides: "lightpad" in it, or "lumi" or "piano m". What is there is asked again twice
  a minute, and a block taken off lets its notes go. Each answer also says how full every block's battery is and
  whether it charges, so those are never more than half a minute old (`glow_block`, and the LUMI's driver for its own:
  `GLOW_KEYS_BATTERY`); ROLI's protocol has no other word for the battery, and ROLI's own host keeps it true the same
  way. ROLI's host calls a battery low under a fifth and high from 0.88 of full.
- **A Lightpad that goes silent** with our grid on it (it started anew, its link stalled) for six seconds is set up
  again, as soon as it is heard.

**Several instruments at once.** Every MPE instrument counts its fingers from channel 2, and the engine keeps a finger's
glide, press and slide by its channel: a Lightpad and a LUMI played together would bend each other's notes. So each
source has a number (`glow_midi_from`), and its fingers get channels of the engine's that no other source is on
(`glowcore.c` `midi_in`). One instrument alone plays exactly as before, to the last bit; two sound as with their
channels kept apart by hand (`glowtest unit` holds both). ALL NOTES OFF from one, or its cable pulled, lets only its own
notes go. Two blocks on one cable still share its channels.

## Touch layouts

Every kind of sound brings its own way to be played, on the same square of 15 x 15 cells (a Lightpad's lights, or as many
on a screen): keys in fourths, a harp to strum, a bass neck, two ribbons for a lead, chord columns for a pad, a square
that moves two macros at once, sixteen drums. The upper twelve rows play, the lower three shape the sound, always in the
same place. The app picks the layout by the sound's category; a person may choose another. The idea comes from
Embodme's Erae, whose player can make a layout for each sound; these seven are our own design. Nobody has played them on
a real Lightpad yet.

- `touch/glow_layout.c` (`include/glow_layout.h`, rules in `touch/layouts.md`): fingers in; notes, glides, slides,
  pressure and control values out, and the picture as at most 25 rectangles. It knows nothing of the engine. A layout is
  data (`touch/glow_made.c`), so an eighth is a few lines.
- `touch/glow_tune.c` (`include/glow_tune.h`, rules in `touch/tunings.md`): Scala's scale files (.scl) and keyboard
  mappings (.kbm) as 128 pitches.
- `touch/glow_play.c` (`include/glow_play.h`; `Kit/GlowTouch.swift` in Swift): the two on the engine. Each finger is an
  MPE note with the numbers the screen's grid already sends, the controls are the track's macros and the hold pedal, and
  under a tuning every pad sounds its own pitch and a glide ends in tune. Chords, the arp, kits and other instruments
  are not tuned.

The tests (`test/layout_check.c`, `tune_check.c`, `playtest.c`) hold the notes against ROLI's own grid program run in
ROLI's own virtual machine, the pitches against the Surge Synth Team's tuning-library, and what a finger plays against
the same MPE sent by hand, to the last bit. How it feels takes a person's hands.

## A person's own sounds

The web apps read a zip of sounds in the browser (`ipad/core/zip.js`, `packs.js`, `flac.js`, `library.js`). The native
apps read the same zips to the same answers, in C (`include/glow_packs.h`):

- `glow_zip.c`: a zip read where it lies, in memory or by a function of the host's (ZIP64, stored and deflated entries, a
  name found whatever its case).
- `glow_audio.c`: FLAC, WAV and AIFF decoded, and the loudness measure that levels a sound against the built-in ones.
- `glow_packs.c`: what a zip holds (a NOISE pack by its manifest, kits listed in a `renders.json`, loose SFZ
  instruments), a plan for what fits the memory a sound may take (stereo to mono, then fewer layers, then long notes
  that do not loop cut shorter, in the page's order), and a sound made ready: `glow_pack_prepare` gives a `glow_sound`,
  and `glow_put` puts it in one of the engine's 24 slots beside the built-in sounds (`include/glowcore.h`).

It is a port of the pages' code, number for number: zone numbers are kept as JavaScript keeps them and every pattern
the page matches is matched the same way, so a pack is the same instrument on the page and in the app. The one known
difference: names are compared without case for ASCII letters only. A zip made by `tools/openpacks` says in its
`glowsets.txt` where each sample set lies by its id, so packs share sets; an engine with a sampler of its own takes a set
whole and untouched (`glow_samples_open`, `glow_samples_decode`: every zone, 16 bits, each sample at its own rate), and
its wavetables the same way (`glowtables.txt`, `glow_table_open`: waves of 2048 samples).
A library's effects, chains, touch curves and modulators are in `glowmodules.txt` (`glow_scan_module`); `glow_tropic_prepare_with` puts them into an
Equator2 preset before it is opened, and both apps list them under Add-ons (`Look/AddOns.swift`). A sound with add-ons has an id of its own.
A sound file C does not decode here (Ogg, MP3) is asked of the host through a hook (`glow_decoder`): the app will hand it
to Apple's decoders.

In the apps the library is a folder of zips and nothing else (`Kit/GlowLibrary.swift`): the app's Documents folder,
which the Files app shows as AFTERGLOW's and a computer can fill over a cable. A zip can also be picked in the app or
opened with it from another app; it is copied into the folder. Every zip there is read each time the app comes to the
front; there is no database to go wrong. A sound is decoded when it is first put on a track, off the main thread, and
then held in one of the engine's 24 slots (`GlowSlots`): asked for again it is there at once, and when the slots'
samples pass the room there is, the sound asked for longest ago that no track plays makes way, before the new one is
decoded (what it will take is known from its files' first bytes). The room is four tenths of what iOS lets the app
take, between 256 MB and 2 GB. A sound takes at most 128 MB, the pages' limit, and is cut to fit exactly as a page cuts
it. A file GlowCore does not decode goes through iOS's own decoders (`AVAudioFile`), a piece at a time. The zips are
left out of the device's backups: a pack can be added again. They may lie in folders of the folder, one deep.

A zip with a `glowpack.json` is a pack of one's own (`tools/openpacks/README.md`): the library lists it as a card by that file alone, with its
picture (`cards`, `cover`), and reads what is in it only when it is `wanted`, together with the packs of recordings it needs. Its sounds
have the ids it gives them, whatever its file is called. `lend` reads one that is not wanted for a song that plays it, or to hear it.
An app that sets no `wanted` reads every one.

A zip is somebody's file and may be damaged, so nothing a file says is believed before it is checked: no size is asked
of memory that the file's own bytes could not fill.

### Equator and Equator2 presets

`glow_tropic.c` (`include/glow_tropic.h`) makes a slot's sound of TROPIC with one preset in it. The engine asks such a slot's
instrument for its frames instead of playing voices of its own (`app/ag_engine.h`, `ag_host`, in native builds only): every note
of a track, an arp or a loop goes to it on a channel of its own, with its own bend, press and slide, and the track's level, pan, mute and
knobs (the preset's first three macros) and the FX pad are over it. A preset names its sample sets and wavetables by id, and they are looked for in
every zip of the folder; a library's zips say in `glowneeds.txt` which one has what is missing. A preset is never cut to fit: it may take a
third of the slots' room, and one that is larger is not played yet. It is played once unheard for its level. ATELIER's own sounds page says how
much of its time the engine takes.

Equator (1) presets go the same way since 24 December 2026: `tropic/engine/SOURCE.md` lists what the engine does differently for them, each measured
on the original. Their first versions' names for a finger's bend, press and strike are read as today's (`tropic.cpp`). One that TROPIC does not take falls
back on its samples, or on a voice of the player's own engine, below.

### A pack's synth sounds

Some sounds of a NOISE pack have no samples: each is a preset of ROLI's Equator synthesizer (three oscillators with FM
between them, noise, two filters, five envelopes, two LFOs and a list of connections from touch, macros, envelopes and
LFOs to almost any number). The pages leave these out. TROPIC plays them (above); where it does not, the native reader has a translation
(`glow_preset.c`): the engine here is smaller (two oscillators with FM, a sub, a unison pair, noise, one filter, two
envelopes, one LFO, eight routes, three macros), so a preset is not run as it is. It is worked out as numbers at a
state of touch, by laws measured on the original (what a level, a time, a cutoff, a curve and a connection's weight
mean, and how connections to one number combine), and asked one question at a time: what is heard at a typical touch,
and what changes when the strike, the pressure, the slide, the lift, a macro, an envelope or an LFO moves alone. Each
change that matters becomes the engine's own means for it, eight of them as routes (what the playing hand does
first: the strongest of the pressure, the slide and the strike, then one for each of the three busiest macros, kept
with their names, then the pressure's and the slide's second), the rest left out.

The engine has one envelope for the level and a preset up to five, any of them on any oscillator's level, added or
one upon the other, of four kinds (one plays its course once, one goes round while the key is down). So the level is
followed through a whole note, every envelope where it is at each moment (down in a straight line, or by the curve
its slope bends it to: steep first and ever slower, or the other way round, and over on time either way), and the
engine's attack, fall, stay and release are those whose curve passes where that one does. A release that the finger's
lift makes longer or shorter is read at a lift that is neither quick nor slow. Of what is wired otherwise than the
engine is, this much is
read: two filters one after the other (the engine's is the one that shapes the sound; the other, if it is a low-pass,
is as far as it ever opens) or side by side; a filter that is switched off; the noise's own filter; ring modulation
(as a tone at the difference of the two oscillators); a slide counted from where the finger came down or from the
key's edge; the key on a number by a curve that adds, scales or limits; three oscillators of which two are a unison
pair (the pair is the engine's first oscillator and its partner, wherever the third is); FM only where its carrier
is one of the loud ones (a louder oscillator is not given up for a little of it). What does not fit is left out: a
third oscillator that is neither a unison partner nor a sub, oscillators whose levels follow different envelopes (one
curve for all, their parts as in the body of a note), pressure or slide on an attack or a fall (the engine sets both
as a note starts, when no finger has moved yet), comb and notch filters, the bit crusher and the equaliser.

What the engine learned for these voices (in native builds only, as the slots are): a route to where the level's
envelope stays under a held key (`D_SUS`: the pressure that holds a struck sound up, which most plucked sounds of
the packs have); a route whose source waits (`sq` 2 to 9: nothing for so many tenths of its way, then straight to
all of it, as most of the originals' pressure curves are drawn: half a press does nothing); a route that takes a
slide either way alike, or one way only (`sq` bits 4 and 5); a release that goes by the pressure and the slide the
finger had as it left; a voice set up to four octaves from the key (a sampled sound: two); and a fall and a release
that are over on time, as the originals' are (`ag_sound.fall`, `rel`: the time is then the whole of it, by a curve
from a straight line to one that is steep first, or slow first; the engine's own falls come ever nearer and are never
there, which is right for its own sounds and too long a tail for these).

The engine got a second kind of slot for it (`ag_pcm_slot_synth`, in native builds only: `AG_SYNTH_SLOTS`; the web
build's `engine.wasm` and the FM-1 package do not move): a slot's sound may be a synth voice instead of samples
(`glow_sound_synth`), which takes no memory. No sample says how loud a voice is, so `glow_pack_prepare` plays it once
on an engine nobody hears (middle C, a firm touch that presses on) and brings it to the level a sampled sound has;
that needs two of the build's six copies of the engine to be free: AFTERGLOW's one engine takes two, ATELIER's stage
four, so either app has room for exactly one more (when it is taken, the voice gets a usual level instead, and
`GlowReady.measured` says so). In a pack's list a synth sound stands
where the pack has it (`glow_psound.voice`, `GlowPackSound.isSynth`).

No preset of anybody's is in the repository: the tests make their own (`packgold.mjs`, "Synth Pack" and, one preset
for each way of wiring the reader knows, "Synth Ways"), a page's answer for each is that it is left out, and
`packtest.c` checks the voices on their own (what each became, that it plays as loud as the sampled sound beside it,
that pressure does what the preset says, on an engine too). Every law in the reader was measured on the original with
made-up presets, and a new one gets its made-up preset and its check. How close a translated sound comes to the
original is judged only where a person's packs and ROLI's own player are, on their PC: `tools/voices.c` plays every
synth voice of a folder of packs into files, each with the same eight touches (`sh tools/voices.sh OUT win` builds it
for a Windows PC; `voices read PRESET` says what the reader made of one preset and how it came to it), for whoever
has the original to play it the same touches and hold the two against each other.

Only made-up sounds are in the tests. No ROLI audio and nobody's pack is in this repository or in what it builds.

## An app's life

What iOS does to an app that makes sound, and what the app does about it (`Kit/GlowHost.swift`, `Kit/GlowLibrary.swift`,
`Kit/GlowMIDI.swift`; `KitTests/LifecycleTests.swift` posts what iOS would post and checks each line here):

- **The engine is made once and outlives everything of iOS's around it.** When iOS resets its media services, every
  audio object an app holds is dead. The session, the AVAudioEngine and the Audio Unit are then made again around the
  same engine (`GlowHost.rebuild`, `GlowAudioUnit.adopt`): its settings, its loops, a person's sounds in their slots
  and everyone's hold of it (Core MIDI's sources, the instruments' drivers) are untouched.
- **In the background the sound sleeps when nobody can want it.** While something is heard, or was touched a moment
  ago, it plays on. Once it has been quiet (`glow_stats.quiet`: under -80 dB) and untouched for 3 seconds with no
  instrument connected, or for ten minutes with one, the notes are let go, the AVAudioEngine stops and the session is
  given back, so that iOS can suspend the app. It wakes when the app comes back. With no instrument connected the
  notes held are let go as soon as the app leaves the screen: nobody can be holding them.
- **The recorded loops are saved as they are made** (`Kit/GlowLoops.swift`), not when the app closes: iOS ends an app that is away without a
  word. A fifth of a second after a loop closes, the audio thread copies the song out, 1 KB with every 32 frames, and it is written on a thread
  of its own, at most once a second. What is owed when the app leaves the screen is written then. The file (`Core/glow_keep.h`) is
  `Application Support/Loops/loops.song`, with the song before it beside it: a save that was cut off, a full disk or a damaged file leaves one
  of the two. The loops come back stopped. The sounds, the tempo and the key are the app's settings and kept with those; a sound whose pack is
  gone plays as a built-in one until the pack is back. Not saved: a take still being recorded, and a loop that closed in the last moment
  before the sound was interrupted (a call), until it runs again, for only the audio thread can copy it.
- **There are as many songs as a person makes,** in both apps (`Look/SongKeeper.swift`). The open one is kept as it is played; another opens only when this
  one is whole in `Application Support/Songs` (a file each: settings, chords, effects, loops), so no way of ending the app loses either. An
  opening that was cut short is finished at the next start, without undoing what was changed since (`SongShelf.rest`). A module that has settings of its own adds them to its
  app's `SongBody` as a part that may be missing: songs from before it have none, and a build that does not know it opens the song without.
- **What is heard goes into a file,** in both apps (`Kit/GlowTake.swift`, `Look/TakeViews.swift`): WAV, 48 kHz, 24 bits, from the first sound on, faded at its end. The
  loops' click and count-in are heard as ever and are not in it (`glow_heard`). Finished ones are in `Documents/Recordings`, which the Files app shows. One that was cut off (the app was ended) is mended at the
  next start (`CutTake`).
- **A call, another app's sound, a new output:** the held notes are let go when the sound is interrupted, so none
  hangs when it comes back, and the sound starts again when the interruption ends. An AVAudioEngine that does not
  start again is made again.
- **Memory:** when iOS says it is short, every one of a person's sounds that no track plays leaves its slot at once and
  the room is halved (not under 256 MB). A sound that left is decoded again when it is next asked for.
- **A zip is a person's file.** The Files app, a cable or another app may cut it short or write over it at any time. So
  what is read is the app's own copy in its Caches (a clone: on an iPhone's disk it takes no room while the two are the
  same), whose name is removed as soon as it is open. A zip from somewhere else is read the way iOS asks
  (`NSFileCoordinator`), so one in iCloud is fetched first.
- **A library may be larger than an app may map.** iOS gives an app only so much memory space, and all of a person's
  packs together may pass it. So no zip is mapped: GlowCore asks for the pieces it wants (`glow_zip_open_read`) and the
  app reads them from the open file; of each zip only its directory stays in memory.
- **Ended in the middle:** half a copy of a zip (a hidden `.part` file in the folder) and a copy not yet opened carry
  the number of the run that made them, and the next run removes what is not its own.
- **Core MIDI:** the 10 ms timer runs only while one of ROLI's instruments is there to be driven. What Core MIDI's
  thread was given for a source that has gone is kept (the newest 32) instead of freed after a guessed while.

## Checking it

```sh
sh ipad/build.sh                    # the page's engine (wasm): the judge
node apple/Core/test/golden.mjs     # the judge still gives the committed expectations
sh apple/Core/test/run.sh plain     # the native build against them (also: asan, tsan, arm64); needs Node too
sh apple/Core/tools/gen.sh --check  # the generated files are what the sources make
sh apple/tools/privacy.sh           # every required-reason API the app calls is in its privacy manifest
```

### Privacy manifest

`App/PrivacyInfo.xcprivacy` says the app tracks nobody and collects nothing, and gives Apple's reason for each
"required reason" API it calls: UserDefaults (a LUMI's own settings, CA92.1), file timestamps (when a zip in Documents
changed, C617.1), the boot-time clock (CLOCK_MONOTONIC for the instruments, 35F9.1) and free disk space (before big sample
sets are kept there, E174.1). App Store Connect refuses an
upload (ITMS-91053) that calls one not listed there, even for TestFlight. `tools/privacy.sh` (CI, `core`) fails when the
code calls a kind the manifest does not name, and `mac-app` checks that each app's device build carries the file.

`run.sh` also runs `test/rolitest.c`: a pretend Lightpad (the web apps' `ipad/test/fakepad.mjs` in C) and a pretend
LUMI keyboard that answers as a real ROLI Piano M did, with every SysEx carried as Core MIDI carries it. The Lightpad's
checks are the web apps' own (`ipad/test/lightpad.mjs`); the LUMI's include the exact bytes ROLI Dashboard sends, a
keyboard that answers nothing, one that is no LUMI (a real Seaboard Block's answer), and that nothing of the Lightpad's
ever reaches the keyboard.

`tools/rolitap.c` puts the same drivers before real instruments, from a Windows PC they are plugged into
(`sh apple/Core/tools/rolitap.sh OUT` builds `rolitap.exe` on Linux with mingw; CI builds it too). The tool has code
of its own (its gates, its buffers, what it puts back), so `run.sh` runs it as well, on Linux: `test/tapsim.c` answers
the few Windows calls it makes (`test/win/`) with the pretend instruments, time is pretend, and every way of the tool
runs in a moment, plain and under the sanitizers, down to a keyboard that acknowledges nothing and one whose modes'
switches are as the real one's were, where the tool has to put back what the driver switched on. What the tool leaves
behind is judged there too: the keyboard's settings as they were found, nothing in API mode, no port open. The
encoders of `glow_roli.c` say how much they write (`out[static N]`), and both builds stop when an array handed to one
is smaller. `rolitap look LOG` only asks: what each instrument is, and what a LUMI has. `rolitap play LOG` runs both
drivers as the app does, with an engine behind them and no sound, changes the track, the key and the scale, then puts
every setting it changed on the LUMI back as it was found and reads it back. Whatever a driver hands over is read
again before it goes out, and what is not on a short list is not sent (never a firmware packet, a reset, a name or a
program saved as the default). `rolitap lights LOG` is the trial of the LUMI's single lights: seven short parts, each
saying what to do and look for, and counting what the keyboard sent, so that part 1 (the keyboard as it is) can be held
against part 5 (the same with our program on it). It says what the mode's switches for the keys' bend and pressure
were and what the driver made of them, and sets the bends of part 1 beside those of part 5: on a keyboard whose keys
did not bend, none before and some after. On 17 December 2026 a Lightpad Block M (firmware 1.1.0) and a ROLI Piano M (1.3.9) ran
through it by cable: the Lightpad had our grid in 7.5 s (160 packets, none sent twice), the keyboard was lit in 1.7 s
and followed every change. That run is where the pretend LUMI's answers come from: a real one tells ten settings when
asked for all of them and the rest only one by one (a quarter of an hour later the same keyboard told thirty-two, its
modes' switches among them; the pretend one does either). Core MIDI and Bluetooth are not tested by it.

`test/golden/*.txt` are scripts (notes, settings, loops, effects, drums; no recorded audio). `golden.mjs` plays them
through the page's engine and writes a hash of the sound at each checkpoint into `*.expect`. `run.sh` builds the native
core with clang and wants the same hashes at a quantum of 128 frames, however the host cuts its blocks and however the
messages arrive, then checks that the 32-frame quantum gives one sound in all those ways, then runs the unit and the
thread tests.

The pack reader's judge is `test/packgold.mjs`: each run, Node makes zips of made-up packs and made-up sound files
(the page tests' own from `ipad/test/fixtures.mjs`, and odd ones: ZIP64, entries that name each other wrongly, SFZ full
of traps, kits with missing pads, damaged files) and writes down what the pages' own code answers for each: what a zip
holds, every sound made ready at six memory budgets (its record, its zones, a hash of its samples, its level), and
every sound file decoded. `test/packtest.c` must give the same lines (a level may differ in its last digits, nothing
else in anything), then plays a pack's sounds in an engine, then damages every file `GLOW_FUZZ` ways (60, more in CI
under AddressSanitizer) and wants no crash, no read past a file's end and no endless loop. Nothing of this is kept in
the repository but the two programs. The same comparison runs once more inside the iPhone simulator, on the reader as
Xcode builds it for a device (`KitTests/LibraryTests.swift`; `mac-app` makes the packs into `apple/Made/Packs` first).

A person's own packs are judged where they lie, by the same two programs: `sh apple/Core/test/real.sh FOLDER` has the
pages' code and GlowCore's read every zip in `FOLDER` and compares them in the same way (what each zip holds, and every
sound made ready, to the last bit of every sample; with shares such as `0.6,0.3,0.1` after the folder, also at those
shares of each sound's size, to see it give way). It writes nothing to the folder, keeps the pages' answers outside
the repository and removes them afterwards, and says counts. It builds no engine (`test/nocopies.c`), so the same
files make a Windows program with a cross-compiler for a PC that has none: the script's first lines say how.
`run.sh plain` runs it over the made-up packs, so it stays in working order.

The build needs `-ffp-contract=off`: with fused multiply-adds (clang's default on arm64) the sound is no longer
bit-identical to the page's.

## Not checked yet

- The dense room by ear. It is measured (echo density, length, level), and a measure is not a listener.
- Anything on a real iPhone or iPad: latency, load, Bluetooth.
- Changing songs and recording to a file on a real iPhone or iPad: how long a song with many loops takes to open, and whether a recording has gaps
  under load. In the simulator the sound is rendered when asked.
- A real Lightpad or LUMI through Core MIDI. Both drivers have run on the real instruments, but from a Windows PC by
  cable (`tools/rolitap.c`, above). Not known: the names the instruments come with over Bluetooth on iOS.
- A LUMI's switch for its keys' bend, on a real keyboard. It is written and read back on the pretend one; that a real
  one then sends bends is what `rolitap lights` is there to show (part 1 against part 5).
- How a real Lightpad or LUMI packs ROLI's own word of a touch with its other messages (see "A packet is read to
  its end"). `rolitap`'s log keeps every packet an instrument sends, to be read for that once someone has played
  one during a run.
- A Lightpad and a LUMI snapped together, on the real ones. Both light up through one port with the pretend pair, made
  from ROLI's own sources; how the two share the port's channels for their fingers is not known.
- More than one person's packs. Both readers have read the owner's twenty (on his PC, where they stayed: 167 sounds
  that play, the same in both to the last bit, also when given less memory), and made-up ones. Sounds whose samples
  lie in another zip of the library are left out by both.
- How close a pack's synth sounds come to the originals. The owner's 72 have been held against ROLI's own player on
  his PC by measure, ten times, the reader corrected after each: all 72 play, and two are the same on every count
  (tone, pitch, the level through a note, what each touch does). No ear has judged them. A sampled preset's own
  wiring (its filter, envelopes and connections around the samples) is not read at all yet: every sampled sound gets
  the same routes.
- The library on a device: the Files app and a cable filling the folder, a zip opened from another app, how long a
  large sound takes to decode, and how much memory the slots may really take on an iPhone (a sound is held in memory
  whole; a file of decoded samples mapped from disk would be the way past that). In a simulator iOS does not say how
  much memory an app may take, so the room by the device has only been seen at its fallback of 512 MB.
- An app's life on a device: a real reset of the media services (Settings, Developer, Reset Media Services), a real
  call, how soon iOS suspends the app once the sound sleeps, and whether a zip's copy is a clone there. In the tests
  the notifications are posted by hand and the AVAudioEngine renders when asked.
- Swift's strict concurrency checking is off: GlowKit says "main thread only" in words, not yet with `@MainActor`.
- As an AUv3 in another app, the unit does not yet hand its state to the host (`fullState`) or publish parameters.
- Two real Lightpads at once (tested with two pretend ones), and by ear: the glide, and how the built-in sounds answer to pressure.
- The LUMI's single lights on a real keyboard (`rolitap lights`): whether ROLI's firmware still sends glide, press and
  slide, and still minds the octave buttons, while a program of ours draws. Its simulator and the pretend LUMI cannot say.
- How a 32-frame quantum sounds next to the page's 128 (`glowtest diff` measures it).
- Denormals on the audio thread, and the jitter of Bluetooth MIDI.
