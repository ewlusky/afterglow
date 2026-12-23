// The look of both apps – the chords of a key on the circle of fifths: majors outside, their minors inside, home at the
// top. Chords that lie beside each other share two of their three notes, so a neighbour always follows well.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

struct ChordWheel: Equatable {
  enum Kind: Equatable {
    case major, minor, diminished
    /// Its three notes over its root.
    var notes: [Int] {
      switch self {
      case .major: return [0, 4, 7]
      case .minor: return [0, 3, 7]
      case .diminished: return [0, 3, 6]
      }
    }
    var sign: String { self == .major ? "" : self == .minor ? "m" : "°" }
  }

  struct Spot: Equatable, Identifiable {
    let id: Int
    /// 0 C ... 11 B.
    let root: Int
    let kind: Kind
    /// All its notes are in the scale; it is the key's own chord.
    let fits: Bool
    let home: Bool
    /// The middle and the radius, with the wheel's own radius 1.
    let x: Double
    let y: Double
    let radius: Double

    var tones: Set<Int> { Set(kind.notes.map { (root + $0) % 12 }) }
  }

  let spots: [Spot]
  static let outside = 0.79, inside = 0.47

  /// `scale`: the semitones over the key that are in it.
  init(key: Int, scale: [Int]) {
    let own = Set(scale.map { ((key + $0) % 12 + 12) % 12 })
    func fits(_ root: Int, _ kind: Kind) -> Bool { kind.notes.allSatisfy { own.contains((root + $0) % 12) } }
    let minor = !scale.contains(4) && scale.contains(3)
    // (at the top: the key's own major chord, or the major chord a minor key shares its notes with)
    let top = minor ? key + 3 : key
    var out: [Spot] = []
    for k in 0..<12 {
      let turn = Double(k) / 12 * 2 * .pi, root = ((top + 7 * k) % 12 + 12) % 12, under = (root + 9) % 12
      let big = fits(root, .major)
      out.append(Spot(id: k, root: root, kind: .major, fits: big, home: !minor && root == key % 12, x: ChordWheel.outside * sin(turn), y: -ChordWheel.outside * cos(turn),
                      radius: big ? 0.142 : 0.105))
      // (the minor chord with the same notes but one; where only its narrow brother is in the scale, that one)
      let kind: Kind = !fits(under, .minor) && fits(under, .diminished) ? .diminished : .minor, small = fits(under, kind)
      out.append(Spot(id: 12 + k, root: under, kind: kind, fits: small, home: minor && under == key % 12, x: ChordWheel.inside * sin(turn), y: -ChordWheel.inside * cos(turn),
                      radius: small ? 0.118 : 0.092))
    }
    spots = out
  }

  /// The chord that some notes make: the one all of whose tones sound, the lowest note's own first. nil: none does.
  func heard(_ notes: [Int]) -> Spot? {
    guard let low = notes.min() else { return nil }
    let sound = Set(notes.map { (($0 % 12) + 12) % 12 }), bass = ((low % 12) + 12) % 12
    let all = spots.filter { $0.tones.isSubset(of: sound) }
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
