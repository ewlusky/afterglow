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

/// The loops by letter, and the arrangement, as the engine tells them (app/ag_letters.h has what they are). A letter is a jam:
/// the same one of every track's slots, A the first, B the second. All of this only where `GlowStage.useLetters` was called.
public struct GlowLetters: Equatable {
  /// Letters there are; the longest loop, in bars; the blocks of an arrangement, the beats of one, the moves of them all.
  public static let most = GlowStage.slots, longest = 32, blocks = 64, blockBeats = 128, moves = 1024
  public static func name(_ letter: Int) -> String { letter >= 0 && letter < most ? String(UnicodeScalar(UInt8(65 + letter))) : "" }

  /// The letter every player is at; nil: they are at different ones, or one is out.
  public var now: Int? = 0
  /// The letter that was asked for and comes in, on the line or at the end of what plays.
  public var next: Int?
  public enum Asked: Int { case no, line, end }
  public var asked = Asked.no
  /// How long what goes round is (the letter's longest loop, or the block), and where it is, in beats. 0: nothing does.
  public var beats = 0.0
  public var at = 0.0
  /// The beats until what was asked for comes in, or the block ends; nil: nothing does.
  public var beatsToGo: Double?
  /// The tracks that are out, and those that go out on the line.
  public var out: Set<Int> = []
  public var leaving: Set<Int> = []
  /// The arrangement plays; its block's number, the next one's, and the one that was asked for. nil: none.
  public var song = false
  public var block: Int?
  public var nextBlock: Int?
  public var jump: Int?
  /// It comes back on the bar line.
  public var back = false
  /// What is asked for by hand waits for a line of so many beats; 0: it does not.
  public var line = 4
  /// Beats since the clock started.
  public var clock = 0.0
  /// How loud each track is in it (1 as it is), and how far its loop is past where the letter is, in beats.
  public var levels = [Double](repeating: 1, count: GlowStage.tracks)
  public var offsets = [Double](repeating: 0, count: GlowStage.tracks)

  public init() {}

  /// Numbers in a picture (AGL_SNAP), and those of one, which begin at `from` (glue.c g_snap: after the punch-ins).
  static let numbers = 24
  init?(_ snap: [Float], from: Int) {
    guard snap.count >= from + GlowLetters.numbers else { return nil }   // (no picture yet)
    let p = Array(snap[from ..< from + GlowLetters.numbers]), i = p.map { Int($0) }
    func letter(_ n: Int) -> Int? { n >= 0 && n < GlowLetters.most ? n : nil }
    func some(_ n: Int) -> Int? { n > 0 ? n : nil }
    func set(_ bits: Int) -> Set<Int> { Set((0..<GlowStage.tracks).filter { bits >> $0 & 1 == 1 }) }
    now = letter(i[0])
    next = letter(i[1])
    asked = Asked(rawValue: i[2]) ?? .no
    beats = Double(p[3])
    at = Double(p[4])
    beatsToGo = p[5] >= 0 ? Double(p[5]) : nil
    out = set(i[6])
    leaving = set(i[7])
    song = i[8] != 0
    (block, nextBlock, jump) = (some(i[9]), some(i[10]), some(i[11]))
    back = i[12] != 0
    line = i[13]
    clock = Double(p[14])
    levels = (0..<GlowStage.tracks).map { Double(p[16 + $0]) }
    offsets = (0..<GlowStage.tracks).map { Double(p[20 + $0]) }
  }

  /// The same without what moves all the time.
  public var still: GlowLetters {
    var l = self
    l.at = 0
    l.beatsToGo = nil
    l.clock = 0
    return l
  }
}

/// A block of the arrangement, as the engine takes it.
public struct GlowBlock: Equatable {
  /// What it is known by, 1 and up.
  public var id: Int
  public var beats: Int
  /// For each track the letter whose loop it plays, nil: it is out; where that loop begins, in beats; how loud, in hundredths (0 ... 130).
  public var from: [Int?]
  public var start: [Int]
  public var level: [Int]
  /// AGL_FX_*, or a punch-in + 1; 0: none. AGL_STEADY, AGL_RISES, AGL_FALLS. How much, 0 ... 100.
  public var effect = 0, how = 0, amount = 0
  /// AGL_BLEND_*, and the beats it takes.
  public var blend = 0, blendBeats = 1
  /// Its moves in the order of time, each as the engine has it (`move`).
  public var moves: [Int32] = []

  public init(id: Int, beats: Int, from: [Int?], start: [Int], level: [Int]) { (self.id, self.beats, self.from, self.start, self.level) = (id, beats, from, start, level) }

  /// At so many 64ths of a beat, a punch-in (0 ... 15), the bend (16) or the throw into the echo (17) goes to `to`: 0 lets go, a
  /// pad and the throw 1 ... 63, the bend 1 ... 63 with 32 in the middle.
  public static func move(at: Int, what: Int, to: Int) -> Int32 { Int32(max(0, min(8191, at)) | max(0, min(31, what)) << 13 | max(0, min(63, to)) << 18) }

  /// Its words (ag_letters.h), its moves being at `move` among all of them.
  func words(move: Int) -> [Int32] {
    func two(_ a: [Int], _ i: Int, _ most: Int) -> Int32 { Int32(max(0, min(most, a[i])) | max(0, min(most, a[i + 1])) << 8) }
    let letters = (0..<GlowStage.tracks).reduce(0) { $0 | (from[$1] ?? 15) << (4 * $1) }
    return [Int32(id), Int32(letters | max(1, min(GlowLetters.blockBeats, beats)) << 16), two(start, 0, 255), two(start, 2, 255), two(level, 0, 130), two(level, 2, 130),
            Int32(effect | how << 5 | max(0, min(100, amount)) << 10), Int32(blend | max(1, min(31, blendBeats)) << 4), Int32(move | moves.count << 11)]
  }
  static let words = 9
}

/// The arrangement on its way into the engine: only the words that changed are sent, then it is taken as a whole.
public final class GlowArrangement {
  private let engine: GlowEngine
  private var sent: [Int32] = []
  private var life: Int
  public init(engine: GlowEngine) {
    self.engine = engine
    life = engine.reopens
  }

  /// At most `GlowLetters.blocks` of them (the rest are left out), and no more moves than there is room for.
  public func write(_ all: [GlowBlock]) {
    if life != engine.reopens { (life, sent) = (engine.reopens, []) }
    let blocks = all.prefix(GlowLetters.blocks), room = GlowLetters.blocks * GlowBlock.words
    var new = [Int32](repeating: 0, count: room + GlowLetters.moves), move = 0
    for (i, b) in blocks.enumerated() {
      var b = b
      b.moves = Array(b.moves.prefix(GlowLetters.moves - move))
      new.replaceSubrange(i * GlowBlock.words ..< (i + 1) * GlowBlock.words, with: b.words(move: move))
      new.replaceSubrange(room + move ..< room + move + b.moves.count, with: b.moves)
      move += b.moves.count
    }
    let old = sent.isEmpty ? [Int32](repeating: 0, count: new.count) : sent
    for i in new.indices where new[i] != old[i] { engine.set(GS_JAM, i, Float(new[i])) }
    engine.set(GS_JAM, -1, Float(blocks.count))
    sent = new
  }
}

/// What a person does with them. The numbers are app/ag_letters.h's AGLT_*.
extension GlowStage {
  private enum Ask: Int { case letter = 1, part, unit, level, hands, play, jump, back, round, new, clear }
  private func ask(_ what: Ask, _ b: Int = 0) { engine.post(.screen, HubPE.loops, what.rawValue, b) }
  private func here(_ letter: Int) -> Bool { letter >= 0 && letter < GlowLetters.most }
  private func one(_ track: Int) -> Bool { track >= 0 && track < GlowStage.tracks }

  /// The loops go by letters from now on: each has its own length, 1 to 32 bars, an empty place in a letter is silent, and each
  /// letter has sounds, levels, chords and arps of its own (`jams`).
  public func useLetters() {
    engine.set(GS_LOOPS_LETTERS, 0, 1)
    jams.begins(self)
  }

  /// A letter comes in, all its loops together, from its top: on the line (`line`), or when what plays ends. A tap that comes up
  /// to a sixteenth late brings it at once, where it would be by then. The clock standing it is there at once. The one that is on
  /// its way, asked for again the same way, is called off. By hand it takes over from the arrangement.
  public func bring(letter: Int, atEnd: Bool = false) { if here(letter) { ask(.letter, letter | (atEnd ? 256 : 0)) } }
  /// One player goes to a letter's loop on the line, in step with the others. `alone`: with the clock standing, the others are out.
  public func bring(track: Int, letter: Int, alone: Bool = false) { if one(track), here(letter) { ask(.part, track | letter << 4 | (alone ? 256 : 0)) } }
  /// It goes out on the line, and its loop goes round unheard.
  public func out(track: Int) { if one(track) { ask(.part, track | 15 << 4) } }
  /// What is asked for by hand waits for the next beat (1), bar (4) or four bars (16), or for nothing (0).
  public func line(_ beats: Int) { ask(.unit, beats) }
  /// How loud a player is, by hand, over its own level: 1 as it is, at most 1.3.
  public func loud(_ v: Double, track: Int) { if one(track) { ask(.level, track | Int((max(0, min(1.3, v)) * 100).rounded()) << 2) } }
  /// The arrangement lets go. What plays goes on.
  public func takeOver() { ask(.hands) }

  /// What plays now, copied into an empty letter, which comes in on the line; `empty`: with nothing in it.
  public func newLetter(_ letter: Int, empty: Bool = false) {
    guard here(letter) else { return }
    jams.forget(letter, self)
    ask(.new, letter | (empty ? 256 : 0))
  }
  /// All loops of a letter go, as one change that `undo()` takes back.
  public func clear(letter: Int) { if here(letter) { ask(.clear, letter) } }

  /// The arrangement (`GlowArrangement` writes it) plays from a block on, now; `before`: from that many beats before its end.
  public func play(block place: Int, before: Int = 0) { if place >= 0, place < GlowLetters.blocks { ask(.play, place | max(0, min(127, before)) << 6) } }
  /// A block comes when the present one ends; asked for again, it does not.
  public func jump(to place: Int) { if place >= 0, place < GlowLetters.blocks { ask(.jump, place) } }
  /// From the hands back to the arrangement, there, on the next bar line; asked for again: no.
  public func back(to place: Int) { if place >= 0, place < GlowLetters.blocks { ask(.back, place) } }
  /// Past the last block comes the first, or it stops there.
  public func round(_ on: Bool) { ask(.round, on ? 1 : 0) }

  /// A finger bends all that plays: from dark (-1) to thin (1), and into the echo (0 ... 1). nil: it left.
  public func bend(_ at: (x: Double, y: Double)?) {
    guard let b = at else { return engine.set(GS_RIDE_X, 0, 2) }
    engine.set(GS_RIDE_Y, 0, Float(max(0, min(1, b.y))))
    engine.set(GS_RIDE_X, 0, Float(max(-1, min(1, b.x))))
  }
}

// MARK: every letter's own sounds

/// What each player has in each letter: its sound and knobs, its place in the mixer, its chords and its arp. The engine has them
/// (ipad/core/glue.h GS_JAM_PART) and changes to them as a player changes letters; this follows, so that the stage's own settings
/// are always those of the letter a player is at, and knows which sounds are a person's own.
public final class GlowJams {
  /// One player in one letter.
  public struct Part: Codable, Equatable {
    /// A built-in sound's number; a pack's id over it, "" for none.
    public var sound: Int
    public var pack: String
    /// The rest in the engine's order (GJ_MACRO and on).
    public var values: [Float]
    /// Its second sound there; nil: none.
    public var second: GlowStage.Second?
    public init(sound: Int, pack: String, values: [Float], second: GlowStage.Second? = nil) { (self.sound, self.pack, self.values, self.second) = (sound, pack, values, second) }
  }
  /// By letter, then by track; nil: nothing of its own yet, it takes what it finds.
  public typealias Kept = [[Part?]]

  private struct Named {
    var sound: Int, pack: String
    var second: (sound: Int, pack: String)?
  }
  private var named = [[Named?]](repeating: [Named?](repeating: nil, count: GlowStage.tracks), count: GlowLetters.most)
  /// The letter each player is at; -1: not known.
  public private(set) var at = [Int](repeating: -1, count: GlowStage.tracks)
  /// What the stage had when a song's letters came: what differs from it by the first picture was picked since, and stays.
  private var found = [Named?](repeating: nil, count: GlowStage.tracks)
  private var on = false
  static let values = GJ_TWO - 1

  init() {}
  private func place(_ k: Int, _ t: Int, _ letter: Int) -> Int { k | t << 5 | letter << 7 }

  func begins(_ stage: GlowStage) { on = true }

  /// With every picture: a player that is at another letter now has what it has there. True: one was.
  func follow(_ slots: [GlowStage.Slots], _ stage: GlowStage) -> Bool {
    guard on else { return false }
    var moved = false
    for t in slots.indices where t < at.count {
      let to = slots[t].at, was = at[t]
      if to != was {
        moved = true
        if was >= 0 { named[was][t] = now(t, stage) }
        at[t] = to
        let picks = was < 0 ? picked(t, stage) : []
        stage.engine.set(GS_JAM_AT, t, Float(to))
        if let n = named[to][t] {
          stage.wears(t, sound: n.sound, pack: n.pack, level: get(GJ_LEVEL, t, to, stage), pan: get(GJ_PAN, t, to, stage), second: n.second)
        } else { named[to][t] = now(t, stage) }
        for p in picks { stage.setSound(p.number, track: t, pack: p.pack, second: p.second) }
        found[t] = nil
      }
      // (a loop that came to be in a letter this player was never at, by Keep that or in a song from before: with what it has now)
      for l in 0..<GlowLetters.most where l != to && slots[t].filled(l) && named[l][t] == nil { copy(t, to, l, stage) }
    }
    return moved
  }
  /// The sounds a player was given between a song's letters and the first picture of where it is in them.
  private func picked(_ t: Int, _ stage: GlowStage) -> [(number: Int, pack: String, second: Bool)] {
    guard let was = found[t] else { return [] }
    let n = now(t, stage)
    var all: [(number: Int, pack: String, second: Bool)] = []
    if n.sound != was.sound || n.pack != was.pack { all.append((number: Int(stage.engine.get(GS_SOUND, t)), pack: n.pack, second: false)) }
    let two = Int(stage.engine.get(GS_TWO_SOUND, t))
    if let s = n.second, two >= 0, s.sound != was.second?.sound || s.pack != was.second?.pack { all.append((number: two, pack: s.pack, second: true)) }
    return all
  }
  private func now(_ t: Int, _ stage: GlowStage) -> Named {
    let n = stage.has(t)
    return Named(sound: n.sound, pack: n.pack, second: n.second)
  }
  private func get(_ k: Int, _ t: Int, _ letter: Int, _ stage: GlowStage) -> Float { stage.engine.get(GS_JAM_PART, place(k, t, letter)) }
  private func copy(_ t: Int, _ from: Int, _ to: Int, _ stage: GlowStage) {
    for k in 0..<GJ_N {
      let v = stage.engine.get(GS_JAM_PART, place(k, t, from))
      if v > -999 { stage.engine.set(GS_JAM_PART, place(k, t, to), v) }
    }
    named[to][t] = now(t, stage)
  }

  /// A letter begins anew: with what plays then.
  func forget(_ letter: Int, _ stage: GlowStage) {
    stage.engine.set(GS_JAM_PART, -2 - letter, 0)
    named[letter] = [Named?](repeating: nil, count: GlowStage.tracks)
  }

  /// All of it, for a song's file.
  public func kept(_ stage: GlowStage) -> Kept {
    (0..<GlowLetters.most).map { l in
      (0..<GlowStage.tracks).map { t in
        guard let n = at[t] == l ? now(t, stage) : named[l][t] else { return nil }
        let v = (1...GlowJams.values).map { stage.engine.get(GS_JAM_PART, place($0, t, l)) }
        guard !v.contains(where: { $0 <= -999 }) else { return nil }
        let second = n.second.map { s in
          GlowStage.Second(sound: s.sound, pack: s.pack, level: get(GJ_TWO_LEVEL, t, l, stage), pan: get(GJ_TWO_PAN, t, l, stage), knobs: (0..<3).map { get(GJ_TWO_MACRO + $0, t, l, stage) })
        }
        return Part(sound: n.sound, pack: n.pack, values: v, second: second)
      }
    }
  }

  /// Another song's in place of these, after its stage and its settings; nil: a song from before there was this, whose letters all
  /// have what it has. What is not sane is left out.
  public func wear(_ song: Kept?, _ stage: GlowStage) {
    let engine = stage.engine
    engine.set(GS_JAM_PART, -1, 0)
    named = [[Named?]](repeating: [Named?](repeating: nil, count: GlowStage.tracks), count: GlowLetters.most)
    at = [Int](repeating: -1, count: GlowStage.tracks)
    found = (0..<GlowStage.tracks).map { now($0, stage) }
    for (l, parts) in (song ?? []).prefix(GlowLetters.most).enumerated() {
      for (t, p) in parts.prefix(GlowStage.tracks).enumerated() {
        guard let p = p, engine.isOwn(sound: p.sound), p.values.count == GlowJams.values, p.values.allSatisfy({ $0.isFinite && $0 > -999 }) else { continue }
        // (a pack's second sound is none until the app has it: `arrived`)
        let s = p.second.flatMap { $0.sane(engine) ? $0 : nil }, two = s ?? GlowStage.Second(sound: -1)
        named[l][t] = Named(sound: p.sound, pack: p.pack, second: s.map { (sound: $0.sound, pack: $0.pack) })
        for (k, v) in ([Float(two.sound)] + two.knobs + [two.level, two.pan]).enumerated() { engine.set(GS_JAM_PART, place(GJ_TWO + k, t, l), v) }
        engine.set(GS_JAM_PART, place(GJ_SOUND, t, l), Float(p.sound))
        for (k, v) in p.values.enumerated() { engine.set(GS_JAM_PART, place(k + 1, t, l), v) }
      }
    }
  }

  /// The pack sounds that some player has in some letter and the engine has not: the app decodes each and says so (`arrived`).
  public func packs(_ stage: GlowStage) -> Set<String> {
    var all = Set<String>()
    for (l, row) in named.enumerated() {
      for t in row.indices {
        let p = at[t] == l ? stage.has(t).pack : row[t]?.pack ?? ""
        if !p.isEmpty, stage.engine.isOwn(sound: Int(stage.engine.get(GS_JAM_PART, place(GJ_SOUND, t, l)))) { all.insert(p) }
        let q = (at[t] == l ? stage.has(t).second : row[t]?.second)?.pack ?? ""
        if !q.isEmpty, get(GJ_TWO, t, l, stage) < 0 { all.insert(q) }
      }
    }
    return all
  }
  /// One of them is in the engine now, by this number.
  public func arrived(_ pack: String, as number: Int, _ stage: GlowStage) {
    for (l, row) in named.enumerated() { for (t, n) in row.enumerated() where n?.pack == pack && at[t] != l { stage.engine.set(GS_JAM_PART, place(GJ_SOUND, t, l), Float(number)) } }
    for (l, row) in named.enumerated() { for (t, n) in row.enumerated() where n?.second?.pack == pack && at[t] != l { stage.engine.set(GS_JAM_PART, place(GJ_TWO, t, l), Float(number)) } }
    for t in 0..<GlowStage.tracks {
      if stage.has(t).pack == pack && Int(stage.engine.get(GS_SOUND, t)) != number { stage.setSound(number, track: t, pack: pack) }
      if stage.has(t).second?.pack == pack && Int(stage.engine.get(GS_TWO_SOUND, t)) != number { stage.setSound(number, track: t, pack: pack, second: true) }
    }
  }
  /// A sound that was picked for a player in one letter has come while it is at another one: it is what it has when it is back
  /// there. `fresh`: its knobs are where it was made.
  public func give(_ number: Int, pack: String, _ t: Int, in letter: Int, second: Bool, fresh: Bool, _ stage: GlowStage) {
    guard t >= 0, t < GlowStage.tracks, letter >= 0, letter < GlowLetters.most, letter != at[t], var n = named[letter][t] else { return }
    func set(_ k: Int, _ v: Float) { stage.engine.set(GS_JAM_PART, place(k, t, letter), v) }
    let new = second && n.second == nil
    if new {
      set(GJ_TWO_LEVEL, get(GJ_LEVEL, t, letter, stage))
      set(GJ_TWO_PAN, get(GJ_PAN, t, letter, stage))
    }
    if second { n.second = (sound: -1, pack: pack) } else {
      n.pack = pack
      if n.sound == GlowEngine.punchIns { n.sound = stage.fresh.sounds[t] }
    }
    set(second ? GJ_TWO : GJ_SOUND, Float(number))
    if fresh || new { for i in 0..<3 { set((second ? GJ_TWO_MACRO : GJ_MACRO) + i, 0.5) } }
    named[letter][t] = n
  }
  /// The same in what a song keeps, for a sound that has not come yet.
  public static func coming(_ pack: String, _ t: Int, in letter: Int, second: Bool, fresh: Bool, _ all: Kept) -> Kept {
    guard all.indices.contains(letter), all[letter].indices.contains(t), var p = all[letter][t], p.values.count == values else { return all }
    if second {
      var s = p.second ?? GlowStage.Second(sound: -1, level: p.values[GJ_LEVEL - 1], pan: p.values[GJ_PAN - 1])
      (s.sound, s.pack) = (-1, pack)
      if fresh { s.knobs = [0.5, 0.5, 0.5] }
      p.second = s
    } else {
      p.pack = pack
      if fresh { for i in 0..<3 { p.values[GJ_MACRO - 1 + i] = 0.5 } }
    }
    var new = all
    new[letter][t] = p
    return new
  }
  /// The engine's numbers of every sound a letter has: none of them may leave its slot.
  public func sounds(_ stage: GlowStage) -> Set<Int> {
    var all = Set<Int>()
    for l in 0..<GlowLetters.most { for t in 0..<GlowStage.tracks where named[l][t] != nil { for k in [GJ_SOUND, GJ_TWO] { all.insert(Int(stage.engine.get(GS_JAM_PART, place(k, t, l)))) } } }
    return all
  }
  /// What a player has in a letter, for a screen: the engine's number of its sound, and the pack's id.
  public func sound(_ t: Int, in letter: Int, _ stage: GlowStage) -> (number: Int, pack: String)? {
    guard t >= 0, t < GlowStage.tracks, letter >= 0, letter < GlowLetters.most, let n = at[t] == letter ? now(t, stage) : named[letter][t] else { return nil }
    return (Int(stage.engine.get(GS_JAM_PART, place(GJ_SOUND, t, letter))), n.pack)
  }
  /// How loud it is there; another player's level in a letter it is not at.
  public func level(_ t: Int, in letter: Int, _ stage: GlowStage) -> Double? {
    let v = stage.engine.get(GS_JAM_PART, place(GJ_LEVEL, t, letter))
    return v > -999 ? Double(v) : nil
  }
  public func set(level: Double, _ t: Int, in letter: Int, _ stage: GlowStage) {
    if at[t] == letter { stage.setLevel(Float(level), track: t, second: false) } else { stage.engine.set(GS_JAM_PART, place(GJ_LEVEL, t, letter), Float(max(0, min(1, level)))) }
  }
}
