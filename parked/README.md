# Parked work

Finished or half-finished pieces that wait for something: a test on real hardware, somebody's ears, or a decision. Nothing here is
built by any workflow. Each says what it waits for. When one is taken up, it becomes a branch and a pull request and leaves this
folder; when it is settled that nobody will need it, delete it.

| Folder | What | Waits for | How to take it up |
|---|---|---|---|
| `lightpad-slide/` | ROLI's own pitch correction for a slide on the 5 x 5 grid (38 bytes in the pad's program), and two new ways of the hardware tool, `rolitap slide` and `rolitap snapped`: five commits | the trial `pad-slide` on a real Lightpad ([docs/hardware-trials.md](../docs/hardware-trials.md)) | `git am parked/lightpad-slide/pad-tune.patch` on a branch from main; it applies cleanly to a8e7db6. It changes the program the apps load into the pad's memory, and with it the web engine and the FM-1 package, so merge it only if slides are better with it |
| `lightpad-rectangles/` | a fourth way for the pad's program, "draw the host's 25 rectangles", so that the seven touch layouts can stand on a real Lightpad: 148 bytes | the same trial: how often and how late the pad tells of a touch | see below |
| `clean-saw/` | a sawtooth and pulse without false tones at the top (Signalsmith's elliptic BLEP, MIT), as a switch in the engine | an ear that misses it | see below |
| `synth-mac-window.patch` | ATELIER Synth's first window on a Mac opens in the middle of the screen, not at the left edge (three lines) | someone with a Mac to try it: `sh apple/Synth/mac.sh` | `git am parked/synth-mac-window.patch` |
| `fm1-release/` | what a signed release of the FM-1 firmware needs: The Firmware Hub's card, `release.sh`, the workflow and the picture | the owner playing AFTERGLOW 0.10 on the FM-1 and saying "release it" | see below |
| `synth-helpers/` | scripts for work on ATELIER Synth without a Mac: stand-ins for Apple's modules, a script that breaks the code on purpose to see whether the tests notice, pictures of the screen | nothing; they are tools | put your own paths in place of `/tmp/wt` (a checkout of this repo) and `/tmp/swift` (Swift for Linux). Make the folders first: `build/w` (run `core_go.sh`, then `core_breaks.py`, from inside it), `build/stub` (copy `stub/` there), `build/face/svg`; `swift_breaks.py` needs one run of `apple/Synth/KitTests/linux.sh` before it |
| `wiring-table/` | the rules of Atelier's wiring table as code with nothing of a screen in it (`rules.js`: what a fiber between two things means, what a song keeps of it), and 29 tests, nine of them named after the owner's own sentences. The app has the same rules in Swift (`apple/Atelier/Wiring.swift`), and its page Wires is built on them, drawn in plain lines for now. `stub/check.sh` type-checks that page without a Mac | the owner playing the table that Duet draws ([#344](https://github.com/ewlusky/afterglow/issues/344)) and saying that the links feel right | see below |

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

## The wiring table's rules

The owner wants Atelier's wiring as a table: instruments, sounds and effects stand on it as things, a fiber of light is pulled from
one to another, there are no ports, and the two things decide what the link means. What cannot work does not connect. Duet draws
that table; `rules.js` is only the deciding, so that a draft, the app and a saved song mean the same by a link.
`node parked/wiring-table/rules.test.js` (29 tests, on the real modules of `modules/`; nine are named after the owner's sentences).

A fiber stays between the two things it was pulled between. The table keeps only things, rows of effects and fibers, and
`read` says what they mean together: who plays what, through which row. So instrument, effect and synth can be linked in any
order and make the same song.

| Between | It means | In a song today |
|---|---|---|
| an instrument and a sound | the instrument plays it. A second sound is its second place; a third is refused | a player's two sounds |
| an instrument and an effect that is nobody's yet | the instrument goes through it, and still needs a sound | the player's chain |
| an effect of an instrument's row and a sound | that instrument plays the sound, through the row | the player's sound |
| a sound and an effect that is nobody's yet | the sound goes through it; it is the row of whoever plays the sound | the player's chain |
| a second effect and a thing that has a row | it snaps on to that row and no fiber stays: where its kind usually stands (a module's family: dynamics, tone, dirt, motion, echo, space), or at the side it is told | the order of the chain |
| an effect and an effect | the one that no fiber holds comes to the other's row, the left one first; where nobody says a side, where its kind usually stands | the order of the chain |
| an effect that is nobody's and Out | it works on everything, just before Out | the chain for everything |
| an instrument and what is its own already, or an effect in somebody's row | the instrument steers its knobs | a cable from the player, or from a hand's lanes (Steer) |
| an instrument and an instrument | the one the fiber came from steers what the other plays (one Lightpad as the wheels of another); pulled back the other way, it turns round | the same cables, into the other's seat |
| a sound and a sound | the one the fiber came from moves the other: with what its module gives (Chops its hits), or with how loud it plays | a cable from a module's port, or from its player's loudness |
| an instrument and Out, a sound and Out, an effect of a row and Out | refused, with a sentence that says what to do in its place | |

From the engine: two sounds for an instrument, four effects in a row, one row for an instrument (its two sounds share it), and a
row for each player, so two instruments that play one sound each keep their own effects. Everything that sounds reaches Out by
itself, through the row for everything. The table is another face of what a song already keeps (`fromSong`, `toSong`): an old song
opens on it, and today's cables, chains and Steer stay what they are. What a song keeps anew is where the things lie, and what
waits on the table (a sound nobody plays yet, a row that is nobody's): the table itself, beside what the song says (below).

An effect lifted out of a row goes alone: the fiber that held the row stays with the row, what moves the effect's knobs goes with
the effect.

Three of these are from the page Duet made for the owner to play with ([#344](https://github.com/ewlusky/afterglow/issues/344)), so that
the page and the app mean the same: two instruments, where an effect that comes by a fiber stands, and that every sound can move
another. Where the two still differ is said there.

Not in it yet: which knob a "steers" or "gives" fiber turns and how far (today's cables have a row and a depth from -1 to 1); the
waves (Swing, Rise, Chance) as things; which of an instrument's two sounds is the first, once a fiber is pulled out and put back.

The app has the same rules in Swift: `apple/Atelier/Wiring.swift`, beside `Cables.swift` and `Chains.swift`, importing nothing of
Apple's, with these tests one for one and in their order (`apple/KitTests/WiringTests.swift`, run by `apple/KitTests/linux.sh`). The
two say the same to every hand: random hands on a table (linking, pulling out, lifting out, setting down, putting away, a song out
and in again) were replayed on both and every answer compared, 1.7 million lines over four seeds. What one of the two is taught,
the other has to learn, and gets the same test. `rules.js` stays here for a draft in a web page; in the app the rules are behind
the page "Wires".

A saved song goes onto the table and back (`apple/Atelier/WiringSong.swift`, `apple/KitTests/WiringSongTests.swift`): each
player's one or two sounds, its row, the row for everything, and the cables as fibers that steer or move, several cables between
the same two as one fiber. Written back, a row that changed is stood anew with every effect's tag kept (so its knobs and whether
it is passed by go with it), a cable whose fiber was pulled out goes, and all the table does not show stays: a gap in a row that
was not touched, a player nobody sits at, a cable from a wave. Who plays what is not written: the stage holds the notes and the
loops, so the table says what to ask of it. The engine has no player without a sound yet; the song keeps what that player had.

How the table moves is there too, with nothing of a screen in it (`apple/Atelier/WiringMoves.swift`, a `Tabletop`;
`apple/KitTests/WiringMovesTests.swift`): things are bodies that are dragged, thrown, slide and bump, a row of effects is one body,
a fiber is a chain of points that swings between the nearest corners of its two things. A finger on a corner pulls a fiber out, and
the fiber says what the rules would make of the thing it is over; let go there it is linked and light runs down it from where it
was set down, then it pulses once; let go over nothing, or refused, it whips back into its corner. An effect alone snaps on to a
row at the side it is set down (left is first), one held still for a third of a second lifts out of its row, a drag on the empty
table moves it and two fingers zoom. Every number of how it feels is in one place (`Tabletop.Feel`), and all of them are guesses
until somebody has had a finger on it.

And the page, with nothing of a screen in it either (`apple/Atelier/WiringPlan.swift`; `apple/KitTests/WiringPlanTests.swift`): it
holds the three together. A song is opened as a table with all of it on the page, the touches are handed on, and one line says
what the fiber in the hand would mean, what a link meant or why not. A fiber that is tapped says what it does, and tapped again
at once it is pulled out; a sound or an effect from the list is dropped where the finger is, an effect with a tag no other had
while the page was open, so that it never comes with another one's knobs. What there is to draw comes in the page's own points,
however the table is seen: the things with their player and whether they are heard, the fibers with their light, the places where
a row opens. It says when the song has to be written, and writes it. The list at the left of the table and the names of things
come from the app's own modules (`apple/Atelier/WiringShelf.swift`; `apple/KitTests/WiringShelfTests.swift`, over the real
`modules/`): what plays first, then the effects in the order a row usually has them; a sound is called as the sound is, an
effect as its module is.

The page shows only what the app does today. A fiber that would steer or move a knob is not taken, and the line says that the
cables on a module's back do that (the cables a song has are shown, and can be pulled out); an instrument keeps at least one
sound, because the engine has no player without one; a sound is one thing on the table, whoever plays it. A thing that is
carried on to the list is put away, when it can be: an instrument and Out stay, an effect in a row of several is lifted out
first, an instrument's only sound stays. The plan knows the song it was laid from (`follows`): what the hands did is written only
into that song, when no finger is on the table. A song that something else changed meanwhile (another page, a letter of the
loops, an instrument's own button) is laid on the table again instead, with what waited on the old table waiting on the new
one, and the line says when a change of the hand was not kept.

A song keeps its table as the hands left it (`SongBody.wiring`, a `Wiring.Kept` in `WiringSong.swift`): the whole table, with
what waits on it and each fiber between the two things it was pulled between, and where each thing lies. A song whose table
still says what the song says, with the same instruments in the seats and each thing on it still what the app calls it, opens
as that very table. One that was changed since (by an older build, on another page, with another instrument in a seat), or
whose module was renamed or taken off the iPad, is laid as the song says, and what waited on the kept table is carried onto
it (`carry`, in both versions of the rules): a thing is the same one by its word, each lies where it lay, a row that waited
stands as it stood, and a fiber comes along only when it changes nothing of what the song says. What the song itself says
always wins. How the table was seen is not kept: a song opens with all of its table on the page. The page tells the desk what
to keep when nothing on the table moves, and when the page, the song or the app leaves the screen; the open song's table is
kept in the app's settings as its chains and cables are. An older build does not know the part and writes a song without it.

The hands on the whole page are in `apple/Atelier/WiringList.swift` (`apple/KitTests/WiringListTests.swift`): a finger that begins
on the list moves it, or carries a module across on to the table; a tap puts one where there is room; every other finger is the
table's. When the song is written and read, and what the desk is told, is in `apple/Atelier/WiringLife.swift`
(`apple/KitTests/WiringLifeTests.swift`, against a made-up desk): a picture changes nothing of the desk, what has to be told is
told right after it and once, the time the page is away is none of the table's, and a turned iPad keeps the table in view.
Only the screen itself is not tested here: `apple/Atelier/WiringPage.swift` hands the touches on and draws with plain lines, one
function for each kind of thing (`WiringDraw`), so that a better drawing takes that function's place. (That drawing is a port of
Duet's draft of the table. Its wireframes and its light are in the app's code and tested against the draft's own files, and not on
the page yet: [HANDOFF.md](../HANDOFF.md), `apple/tools/table/gold.mjs`.) The stage is asked in steps
(`Wiring.Song.Asked.steps`, done by `StageDesk.stand`): a sound that is linked is heard at once, one whose fiber is pulled out is
gone, and a second sound that becomes the first comes up with what it was turned to.

Before a Mac is asked, `sh parked/wiring-table/stub/check.sh` type-checks `WiringPage.swift` and `WiringSurface.swift` (the view
that draws the table's light) on Linux (after one run of `apple/KitTests/linux.sh`), against stand-ins for Apple's modules: the
synth's (`parked/synth-helpers/stub`) and the signatures of what the page draws with (`stub/SwiftUI-more.swift`), of Metal
(`stub/MetalKit.swift`), and of the app's own files that need a Mac (`stub/AppStub.swift`). It
shows that the page's own code holds together and names an expression that takes the compiler long, which the older Xcode of
`screens.yml` gives up on. It cannot show that Apple's calls are spelled as Apple has them: the Mac still decides.

To take it up: the look (Duet's draft: its scene, its camera and its fibers are still to be ported), a fiber that steers with a knob and a depth of its own, so that it can be made on the table,
and a player with no sound in the engine.

## The wiring table's drawing

`wiring-table/draft/` is the drawing code of the table that Duet draws, as the app's port is held against it. Look and feel are
decided in the page, which stays outside this repository; when they change there, these files change after it.

| File | What |
|---|---|
| `gl.js` | the light: one list of quads, one shader, one call |
| `wire.js` | the 31 shapes, and `GRIP`: where the mark sits that says a thing can be dragged |
| `rope.js` | a fiber: sixteen points |
| `cat.js` | what can stand on the table: names, colours, sizes |
| `table.js` | the camera (`see`, `touch`), sky, ground and sun, the hands, springs and throws |
| `things.json` | the 31 shapes at rest as points, faces and lines, made from `wire.js` |

The mark itself (an amber bead here, `bead()` in `table.js`) is being drawn anew: keep it one function, and leave it empty for now.

`table.js` is there to be read and measured, not run: the page, its rules, its sound and the compiled modules are not here. (One statement of
it is run: the loop that paints a thing's parts, which the judge below takes out of the file as it stands.) Three checks
run alone: `node parked/wiring-table/draft/names.test.cjs` (every file reads in strict mode, so no name is taken twice), `node parked/wiring-table/draft/shapes.test.cjs` (`things.json` is what `wire.js` draws, line for line) and
`node parked/wiring-table/draft/rope.test.cjs` (a fiber comes to rest, holds when it is torn about, and is reeled in).

The app's port is held against these files by `apple/tools/table/gold.mjs`, which writes what they draw and what the app's Swift must
draw as well. After new files: `node apple/tools/table/gold.mjs --write`, and the Swift follows until its tests pass
([HANDOFF.md](../HANDOFF.md)). `table.yml` runs the three checks and that judge whenever these files change.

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
