// The look of both apps – the chords of a key on the circle of fifths: majors outside, their minors inside, home at the
// top. Chords that lie beside each other share two of their three notes, so a neighbour always follows well. Or the seven
// chords of the key by their steps, from the tonic up. On both a person can give any chord another shape (ChordBook).
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

/// The shape a person gives one chord, whatever it is by itself.
enum ChordShape: String, Codable, CaseIterable {
  case own, major, minor, sus2, sus4, seven, majorSeven, minorSeven, diminished, augmented
  case six, minorSix, addNine, nine, majorNine, minorNine, sevenSus, halfDiminished, diminishedSeven

  var kind: ChordWheel.Kind? {
    switch self {
    case .own: return nil
    case .major: return .major
    case .minor: return .minor
    case .sus2: return .sus2
    case .sus4: return .sus4
    case .seven: return .seven
    case .majorSeven: return .majorSeven
    case .minorSeven: return .minorSeven
    case .diminished: return .diminished
    case .augmented: return .augmented
    default: return .more(self)
    }
  }
  /// On its button; in full, for who does not see it.
  var word: String {
    switch self {
    case .own: return "Own"
    case .major: return "Maj"
    case .minor: return "Min"
    case .diminished: return "Dim"
    case .augmented: return "Aug"
    default: return kind?.sign ?? ""
    }
  }
  var said: String {
    switch self {
    case .own: return "Its own shape"
    case .major: return "Major"
    case .minor: return "Minor"
    case .sus2: return "Suspended second"
    case .sus4: return "Suspended fourth"
    case .seven: return "Seventh"
    case .majorSeven: return "Major seventh"
    case .minorSeven: return "Minor seventh"
    case .diminished: return "Diminished"
    case .augmented: return "Augmented"
    case .six: return "Sixth"
    case .minorSix: return "Minor sixth"
    case .addNine: return "Added ninth"
    case .nine: return "Ninth"
    case .majorNine: return "Major ninth"
    case .minorNine: return "Minor ninth"
    case .sevenSus: return "Seventh, suspended fourth"
    case .halfDiminished: return "Half diminished"
    case .diminishedSeven: return "Diminished seventh"
    }
  }
}

/// The shapes the chords were given, for each instrument, and which of the two layouts is up. Kept by itself: the engine
/// knows nothing of it.
struct ChordBook: Equatable {
  static let count = 4
  /// By a chord's place (ChordWheel.Spot.place).
  var tracks = [[Int: ChordShape]](repeating: [:], count: ChordBook.count)
  /// What was done to them by hand (ChordHand.swift).
  var hands = [[Int: ChordHand]](repeating: [:], count: ChordBook.count)
  /// The seven chords of the key, not the circle.
  var inKey = false
  /// The piano stands under the chords, not the strings.
  var piano = false

  mutating func give(_ shape: ChordShape, to place: Int, track t: Int) {
    guard tracks.indices.contains(t) else { return }
    tracks[t][place] = shape == .own ? nil : shape
    // (it keeps its inversion, if the new shape has so many; one that was built by hand goes)
    guard hands.indices.contains(t), let h = hands[t][place] else { return }
    let turn = h.notes == nil ? min(h.turn, (shape.kind?.notes.count ?? 3) - 1) : 0
    hands[t][place] = turn > 0 ? ChordHand(turn: turn) : nil
  }
  func shape(_ place: Int, track t: Int) -> ChordShape { tracks.indices.contains(t) ? tracks[t][place] ?? .own : .own }

  private static let name = "chords.book.v1"
  static func kept(in store: UserDefaults) -> ChordBook? {
    guard let data = store.data(forKey: name), let b = try? JSONDecoder().decode(ChordBook.self, from: data), b.tracks.count == count, b.hands.count == count else { return nil }
    return b
  }
  func keep(in store: UserDefaults) {
    if let data = try? JSONEncoder().encode(self) { store.set(data, forKey: ChordBook.name) }
  }
}

extension ChordBook: Codable {
  private enum Keys: String, CodingKey { case tracks, hands, inKey, piano }
  /// (one kept before a chord could be built by hand has only its shapes)
  init(from decoder: Decoder) throws {
    let c = try decoder.container(keyedBy: Keys.self)
    self.init()
    tracks = try c.decode([[Int: ChordShape]].self, forKey: .tracks)
    inKey = try c.decode(Bool.self, forKey: .inKey)
    hands = try c.decodeIfPresent([[Int: ChordHand]].self, forKey: .hands) ?? hands
    piano = try c.decodeIfPresent(Bool.self, forKey: .piano) ?? false
  }
  func encode(to encoder: Encoder) throws {
    var c = encoder.container(keyedBy: Keys.self)
    try c.encode(tracks, forKey: .tracks)
    try c.encode(hands, forKey: .hands)
    try c.encode(inKey, forKey: .inKey)
    try c.encode(piano, forKey: .piano)
  }
}

struct ChordWheel: Equatable {
  enum Kind: Equatable {
    case major, minor, diminished, augmented, sus2, sus4, seven, majorSeven, minorSeven
    /// What a rare scale puts on one of its steps: its third and its fifth.
    case other(Int, Int)
    /// A shape only a person gives; the notes of one built by hand, each once, within an octave.
    case more(ChordShape), made([Int])
    /// Its notes over its root.
    var notes: [Int] {
      switch self {
      case .major: return [0, 4, 7]
      case .minor: return [0, 3, 7]
      case .diminished: return [0, 3, 6]
      case .augmented: return [0, 4, 8]
      case .sus2: return [0, 2, 7]
      case .sus4: return [0, 5, 7]
      case .seven: return [0, 4, 7, 10]
      case .majorSeven: return [0, 4, 7, 11]
      case .minorSeven: return [0, 3, 7, 10]
      case .other(let third, let fifth): return [0, third, fifth]
      case .made(let all): return all
      case .more(let shape):
        switch shape {
        case .six: return [0, 4, 7, 9]
        case .minorSix: return [0, 3, 7, 9]
        case .addNine: return [0, 4, 7, 14]
        case .nine: return [0, 4, 7, 10, 14]
        case .majorNine: return [0, 4, 7, 11, 14]
        case .minorNine: return [0, 3, 7, 10, 14]
        case .sevenSus: return [0, 5, 7, 10]
        case .halfDiminished: return [0, 3, 6, 10]
        case .diminishedSeven: return [0, 3, 6, 9]
        default: return [0, 4, 7]
        }
      }
    }
    var sign: String {
      switch self {
      case .major, .other, .made: return ""
      case .minor: return "m"
      case .diminished: return "°"
      case .augmented: return "+"
      case .sus2: return "sus2"
      case .sus4: return "sus4"
      case .seven: return "7"
      case .majorSeven: return "maj7"
      case .minorSeven: return "m7"
      case .more(let shape):
        switch shape {
        case .six: return "6"
        case .minorSix: return "m6"
        case .addNine: return "add9"
        case .nine: return "9"
        case .majorNine: return "maj9"
        case .minorNine: return "m9"
        case .sevenSus: return "7sus4"
        case .halfDiminished: return "m7♭5"
        case .diminishedSeven: return "°7"
        default: return ""
        }
      }
    }
    static func of(third: Int, fifth: Int) -> Kind {
      let plain: [Kind] = [.major, .minor, .diminished, .augmented]
      return plain.first { $0.notes == [0, third, fifth] } ?? .other(third, fifth)
    }
  }

  struct Spot: Equatable, Identifiable {
    let id: Int
    /// 0 C ... 11 B.
    let root: Int
    var kind: Kind
    /// All its notes are in the scale; it is the key's own chord.
    let fits: Bool
    let home: Bool
    /// The middle and the radius, with the wheel's own radius 1.
    let x: Double
    let y: Double
    let radius: Double
    /// Where the book keeps its shape: a chord of the circle by what it is, one of the key by its step, so that it goes along
    /// into another key.
    var place = 0
    /// The shape it was given.
    var shape = ChordShape.own
    /// Its step in the key, 0 ..< 7 (-1: it is on the circle).
    var step = -1
    /// What it is before anybody changes it; how many of its notes went from the bottom to the top; and the notes over its
    /// root that it was built of by hand (ChordHand.swift).
    var bare = Kind.major
    var turn = 0
    var made: [Int]?
    /// Its notes as they are played, low to high.
    var voiced: [Int] = []

    var tones: Set<Int> { Set(kind.notes.map { (root + $0) % 12 }) }
  }

  let spots: [Spot]
  static let outside = 0.79, inside = 0.47
  /// They are the chords of the key, by their steps (`tile` says where each stands).
  let inKey: Bool
  /// The tones of the key, 0 C ... 11 B.
  let own: Set<Int>
  /// What each of the twelve tones is called in this key (ChordSpelling).
  let names: [String]

  /// `scale`: the semitones over the key that are in it. `shapes`: what the chords were given, by their places.
  init(key: Int, scale: [Int], shapes: [Int: ChordShape] = [:], hands: [Int: ChordHand] = [:], inKey: Bool = false) {
    self.inKey = inKey
    let own = Set(scale.map { ((key + $0) % 12 + 12) % 12 })
    self.own = own
    names = ChordSpelling.key(key, scale: ChordWheel.parent(scale))
    func given(_ place: Int, _ own: Kind) -> (kind: Kind, shape: ChordShape) {
      let s = shapes[place] ?? .own
      return (s.kind ?? own, s)
    }
    /// What a person did to it by hand comes over it.
    func handled(_ spot: Spot, bare: Kind) -> Spot {
      var s = spot
      let base = ChordWheel.note(s.root, from: ChordWheel.base), h = hands[s.place] ?? ChordHand()
      s.bare = bare
      if let made = h.notes, !made.isEmpty {
        s.made = made
        s.voiced = ChordWheel.placed(made, base: base)
        s.kind = .made(Set(made.map { (($0 % 12) + 12) % 12 }).sorted())
      } else {
        s.turn = min(h.turn, s.kind.notes.count - 1)
        s.voiced = ChordWheel.voiced(s.kind.notes, turn: s.turn, base: base)
      }
      return s
    }
    if inKey {
      spots = ChordWheel.steps(scale).enumerated().map { d, s in
        let place = 100 + d, g = given(place, s.kind)
        return handled(Spot(id: d, root: ((key + s.over) % 12 + 12) % 12, kind: g.kind, fits: true, home: d == 0, x: 0, y: 0, radius: 0, place: place, shape: g.shape, step: d), bare: s.kind)
      }
      return
    }
    func fits(_ root: Int, _ kind: Kind) -> Bool { kind.notes.allSatisfy { own.contains((root + $0) % 12) } }
    let minor = !scale.contains(4) && scale.contains(3)
    // (at the top: the key's own major chord, or the major chord a minor key shares its notes with)
    let top = minor ? key + 3 : key
    var out: [Spot] = []
    for k in 0..<12 {
      let turn = Double(k) / 12 * 2 * .pi, root = ((top + 7 * k) % 12 + 12) % 12, under = (root + 9) % 12
      let big = fits(root, .major)
      let outer = given(root, .major)
      out.append(handled(Spot(id: k, root: root, kind: outer.kind, fits: big, home: !minor && root == key % 12, x: ChordWheel.outside * sin(turn), y: -ChordWheel.outside * cos(turn),
                      radius: big ? 0.142 : 0.105, place: root, shape: outer.shape), bare: .major))
      // (the minor chord with the same notes but one; where only its narrow brother is in the scale, that one)
      let kind: Kind = !fits(under, .minor) && fits(under, .diminished) ? .diminished : .minor, small = fits(under, kind)
      let inner = given(12 + under, kind)
      out.append(handled(Spot(id: 12 + k, root: under, kind: inner.kind, fits: small, home: minor && under == key % 12, x: ChordWheel.inside * sin(turn), y: -ChordWheel.inside * cos(turn),
                      radius: small ? 0.118 : 0.092, place: 12 + under, shape: inner.shape), bare: kind))
    }
    spots = out
  }

  /// The scale that a key's chords come from: a scale of five notes, or the blues', takes the chords of the seven notes it is
  /// a part of (as the engine does, app/ag_mods.h chord_scale).
  static func parent(_ scale: [Int]) -> [Int] {
    let major = [0, 2, 4, 5, 7, 9, 11], minor = [0, 2, 3, 5, 7, 8, 10]
    switch scale {
    case [0, 2, 4, 7, 9], [0, 4, 5, 7, 11]: return major
    case [0, 3, 5, 7, 10], [0, 3, 5, 6, 7, 10]: return minor
    case [0, 2, 5, 7, 10]: return [0, 2, 3, 5, 7, 9, 10]
    case [0, 4, 6, 7, 11]: return [0, 2, 4, 6, 7, 9, 11]
    case [0, 1, 3, 4, 5, 6, 8, 10]: return [0, 1, 3, 5, 6, 8, 10]
    default: return (6...8).contains(scale.count) ? scale : major
    }
  }

  /// The chord on every step of a scale, seven at most: every other note of it.
  static func steps(_ scale: [Int]) -> [(over: Int, kind: Kind)] {
    let all = parent(scale), n = all.count
    func note(_ i: Int) -> Int { all[i % n] + 12 * (i / n) }
    return (0..<min(7, n)).map { d in (over: all[d], kind: Kind.of(third: note(d + 2) - all[d], fifth: note(d + 4) - all[d])) }
  }

  /// The seventh chord on a step: its four notes over its root (app/ag_mods.h stack_iv).
  static func seventh(_ scale: [Int], _ d: Int) -> [Int] {
    let all = parent(scale), n = all.count, on = n == 6 ? [0, 2, 4, 5] : [0, 2, 4, 6]
    return on.map { all[(d + $0) % n] + 12 * ((d + $0) / n) - all[d % n] }
  }

  /// A step's number as players write it, large for a major third and small for a minor one; and its name.
  static func numeral(_ s: Spot) -> String {
    let up = ["I", "II", "III", "IV", "V", "VI", "VII"]
    guard up.indices.contains(s.step) else { return "" }
    let kind = s.made == nil ? s.kind : s.bare, low = kind.notes[1] == 3, end = kind == .diminished ? "°" : kind == .augmented ? "+" : ""
    return (low ? up[s.step].lowercased() : up[s.step]) + end
  }
  func stepName(_ s: Spot) -> String {
    let names = ["Tonic", "Supertonic", "Mediant", "Subdominant", "Dominant", "Submediant", "Leading"]
    guard inKey, spots.count == 7, names.indices.contains(s.step) else { return s.step == 0 ? "Tonic" : "" }
    // (a whole tone under the tonic it does not lead there)
    return s.step == 6 && (s.root - spots[0].root + 12) % 12 != 11 ? "Subtonic" : names[s.step]
  }

  /// Where a chord of the key stands, in a box 1 wide and 1 high from its top left: two rows, the tonic at the lower left,
  /// upwards as on the pads.
  static func tile(_ i: Int, of n: Int) -> (x: Double, y: Double, w: Double, h: Double) {
    let below = (n + 1) / 2, low = i < below, many = Double(max(1, low ? below : n - below)), at = Double(low ? i : i - below)
    return (at / many, low ? 0.5 : 0, 1 / many, 0.5)
  }
  /// The tile under a place of that box.
  func tile(at x: Double, _ y: Double) -> Int? {
    guard (0..<1).contains(x), (0..<1).contains(y) else { return nil }
    return spots.indices.first {
      let t = ChordWheel.tile($0, of: spots.count)
      return x >= t.x && x < t.x + t.w && y >= t.y && y < t.y + t.h
    }.map { spots[$0].id }
  }

  /// The chord that some notes make: while a finger holds one (`down`), that one or none (an arp and a loop may make others
  /// by the way); else the one all of whose tones sound,
  /// the lowest note's own first (C sus2 and G sus4 are the same notes). nil: none does.
  func heard(_ notes: [Int], down: Set<Int> = [], arp: Bool = false) -> Spot? {
    // (an arp's notes come one by one and in other octaves: what sounds together by the way is no chord anybody chose)
    if arp { return spots.first { down.contains($0.id) } }
    guard let low = notes.min() else { return nil }
    let sound = Set(notes.map { (($0 % 12) + 12) % 12 }), bass = ((low % 12) + 12) % 12
    let all = spots.filter { $0.tones.isSubset(of: sound) }
    if !down.isEmpty { return all.first { down.contains($0.id) } }
    return all.first { $0.root == bass } ?? all.first { $0.fits } ?? all.first
  }

  /// The spot nearest to a place of the wheel, its own radius 1; nil: nothing is near.
  func near(_ x: Double, _ y: Double) -> Int? {
    func far(_ s: Spot) -> Double { ((s.x - x) * (s.x - x) + (s.y - y) * (s.y - y)).squareRoot() }
    guard let s = spots.min(by: { far($0) < far($1) }), far(s) < 0.2 else { return nil }
    return s.id
  }

  /// Where a chord's root is played: the octave from `base` up.
  static func note(_ root: Int, from base: Int) -> Int { base + (((root - base) % 12) + 12) % 12 }
}

/// Eight strings tuned to a chord: one hand holds it, the other strums. A string is one plain note, whatever the player's
/// own chords are, and rings on for a moment after the finger has left it.
enum ChordStrings {
  static let count = 8
  /// The strings that ring at once, and how long one rings after the finger, seconds. (Every one is a voice of the engine's.)
  static let most = 6
  static let rings = 0.7

  /// The chord's own notes from middle C up, low to high: they stay in one place from chord to chord, so that a strum over a
  /// change leads on. (One with another note at the bottom, or built by hand, has its own lowest note on the first string,
  /// and may have fewer.)
  static func notes(_ spot: ChordWheel.Spot) -> [Int] {
    var out: [Int] = [], n = spot.byHand ? 60 + (spot.voiced.first ?? 0) % 12 : 60
    while out.count < count, n <= 96 {
      if spot.tones.contains(n % 12) { out.append(n) }
      n += 1
    }
    return out
  }

  /// How hard a string sounds under a finger that crosses it, points a second; a tap: nil.
  static func velocity(_ speed: Double?) -> Int {
    guard let v = speed else { return 84 }
    return Int((50 + 66 * min(1, max(0, v) / 1800).squareRoot()).rounded())
  }

  /// The strings between two places, the one it came from left out: none is skipped by a fast hand.
  static func crossed(from a: Int, to b: Int) -> [Int] { a == b ? [] : a < b ? Array(a + 1...b) : Array((b..<a).reversed()) }

  /// Which strings ring, the one plucked longest ago first.
  struct Ring {
    private(set) var order: [Int] = []
    /// -> the string that has to stop for it.
    mutating func pluck(_ i: Int) -> Int? {
      order.removeAll { $0 == i }
      let old = order.count >= ChordStrings.most ? order.removeFirst() : nil
      order.append(i)
      return old
    }
    mutating func end(_ i: Int) { order.removeAll { $0 == i } }
  }
}
