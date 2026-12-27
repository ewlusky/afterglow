# The native apps: decisions and traps

What each folder is and how it is tested stands in [apple/README.md](../apple/README.md). This page keeps why it is so, and what cost time.

**Names.** On the device the iPhone app is Cacophony and the iPad app Atelier. In the code they are AFTERGLOW and ATELIER: targets, bundle ids and folders
keep those, so an installed app updates in place. `Brand.name` in `apple/App/Palette.swift` and the display names and Bluetooth texts in `apple/project.yml` say the new
ones, and so do two lines of `apple/Atelier/SoundsPanel.swift`. There will be no web versions of new work; the pages stay as a check on the native core.

## The audio unit

- `apple/AU/glow_au.m` is C in an Objective-C file, because Apple's `AURenderEvent` exists only there. It is all that runs on the audio thread and on Core MIDI's.
- The engine runs at 48 kHz, always. A host at another rate gets it opened again in place (`glow_reopen`): the same handle, settings from the start, sounds
  still in their slots.
- MIDI on cable 1 is a pad, where every channel is a finger. Everything else is a keyboard or MPE.
- Apple's fortified `<string.h>` makes `memcpy` a macro, and the engine declares it itself: the engine's target needs `-D_FORTIFY_SOURCE=0` and
  `CLANG_ENABLE_MODULES=NO`. XcodeGen links a static library into a framework only with `link: true`.
- An app may only call C that something in `apple/Kit` calls too, or the linker leaves it out. Give new C a thin Swift face there.

## ROLI's instruments

- **The LUMI is written to as little as possible,** because it keeps a setting for good. A value goes out only when it differs from what the keyboard told, never
  twice running, and is read back. What it had when it was found is kept in UserDefaults (`lumi.found.<serial>`). There is no "put it back" button yet.
- Its colours show only in a mode whose colour scheme is User: the first such mode is used, else mode 0 is made one.
- Nothing is ever written to a Lightpad's firmware or saved on it: our program lives in its working memory until it is unplugged.
- The LUMI's wire takes 3,300 bytes a second, 2,600 when it is snapped behind a pad.
- `apple/Core/touch` and the pad's program: [touch-layouts.md](touch-layouts.md). ROLI's pad language has traps of its own: [cards/littlefoot.md](cards/littlefoot.md).

## A person's sounds

- **The library is the app's Documents folder,** full of zips: the Files app, a cable and "open with" all work, and there is no database. It is left out of device
  backups.
- `glow_zip.c`, `glow_audio.c` and `glow_packs.c` are a port of `ipad/core`, number for number. Change both, or CI fails. Names are compared without case in ASCII only.
- Up to 24 sounds are held, 128 MB each (an Equator2 preset may take a third of the room for all), and together 40 % of what iOS says is free (256 MB to 2 GB). Past that the sound asked for longest ago that no track plays
  makes way. A memory warning frees everything that no track plays.
- The player's own engine holds a sound in memory whole; large ones will have to come from the disk: [cards/sample-streaming.md](cards/sample-streaming.md).
  TROPIC reads sample sets of 16 MB and more from the storage (`Core/glow_store.c`).

## An app's life

- One `GlowEngine`, made once, outlives whatever iOS does. After a reset of the media services the session, the AVAudioEngine and the unit are built again around
  it. Don't add a second owner of its lifetime.
- In the background the sound sleeps once it is quiet (under -80 dB) and nobody has played for 3 s, or for 10 minutes while an instrument is there.
- A zip is read from a clone in Caches that is unlinked at once, so it can be deleted under the app. The next launch sweeps what a crash left.
- The tests render without an audio session (`GlowHost.manualFrames = 512`) and post iOS's notifications by hand.
- [cards/ios-app.md](cards/ios-app.md) has the whole table: what iOS can do to a music app, and what ours answers. [cards/ios-auv3.md](cards/ios-auv3.md) is
  the same for a plug-in, and what is still owed there (`fullState`, a parameter tree).

## Open in the code

Swift's strict concurrency; whether Core MIDI's client survives a reset; the unit's state for a host; and everything under
["Not checked yet"](../apple/README.md#not-checked-yet).
