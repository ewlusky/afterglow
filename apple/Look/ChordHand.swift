// The look of both apps – a chord changed by hand: another kind, another note at the bottom, or built key by key on a
// piano; and what the notes that come of it are called.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

/// What a person did to one chord beyond its shape. Kept with the chord's place, so that it goes along into another key.
struct ChordHand: Equatable, Codable {
  /// How many of its notes went from the bottom to the top.
  var turn = 0
  /// Built on the piano: its notes over the root as it is played there, low to high.
  var notes: [Int]?
  var isEmpty: Bool { turn == 0 && notes == nil }
}

/// A change to the chord in front.
enum ChordEdit: Equatable {
  case shape(ChordShape)
  /// The next inversion; after the last the root is at the bottom again.
  case turn
  /// A key of the piano: its note comes into the chord, or goes.
  case key(Int)
  /// As it was before anybody changed it.
  case reset
}

extension ChordBook {
  /// The most notes a chord built by hand can have. (Each is a voice of the engine's.)
  static let most = 8

  /// The chord as `spot` has it now, changed. -> false: nothing came of it.
  mutating func edit(_ e: ChordEdit, _ spot: ChordWheel.Spot, track t: Int) -> Bool {
    guard tracks.indices.contains(t), hands.indices.contains(t) else { return false }
    let was = self, base = ChordWheel.note(spot.root, from: ChordWheel.base)
    switch e {
    case .shape(let c): give(c, to: spot.place, track: t)
    case .reset:
      tracks[t][spot.place] = nil
      hands[t][spot.place] = nil
    case .turn:
      if let made = spot.made {
        put(ChordWheel.voiced(made, turn: 1, base: base), spot, base, t)
      } else {
        hands[t][spot.place] = ChordHand(turn: (spot.turn + 1) % min(4, spot.kind.notes.count))
        if hands[t][spot.place]?.isEmpty ?? false { hands[t][spot.place] = nil }
      }
    case .key(let n):
      var all = Set(spot.voiced)
      if all.remove(n) == nil { all.insert(n) }
      guard !all.isEmpty, all.count <= ChordBook.most else { return false }
      put(all.sorted(), spot, base, t)
    }
    return self != was
  }

  /// Notes onto a chord. What is one of the shapes, in any of its inversions, is kept as that.
  private mutating func put(_ notes: [Int], _ spot: ChordWheel.Spot, _ base: Int, _ t: Int) {
    for c in ChordShape.allCases {
      let over = (c.kind ?? spot.bare).notes
      for k in 0..<min(4, over.count) where ChordWheel.voiced(over, turn: k, base: base) == notes {
        tracks[t][spot.place] = c == .own ? nil : c
        hands[t][spot.place] = k == 0 ? nil : ChordHand(turn: k)
        return
      }
    }
    tracks[t][spot.place] = nil
    hands[t][spot.place] = ChordHand(notes: notes.map { $0 - base })
  }
}

extension ChordWheel {
  /// The octave the lowest note of a chord is in, from this note up; and the highest key of a chord built by hand.
  static let base = 48, top = 76

  /// A chord as it is played: its lowest notes go up an octave, `turn` of them, and its bass stays in the one octave from
  /// `base` up, so that an inversion turns in its place and does not climb.
  static func voiced(_ over: [Int], turn: Int, base root: Int) -> [Int] {
    var n = over.map { $0 + root }.sorted()
    for _ in 0..<max(0, turn) where n.count > 1 {
      // (past the one that is lowest now, or it would be no inversion; and onto a key of its own: none is lost)
      var low = n.removeFirst() + 12
      while low <= n[0] || n.contains(low) { low += 12 }
      n.append(low)
      n.sort()
    }
    while let low = n.first, low >= base + 12 { n = n.map { $0 - 12 } }
    while let low = n.first, low < base { n = n.map { $0 + 12 } }
    return n
  }

  /// One built by hand stays where it was put, as long as the piano has the keys.
  static func placed(_ over: [Int], base root: Int) -> [Int] {
    var n = over.map { $0 + root }.sorted()
    while let low = n.first, low < base { n = n.map { $0 + 12 } }
    while let low = n.first, let high = n.last, high > top, low - 12 >= base { n = n.map { $0 - 12 } }
    return n
  }

  /// The shapes of a chord as a finger goes through them, its own in the middle: upwards it gets more notes, the seventh
  /// that the key has first; downwards it is suspended, then has the other third.
  func ladder(_ s: Spot) -> [ChordShape] {
    let small = s.bare.notes.count > 1 && s.bare.notes[1] == 3, flat = own.contains((s.root + 10) % 12) && !own.contains((s.root + 11) % 12)
    let down: [ChordShape] = [.sus4, .sus2, small ? .minor : .major, small ? .major : .minor, .sevenSus, .diminished, .halfDiminished, .diminishedSeven, .augmented]
    let up: [ChordShape] = small ? [.minorSeven, .minorNine, .minorSix, .seven, .nine, .majorSeven, .majorNine, .addNine, .six]
      : (flat ? [.seven, .nine] : [.majorSeven, .majorNine]) + [.addNine, .six] + (flat ? [.majorSeven, .majorNine] : [.seven, .nine]) + [.minorSeven, .minorNine, .minorSix]
    // (the one it is by itself is there once, as its own)
    func others(_ all: [ChordShape]) -> [ChordShape] { all.filter { $0.kind != s.bare } }
    return others(down).reversed() + [.own] + others(up)
  }
}

extension ChordWheel.Spot {
  /// It is played note by note, as it stands here: the engine makes no such chord by itself.
  var byHand: Bool { turn > 0 || made != nil }

  /// What it is called: Cm7, Cm7/E♭; one that has no name says its notes.
  func words(_ name: (Int) -> String) -> String {
    guard let low = voiced.first else { return name(root) + kind.sign }
    if made == nil { return name(root) + kind.sign + (turn > 0 ? "/" + name(low % 12) : "") }
    if voiced.count == 1 { return name(low % 12) + " alone" }
    guard let it = ChordName.of(voiced, root: root) else { return said(name) }
    return name(it.root) + it.sign + (low % 12 == it.root ? "" : "/" + name(low % 12))
  }

  /// Its notes, low to high.
  func said(_ name: (Int) -> String) -> String { voiced.map { name($0 % 12) }.joined(separator: " ") }

  /// Which inversion it is: 0 the root is at the bottom. nil: nobody can say, it has no name.
  var inversion: Int? {
    guard made != nil else { return turn }
    guard let low = voiced.first, let it = ChordName.of(voiced, root: root) else { return nil }
    let over = Set(voiced.map { ($0 - it.root + 144) % 12 }), third = over.contains(3) || over.contains(4)
    // (a second beside a third is a ninth: it counts from the top)
    func place(_ i: Int) -> Int { i < 3 && i > 0 && third ? i + 12 : i }
    return over.map(place).sorted().firstIndex(of: place((low - it.root + 144) % 12))
  }
}

/// Notes by their letters, as they are written: a third is two letters up, so that the chord on E♭ has a G♭ and never an F♯.
enum ChordSpelling {
  private static let letters: [(name: String, tone: Int)] = [("C", 0), ("D", 2), ("E", 4), ("F", 5), ("G", 7), ("A", 9), ("B", 11)]
  /// The keys as the app calls them.
  private static let usual = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
  private static let flats = ["C", "D♭", "D", "E♭", "E", "F", "G♭", "G", "A♭", "A", "B♭", "B"]
  private static let sharps = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"]

  /// A tone so many letters over a named one. nil: it would need a double sharp or flat, which nobody wants to read.
  private static func letter(_ steps: Int, over name: String, tone: Int) -> String? {
    guard let first = name.first, let i = letters.firstIndex(where: { $0.name == String(first) }) else { return nil }
    let l = letters[(i + steps) % 7]
    switch (tone - l.tone + 12) % 12 {
    case 0: return l.name
    case 1: return l.name + "♯"
    case 11: return l.name + "♭"
    default: return nil
    }
  }

  /// The twelve tones in a key: those of its scale a letter each, the others as its own are, flat or sharp.
  static func key(_ key: Int, scale: [Int]) -> [String] {
    let k = ((key % 12) + 12) % 12
    var out = usual
    if scale.count == 7 {
      let own = scale.enumerated().map { i, over in (tone: (k + over) % 12, name: letter(i, over: usual[k], tone: (k + over) % 12)) }
      let said = own.compactMap { $0.name }.joined()
      if said.contains("♭") { out = flats } else if said.contains("♯") { out = sharps }
      for o in own { if let n = o.name { out[o.tone] = n } }
    }
    return out
  }

  /// The twelve tones round a chord: its own by their places in it, the others as in the key.
  static func chord(root: Int, over: [Int], in key: [String]) -> [String] {
    let has = Set(over.map { (($0 % 12) + 12) % 12 }), name = key[root]
    var out = name.contains("♭") ? flats : name.contains("♯") ? sharps : key
    out[root] = name
    for i in has where i > 0 {
      let steps: Int
      switch i {
      case 1, 2: steps = 1
      case 3: steps = has.contains(4) ? 1 : 2                                       // (♯9)
      case 4: steps = 2
      case 5: steps = 3
      case 6: steps = has.contains(7) ? 3 : 4                                       // (♯11, ♭5)
      case 7: steps = 4
      case 8: steps = has.contains(7) || !has.contains(4) ? 5 : 4                   // (♭13, ♯5)
      case 9: steps = has.contains(3) && has.contains(6) && !has.contains(7) ? 6 : 5 // (a diminished seventh, a sixth)
      default: steps = 6
      }
      let tone = (root + i) % 12
      out[tone] = letter(steps, over: name, tone: tone) ?? out[tone]
    }
    return out
  }
}

extension ChordWheel {
  /// What the notes are called round one of its chords, by their numbers.
  func says(_ s: Spot) -> (Int) -> String {
    let all = ChordSpelling.chord(root: s.root, over: s.kind.notes, in: names)
    return { all[(($0 % 12) + 12) % 12] }
  }
}

/// What notes are called together.
struct ChordName: Equatable {
  /// 0 C ... 11 B.
  let root: Int
  let sign: String

  /// By the notes over a root, the plainest first.
  private static let known: [([Int], String)] = [
    ([0, 4, 7], ""), ([0, 3, 7], "m"), ([0, 7], "5"), ([0, 3, 6], "°"), ([0, 4, 8], "+"), ([0, 5, 7], "sus4"), ([0, 2, 7], "sus2"),
    ([0, 4, 7, 10], "7"), ([0, 4, 7, 11], "maj7"), ([0, 3, 7, 10], "m7"), ([0, 3, 6, 10], "m7♭5"), ([0, 3, 6, 9], "°7"), ([0, 3, 7, 11], "m(maj7)"),
    ([0, 4, 8, 10], "7♯5"), ([0, 4, 6, 10], "7♭5"), ([0, 4, 8, 11], "maj7♯5"), ([0, 5, 7, 10], "7sus4"),
    ([0, 4, 7, 9], "6"), ([0, 3, 7, 9], "m6"), ([0, 2, 4, 7], "add9"), ([0, 2, 3, 7], "m(add9)"), ([0, 2, 4, 7, 9], "6/9"),
    ([0, 2, 4, 7, 10], "9"), ([0, 2, 4, 7, 11], "maj9"), ([0, 2, 3, 7, 10], "m9"), ([0, 2, 5, 7, 10], "9sus4"),
    ([0, 1, 4, 7, 10], "7♭9"), ([0, 3, 4, 7, 10], "7♯9"), ([0, 2, 3, 5, 7, 10], "m11"), ([0, 2, 4, 7, 9, 10], "13"),
    ([0, 4, 10], "7"), ([0, 3, 10], "m7"), ([0, 4, 11], "maj7"), ([0, 4], "(no 5)"), ([0, 3], "m(no 5)")
  ]

  /// `root`: the root of the chord they were made from. While it is among them they are named from it, so that a chord keeps
  /// its name as its notes change places: C E♭ G B♭ over E♭ is Cm7/E♭ there, not E♭6. Else the plainest name, the lowest note's first.
  static func of(_ notes: [Int], root: Int) -> ChordName? {
    guard let low = notes.min() else { return nil }
    let tones = Set(notes.map { (($0 % 12) + 12) % 12 })
    func place(_ r: Int) -> Int? {
      let over = Set(tones.map { ($0 - r + 12) % 12 }).sorted()
      return known.firstIndex { $0.0 == over }
    }
    if tones.contains(root), let i = place(root) { return ChordName(root: root, sign: known[i].1) }
    let bass = ((low % 12) + 12) % 12
    let all = tones.compactMap { r in place(r).map { (r, $0) } }
    guard let best = all.min(by: { ($0.1, $0.0 == bass ? 0 : 1, $0.0) < ($1.1, $1.0 == bass ? 0 : 1, $1.0) }) else { return nil }
    return ChordName(root: best.0, sign: known[best.1].1)
  }
}

/// The piano a chord stands on.
enum ChordKeys {
  static let low = ChordWheel.base, high = 88
  /// The white keys of a piano that stays, C to the G two octaves up: every chord the wheel makes is on them, turned any
  /// way (the highest is the F♯ of a B seventh turned three times).
  static let stay = 19

  /// So many white keys that a finger hits each one, from the octave's first if they all fit; else with the chord in the
  /// middle, `moved` white keys along. `stays`: the same keys from the same first one under every chord, however narrow
  /// that makes them, so that a chord is learnt by where it lies; only a chord built by hand above them brings more.
  static func board(_ chord: [Int], width: Double, moved: Int = 0, stays: Bool = false) -> KeyBoard {
    let all = (low...high).filter { KeyBoard.isWhite($0) }, fit = min(17, max(8, Int(width / 34)))
    func white(_ n: Int) -> Int { all.lastIndex { $0 <= n } ?? 0 }
    let a = white(chord.min() ?? low), b = white(chord.max() ?? low)
    if stays {
      // (a black key on the last white one's right shoulder is not there: it needs the white key behind it)
      let n = min(all.count, max(stay, b + (KeyBoard.isWhite(chord.max() ?? low) ? 1 : 2)))
      return KeyBoard(low: all[min(all.count - n, max(0, moved))], whites: n)
    }
    // (a chord wider than the keys: smaller keys)
    let n = min(all.count, max(fit, b - a + 2)), from = n >= 17 ? 0 : a - (n - (b - a + 1)) / 2
    return KeyBoard(low: all[min(all.count - n, max(0, from + moved))], whites: n)
  }

  /// A chord as keys that nothing moves show it.
  struct Shown: Equatable {
    /// The keys to light, low to high.
    var notes: [Int]
    /// How many octaves over where it sounds the chord is shown (under it: less than 0).
    var octaves = 0
    /// Those of `notes` that came onto a key of their name by themselves: the chord is wider than the keys.
    var folded: [Int] = []
  }

  /// Where a chord lies on keys that stay as they are, whichever they are (rows of them too): where it sounds, when all
  /// of it is there. Else whole octaves off, the nearest way (of two as near, down), so that it keeps its shape, and
  /// `octaves` says how many, for a mark: the key of a note n is n + 12 * octaves. If no way brings all of it on, the
  /// way that brings most, and each note still beyond comes onto the nearest key of its name by itself (`folded`). A
  /// note whose name has no key is left out.
  static func shown(_ chord: [Int], on board: KeyBoard) -> Shown {
    let there = Set(board.keys(width: 1, height: 1).map { $0.note }), notes = Set(chord).sorted()
    func on(_ k: Int) -> Int { notes.filter { there.contains($0 + 12 * k) }.count }
    var k = 0
    for way in (1...10).flatMap({ [-$0, $0] }) where on(k) < notes.count && on(way) > on(k) { k = way }
    var whole = Set<Int>(), alone = Set<Int>()
    for n in notes {
      let at = n + 12 * k
      if there.contains(at) { whole.insert(at) } else if let near = there.filter({ ($0 - at) % 12 == 0 }).sorted().min(by: { abs($0 - at) < abs($1 - at) }) { alone.insert(near) }
    }
    return Shown(notes: whole.union(alone).sorted(), octaves: k, folded: alone.subtracting(whole).sorted())
  }
}
