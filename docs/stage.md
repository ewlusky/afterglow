# Atelier's stage: three instruments at once

A Lightpad, the LUMI keys and a second Lightpad, each with a sound of its own, played, mixed and looped together. It is the one thing the iPad app
must do. The files are listed in [apple/README.md](../apple/README.md); this page is for whoever builds a screen or a driver on them.

## How it is made

- **A seat is a track:** LEFT PAD 0, KEYS 1, RIGHT PAD 2. Track 3 is EXTRA, the selected one, played by whatever has no seat. An instrument plays its
  seat's track whatever is selected (`glow_source_track`), and a Lightpad shows that track from a driver in a view of its own (`glow_open_views`,
  `glow_pad_new_at`).
- The LUMI takes the keys, Lightpads the left and then the right. Seats are remembered by serial number, and a person's own choice wins ("Swap pads").
- `GLOW_ENGINES` = 3, so six copies of the engine; the stage takes four, and the two left are one spare engine.
- Level, pan, mute, chords and arp are each track's own. Effects, key, scale, tempo and the room are one set for all.
- A tap on a Lightpad's side button turns the pad over to the chord pad and back; held for half a second it is REC for its own track (turned over: for the keys, whose chords it alters), and a tap ends that take. Surfaces on the glass are sources 29 to 31.
- On a real Lightpad only Grid and Drums can be shown so far; the seven touch layouts are for the glass ([touch-layouts.md](touch-layouts.md)).

## The model

`GlowStage`, `GlowSources` and `GlowEngine` in `apple/Kit`, `AtelierModel` in `apple/Atelier/AtelierApp.swift`. `model.picture` is the still picture,
published when it changes. `model.live.now` moves 30 times a second.

| You want | It is |
|---|---|
| one REC button | `model.record()`: the loop being laid (then REC closes it), else who played last, else the selected track. Which one that is now: `live.now.recordTrack`. Who played last: `live.now.playedLast`, -1 for nobody yet; a person's notes only |
| REC for a second track | the engine closes the first on its bar line and begins the second there. `picture.next` (closing, asked, was) while that waits |
| a loop's place in time | `live.now.bars[t]`, `live.now.bar`, `strip.loop.bars`, `closesAt`, `barsLeft(in:)`, `closesNow` (the bars it would have if REC came now), `closesAlone`, `picture.firstBars` |
| the letters (Atelier) | `picture.letters` (`GlowLetters`): the one that plays (nil: the players are at different ones), the next, who is out, how loud, and where it is; what moves is in `live.now.letters` |
| to start them | `bring(letter:atEnd:)`, one player's `bring(track:letter:alone:)` and `out(track:)`, `line(_:)` (how many beats it waits for), `newLetter(_:empty:)`, `clear(letter:)` |
| the song of blocks (Atelier) | `GlowArrangement(engine:).write([GlowBlock])`, also while it plays; `play(block:before:)`, `jump(to:)`, `takeOver()`, `back(to:)`, `round(_:)`. `letters.block` is the id of the one that plays |
| a letter's own sounds | `model.jams` (`GlowJams`): `kept(_:)` and `wear(_:_:)` for a song's file. What is turned while a letter plays is that letter's |
| the bend of everything | `bend((x:y:))` from -1 to 1, nil: let go |
| twelve loops a track | `strip.slots`: `at`, `queued`, `bars[12]` (0 is empty), `playing`, `free` (where "Keep that" would go) |
| to switch, keep, clear | `queue(track:slot:again:)`, `queueSet(_:)` (the same place on every track that has a loop there), `keep(track:bars:)`, `clear(track:slot:)`. `undo()` and `redo()` go over every change to the loops on any track (`picture.canUndo`, `canRedo`); `undo(track:)` is only that track's last layer. `stay()` right after a keep that set the tempo (`picture.tempoBefore`). `live.now.beatsToSwitch` counts down |
| pan | `strip.pan` -1 to 1, `model.setPan(_:track:)` |
| battery | `strip.instruments[i].battery` 0 to 100, -1 for not told; `.charging`. At most 30 s old |
| a touch surface | `model.surface(of: seat)`: `finger(.down/.move/.up, id, x:y:z:)`, `picture()`. `model.setLayout(_:seat:)`, `strip.layout` |

## Traps

- `keep` answers nil when every place is full and also while the track is being laid.
- A place queued on a track that is being laid waits until the take has closed: `strip.switchWaits`.
- Never judge "asked again" from a picture: `again: true` lets the engine do it, `again: false` is a plain ask that stays.
- One of three ways a seat at a time: the touch surface, the plain on/off pads, or MIDI of your own on `GlowStage.surface(seat)`.
- In a test, wait for the clock with a counted loop (`for _ in 0..<40 where ...`), never `while`: a wrong model leaves the clock standing and
  the test holds a Mac until the job's limit.

## Not proven

Two real Lightpads at once, a real iPad, and which side is which. Blocks snapped together share one MIDI port, so today all of them play one track:
each needs channels of its own, and how the blocks share them is what the `snapped` trial asks ([hardware-trials.md](hardware-trials.md)). Until then connect
each block by itself. The time from a note to its sound (the aim is 5 ms) is measured by `glow_waits` and shown on the Instruments panel; nobody has
read it on a device.
