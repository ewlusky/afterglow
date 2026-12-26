# Working in this repo

One sound engine in three products, and beside it a synthesizer and preset engines with code of their own:

- `app/` + `pad/`: **AFTERGLOW on the Mvave FM-1** (fm1-base), played with a ROLI Lightpad; its manual is `app/README.md`. The engine itself is
  `app/ag_engine.c` and `app/ag_play.c` (plain freestanding C, no libc), with the Lightpad driver in `app/ag_pad.c`
  and `app/ag_grid.c`.
- `ipad/`: **ATELIER** (after ROLI Studio) and **AFTERGLOW for iPad** (after NOISE), the same C compiled to
  WebAssembly. Live test builds: evanlusky.com/atelier/ and /afterglow/ (site repo ewlusky/evanlusky.com, `public/`).
- `apple/Core/synth` + `apple/Synth`: **ATELIER Synth**, app and plug-in. `apple/Core/solo`, `trio`, `tropic`, `rack`, `band`: engines that
  play a person's own Strobe2, Cypher2 and Equator2 presets, in no app yet. Their tests: `apple/Core/test/run.sh plain`,
  `apple/Core/trio/test/run.sh`, `apple/Core/tropic/test/run.sh`.
- `apple/`: the **native iPhone and iPad apps**, on a device Cacophony (in the code AFTERGLOW) and Atelier (Swift, an AUAudioUnit around the same engine): GlowCore (`apple/Core`,
  C, with the Lightpad and LUMI keyboard drivers in `glow_roli.c` and the reader of sound packs in `glow_zip.c`,
  `glow_audio.c` and `glow_packs.c`, a port of `ipad/core/zip.js`, `flac.js`, `packs.js` and `library.js` that must
  answer as they do; beyond the pages, `glow_preset.c` reads a pack's synth sounds, which have no samples, as voices
  of the engine; `apple/Core/touch` has the touch layouts and the tunings), GlowKit (`apple/Kit`, Swift, with ATELIER's
  stage of three instruments at once in `GlowStage.swift`), the look both apps share (`apple/Look`: what is drawn is
  plain Swift, tested on Linux too) and their screens (`apple/App`, `apple/Atelier`). `apple/README.md` says what each
  folder is.

`HANDOFF.md` says where the project stands and what comes next: read it first, and bring it up to date before you stop.
`docs/` has what was learned and measured, `parked/` the pieces that wait for a test. What is not public (the laws of the
preset engines, their judge, the labs) is in one folder on the owner's PC, `afterglow-private`; "The private folder" in
`HANDOFF.md` says what is in it and which work needs it. A comment that says `noisier-handoff` and a path, or names a
file of that old repo, means the same path in that folder (`lib/cards` and `lib/judge` are `docs/cards` and `docs/cards/judge` here).

## Build and test

- `sh build.sh check`: engine, player, chords, arp and loops on the bench (C compiler + Node). `PAD=1` adds the pad
  program in ROLI's LittleFoot VM. A change to the pad program that should change nothing it does (room made, a
  function rewritten) is held against the build before it: `python3 pad/same.py OLD.bin NEW.bin`. A Lightpad has
  7,200 bytes for program and heap; `sh pad/lfc/build.sh` says how many are taken.
- `sh ipad/build.sh`, then the Node and browser tests listed in `ipad/README.md`. The page tests in WebKit on a Mac
  (`.github/workflows/ipad.yml`, job `webkit`) run only when asked for by hand (Actions, "iPad apps", Run workflow):
  the apps are native now and the owner needs no web versions, so the pages are what the native core is held against
  and test builds, and a Mac is spent on how a page sits in Safari only when someone means to change that.
- `sh apple/Core/test/run.sh plain` (also `asan`, `tsan`, `arm64`) and `sh apple/Core/tools/gen.sh --check` for the
  native core (the golden scripts, a pretend Lightpad and LUMI keyboard in `test/rolitest.c`, on Linux the Windows
  tool `tools/rolitap.c` before the same pretend ones in `test/tapsim.c`, and the pack reader against the pages' own
  in `test/packtest.c`: `test/packgold.mjs` makes the made-up packs and the pages' answers afresh each run, so
  `run.sh` needs Node); they need `sh ipad/build.sh` first only when the golden expectations are remade. A new way of
  `rolitap` gets a line in `run.sh`'s list: the tool reaches a person's real instruments, and nothing else runs it.
  A change to how the pages read a pack (`ipad/core`) is made in `apple/Core/glow_packs.c` too. A synth voice is
  tested apart (`packtest.c` `voices` and `ways`, on the made-up "Synth Pack" and "Synth Ways"): a page leaves such
  a sound out, and `packtest` prints it as the page's own line, so the comparison with the pages stays whole. What the
  reader knows of the synthesizer those presets were made for was measured on it with made-up presets: a new law gets
  a made-up preset in "Synth Ways" and a check. `apple/Core/tools/voices.c` plays every synth voice of a folder of
  packs into files, to be held against the original where a person's packs are (`sh apple/Core/tools/voices.sh OUT
  win` builds it for a Windows PC; `voices read PRESET` says how the reader came to one voice). Swift is built and
  tested only in CI (`.github/workflows/apple.yml`, job `mac-app`, runner `xcode-27`): a cloud session has no Swift
  (swift.org's Linux toolchain, 0.9 GB unpacked outside the repo, runs `linux.sh` there; SwiftUI is still only CI's).
  The exception is what imports nothing of Apple's (`GlowEngine`, `GlowSources`, `GlowStage`: who plays which track;
  `GlowTouch`): `sh apple/KitTests/linux.sh` runs `StageTests.swift` and `TouchTests.swift` wherever a `swiftc` is,
  as CI's Linux job does; a test file of that kind joins the script's `TESTS`.
  On a Mac, `node apple/Core/test/packgold.mjs apple/Made/Packs` before `xcodegen generate` gives the app's tests
  their made-up packs. A person's own packs are judged only on their own machine: `sh apple/Core/test/real.sh FOLDER`
  (both readers over every zip in the folder; what it writes stays outside the repo and is removed).
- **ATELIER Synth** (`apple/Core/synth`, `apple/Synth`; its README is `apple/Synth/README.md`) shares no code with GlowCore:
  `sh apple/Core/synth/test/run.sh` (also `asan`, `tsan`, `arm64`), and `synth.yml` on a Mac. Its parameters are one list,
  `synth_params.json`; after a change run `node apple/Core/synth/tools/gen_params.mjs`. Numbers, keys and choices that a
  person's projects hold never change.
- `python3 tools/openpacks/test.py` (numpy, ffmpeg, Node): the tool that makes the owner's Equator and Equator2 packs
  into zips for the apps, and a library of packs (`library.py`), on made-up packs. Both readers find a set by its id in a zip's `glowsets.txt` ("Open Packs"
  in `packgold.mjs`); `packtest.c` `sets` checks a set handed over whole (`glow_samples_open`), `tables` a wavetable
  (`glowtables.txt`, `glow_table_open`).
- Both native apps reach the owner's devices only through `.github/workflows/testflight.yml`: a commit on `main` that
  `apple.yml` passes, and that changes something in an app since the last build sent, is signed, sent to TestFlight
  (internal testers only) and seen through Apple's processing. So merge to `main` only what runs, and give a pull
  request a title in plain words: the titles since the build before are that build's notes, which the owner reads in
  TestFlight. `apple/README.md` ("To a device, through TestFlight") has the setup, and how to ask Apple what became of
  a build and what a tester sent back (`apple/tools/asc.mjs apps`, `feedback`). The synth goes the same way by a workflow
  of its own, `synth-testflight.yml`, after `synth.yml`.
- GitHub is short of Macs: a job that waits too long for one is given up ("was not acquired by Runner"), which turns a
  run red though nothing failed. `.github/workflows/again.yml` starts such jobs again, twice at most; after that,
  "Re-run failed jobs" by hand does the same. So ask for a Mac sparingly: one Mac job in a workflow, and none for what
  a Linux job can show. On a branch a newer push stops the run before it; on `main` the next run of `apple.yml` waits
  for the one before, so a merge never costs the build that was on its way. Pictures of both apps' screens in
  simulators are taken by `.github/workflows/screens.yml`, by hand, on the branch to be looked at
  (`apple/tools/shots.sh`; they come out of the job's log, JPEG in base64 between `@@SHOT` and `@@END`).
- The FM-1 package is built only by `.github/workflows/fm1-build.yml` (it runs on every push to `main` and
  `claude/**`). Do not fetch the JieLi toolchain or AC79 SDK into a cloud session, and do not route around the proxy
  to get them. The package comes out of the job log (`@@FILE` base64 between markers, SHA-256 printed).
- Engine changes keep the web build's `engine.wasm` and the FM-1 package unchanged unless the change means to alter
  them; say so in the PR when they move. Native builds compile the engine with `-ffp-contract=off` (arm64 FMA
  contraction changes the sound).

## Rules that never move

- No ROLI audio, no pack from anyone's library and no sample bank made from them ever enters this repo, a build, a
  release or a CI artifact. Tests use made-up signals and packs. The same goes for a preset of anyone's pack, what a
  translator makes of one, and tables measured from ROLI's waves: the repo holds what a preset's numbers mean, never
  a preset.
- Signed iOS builds carry device identifiers: never upload one as a public artifact or release. Signing keys live in
  GitHub secrets only and are never printed.
- No GPL or AGPL code in this MIT repo: from such projects (Surge, Vital, Cardinal, JUCE's AGPL edition ...) take
  ideas, measurements and algorithms in our own words, never code.
- ROLI's names and logos are not used as product names; READMEs name the hardware with a disclaimer.
- On the owner's PC: close everything you open, play nothing out loud unannounced, and do not install an old-pin
  FM-1 build straight after a new-pin one (fm1-base boot guard; all current builds are new-pin, a62027d).
