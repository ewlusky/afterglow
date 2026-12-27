# Handoff: where the project stands

State of 24 December 2026, when the owner paused the project until some sound packs have arrived. This page is for whoever picks
the work up, a person or an AI, with no history here. "The owner" is the owner of this repo. Where this page and the code
differ, the code is right; where it and an older note differ, this page is newer.

## The short version

- **Cacophony** (iPhone) and **Atelier** (iPad) are native apps, both on TestFlight as build 58.3. They have their real screens, the
  touch grid, 31 built-in sounds (three of them kits), twelve loops a track, chords, an arpeggiator, effects and a reader for sound packs. Atelier has the stage for three
  instruments at once.
- **ATELIER Synth** is a synthesizer of its own, app and plug-in. It is built and tested, and waits for its entry in App Store Connect.
- **Three engines that play a person's own Strobe2, Cypher2 and Equator2 preset files** are built, tested and merged. TROPIC (Equator2) plays in the
  slots of both apps; SOLO and TRIO play in the same slots, not tried on a device yet. TRIO's Euclid pad (`LAW pad` in `trio.c`) is measured and built.
- **AFTERGLOW for the FM-1** is at 0.10, not released.
- Nothing is running. Everything is merged, or saved in [parked/](parked/README.md) with what it waits for.
- **Nobody has confirmed either app on a real iPhone or iPad yet.** That comes before everything else.
- **The best next piece of work for a developer** is to measure what the three engines cost on an iPad, then to make the loops outlive the app.

## Contents

[The apps](#the-apps) · [ATELIER Synth](#atelier-synth) · [The preset engines](#the-preset-engines) · [The FM-1](#the-fm-1) ·
[Sound packs](#sound-packs) · [The private folder](#the-private-folder) · [Building, testing, sending](#building-testing-sending) ·
[Dates](#dates) · [Open points](#open-points-in-order-of-value) · [Waiting on the owner](#waiting-on-the-owner) ·
[Rules](#rules-that-hold-for-everyone) · [Starting again](#starting-again)

## The apps

Swift on a core in plain C. What each folder is, how the apps are built and what was checked: [apple/README.md](apple/README.md).
Why things are as they are, and the traps: [docs/apps-notes.md](docs/apps-notes.md), [docs/stage.md](docs/stage.md), [docs/look.md](docs/look.md).

| App | Device | Bundle id | State |
|---|---|---|---|
| Cacophony | iPhone (runs on an iPad too) | com.evanlusky.afterglow | TestFlight build 58.3 |
| Atelier | iPad | com.evanlusky.atelier | TestFlight build 58.3 |
| ATELIER Synth | iPhone, iPad, Mac, plug-in (AUv3) | com.evanlusky.synth | built and tested, no entry in App Store Connect yet |

In the code Cacophony has its old name, AFTERGLOW (its scheme in Xcode is Afterglow, the synth's is SynthApp). Build 58.3 was made from commit 55f714d; later merges changed nothing that is in
these two apps, so no newer build was sent.

**What works,** shown by tests on GitHub's Macs, in simulators and with pretend instruments: the screens in the look the owner approved;
all five dimensions of touch; 19 scales; seven touch layouts, on Atelier's screen; four tracks with twelve loops each that switch on the
bar, and "Keep that", which makes a loop of what was just played and, with nothing running, finds the speed it was played at; Undo and Redo for every change to the loops; mixer, chords, arpeggiator, effects; packs as zips (NOISE packs, kits, SFZ, and Equator
packs with open samples, made into zips by `tools/openpacks`; Equator2 presets on TROPIC, with samples and wavetables from any zip in the folder); Atelier's stage of Lightpad, LUMI keys and second Lightpad, each with its own sound. Atelier's
bench: modules to swap, move and restyle, five ready setups and a person's own.
The instruments' drivers have also run on real ones, by cable from a Windows PC.

**What is not proven:** anything on a real iPhone or iPad (sound delay, load, Bluetooth, the real instruments on iOS); two real
Lightpads at once; how it sounds, since the glide, the "Smoother room" switch and the way built-in sounds answer to pressure were measured and not listened to. The full list is
["Not checked yet"](apple/README.md#not-checked-yet); the trials that need real instruments are in [docs/hardware-trials.md](docs/hardware-trials.md).

**What a player would miss,** checked in the code:

- **Both:** recorded loops are not saved when the app closes; one song only; no export; no favourites or search; no snap to the beat;
  no groove kits; a real Lightpad shows only the grid (a kit: the drums); no touch sensitivity settings; no way to load a Scala tuning
  (`apple/Kit/GlowTouch.swift` can, no screen asks it); the sounds of the preset engines; not yet plug-ins for other music apps; no
  Ableton Link.
- **Cacophony:** the seven touch layouts.
- **Atelier's bench** ([docs/bench.md](docs/bench.md)): modules are moved from their menus, not dragged; the arp's steps are shown, not edited.
- **Atelier:** five controls named by each sound; pages on the Lightpad; one chord shape for each note of the scale; shaping each layer
  of the arpeggiator; chord and arpeggio lights on the LUMI keys.

## ATELIER Synth

Not a copy of anyone's. Two oscillators with up to eight copies each and ten shapes, one of them a wave of your own from a file or
a recording; a filter; two envelopes; two LFOs; 32 modulation routes; seven effects in any order; glide; 16 voices with MPE
touch; 23 sounds; a folder for your own. How it works and is tested: [apple/Synth/README.md](apple/Synth/README.md).
What was decided, what failed first: [docs/synth-notes.md](docs/synth-notes.md).

- **On a Mac:** `sh apple/Synth/mac.sh` builds it into the Applications folder of your home, and updates it there without touching
  your own sounds. Apple's plug-in checker passes it (`auval -v aumu syn1 EvLu`).
- **To get it onto TestFlight,** the owner makes the entry once: App Store Connect, Apps, +, New App. Platform iOS, any free name,
  English (U.S.), bundle ID "ATELIER Synth - com.evanlusky.synth", SKU `atelier-synth`, Full Access. Then here: Actions,
  "synth-testflight", Run workflow, on main. Without the entry that workflow ends green and sends nothing.
- **Never tried:** a real iPhone or iPad, GarageBand, Logic, AUM, the Mac's light mode, a saved sound through an update.
- **Before its first release:** record automation in Logic, open the project with a build that has one more parameter, and see whether
  the recorded lane moved. If it did, the parameter list has to be fixed before anyone has projects.
- **Next:** the first window on a Mac opens at the left edge; three lines that centre it wait in `parked/synth-mac-window.patch` for
  someone with a Mac.

## The preset engines

Each loads a preset file as it is and plays it as an MPE instrument. SOLO, TRIO and RACK are this project's own code; TROPIC is
[Solstice](https://github.com/sabbour/solstice) (MIT, by Ahmed Sabbour) with this project's fixes. Each is held against the original by a judge that is
not part of it, on the owner's PC. Where a law of an engine comes from is said beside it in the code (`LAW`) and written down in full in the
private folder.

| Engine | Plays | Code | Its test, on any machine | How far |
|---|---|---|---|---|
| SOLO | `.Strobe2` | [apple/Core/solo](apple/Core/solo/README.md) | `sh apple/Core/test/run.sh plain` | more than nine checks in ten pass on the sounds judged |
| TRIO | `.Cypher2` | [apple/Core/trio](apple/Core/trio/README.md) | `sh apple/Core/trio/test/run.sh` | the same, with the effects and the arpeggiator still to be judged |
| TROPIC | `.equatorpreset` (Equator 1 and 2) | [apple/Core/tropic](apple/Core/tropic/README.md) | `sh apple/Core/tropic/test/run.sh` | about eight in ten on the few sounds that need no sample files; of 277 sampled library sounds 155 are within 0.1 dB of ROLI's own recordings, 259 within 1, 272 within 2 and 274 within 3, each on the sample alternate ROLI's take was on (26 December, evening) |
| RACK | the 29 effects behind SOLO and TRIO | [apple/Core/rack](apple/Core/rack/README.md) | `sh apple/Core/test/run.sh plain` | done and tested |

`apple/Core/band` has SOLO's arpeggiator (`band_arp.c`) and TRIO's step page (`band_seq.c`, whose list of step lengths SOLO uses too).

**In the apps:** a preset of any of the three kinds is a sound like any other (`apple/Core/glow_tropic.c`, and `glow_synth.c` for SOLO and
TRIO). It comes in a zip: in a pack's manifest, or, for Strobe2 and Cypher2, simply lying in the zip. SOLO's and TRIO's first three macros
are the sound's three knobs. The load on an iPad is not known.

**Changing how an engine sounds cannot be done with this repo alone.** Its laws, the judge, the recordings and the list of what is still
off, with the next step for each engine, are in [the private folder](#the-private-folder) and on the owner's PC. Without them there
is no way to tell a better sound from a worse one, and TROPIC's `engine/` folder is written by a script that is there. The tests here only
show that an engine still runs and still does what it did.

## The FM-1

The firmware's manual is [app/README.md](app/README.md). Version 0.10 is on the owner's site as a development build and waits for
the owner to play it. What a release needs is ready in `parked/fm1-release`. The package is built only by
`.github/workflows/fm1-build.yml`. A new one goes onto the site with `node tools/fm1-native.mjs` in
[ewlusky/evanlusky.com](https://github.com/ewlusky/evanlusky.com), whose `CLAUDE.md` says how that site works.

## Sound packs

The apps read a person's own packs as zips from their Documents folder; nothing of anyone's ships with them.
[apple/README.md](apple/README.md#a-persons-own-sounds) says what the reader takes.

When an Equator or Equator2 pack arrives with open samples (a folder with its `.manifest`, its presets, and each sample set as `.wav` files
with an `.sfz` and the original key map, `.roliinstrument`):

1. Keep the pack as it came, and work on a copy. It stays on its owner's machines and devices, never in a repo, a build or a CI run.
2. `python3 tools/openpacks/openpacks.py FOLDER --check` reads every file, writes nothing, and names any set that is not sound.
   **"0 packs, 0 sample sets" means that it tested nothing,** though it ends without an error: the pack's own files are missing.
3. `python3 tools/openpacks/openpacks.py FOLDER OUT` makes the zips. [Its README](tools/openpacks/README.md) has the format, and how
   `putloops.py` finds missing loop points (`--loops`).
4. `sh apple/Core/test/real.sh OUT` has both readers read them, on the owner's own machine.
5. The zips go to a device by cable (the Finder, or Apple Devices on Windows: Files, the app) or through the Files app.

A library of one's own (folders with a `pack.json` each, whose presets' originals lie elsewhere) becomes a zip a pack with
`python3 tools/openpacks/library.py LIBRARY LISTS OUT` ([its README](tools/openpacks/README.md), "A library"). Its zips share what they hold:
`glowneeds.txt` in each says which other zip has a sample set or a wavetable that a preset asks for.

Only WAV files with an SFZ, and none of a pack's own files: zip the folder as it is. The apps read loose SFZ instruments, and step 4 tests that
zip too. Files that are locked are not opened by anything here.

A longer list, with what to check first and which sounds each pack completes, is in the private folder's `HANDOFF-PRIVATE.md`.

## The private folder

Part of the project is not in this public repo. It is a plain folder named **`afterglow-private`** on the owner's Windows PC, beside the
owner's other project folders. There is one copy and it is on no server. It took the place of a private repo, `noisier-handoff`, on 24 December 2026.

| In it | For |
|---|---|
| `README.md`, `HANDOFF-PRIVATE.md` | the way in: what to read for which work, where the engines stand, the next step for each |
| `engines/` | the laws and specifications of SOLO, TRIO and TROPIC |
| `judge/`, `scoreboard/` | the judge of the three engines, and the catalogue of sounds |
| `research/`, `memory/`, `notes/`, `lib/` | studies of the instruments and file formats, the labs' scripts, working notes |
| `history/` | the whole git history of `noisier-handoff` in one file |

The recordings the judge compares with are on the same PC and are not in the folder; its README says where.

- **What cannot go on without it:** any change to how SOLO, TRIO, TROPIC or RACK sound; judging them; the measuring labs. **Everything
  else can:** the apps, the synth, the FM-1, the pages, and putting the engines into the apps.
- An AI that works with the owner's PC: ask the owner to connect that folder, and read its `README.md` first. An AI without the PC:
  ask the owner for the one file you need.
- **What is in it stays in it.** Nothing from there goes into this repo without being read for that first.
- Comments in this repo that say `noisier-handoff` and a path (`engines/strobe2-laws.md`, `judge/README.md`) mean the same path
  in that folder.

## Building, testing, sending

These run on any Linux or Mac and need no account and no pack. The ones under `apple/Core` need clang. On Ubuntu:
`apt install clang lld libclang-rt-18-dev`. Without the last of these, put `TRIO_SAN=0` or `TROPIC_SAN=0` before the two engine tests: it leaves out
their second run, which otherwise ends with a linker error after everything has passed. The apps' core and the synth take about eight minutes each.

```sh
sh build.sh check                          # the sound engine of the apps and the FM-1 (C compiler, Node)
sh ipad/build.sh                           # the pages; then the tests in ipad/README.md
sh apple/Core/test/run.sh plain            # the apps' core, SOLO, RACK, pretend instruments (also: asan, tsan, arm64)
sh apple/Core/tools/gen.sh --check         # that the generated files are up to date
sh apple/Core/trio/test/run.sh             # TRIO
sh apple/Core/tropic/test/run.sh           # TROPIC
sh apple/Core/synth/test/run.sh            # ATELIER Synth
python3 tools/openpacks/test.py            # the pack tool (numpy, ffmpeg, Node)
```

`sh docs/cards/judge/run.sh` checks what the notes in `docs/cards` claim. It needs the network and `gh`, and ends with an error today: two checks fail and
are known ([docs/cards/README.md](docs/cards/README.md)).

The apps need a Mac with Xcode 27: ["Building it on a Mac"](apple/README.md#building-it-on-a-mac). Without a Mac, GitHub builds and tests
them (`.github/workflows/apple.yml`) on a push that changes something in the apps or the engine, and [docs/ci-and-builds.md](docs/ci-and-builds.md) says how far one gets on Linux.

**Name your branch `claude/...`.** Only `main` and branches of that name get all the builds. On `ewl/...` the apps and the synth are tested but the
FM-1 package is not built, and on a branch of any other name neither the apps nor the synth nor the FM-1 package are built unless you start it by hand under Actions.

**How a build reaches a phone.** A pull request is merged to `main`; `apple.yml` tests it; if something inside an app changed,
`testflight.yml` signs both apps and sends them to Apple. The titles of the pull requests become the notes the owner reads in
TestFlight, so write them in plain words. To send one without a change: Actions, "testflight", Run workflow, on main. The synth goes
the same way through `synth.yml` and `synth-testflight.yml`. Builds reach the owner's own testers only.

**Signing.** Apple signs in its cloud, so there is no certificate to look after. It uses one App Store Connect key, kept as secrets of
the `testflight` environment, which only `main` may use. If it is ever lost, the owner makes a new one in App Store Connect
(Users and Access, Integrations) and puts it in the same four secrets; [apple/README.md](apple/README.md#to-a-device-through-testflight) has the steps.

**Good to know.** GitHub is short of Macs, and a job can turn red because none came; `again.yml` tries twice more by itself. A separate
AI reads every pull request once when it opens (`ai-review.yml`) and leaves its findings as comments on lines.

## Dates

| When | What | What to do |
|---|---|---|
| January 2027 | a dated task for the preset engines | see "Dates" in the private folder's `HANDOFF-PRIVATE.md`, soon |
| **23 March 2027** | TestFlight build 58.3 stops opening (90 days) | send a new build. Nothing does this by itself |
| about December 2027 | the Apple Developer membership is due | the owner's Apple account has the date |

## Open points, in order of value

1. **Hear and touch both apps on real devices.** Everything else is worth more once this is known.
2. **Measure SOLO, TRIO and TROPIC on an iPad** ([The preset engines](#the-preset-engines)): Atelier's page of your own sounds shows the load.
   It also counts the blocks that came too late since the app opened. Chords no longer break up at the output
   ([docs/engine-notes.md](docs/engine-notes.md#chords-at-the-output)); measured, not yet heard on a device.
3. **Save recorded loops when the app closes,** and allow more than one song. It is the first thing a player loses. The engine can write
   loops as bytes (`agp_keep_*` in `app/ag_play.h`; the FM-1 and the iPad page use it), **but only the one loop that plays on each track, and
   loading them empties the other places.** So the format has to learn the twelve places first; then GlowCore has to offer it to the apps, and
   `Song` in `apple/App/Song.swift` to keep it.
4. **ATELIER Synth on TestFlight,** then the test in Logic before its first release.
5. **TROPIC on a real iPad.** It plays Equator and Equator2 presets in both apps' slots; the load on a device is not known yet (ATELIER's own sounds page
   shows it). Its sample sets of 16 MB and more are read from the storage (`apple/Core/glow_store.c`).
   A modulation route the engine does not have is left out and the rest plays (`tropic_left_out`), as is
   the weakest link where modulators move each other in a ring. Of a library of 3,994 presets
   3,988 play; samples of the other six are missing.
   Effects, chains, touch curves and modulators of a library go into any Equator2 sound (Add-ons, beside Mine, in both
   apps); Equator 1 sounds take none. Not tried on a device yet.
   Equator (1) presets, against 72 of the original's recordings: 50 close on every count, the tone 0.2 dB off in the median (it was 4 and 5.1 dB with
   the player's own voices). Still off: how far Slide opens a sound, very short decays, the bitcrusher's Reduce near the top, combs fed back all the way.
6. **Pages on the Lightpad** (loops, mixer, chords), and a track of its own for each snapped block, after the three hardware trials.
7. **A listening check.** All closeness so far is measured; nobody has compared by ear.
8. **Large sampled sounds from the disk for the player's own engine too** ([docs/cards/sample-streaming.md](docs/cards/sample-streaming.md)): TROPIC
   has it; not yet heard or measured on a device.
9. **The two apps as plug-ins** ([docs/cards/ios-auv3.md](docs/cards/ios-auv3.md) says what is owed), and the rest of what a player would miss.
10. Small ones in the code: what `parked/` holds, and "Not known" at the end of [docs/synth-notes.md](docs/synth-notes.md).

What is still off in the engines, and the measurements they need, are in the private folder's own list.

**Known gaps in what is written here,** small, for whoever passes by:

- `build.sh` (line 23) still calls the FM-1's package 0.3 unless `AFTERGLOW_FM1_VERSION` says otherwise, while the firmware is at 0.10.
- The hardware trials need start scripts that are on the owner's PC: they refuse to run while ROLI's own app is open, and a `rolitap` you build
  yourself does not check that. Close it first.
- Comments in the code that name `noisier-handoff lib/cards` or `lib/judge` mean `docs/cards` and `docs/cards/judge` here. Names such as `rack-q8` or
  `cypher2-q6` are questions of the engines' lab, answered in the private folder's papers or beside them on the owner's PC.
- What SOLO and TRIO cost on an iPad's processor nobody has measured.
- This page was tried on a fresh AI on 24 December 2026, once with this repo alone and once with the private folder beside it. What would mislead is put right.
  A second check of the smaller facts in `docs/` and here was cut short: where a page and the code differ, believe the code.

## Waiting on the owner

- **Both apps on the real iPhone and iPad:** install them from TestFlight, play, and say what is right and what is wrong.
- **The packs.**
- **The App Store Connect entry for ATELIER Synth** ([steps above](#atelier-synth)), then playing it: which of the 23 sounds to keep.
- **Three hardware trials** with a Lightpad and LUMI keys on a cable, a few minutes each ([docs/hardware-trials.md](docs/hardware-trials.md)).
- **Listening:** the glide, "Smoother room", the built-in sounds under pressure.
- **Playing AFTERGLOW 0.10 on the FM-1,** and saying whether it may be released.

## Rules that hold for everyone

[CLAUDE.md](CLAUDE.md) has the rules of the code ("Rules that never move"). Beyond them:

- Nothing is sent to anyone outside, and nothing is released, without the owner's yes.
- This repo and evanlusky.com are public, with their logs and pull requests. No pack, preset, recording or anything made from them, no key or token,
  and nothing personal goes in.
- Nothing plays out loud on the owner's computers unannounced, and what is opened there is closed again.
- Never write firmware to a Lightpad. Our program lives in its working memory and is gone when it is unplugged.
- An outside check decides whether work is right, never the one who did it: a test that can fail, a recording, a real instrument, a person's ears.

## Starting again

1. Read this page, then the README of the part you will work on, then the page of [docs/](docs/README.md) that names it.
2. Clone the repo and run the tests above for that part.
3. See what may have changed since: open pull requests, the last runs under Actions, the date of the TestFlight build.
4. Work on a branch named `claude/...`, open a pull request with a title in plain words, and merge when `apple` (or `synth`) has run and is green.
   Other branches still on GitHub are finished work: their pull requests are merged or closed.
5. For the sound of an engine, start in [the private folder](#the-private-folder) instead.
6. Bring this page up to date before you stop.
