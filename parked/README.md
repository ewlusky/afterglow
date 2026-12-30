# Parked work

Finished or half-finished pieces that wait for something: a test on real hardware, somebody's ears, or a decision. Nothing here is
built by any workflow. Each says what it waits for. When one is taken up, it becomes a branch and a pull request and leaves this
folder; when it is settled that nobody will need it, delete it.

| Folder | What | Waits for | How to take it up |
|---|---|---|---|
| `lightpad-slide/` | ROLI's own pitch correction for a slide on the 5 x 5 grid (38 bytes in the pad's program), and two new ways of the hardware tool, `rolitap slide` and `rolitap snapped`: five commits | the trial `pad-slide` on a real Lightpad ([docs/hardware-trials.md](../docs/hardware-trials.md)) | `git am parked/lightpad-slide/pad-tune.patch` on a branch from main; it applies cleanly to a8e7db6. It changes the program the apps load into the pad's memory, and with it the web engine and the FM-1 package, so merge it only if slides are better with it |
| `lightpad-rectangles/` | a fourth way for the pad's program, "draw the host's 25 rectangles", so that the seven touch layouts can stand on a real Lightpad: 148 bytes | the same trial: how often and how late the pad tells of a touch | see below |
| `clean-saw/` | a sawtooth and pulse without false tones at the top (Signalsmith's elliptic BLEP, MIT), as a switch in the engine | an ear that misses it | see below |
| `loop-first-beat/` | a new loop plays its first beat the first time round: a sketch of the fix in `app/ag_loops.h` (bug B8 in [HANDOFF.md](../HANDOFF.md#what-comes-next)) | comparing it with the looper fixes on the owner's PC that are not pushed | see below |
| `synth-mac-window.patch` | ATELIER Synth's first window on a Mac opens in the middle of the screen, not at the left edge (three lines) | someone with a Mac to try it: `sh apple/Synth/mac.sh` | `git am parked/synth-mac-window.patch` |
| `fm1-release/` | what a signed release of the FM-1 firmware needs: The Firmware Hub's card, `release.sh`, the workflow and the picture | the owner playing AFTERGLOW 0.10 on the FM-1 and saying "release it" | see below |
| `synth-helpers/` | scripts for work on ATELIER Synth without a Mac: stand-ins for Apple's modules, a script that breaks the code on purpose to see whether the tests notice, pictures of the screen | nothing; they are tools | put your own paths in place of `/tmp/wt` (a checkout of this repo) and `/tmp/swift` (Swift for Linux). Make the folders first: `build/w` (run `core_go.sh`, then `core_breaks.py`, from inside it), `build/stub` (copy `stub/` there), `build/face/svg`; `swift_breaks.py` needs one run of `apple/Synth/KitTests/linux.sh` before it |

## The Lightpad's rectangles

`mode4.patch` was made against afterglow 320d224 (22 December 2026, the pad's program version 4). It leaves 97 of the pad's 7,200 bytes
free. The slide correction above also fits beside it. It has never been on a real pad. A word in the pad's memory: x | y << 4 |
(w - 1) << 8 | (h - 1) << 12 | colour (5 6 5 bits) << 16; 0 is nothing. Touches go to the host as in 'MODE' 1.

Checked in ROLI's own virtual machine: `words.c` writes what `apple/Core/touch/glow_layout.c` draws for the seven layouts, `vm.py`
has the pad's program draw the same words, and all 225 lights are the same; `pad/same.py` found no difference in the program's
other ways over 400 random runs. To do it again: `clang -Iapple/Core -Iapple/Core/include parked/lightpad-rectangles/words.c
apple/Core/touch/glow_layout.c apple/Core/touch/glow_made.c -lm -o words && ./words > words.txt`, then `vm.py` beside it, with `v2.bin` = the
patched program and `/tmp/ag-lfc/lfc` = what `sh pad/lfc/build.sh` builds. When it goes in, it needs version 5 in the program's header, a case in `pad/test.sh` and a run of `pad/same.py`.

If the trial says touches come quickly enough, two steps make it an instrument: read 'TOU' where the instrument's MIDI
arrives, not on the screens' thread; and give `glow_play_touch` the packet's time, so that `glow_waits` counts these notes.

## A loop's first beat

`git apply parked/loop-first-beat/first-beat.patch`; it applied to main on 29 December 2026. Today a take that is closed on the bar line plays from a little after it, so a first note on the line is
silent until the second round, at each of 25 speeds from 60 to 180 bpm. With the patch the loop goes back to the line and plays at once what lies between: right at all 25. The tests of the loops, the songs and the
jam pass with it. The golden files of the loops script have to be made again (the first take comes out louder, by the beat that was missing). The web engine and the sanitizers were not run with it.
Left: "Loop it" tapped 30 ms or more after the line still skips a hit that is already past.

## The clean sawtooth

`clean-saw.patch` applies to ed9f8dc on main (22 December 2026) and no longer to today's: `ag_engine.c`, `ag_engine.h`, `glow_build.h` and the pages'
`glue.c` and `glue.h` have moved on. Apply it there and merge main into it. Measured by band (`by-band.txt`), the false tones of the plain oscillator are
where hardly anybody hears them: for a high C (1046 Hz) -40 dB at 19.7 kHz, but -73 dB under 5 kHz. Up to E7 nothing of a sawtooth or a square under 5 kHz is
louder than -68 dB (the narrowest pulse reaches -54 dB), and most sounds have a low-pass behind the oscillator. The clean one costs 7.5 ns a sample for the plain one's
1.2. What it would give: a top 2.5 to 4 dB brighter at 18 kHz, and smoother narrow pulses on high notes. `targets.txt` was written before
it was built; `cleantest.txt` is how it did against them (three missed: two for the narrow pulse on high notes, and the loudness, by 0.01 dB).

## The FM-1's release

1. Copy `fmhub.json` and `release.sh` to the top of the repo, `screen.png` to `docs/screen.png` and `release.yml` to
   `.github/workflows/`. With `docs/screen.png` in the tree, `build.sh package` makes a release build (no DEV mark), so every package
   that CI builds from then on is one.
2. Set the version in the same pull request: `VERSION` in `build.sh` (line 23) still says 0.3, and every package that CI builds takes it from
   there. Merge, and push a tag `vX.Y` with the same number. The hub's shared workflow (`zvenson/fm1-build@v1`) builds, signs and publishes it.
3. Install that exact package on an FM-1 and go back to the firmware before it, once.
4. Send the hub's form, and put the `verify` code from its mail into `fmhub.json`.

It was pull request 5. A web layout of AFTERGLOW for the iPhone was pull request 24; it was closed because the apps are native now.
