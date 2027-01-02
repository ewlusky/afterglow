# Working in this repo

One sound engine in plain C with the instruments built round it, a synthesizer of its own, and engines that play a person's own presets.
**Read [HANDOFF.md](HANDOFF.md) first:** it says where the project stands and what comes next. `docs/` has what was learned and measured (its README says
which page to read before which work), `parked/` the pieces that wait for a test.

| Folder | What | Its page |
|---|---|---|
| `app/`, `bench/` | the engine: `ag_engine.c`, `ag_play.c` and their headers (freestanding C, no libc), its bench, and the firmware for the Mvave FM-1 round it (`app.c`) | `app/README.md` |
| `pad/` | the program that runs on a Lightpad | `docs/cards/littlefoot.md` |
| `ipad/` | the web pages: the same engine as WebAssembly. Kept as what the native core is held against; no new work goes there | `ipad/README.md` |
| `apple/Core` | GlowCore, the engine behind a native host: instruments (`glow_roli.c`), packs (`glow_zip.c`, `glow_audio.c`, `glow_packs.c`), synth presets as voices (`glow_preset.c`), kept loops, touch layouts | `apple/README.md` |
| `apple/Core/solo`, `trio`, `rack`, `band`, `tropic` | the preset engines, which play in both apps' slots | a README in each |
| `apple/Kit`, `apple/Look`, `apple/App`, `apple/Atelier` | GlowKit (Swift), the look both apps share, and the screens of Cacophony (in the code AFTERGLOW) and Atelier | `apple/README.md` |
| `apple/Core/synth`, `apple/Synth` | ATELIER Synth, app and plug-in. It shares no code with GlowCore | `apple/Synth/README.md` |
| `modules` | the kit for making Atelier modules, and the modules. One folder each, checked by `modules/kit/check.py`; when one arrives from outside, follow `modules/INTAKE.md` | `modules/README.md` |

## Build and test

- `sh tools/check.sh` runs the tests that need no Mac; `sh tools/check.sh engine core` only those two. `apple/Core/test/run.sh` and
  `apple/Core/synth/test/run.sh` also take `asan`, `tsan` and `arm64`; CI runs those (the first one's `plain` on an arm64 machine
  instead), and what only a Mac can.
- **A change that should change nothing a player hears:** `python3 tools/same_code.py` says whether the code is still the same. For the pad's program
  it is `python3 pad/same.py OLD.bin NEW.bin`; a Lightpad has 7,200 bytes for program and heap. For a module whose code did change (a number for
  its face, say), `python3 modules/kit/same.py modules/<id> --from main` plays the old and the new and holds the sound bit for bit.
- **A change to the engine** leaves `engine.wasm` and the FM-1 package as they were unless it means to alter them; say so in the pull request when
  they move. Native builds need `-ffp-contract=off`: fused multiply-adds change the sound.
- **Swift** is built and tested by CI (`apple.yml`, on a Mac). What imports nothing of Apple's is tested on Linux as well (`apple/KitTests/linux.sh`), so
  keep logic out of files that import SwiftUI, UIKit, AVFoundation or CoreMIDI.

What has to be changed in two places:

- How a pack is read: `ipad/core` (`zip.js`, `flac.js`, `packs.js`, `library.js`) and `apple/Core/glow_*.c`. `packtest` holds one against the other.
- A new way of the tool `rolitap` gets a line in the list of `apple/Core/test/run.sh`: it reaches a person's real instruments, and nothing else runs it.
- A new law of the synth presets gets a made-up preset in "Synth Ways" (`packgold.mjs`) and a check in `packtest.c`.
- The engine gained or lost a shared name: `sh apple/Core/tools/gen.sh`. The synth's `synth_params.json` changed:
  `node apple/Core/synth/tools/gen_params.mjs`.

What must not be changed by hand or at all:

- `apple/Core/tropic/engine` is written by a script on the owner's PC: an edit there is lost with its next run.
- `apple/tools/table/wire.js` and `gl.js` are the files of the wiring table's draft, a page outside this repo where its look is decided. A change is
  made there and the file brought here anew; then `node apple/tools/table/gold.mjs --write`, and the Swift follows (`HANDOFF.md`).
- Numbers, keys and choices of the synth's parameters: a person's projects hold them.

## Branches, builds, Macs

- Name a branch `claude/...`: only those and `main` get all the builds.
- A merge to `main` that changes an app goes to the owner's phone through TestFlight, and the first lines of the commits are its notes: plain
  words. Merge only when `apple` (or `synth`) is green.
- **The owner's MacBook counts in place of GitHub's Mac job** (the owner, 30 December 2026), when it passed that very commit and what that job
  tests: both apps built and the app tests for `apple`, the plug-in's tests and its app for `synth`. GitHub's other jobs still have to pass. Say in
  the pull request which commit passed there, and what was not run. A commit pushed after it needs its own pass.
- GitHub is short of Macs: one Mac job in a workflow, and none for what Linux can show. A job "not acquired by Runner" failed nothing; `again.yml`
  asks again. `screens.yml` takes pictures of the screens, by hand only. More: `docs/ci-and-builds.md`.
- The FM-1 package is built only by `fm1-build.yml`. Do not fetch the JieLi toolchain or the AC79 SDK into a cloud session, and do not route
  around the proxy to get them.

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
- What is not public (the engines' laws, their judge, the labs) is in the folder `afterglow-private` on the owner's PC. A comment that names
  `noisier-handoff` and a path means the same path there (`lib/cards` and `lib/judge` are `docs/cards` and `docs/cards/judge` here).
- On the owner's PC: close everything you open, play nothing out loud unannounced, and do not install an old-pin
  FM-1 build straight after a new-pin one (fm1-base boot guard; all current builds are new-pin, a62027d).
