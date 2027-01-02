# CI, TestFlight and work without a Mac: what was learned

How builds go out is in [apple/README.md](../apple/README.md#to-a-device-through-testflight). This page has the traps.

## GitHub's Macs

- "The job was not acquired by Runner" means that no Mac came: nothing failed. Measured on 22 December 2026 over 17 hours: of 310 Mac jobs 119 ran. GitHub gave about 8 Macs an hour
  however many were asked for, with a median wait of 20 minutes. So ask for fewer, and ask again. `again.yml` does that twice by itself; for `screens.yml` do it by hand.
- One Mac job a workflow. `apple.yml` runs the C tests and the app's in the same one (23 to 29 of its 45 minutes at the end of December). Its Linux job `core` runs as three side by side (plain, the sanitizers, a real arm64 machine), 4 to 7 of their 30 minutes each: count them before adding a
  test.
- A merge right behind another costs no second Mac: on `main` the waiting run is replaced by the newer one, which carries both.
- **A push of `main`'s head under a branch's name starts that branch's Mac jobs for nothing.** Push it with the first new commit, or cancel the run
  (`gh api -X POST repos/ewlusky/afterglow/actions/runs/ID/cancel`).
- Never boot a simulator to take pictures on the runner `xcode-27`: it keeps the machine busy without end and its log is lost (actions/runner-images issue 15553). `screens.yml` uses macos-26.
- A cancelled or failed run of `apple.yml` on main still starts a run of `testflight.yml` and `again.yml` that skips itself. That is noise.
- A step with `continue-on-error` shows "success" whatever happened: read the log. A job's log can be read only once the job has ended.

## Pictures of the screens

`screens.yml`, by hand, on the branch to be looked at. Its inputs `ipad`, `iphone` and `small` are lists of states, or `none`; all 39 take about an hour, so name only those you need. `rows:28` waits 28 s
after the launch. The inputs' defaults name nearly all there are; the rest are in `apple/App/Shots.swift` and `apple/Atelier/DeskPose.swift` (an unknown name gives a picture of the idle screen and no error).
For the iPad `-turned` is landscape. They come out of the job's log as JPEG in base64 between `@@SHOT <scheme> <name> <width> <height>` and `@@END`; skip a line that is not pure base64. The
`-turned` ones lie on their side.

## The app's Swift without a Mac

- A Swift for Linux: the layers of the Docker image `swift:noble`, unpacked to a folder (Swift 6.4.4 worked). Put it on the PATH for `swiftc` only, and keep the system's clang for C:
  `PATH=/tmp/swift/usr/bin:$PATH CC=/usr/bin/clang sh apple/KitTests/linux.sh`. With Swift's own clang, `engine.wasm` gets another hash than CI's.
- `linux.sh` runs real tests of everything that imports nothing of Apple's. So keep logic out of files that import SwiftUI, UIKit, AVFoundation or CoreMIDI.
- The screens can be type-checked against stand-ins for Apple's modules: Tokamak (Apache 2) for SwiftUI, a page of signatures for the rest ([parked/synth-helpers](../parked/README.md) has the synth's, `parked/wiring-table/stub` the wiring page's, with a script that names the long expressions).
  About 6,000 lines checked that way compiled on a Mac at the first try. The Mac still decides.
- Xcode 26 gives up on long expressions that Xcode 27 takes. `swiftc -Xfrontend -warn-long-expression-type-checking=300` finds them; give their parts explicit types.
- XcodeGen builds on Linux too (set USER and LOGNAME).

## TestFlight

- The key's environment `testflight` serves only `main`; a run by hand on a branch is refused. In PowerShell 5 a pipe adds a mark to the front of a secret: use
  `cmd /c "gh secret set X --env testflight -R ewlusky/afterglow < file"`.
- Logs are public: never print the team id, a legal name or a mail address.
- Apple refuses to put a known tester into an internal group (409); `asc.mjs tester` makes the tester again with the group.
- "The requested app is not available" on installing, though `asc.mjs apps` says the testers have it: Apple's side (developer forum 826046, 848226, 848325), a support case for the account's owner.
- On a device a new build installs by itself only with Automatic Updates on in TestFlight.

## The AI review

`ai-review.yml` has a separate AI read each pull request once, when it opens. Its findings are comments on lines: a green check does not mean that there are none. To have it read again, the owner comments
`/ai-review again` on the pull request, or starts the workflow by hand with `pr` and `again`. On a change it judges too small it says nothing at all. It needs the secret `CLAUDE_CODE_OAUTH_TOKEN`; without it the
job ends green with a notice and nothing else depends on it.

## Habits that paid off

- Look at a pull request that should change nothing in the pages by building `ipad/dist` with and without it and comparing the two folders.
- Break the code on purpose, one place at a time, and see which test notices. It found more weak tests than reading did. The copy that is broken has to be built, or the test judges the old one.
- Two builds or two synths fed the same random events, one whole and one cut into crumbs, must agree to the last bit. That finds what a list of cases misses.
