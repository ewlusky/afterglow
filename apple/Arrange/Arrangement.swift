// ATELIER – the arrangement: jams as blocks in the order they play in, each with its own mix, effect and way into the next.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A jam is a letter of the loops (app/ag_letters.h): everything that was on when it was played. A block plays one of them, or
// parts of several, for so many beats. The song has the arrangement (SongBody); the engine only plays it (GlowArrangement).
// Nothing of Apple's here: tested on Linux too (KitTests/ArrangeTests.swift).

import Foundation
import GlowKit

/// What a block does to all that plays in it.
enum JamEffect: Int, Codable, CaseIterable {
  case muffle, thin, echo, crush, gate, half, shuffle, glitch

  var name: String { ["Muffle", "Thin", "Echo", "Crush", "Gate", "Half time", "Shuffle", "Glitch"][rawValue] }
  /// The engine's number (app/ag_letters.h AGL_FX_*): one of the arrangement's own, or a punch-in + 1.
  var number: Int { [17, 18, 19, 20, 11, 8, 9, 10][rawValue] }
  /// Its picture: a line in a box 54 wide and 24 high.
  var line: String {
    ["M4 6 L20 6 C30 6 32 20 50 20", "M4 20 C22 20 24 6 34 6 L50 6", "M6 3 L6 21 M20 7 L20 21 M32 11 L32 21 M42 14 L42 21 M50 17 L50 21", "M4 18 L12 18 L12 12 L20 12 L20 5 L30 5 L30 12 L38 12 L38 17 L50 17",
     "M4 20 L4 6 L12 6 L12 20 L20 20 L20 6 L28 6 L28 20 L36 20 L36 6 L44 6 L44 20 L50 20", "M4 12 C12 -2 18 -2 26 12 C34 26 40 24 50 12", "M4 6 L16 6 L36 18 L50 18 M4 18 L16 18 L36 6 L50 6",
     "M4 12 L12 12 L15 4 L19 20 L23 8 L26 14 L32 14 L35 5 L38 19 L41 12 L50 12"][rawValue]
  }
}

/// How the effect goes through the block.
enum JamSlope: Int, Codable, CaseIterable {
  case steady, rises, falls
  var name: String { ["Steady", "Rises", "Falls"][rawValue] }
}

/// The way out of a block into the next one.
enum JamBlend: Int, Codable, CaseIterable {
  case straight, hand, sweep, sink, echo, riser, roll, stop, breath

  var name: String { ["Straight in", "Hand over", "Sweep up", "Sink", "Echo out", "Riser", "Roll up", "Tape stop", "Breath"][rawValue] }
  var says: String {
    ["The next block starts on the beat.", "The players change over one after another, the last one first.", "The low end thins away, then drops back in.", "It goes under water, then opens up again.",
     "The last beats ring on over the next block.", "Noise climbs into the next block.", "It stutters faster and faster, like a drum fill.", "It slows to a stop, then the next one hits.", "Silence just before the next block."][rawValue]
  }
  var line: String {
    ["M27 3 L27 21 M8 12 L20 12 M34 12 L46 12", "M4 5 L18 5 L18 10 L30 10 L30 15 L42 15 L42 20 L50 20", "M4 19 C28 19 38 16 46 4 M46 4 L38 5 M46 4 L47 12", "M4 5 C28 5 38 8 46 20 M46 20 L38 19 M46 20 L47 12", "M6 3 L6 21 M18 6 L18 21 M29 10 L29 21 M39 13 L39 21 M48 17 L48 21", "M4 20 L48 4 L48 20 Z",
     "M4 6 L4 20 M16 6 L16 20 M26 6 L26 20 M34 6 L34 20 M40 6 L40 20 M45 6 L45 20 M49 6 L49 20", "M4 12 C7 2 10 2 13 12 C19 21 23 21 26 12 C31 5 35 6 38 12 L50 12", "M4 12 L16 12 M38 12 L50 12 M16 6 L16 18 M38 6 L38 18"][rawValue]
  }
  static let lengths = [1, 2, 4, 8]
}

/// What a finger did while a block was kept: a pad or the bend, at so many 64ths of a beat (GlowBlock.move).
struct JamMove: Codable, Equatable {
  var at: Int
  /// 0 ... 15 a punch-in, 16 the bend, 17 its throw into the echo.
  var what: Int
  var to: Int
  static let bend = 16, thrown = 17
}

struct JamBlock: Codable, Equatable, Identifiable {
  var id: Int
  var beats: Int
  /// For each player the letter it plays from, nil: it is out; where its loop begins, in beats; how loud, in hundredths.
  var from: [Int?]
  var start = [Int](repeating: 0, count: GlowStage.tracks)
  var level = [Int](repeating: 100, count: GlowStage.tracks)
  var effect: JamEffect?
  var slope = JamSlope.steady
  var amount = 60
  var blend = JamBlend.straight
  var blendBeats = 4
  var moves: [JamMove] = []

  init(id: Int, beats: Int, from: [Int?]) { (self.id, self.beats, self.from) = (id, beats, from) }

  /// The letter most of its players are from; nil: nobody plays.
  var lead: Int? {
    var n = [Int: Int]()
    for l in from { if let l = l { n[l, default: 0] += 1 } }
    let most = n.values.max() ?? 0
    return from.compactMap { $0 }.first { n[$0] == most }
  }
  /// Not every player that plays is from one letter.
  var mixed: Bool { Set(from.compactMap { $0 }).count > 1 }
  /// Its blend cannot be longer than it is.
  var blendLength: Int { min(blendBeats, beats) }

  var sane: Bool {
    let n = GlowStage.tracks
    return id > 0 && id < 1 << 24 && (1...GlowLetters.blockBeats).contains(beats) && from.count == n && start.count == n && level.count == n && from.allSatisfy { ($0 ?? 0) >= 0 && ($0 ?? 0) < GlowLetters.most }
      && start.allSatisfy { (0..<256).contains($0) } && level.allSatisfy { (0...130).contains($0) } && (0...100).contains(amount) && (1...31).contains(blendBeats)
      && moves.allSatisfy { (0..<8192).contains($0.at) && (0...17).contains($0.what) && (0...63).contains($0.to) }
  }

  /// As the engine takes it.
  var engine: GlowBlock {
    var b = GlowBlock(id: id, beats: beats, from: from, start: start, level: level)
    if let e = effect { (b.effect, b.how, b.amount) = (e.number, slope.rawValue, amount) }
    if blend != .straight { (b.blend, b.blendBeats) = (blend.rawValue, blendLength) }
    b.moves = moves.filter { $0.at < beats * 64 }.map { GlowBlock.move(at: $0.at, what: $0.what, to: $0.to) }
    return b
  }

  /// Words for its length: "4 bars", "6 beats".
  static func long(_ beats: Int) -> String {
    beats % 4 != 0 ? "\(beats) beat" + (beats == 1 ? "" : "s") : "\(beats / 4) bar" + (beats == 4 ? "" : "s")
  }
}

/// The jams there are to choose from: the loops of each letter.
struct Jams: Equatable {
  /// By player, then by letter, bars.
  let bars: [[Int]]
  init(_ sets: [LoopSet]) { bars = (0..<GlowStage.tracks).map { $0 < sets.count ? sets[$0].bars : [] } }

  func has(_ t: Int, _ letter: Int) -> Bool { bar(t, letter) > 0 }
  func bar(_ t: Int, _ letter: Int) -> Int { t >= 0 && t < bars.count && letter >= 0 && letter < bars[t].count ? bars[t][letter] : 0 }
  /// As long as its longest loop.
  func beats(_ letter: Int) -> Int { 4 * ((0..<bars.count).map { bar($0, letter) }.max() ?? 0) }
  /// The letters with a loop.
  var letters: [Int] { (0..<GlowLetters.most).filter { beats($0) > 0 } }
  /// The players with a loop in any of them.
  var who: [Int] { (0..<bars.count).filter { t in bars[t].contains { $0 > 0 } } }
  func players(_ letter: Int) -> [Int?] { (0..<GlowStage.tracks).map { has($0, letter) ? letter : nil } }
}

/// The arrangement, and everything that is done to it.
struct Arrangement: Codable, Equatable {
  private(set) var blocks: [JamBlock] = []
  /// Past the last block comes the first.
  var round = true

  init() {}
  init(blocks: [JamBlock], round: Bool = true) { (self.blocks, self.round) = (blocks, round) }

  /// What of a file makes sense: blocks that do not are left out, and no two have one number.
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: CodingKeys.self)
    round = (try? c.decode(Bool.self, forKey: .round)) ?? true
    var seen = Set<Int>()
    let all = (try? c.decode([Loose].self, forKey: .blocks)) ?? []
    blocks = Array(all.compactMap { $0.block }.filter { $0.sane && seen.insert($0.id).inserted }.prefix(GlowLetters.blocks))
  }
  private enum CodingKeys: String, CodingKey { case blocks, round }
  /// (one from a newer build that this one does not know leaves the others alone)
  private struct Loose: Decodable {
    let block: JamBlock?
    init(from decoder: Decoder) throws { block = try? JamBlock(from: decoder) }
  }

  var beats: Int { blocks.reduce(0) { $0 + $1.beats } }
  var full: Bool { blocks.count >= GlowLetters.blocks }
  func place(_ id: Int?) -> Int? { id.flatMap { n in blocks.firstIndex { $0.id == n } } }
  func block(_ id: Int?) -> JamBlock? { place(id).map { blocks[$0] } }
  /// The one after a place, round the end.
  func after(_ place: Int) -> JamBlock? { blocks.isEmpty ? nil : blocks[(place + 1) % blocks.count] }
  private var nextId: Int { (blocks.map { $0.id }.max() ?? 0) + 1 }

  /// A jam goes in at a place (nil: at the end), as long as it is. Its number; nil: there is no such jam, or no room.
  @discardableResult
  mutating func add(_ letter: Int, _ jams: Jams, at place: Int? = nil) -> Int? {
    let n = jams.beats(letter)
    guard n > 0, !full else { return nil }
    let b = JamBlock(id: nextId, beats: min(n, GlowLetters.blockBeats), from: jams.players(letter))
    blocks.insert(b, at: max(0, min(blocks.count, place ?? blocks.count)))
    return b.id
  }
  /// Blocks that were played, at the end.
  @discardableResult
  mutating func add(_ played: [JamBlock]) -> [Int] {
    var ids: [Int] = []
    for var b in played where !full {
      b.id = nextId
      ids.append(b.id)
      blocks.append(b)
    }
    return ids
  }
  /// A block goes before the one that stands at a place now (`blocks.count`: to the end).
  mutating func move(_ id: Int, to place: Int) {
    guard let i = self.place(id), place != i, place != i + 1 else { return }
    let b = blocks.remove(at: i)
    blocks.insert(b, at: max(0, min(blocks.count, place > i ? place - 1 : place)))
  }
  @discardableResult
  mutating func copy(_ id: Int) -> Int? {
    guard let i = place(id), !full else { return nil }
    var b = blocks[i]
    b.id = nextId
    blocks.insert(b, at: i + 1)
    return b.id
  }
  mutating func remove(_ id: Int) { blocks.removeAll { $0.id == id } }
  mutating func removeAll() { blocks = [] }
  mutating func change(_ id: Int, _ how: (inout JamBlock) -> Void) {
    guard let i = place(id) else { return }
    how(&blocks[i])
    blocks[i].id = id
  }

  /// It plays another jam, whole; its length, effect and blend stay.
  mutating func set(_ id: Int, jam letter: Int, _ jams: Jams) {
    guard jams.beats(letter) > 0 else { return }
    change(id) {
      $0.from = jams.players(letter)
      $0.start = [Int](repeating: 0, count: GlowStage.tracks)
    }
  }
  /// One player from another jam; from the one it has: it is out.
  mutating func set(_ id: Int, player t: Int, from letter: Int) {
    change(id) {
      guard $0.from.indices.contains(t) else { return }
      $0.from[t] = $0.from[t] == letter ? nil : letter
      $0.start[t] = 0
    }
  }
  /// A bar longer or shorter, on whole bars.
  mutating func lengthen(_ id: Int, by bars: Int) {
    change(id) {
      let now = $0.beats
      $0.beats = max(4, min(GlowLetters.blockBeats, bars < 0 ? (now + 3) / 4 * 4 + 4 * bars : now / 4 * 4 + 4 * bars))
    }
  }
  mutating func set(_ id: Int, blend: JamBlend, beats: Int? = nil) {
    change(id) {
      $0.blend = blend
      if let n = beats { $0.blendBeats = n }
    }
  }
  /// The same way out of every block.
  mutating func blendAll(as id: Int) {
    guard let b = block(id) else { return }
    for i in blocks.indices { (blocks[i].blend, blocks[i].blendBeats) = (b.blend, b.blendBeats) }
  }

  /// The beat a block begins at.
  func begins(_ place: Int) -> Int { blocks.prefix(place).reduce(0) { $0 + $1.beats } }
}

/// The arrangement as it was, to go back to.
struct ArrangePast {
  private var past: [Arrangement] = []
  private var last = ""
  var any: Bool { !past.isEmpty }
  /// Before a change. `run`: a finger that goes on doing the same thing is one change.
  mutating func mark(_ now: Arrangement, run: String = "") {
    if !run.isEmpty, run == last { return }
    last = run
    guard past.last != now else { return }
    past.append(now)
    if past.count > 60 { past.removeFirst() }
  }
  mutating func over() { last = "" }
  mutating func back() -> Arrangement? {
    last = ""
    return past.popLast()
  }
}

// MARK: keeping what is played

/// What was played by hand, or over the arrangement, as blocks. It is told every picture of the engine (`follow`) and every finger
/// (`pad`, `bend`), and cuts where a player changes: on the nearest beat.
struct JamTake {
  enum State: Equatable { case off, waits, on }
  private(set) var state = State.off
  private var blocks: [JamBlock] = []
  /// The one that is being kept, and the beat of the clock it began at.
  private var piece: JamBlock?
  private var began = 0
  private var line = 0.0
  /// How long the arrangement's block is that it is a copy of: its blend is at that one's end.
  private var whole: Int?
  /// Where each player's loop is against the clock: while that stays, nothing was changed.
  private var against: [Int?] = []
  private var clock = 0.0
  /// The pads that are down, and where the bend is: what the next block begins with.
  private var down = [Int: Int]()

  /// From the next bar line on (now, if the clock is on one).
  mutating func begin(_ l: GlowLetters) {
    self = JamTake()
    state = .waits
    line = (l.clock / 4 - 0.02).rounded(.up) * 4
  }

  /// `at`: the letter each player is at; `song`: the block of the arrangement that plays.
  mutating func follow(_ l: GlowLetters, at: [Int], _ jams: Jams, song: JamBlock?) {
    guard state != .off else { return }
    clock = l.clock
    if state == .waits {
      guard clock >= line else { return }
      state = .on
    }
    let n = GlowStage.tracks
    // (the clock's numbers are a picture old at most: a change is on the nearest beat)
    let from: [Int?] = (0..<n).map { t in t < at.count && !l.out.contains(t) && jams.has(t, at[t]) ? at[t] : nil }
    let now: [Int?] = (0..<n).map { t in
      guard let f = from[t] else { return nil }
      let len = Double(4 * jams.bar(t, f)), v = l.at + l.offsets[t] - clock
      // (a loop that lies between two beats stays on the one it was taken for)
      if t < against.count, let was = against[t], piece?.from[t] == f {
        let d = (v - Double(was)).truncatingRemainder(dividingBy: len), off = min(abs(d), len - abs(d))
        if off < 0.75 { return was }
      }
      return JamTake.mod(Int(v.rounded()), Int(len))
    }
    if piece == nil || piece?.from != from || against != now {
      let beat = piece == nil ? Int(line) : Int(clock.rounded())
      close(at: beat)
      var b = JamBlock(id: 1, beats: 4, from: from)
      b.start = (0..<n).map { t in from[t].map { JamTake.mod((now[t] ?? 0) + beat, 4 * jams.bar(t, $0)) } ?? 0 }
      for (what, to) in down.sorted(by: { $0.key < $1.key }) { b.moves.append(JamMove(at: 0, what: what, to: to)) }
      (piece, began, against) = (b, beat, now)
    }
    piece?.level = l.levels.map { Int((max(0, min(1.3, $0)) * 100).rounded()) }
    whole = song?.beats
    guard let s = song, var b = piece else { return }
    (b.effect, b.slope, b.amount, b.blendBeats) = (s.effect, s.slope, s.amount, s.blendBeats)
    // (players that changed over one after another are blocks of their own already)
    b.blend = s.blend == .hand ? .straight : s.blend
    piece = b
  }
  private static func mod(_ a: Int, _ b: Int) -> Int { b > 0 ? (a % b + b) % b : 0 }

  private mutating func close(at beat: Int) {
    guard var b = piece else { return }
    piece = nil
    var left = beat - began
    // (one that lasted less than half a beat was never there)
    guard left > 0 else { return }
    if left != whole { b.blend = .straight }
    let moves = b.moves
    var from = 0
    while left > 0 {
      let n = min(left, GlowLetters.blockBeats)
      b.beats = n
      b.moves = moves.filter { $0.at >= from * 64 && $0.at < (from + n) * 64 }.map { JamMove(at: $0.at - from * 64, what: $0.what, to: $0.to) }
      if !blocks.isEmpty || b.from.contains(where: { $0 != nil }) { blocks.append(b) }
      from += n
      left -= n
      b.start = b.start.map { $0 + n }                 // (whoever asks for it takes it round its loop: `end`)
    }
  }

  private mutating func note(_ what: Int, _ to: Int) {
    if to == 0 { down[what] = nil } else { down[what] = to }
    guard state == .on, let b = piece else { return }
    let at = max(0, min(8191, Int(((clock - Double(began)) * 64).rounded())))
    // (a finger that moves is told thirty times a second: every sixteenth part of a beat is enough, but where it lets go)
    if to != 0, let last = b.moves.last(where: { $0.what == what }), last.to != 0, at - last.at < 4 || abs(last.to - to) < 3 { return }
    piece?.moves.append(JamMove(at: at, what: what, to: to))
  }
  /// A finger on a pad leans so far, 0 ... 1; nil: it left.
  mutating func pad(_ p: Int, _ lean: Double?) { if (0..<16).contains(p) { note(p, lean.map { 1 + Int((max(0, min(1, $0)) * 62).rounded()) } ?? 0) } }
  mutating func bend(_ at: (x: Double, y: Double)?) {
    note(JamMove.bend, at.map { max(1, min(63, 32 + Int(($0.x * 31).rounded()))) } ?? 0)
    let up = at.map { Int((max(0, min(1, $0.y)) * 63).rounded()) } ?? 0
    if up > 0 || down[JamMove.thrown] != nil { note(JamMove.thrown, up) }
  }

  /// It is over: the blocks, the last one on whole bars when it is longer than two beats.
  mutating func end(_ jams: Jams) -> [JamBlock] {
    if state == .on, piece != nil {
      let n = clock - Double(began)
      close(at: began + (n > 2 ? max(1, Int((n / 4).rounded())) * 4 : max(blocks.isEmpty ? 1 : 0, Int(n.rounded()))))
    }
    var out = blocks
    var room = GlowLetters.moves
    for i in out.indices {
      out[i].start = (0..<GlowStage.tracks).map { t in out[i].from[t].map { JamTake.mod(out[i].start[t], 4 * jams.bar(t, $0)) } ?? 0 }
      out[i].moves = Array(out[i].moves.prefix(room))
      room -= out[i].moves.count
    }
    self = JamTake()
    return out
  }
}

// MARK: playing by hand

enum Perform {
  /// When what is tapped comes in.
  static let lines = [(0, "Now"), (1, "On the beat"), (4, "On the bar"), (16, "Every 4 bars")]
  /// What the bend does when the finger leaves.
  enum Leaves: Int, CaseIterable {
    case springs, stays, repeats
    var name: String { ["Springs back", "Stays", "Repeats"][rawValue] }
  }

  /// What a player's place under a letter is.
  enum Clip: Equatable {
    case none, rests, plays, comes, goes
  }
  /// `queued`: the letter the player was asked to go to.
  static func clip(_ l: GlowLetters, _ jams: Jams, _ t: Int, _ letter: Int, at: Int, queued: Int?, runs: Bool) -> Clip {
    guard jams.has(t, letter) else { return .none }
    if queued == letter || l.next == letter { return .comes }
    guard runs, at == letter, !l.out.contains(t) else { return .rests }
    return l.leaving.contains(t) || queued != nil || l.next != nil ? .goes : .plays
  }

  /// Every player from another jam that has a loop for it; one that is held stays. nil: it stays as it is.
  static func shuffle(_ jams: Jams, at: [Int], held: Set<Int>, _ any: (Int) -> Int) -> [Int?] {
    (0..<GlowStage.tracks).map { t in
      let can = jams.letters.filter { jams.has(t, $0) && !($0 == at[t]) }
      return held.contains(t) || can.isEmpty ? nil : can[any(can.count)]
    }
  }

  /// A bend that repeats: where the finger was, by the beats since it came down.
  struct Loop: Equatable {
    private(set) var path: [(at: Double, x: Double, y: Double)] = []
    private(set) var beats = 0.0
    private var from = 0.0
    static func == (a: Loop, b: Loop) -> Bool { a.beats == b.beats && a.from == b.from && a.path.count == b.path.count }

    mutating func down(_ clock: Double, _ x: Double, _ y: Double) { (path, beats, from) = ([(0, x, y)], 0, clock) }
    mutating func moved(_ clock: Double, _ x: Double, _ y: Double) { if beats == 0, !path.isEmpty, path.count < 2000 { path.append((max(0, clock - from), x, y)) } }
    /// The finger left: it goes round in 1, 2, 4 or more whole bars' beats. False: it was only a tap.
    mutating func up(_ clock: Double) -> Bool {
      let n = clock - from
      guard path.count > 3, n > 0.2 else {
        self = Loop()
        return false
      }
      beats = n > 6 ? (n / 4).rounded(.up) * 4 : n > 2 ? 4 : max(1, n.rounded())
      return true
    }
    func at(_ clock: Double) -> (x: Double, y: Double)? {
      guard beats > 0, let first = path.first else { return nil }
      let t = ((clock - from).truncatingRemainder(dividingBy: beats) + beats).truncatingRemainder(dividingBy: beats)
      let p = path.last { $0.at <= t } ?? first
      return (p.x, p.y)
    }
  }
}

/// What a song keeps of its jams beside their loops: every letter's own sounds, and the arrangement.
struct JamBook: Codable, Equatable {
  var arrangement = Arrangement()
  /// nil: a song from before letters had their own.
  var sounds: GlowJams.Kept?

  private static let name = "desk.jams.v1"
  static func kept(in store: UserDefaults) -> JamBook? { store.data(forKey: name).flatMap { try? JSONDecoder().decode(JamBook.self, from: $0) } }
  func keep(in store: UserDefaults) { if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: JamBook.name) } }
}
