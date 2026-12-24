---
card: ios-app
read-when: changing the app around the engine (GlowHost, GlowLibrary/GlowSlots, GlowMIDI timers, SwiftUI screens), its Info.plist/project.yml, or preparing any TestFlight/App Store upload
verified: 17 Dec 2026 by reading afterglow main 052013c, lifecycle rows again at main 1b3328d (PR 33: each row has a test in apple/KitTests/LifecycleTests.swift that passes in the simulator; no device yet). Sources: SOURCES.tsv (rows claude-code-apple-skills, ios-app-genesis-mega-prompt, claude-code-ios-dev-guide), checked by an outside review whose findings were re-read in the code. Apple facts [unverified here] until a device run.
---
# The app around the engine: lifecycle, memory, files, App Store readiness

ios-auv3.md covers the render thread. This card covers what kills a correct engine on a real phone.

## Upload gates (fail before review, not at it)
1. **Privacy manifest** App/PrivacyInfo.xcprivacy, kept honest by `sh apple/tools/privacy.sh` (CI core). Every
   required-reason API needs a reason code, or the upload is refused (ITMS-91053): UserDefaults CA92.1, file
   timestamps in our container C617.1, CLOCK_MONOTONIC/mach_absolute_time/systemUptime 35F9.1, disk space 85F4.1.
   A new call to any of them = a new entry (afterglow PR 31).
2. Info.plist already has ITSAppUsesNonExemptEncryption false (else every TestFlight build waits on a questionnaire),
   NSBluetoothAlwaysUsageDescription, all four iPad orientations.
3. App Review notes (write before the first external TestFlight): why background audio (a synth played from
   MIDI keeps sounding), that a Lightpad/LUMI is optional and the screen pads play without one, a demo video, a
   privacy-policy URL on evanlusky.com. Guideline 2.5.4 rejects background audio that is not audible.

## Lifecycle: every system event has a written answer and a test that fires it
| event | the app must |
|---|---|
| interruption began / ended | all-notes-off; resume on ended |
| media services reset | rebuild everything: session category, AVAudioEngine, the AU, and re-point MIDI + slots (old objects are dead) |
| route/config change | restart; the rate may change (engine coefficients) |
| background | if no MIDI source and nothing sounds: stop engine, deactivate session, pause timers; else keep playing |
| memory warning | evict every sound no track plays, then pump |
How afterglow answers each row since PR 33 (main 1b3328d; apple/README.md "An app's life" has the prose):
- **One engine, made once.** GlowHost keeps the GlowEngine; everything of iOS's is rebuilt around it
  (`GlowHost.rebuild`, `GlowAudioUnit.adopt(engine)` hands it to the next unit made). So MIDI, the drivers and the slots
  are never re-pointed: they hold the same `glow *`. Do not add a second owner of the engine's lifetime.
- **Another rate** = `glow_reopen(g, cfg)`: same pointer, settings start again, each slot keeps its sound. Only while
  nothing renders and no other thread sends (an AU before allocateRenderResources). The app itself stays at 48 kHz.
- **Background:** sleep when `GlowHost.sleeps(quiet, untouched, instrument)`: quiet = `glow_stats.quiet` frames under
  -80 dB (1e-4), untouched = seconds since `stats.events` last moved; 3 s with no MIDI source, 600 s with one.
  `GlowEngine.letGo()` (PE_LINK_LOST) before every stop: held notes end, loops play on. Measured on the bench: every
  built-in sound is quiet within 6 s of letGo (NIGHT DRONE is the longest, 5.3 s), sound 0 within 3.3 s.
- **Memory:** `GlowSlots.room()` = 40 % of os_proc_available_memory(), 256 MB..2 GB (0 in a simulator: 512 MB);
  `load` makes way before decoding from `GlowLibrary.plannedBytes` (exact for files GlowCore decodes, an over-estimate
  for files only iOS decodes) beside `glow_sounds_bytes` (counts what the audio thread has not let go of yet);
  `shed()` on a memory warning, limit halved.
- **Files:** GlowZip maps `Caches/GlowZips/<pid>-<uuid>.zip` (FileManager.copyItem: a clone on APFS) and unlinks it at
  once; `.part` files and shadows carry the pid and the next launch sweeps what is not its own.
- **Testing lifecycle without hardware:** `GlowHost.manualFrames = 512` makes its AVAudioEngine render offline
  (`host.audio.renderOffline`), no AVAudioSession call; post the notifications by hand (reset, didEnterBackground,
  didBecomeActive, memory warning). stop() then start() keeps manual rendering mode (seen passing on xcode-27).
Still open: @MainActor + SWIFT_STRICT_CONCURRENCY; AUv3 fullState/parameter tree; a real reset, call and suspension on
a device; whether Core MIDI's client survives a media-services reset (not handled, not seen).

## Memory and files
- No swap on iOS: decoded samples are dirty memory. Size budgets from os_proc_available_memory(), never a constant.
  Decode in chunks (not whole file to float, then a second copy). Count bytes freed only when the slot is empty.
- Treat every file in Documents as changeable at any moment (Files app, cable). Mapping one in place can SIGBUS if
  truncated: map a clonefile() copy in Caches or pread. Copy picked/opened files through NSFileCoordinator (iCloud
  placeholders). Clean leftover .part files at launch.

## Swift and screens
- Main-thread-only types get @MainActor so the compiler enforces it; try SWIFT_STRICT_CONCURRENCY=complete in CI.
- A touch releases the note it pressed (store it at press time); SwiftUI may cancel a gesture without onEnded.

## Process (from the iOS setup guide)
- On the Mac: XcodeBuildMCP (`claude mcp add XcodeBuildMCP -- npx -y xcodebuildmcp@latest`) gives a session build,
  test and simulator/device runs directly, instead of an 8-minute CI round trip per Swift change. CI stays the judge.
