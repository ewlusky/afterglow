// GlowKit – the recorded loops, kept in a file so that they outlive the app.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// They are kept as they are made, not when the app closes: iOS may end an app that is away without a word, and a crash
// asks nobody. A few times a second this looks at one number (glow_song_changes). When it has moved, the audio thread
// copies the song out beside its work, and the copy is written on a queue of its own (glow_keep.h, which says how a file
// survives being ended in the middle). A song goes back into the engine when this is made, before anything is written:
// the empty engine an app starts with never takes the place of what was kept.
// In the file: every loop of every slot, and the slot each track is at. The sounds, the tempo and the key are the app's
// settings, kept by the app. A take still being recorded is not a loop yet, and is not kept.
// Main thread only. Nothing here is Apple's: tested on Linux too (KitTests/KeepTests.swift).

import Foundation
import GlowCore

public final class GlowLoops {
  /// How often the song was written since this was made.
  public private(set) var writes = 0

  private let engine: GlowEngine
  private let path: String
  private let tell: (String) -> Void
  private let files = DispatchQueue(label: "glow.loops", qos: .userInitiated)
  private var timer: Timer?
  /// The file was read, and its song (if any) is in the engine or on its way.
  private var opened = false
  private var writing = false
  /// The change the file holds, or that needs no keeping.
  private var seen: UInt32
  /// The engine's song as the file has it; nil: there is none in the file, or not this one.
  private var kept: Data?
  /// Nothing is written (or a file that was shut is not tried again) before then.
  private var notBefore = Date.distantPast
  private var failing = false
  /// Writes that failed.
  private var misses = 0
  private var toldShut = false
  /// The engine's `reopens` when its loops were last put in: after another it has none, and they are put in again.
  private var life: Int
  private var hurry: Timer?
  private var hurried: [() -> Void] = []

  /// Where an app keeps its loops: in Application Support, which iOS never empties and which goes into a backup.
  public static func file() -> URL? {
    let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
    return support?.appendingPathComponent("Loops", isDirectory: true).appendingPathComponent("loops.song")
  }

  /// The loops the file holds go into the engine, stopped, and from now on every change to them into the file. `tell`:
  /// what a person should know, in words (the file was damaged, the device is full), on the main thread.
  public init(engine: GlowEngine, file: URL, tell: @escaping (String) -> Void) {
    self.engine = engine
    self.tell = tell
    path = file.path
    seen = glow_song_changes(engine.raw)
    life = engine.reopens
    try? FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
    look()
    let t = Timer(timeInterval: 0.2, repeats: true) { [weak self] _ in self?.look() }
    t.tolerance = 0.05
    RunLoop.main.add(t, forMode: .common)            // (also while a finger scrolls)
    timer = t
  }

  deinit {
    timer?.invalidate()
    hurry?.invalidate()
  }

  /// The app is going away: what is not in the file yet goes there now, then `done`. It gives up after `seconds` (the
  /// engine gives no copy while nothing renders), and at once when the file cannot be written.
  public func flush(within seconds: Double = 3, _ done: @escaping () -> Void) {
    hurried.append(done)
    guard hurry == nil else { return }
    let end = Date().addingTimeInterval(seconds)
    let missed = misses
    var still = 0
    let t = Timer(timeInterval: 0.02, repeats: true) { [weak self] _ in
      guard let self = self else { return }
      self.look(now: true)
      // (a quarter of a second of nothing new: what was played or let go last has reached the audio thread by then)
      still = self.settled ? still + 1 : 0
      if still >= 12 || self.misses > missed || Date() >= end { self.hurryOver() }
    }
    RunLoop.main.add(t, forMode: .common)
    hurry = t
  }

  /// Whether the app is still seeing to the file before it goes (`flush`).
  public var flushing: Bool { hurry != nil }

  private func hurryOver() {
    hurry?.invalidate()
    hurry = nil
    let all = hurried
    hurried = []
    all.forEach { $0() }
  }

  /// A song with no loop in it (app/ag_loops.h, "the song": its head alone, every track at its first slot).
  public static let empty = Data([0x41, 0x47, 0x4C, 0x4B, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 0, 0, 0, 0, 0, 0, 0])

  /// The engine's song, when the file holds all of it; nil: something is still owed to the file, or it could not be read.
  public var whole: Data? { opened && settled ? kept ?? GlowLoops.empty : nil }

  /// Another song's loops in place of these, stopped, and nothing of these can be undone into them. Only when the file
  /// holds what goes, and that is still `old` when it is given (what somebody put away a moment ago): else, or when the
  /// engine does not know the new ones, `done(false)` and nothing has changed. (While the engine cannot take them, as when it
  /// has made no sound yet, they wait up to five seconds.) The settings of the song that comes are sent from `done`: they
  /// reach the engine after its loops.
  public func replace(with song: Data, old: Data? = nil, _ done: @escaping (Bool) -> Void) {
    replace(with: song, old, until: Date().addingTimeInterval(5), done)
  }

  private func replace(with song: Data, _ old: Data?, until end: Date, _ done: @escaping (Bool) -> Void) {
    flush { [weak self] in
      guard let self = self, let now = self.whole, old == nil || old == now else { return done(false) }
      // (the key among the settings is the one the song that comes is in: it moves no loop of it, nor of this one)
      let full = self.engine.get(GS_LOOPS_FULL, 0)
      if full == 1 { self.engine.set(GS_LOOPS_FULL, 0, 2) }
      defer { if full == 1 { self.engine.set(GS_LOOPS_FULL, 0, 1) } }
      let taken = self.put(song)
      if taken == 0, Date() < end {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { self.replace(with: song, old, until: end, done) }
        return
      }
      guard taken == 1 else { return done(false) }
      // (what comes is owed to the file from this moment on, though the audio thread has not taken it yet)
      self.seen = glow_song_changes(self.engine.raw) &- 1
      self.notBefore = .distantPast
      done(true)
    }
  }

  /// Nothing is owed to the file.
  private var settled: Bool { !writing && glow_song_changes(engine.raw) == seen }

  private func look(now: Bool = false) {
    guard !writing else { return }
    if life != engine.reopens {                        // (the engine started again, empty: that is no change a person made)
      life = engine.reopens
      seen = glow_song_changes(engine.raw)
      kept = nil
      opened = false
      notBefore = .distantPast
    }
    if !opened {
      if Date() >= notBefore { bring() }
      return
    }
    guard !settled, now || Date() >= notBefore, let (song, loops, change) = copy() else { return }
    if song == kept || (kept == nil && loops == 0) {   // (undone and done again, or nothing was ever recorded)
      seen = change
      return
    }
    writing = true
    let path = self.path
    files.async { [weak self] in
      let error = song.withUnsafeBytes { glow_keep_write(path, $0.bindMemory(to: UInt8.self).baseAddress!, Int32(song.count), loops) }
      DispatchQueue.main.async { self?.wrote(song, change, error) }
    }
  }

  /// The engine's song, its loops and the change it is of; nil: it is on its way (asked for here).
  private func copy() -> (Data, Int32, UInt32)? {
    var n: Int32 = 0
    var change: UInt32 = 0
    let bytes = glow_song_take(engine.raw, &n, &change)
    guard let b = bytes, n > 0 else {
      if n < 0 { seen = change }                       // (not a song: what the file has is better)
      if n == 0 { _ = glow_song_ask(engine.raw) }
      return nil
    }
    return (Data(bytesNoCopy: b, count: Int(n), deallocator: .free), glow_song_loops(b, n), change)
  }

  private func wrote(_ song: Data, _ change: UInt32, _ error: Int32) {
    writing = false
    if error == 0 {
      writes += 1
      kept = song
      seen = change
      notBefore = Date().addingTimeInterval(1)         // (layer upon layer: at most one write a second)
      if failing { tell("Your loops are saved again.") }
      failing = false
    } else {
      misses += 1
      notBefore = Date().addingTimeInterval(5)
      if !failing {
        tell(error == ENOSPC || error == EDQUOT ? "This device is full: your newest loops are not saved."
             : "Your newest loops could not be saved: \(String(cString: strerror(error))).")
      }
      failing = true
    }
  }

  /// The song in the file into the engine: the last one, or the one before it when that is damaged.
  private func bring() {
    var newer = false
    if !settled {                                      // (the file was shut so long that something changed meanwhile)
      guard let (_, loops, change) = copy() else { return }
      newer = loops > 0
      if !newer { seen = change }
    }
    let last = read(GLOW_KEEP_LAST)
    if last.state == GLOW_KEEP_SHUT {                  // (as before a device is first unlocked: later, and nothing is
      notBefore = Date().addingTimeInterval(1)         //  written over it meanwhile)
      if !toldShut { tell("Your saved loops cannot be read just now.") }
      toldShut = true
      return
    }
    if newer {                                         // (there are new loops: they stay, and the file's are not lost)
      opened = true
      if last.song != nil, glow_keep_aside(path) == 0 { tell("Your new loops are kept. The ones from before are put aside, in a file of their own.") }
      return
    }
    if let song = last.song {
      let taken = put(song)
      if taken == 0 {                                  // (not now: no memory. The file is good, and is tried again)
        notBefore = Date().addingTimeInterval(1)
        return
      }
      if taken > 0 {
        kept = song
        opened = true
        return
      }
      _ = glow_keep_aside(path)
    }
    opened = true
    let before = read(GLOW_KEEP_BEFORE)
    let back = before.song.map { glow_song_loops([UInt8]($0), Int32($0.count)) > 0 && put($0) > 0 } ?? false
    if last.song != nil {
      tell("Your last loops were saved by a newer version of the app: they are kept aside" + (back ? ", and the ones before them are back." : "."))
    } else if back {
      // (the newest file can also be gone while the one before it is there, as after an older version put it aside)
      tell(last.state == GLOW_KEEP_DAMAGED ? "Your last save was damaged: these are the loops from before it."
           : "Your last save is not there: these are the loops from before it.")
    } else if last.state == GLOW_KEEP_DAMAGED {
      tell("Your saved loops were damaged and could not be brought back.")
    }
  }

  private func read(_ which: Int) -> (state: Int, song: Data?) {
    var bytes: UnsafeMutablePointer<UInt8>?
    var n: Int32 = 0
    let state = Int(glow_keep_read(path, Int32(which), &bytes, &n))
    guard state == GLOW_KEEP_WHOLE, let b = bytes, n > 0 else { return (state, nil) }
    return (state, Data(bytesNoCopy: b, count: Int(n), deallocator: .free))
  }

  /// glow_song_put: 1, -1 when the engine does not know it, 0 when it cannot be taken now.
  private func put(_ song: Data) -> Int32 {
    song.withUnsafeBytes { glow_song_put(engine.raw, $0.bindMemory(to: UInt8.self).baseAddress!, Int32(song.count)) }
  }
}

// MARK: the letters and the arrangement

/// The loops by letter, and the arrangement, as the engine tells them (app/ag_letters.h has what they are). A letter is the
/// same one of every track's slots: A the first, B the second. All of this only where `GlowStage.useLetters` was called.
public struct GlowLetters: Equatable {
  /// Letters there are; the longest loop, in bars; letters an arrangement can have.
  public static let most = GlowStage.slots, longest = 32, steps = 64
  public static func name(_ letter: Int) -> String { letter >= 0 && letter < most ? String(UnicodeScalar(UInt8(65 + letter))) : "" }

  public enum Song: Int { case off, on, paused }

  /// The letter that plays (or would, the clock standing), and the one that comes in next, by hand or by the arrangement.
  public var now = 0
  public var next: Int?
  /// The next one was asked for by hand: for the next bar line, or for the end of the present one.
  public enum Asked: Int { case no, bar, end }
  public var asked = Asked.no
  /// How long the letter is: as its longest loop. 0: it has none.
  public var bars = 0
  /// Where it is, in bars from its top, and the beats until the next one comes in. They move all the time (`still`).
  public var at = 0.0
  public var beatsToGo: Double?
  /// The tracks whose loop goes round by itself: it was brought in alone, from another letter.
  public var alone: [Int] = []
  /// The arrangement: its letters, whether it plays, the place it is at (nil: not begun), and that it stays there for now.
  public var order: [Int] = []
  public var song = Song.off
  public var step: Int?
  public var stays = false

  public init() {}

  /// Numbers in a picture (AGL_SNAP), and those of one, which begin at `from` (glue.c g_snap: after the punch-ins).
  static let numbers = 12 + steps / 4
  init?(_ snap: [Float], from: Int) {
    guard snap.count >= from + GlowLetters.numbers else { return nil }   // (no picture yet)
    let p = Array(snap[from ..< from + GlowLetters.numbers]), i = p.map { Int($0) }
    now = max(0, min(GlowLetters.most - 1, i[0]))
    next = i[1] >= 0 && i[1] < GlowLetters.most ? i[1] : nil
    asked = Asked(rawValue: i[2]) ?? .no
    bars = max(0, i[3])
    at = Double(p[4])
    beatsToGo = p[5] >= 0 ? Double(p[5]) : nil
    alone = (0..<GlowStage.tracks).filter { i[6] >> $0 & 1 == 1 }
    song = Song(rawValue: i[7]) ?? .off
    let n = max(0, min(GlowLetters.steps, i[10]))
    step = i[8] >= 0 && i[8] < n ? i[8] : nil
    stays = i[9] != 0
    order = (0..<n).map { min(GlowLetters.most - 1, i[12 + $0 / 4] >> (4 * ($0 % 4)) & 15) }
  }

  /// The same without what moves all the time.
  public var still: GlowLetters {
    var l = self
    l.at = 0
    l.beatsToGo = nil
    return l
  }
}

/// What a person does with them. The numbers are app/ag_letters.h's AGLT_*.
extension GlowStage {
  private enum Ask: Int { case letter = 1, new, clear, insert, put, remove, wipe, song, stay }
  private func ask(_ what: Ask, _ b: Int = 0) { engine.post(.screen, HubPE.loops, what.rawValue, b) }

  /// The loops go by letters from now on: each has its own length, 1 to 32 bars, and an empty place in a letter is silent.
  public func useLetters() { engine.set(GS_LOOPS_LETTERS, 0, 1) }

  /// A letter comes in, all its loops together, from its top: on the next bar line, or when the present one ends. A tap that
  /// comes up to a sixteenth late brings it at once, where it would be by then. The clock standing it is there at once. The one
  /// that is on its way, asked for again the same way, is called off. A letter by hand pauses the arrangement.
  public func bring(letter: Int, atEnd: Bool = false) {
    guard letter >= 0, letter < GlowLetters.most else { return }
    ask(.letter, letter | (atEnd ? 256 : 0))
  }
  /// What plays now, copied into an empty letter (nil: the next one there is), which comes in on the next bar line; `empty`: with
  /// nothing in it.
  public func newLetter(_ letter: Int? = nil, empty: Bool = false) { ask(.new, max(0, min(255, letter ?? 255)) | (empty ? 256 : 0)) }
  /// All loops of a letter go, as one change that `undo()` takes back.
  public func clear(letter: Int) {
    guard letter >= 0, letter < GlowLetters.most else { return }
    ask(.clear, letter)
  }

  /// The arrangement: a letter put in at a place (nil: at the end), a place given another letter, one taken out, all of it.
  public func arrange(_ letter: Int, at place: Int? = nil) {
    guard letter >= 0, letter < GlowLetters.most else { return }
    ask(.insert, max(0, min(255, place ?? 255)) | letter << 8)
  }
  public func rearrange(_ place: Int, to letter: Int) {
    guard letter >= 0, letter < GlowLetters.most, place >= 0, place < GlowLetters.steps else { return }
    ask(.put, place | letter << 8)
  }
  public func unarrange(_ place: Int) {
    guard place >= 0, place < GlowLetters.steps else { return }
    ask(.remove, place)
  }
  public func wipeArrangement() { ask(.wipe) }
  /// The arrangement plays, or is off and the letter goes round. It begins at the present letter's end (at once when that is
  /// the arrangement's first), and after a pause goes on from where it was.
  public func playArrangement(_ on: Bool) { ask(.song, on ? 1 : 0) }
  /// It goes on from a place, at the present letter's end; the clock standing, the next `transport(play:)` begins there.
  public func playArrangement(from place: Int) {
    guard place >= 0, place < GlowLetters.steps else { return }
    ask(.song, 256 | place)
  }
  /// The present letter goes round until this is off again.
  public func stay(inLetter on: Bool) { ask(.stay, on ? 1 : 0) }
}
