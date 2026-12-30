# AFTERGLOW, Cacophony, Atelier

*What still glows after NOISE went dark.*

The Lightpad Block and the LUMI keys were made to be played with two apps, NOISE and ROLI Studio. This repo is for those
instruments to go on without them: one sound engine in plain C with the instruments built round it, a synthesizer of its own, and
engines that play a person's own presets.

| Product | For | Where | State, 27 December 2026 |
|---|---|---|---|
| **Cacophony** (in the code: AFTERGLOW) | iPhone, after NOISE (it runs on an iPad too) | [apple/](apple/README.md) | in private testing on TestFlight; not yet confirmed on a real device |
| **Atelier** | iPad, after ROLI Studio: a Lightpad, LUMI keys and a second Lightpad at once | [apple/](apple/README.md) | the same |
| **ATELIER Synth** | iPhone, iPad, Mac, and as a plug-in (AUv3): a synthesizer of its own, with MPE touch | [apple/Synth](apple/Synth/README.md) | built and tested; waits for its App Store Connect entry |
| **AFTERGLOW for the FM-1** | the Mvave FM-1, played with a Lightpad | [the manual](app/README.md) | 0.10, in development. [Install page](https://evanlusky.com/fm1/native/#afterglow) |
| The web pages | a browser on an iPad | [ipad/](ipad/README.md) | test builds, and what the native core is held against. No new work goes there |
| **SOLO, TRIO, TROPIC** and RACK | engines that play preset files of the `.Strobe2`, `.Cypher2` and `.equatorpreset` kinds, and 29 effects | [solo](apple/Core/solo/README.md), [trio](apple/Core/trio/README.md), [tropic](apple/Core/tropic/README.md), [rack](apple/Core/rack/README.md) | tested, and play in both apps |

## Start here

- **You play an FM-1:** [the manual](app/README.md).
- **You pick up the work,** a person or an AI: [HANDOFF.md](HANDOFF.md) says where everything stands, what comes next and what waits
  for whom. [CLAUDE.md](CLAUDE.md) has the rules of the code and works for any model. [docs/](docs/README.md) has what was learned on
  the way, [parked/](parked/README.md) the pieces that wait.
- **You want to build it:** any Linux or Mac with clang and Node (more under [Building, testing, sending](HANDOFF.md#building-testing-sending)):

```sh
sh tools/check.sh                      # every test that needs no Mac
sh build.sh check                      # the sound engine, on the bench
sh ipad/build.sh                       # the web pages, into ipad/dist (needs clang and lld for WebAssembly)
sh apple/Core/test/run.sh plain        # the native apps' core
cd apple && xcodegen generate && open Afterglow.xcodeproj      # the apps: a Mac with Xcode 27
```

## What is where

| Folder | What |
|---|---|
| `app/`, `bench/`, `pad/` | the engine (`ag_engine.c`, `ag_play.c`), the FM-1 firmware round it, its tests, and the program that runs on the Lightpad |
| `apple/` | the native apps, the synth and the preset engines |
| `ipad/` | the web pages: the same engine as WebAssembly |
| `modules/` | the kit for making an instrument or effect for Atelier: [the guide](modules/README.md), the rules, a test and an example |
| `tools/` | sample banks for the FM-1 (`bank`), packs of your own (`glowpack`), open sample sets into zips for the apps (`openpacks`) |
| `docs/`, `parked/` | notes behind the code, and finished work that waits for a test or a decision |

No ROLI audio, preset or pack is in this repo or in any build of it: the apps read the packs a person owns, on that person's own
device. ROLI, NOISE, Lightpad, LUMI, Equator, Strobe2 and Cypher2 are names of ROLI and of FXpansion, which later became part of ROLI; they
are used here only to say which instruments and files this software works with. This project is not made, approved or supported by them.

## Licence

MIT, see [LICENSE](LICENSE). What was built on: [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal (the FM-1),
ROLI's [roli_blocks_basics](https://github.com/WeAreROLI/roli_blocks_basics) (ISC, the instruments' protocol) and
[Solstice](https://github.com/sabbour/solstice) by Ahmed Sabbour (MIT, under TROPIC). Each part's README names the rest.
