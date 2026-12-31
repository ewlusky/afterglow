// ATELIER – the loops' page: recording jams, building a song of them, and playing them by hand. What stands where, the jams'
// colours, and what is said.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: tested on Linux too (KitTests/ArrangeTests.swift).

import Foundation
import GlowKit

/// What the page is for now.
enum JamMode: String, CaseIterable {
  case loops, build, perform
  var title: String { ["Loops", "Build", "Perform"][JamMode.allCases.firstIndex(of: self) ?? 0] }
}

/// Every jam has a colour of its own. (A player's colour says who, on the other pages: here a player is a row.)
enum JamInk {
  static let hues: [UInt32] = [0xFF6A3D, 0xFFC21F, 0x2FE08E, 0x35C8FF, 0xA77BFF, 0xFF5CA8, 0xA6E34A, 0x5C82FF, 0xE874FF, 0x3FE0D0, 0xFFA48A, 0xC9D8F0]
  static func hue(_ letter: Int?) -> RGB { letter.flatMap { hues.indices.contains($0) ? RGB(hues[$0]) : nil } ?? RGB(0x40606F) }
  /// The same in an instrument's five strengths, for what is drawn with those.
  static func ink(_ letter: Int?) -> Ink {
    let c = hue(letter)
    return Ink(hex(c.darker(0.26)), hex(c.darker(0.62)), hex(c), hex(c.mix(.white, 0.45)), hex(c.mix(.white, 0.88)))
  }
  static func hex(_ c: RGB) -> UInt32 {
    func one(_ v: Double) -> UInt32 { UInt32(max(0, min(255, (v * 255).rounded()))) }
    return one(c.r) << 16 | one(c.g) << 8 | one(c.b)
  }
}

enum Arranging {
  static let bar = 46.0, over = 10.0
  /// The rows of the loops need so much; what is left over them is for the three words that turn the page. 0: there is none (a
  /// small module of the bench has only the loops).
  static func room(_ height: Double) -> Double {
    let need = LoopsLayout.foot + LoopsLayout.over + 4 * 56 + 3 * LoopsLayout.gap
    return height - bar - over >= need ? bar + over : 0
  }

  /// What a column's foot is on the loops' page.
  enum Foot: Equatable {
    case letter(plays: Bool, comes: Bool)
    /// A letter with nothing in it, to begin. `copy`: with what plays now.
    case begin(copy: Bool)
  }
  static func foot(_ l: GlowLetters, _ sets: [LoopSet], _ row: Int) -> Foot {
    if Parts.any(sets, in: row) || row == l.now || row == l.next { return .letter(plays: row == l.now, comes: row == l.next) }
    return .begin(copy: l.beats > 0)
  }
  /// The same for a screen reader.
  static func says(_ f: Foot, asked: GlowLetters.Asked) -> (value: String, hint: String) {
    switch f {
    case .letter(plays: _, comes: true): return (asked == .end ? "Comes in at the end of this one" : "Comes in on the next line", "Calls it off")
    case .letter(plays: true, comes: _): return ("Plays", "")
    case .letter: return ("", "Brings its loops in together")
    case .begin(let copy): return ("Empty", copy ? "Begins it as a copy of what plays" : "Begins it")
    }
  }

  /// A tap on a letter: it comes in on the line. The one that was asked for already is called off, and for that it is asked for
  /// once more just as it was: on the line, or at the end.
  static func tap(_ l: GlowLetters, _ letter: Int) -> (atEnd: Bool, off: Bool) {
    let off = l.next == letter && l.asked != .no
    return (off && l.asked == .end, off)
  }

  /// The words under the loops' rows. `parts`: how many columns there are to see.
  static func words(any: Bool, parts: Int) -> String {
    if !any { return "Every loop you record shows its notes here." }
    return parts > 2 ? "Hold a letter or a loop for more." : "Tap + for a new jam: a copy to change."
  }

  /// The arrangement's length: "2:14, 32 bars".
  static func length(_ beats: Int, tempo: Double) -> String {
    let s = Int((Double(beats) * 60 / max(1, tempo)).rounded())
    return "\(s / 60):" + String(format: "%02d", s % 60) + ", " + JamBlock.long(beats)
  }

  /// The one line at the top of the app, while the page is on.
  static func line(_ mode: JamMode, _ jams: Jams, blocks: Int) -> (big: String?, small: String) {
    guard !jams.letters.isEmpty else { return (nil, "Record a loop first. What plays together is a jam.") }
    if mode == .build { return (nil, blocks == 0 ? "Tap jams in the order you want them, or drag them to the grid." : "Tap a block for its mix, or the gap after it for a blend.") }
    return (nil, "Tap a player’s jam and it comes in on the beat you pick.")
  }

  /// "block:7" or "jam:2": what a finger carries.
  enum Carried: Equatable {
    case jam(Int), block(Int)
    var word: String {
      switch self {
      case .jam(let l): return "jam:\(l)"
      case .block(let id): return "block:\(id)"
      }
    }
    init?(_ word: String) {
      let p = word.split(separator: ":")
      guard p.count == 2, let n = Int(p[1]) else { return nil }
      switch p[0] {
      case "jam": self = .jam(n)
      case "block": self = .block(n)
      default: return nil
      }
    }
  }

  /// Where things stand on the build page.
  struct Build: Equatable {
    let wide: Bool
    let shelf: Double, panel: Double, columns: Int, cell: Double
    static let gap = 14.0, joint = 34.0, block = 108.0
    init(width: Double) {
      wide = width > 900
      shelf = wide ? 128 : 0
      panel = wide ? min(340, width * 0.32) : 0
      let free = width - (wide ? shelf + panel + 2 * Build.gap : 0)
      columns = max(2, Int(free / 156))
      cell = free / Double(columns)
    }
  }

  /// A line's place in a loop: how loud it was `x` of the way through a block (0 ... 1). `ring`: its loop's steps.
  static func loud(_ ring: [Double], _ x: Double, start: Int, beats: Int, loop: Int) -> Double {
    guard loop > 0, !ring.isEmpty else { return 0 }
    let p = (Double(start) + x * Double(beats)) / Double(loop), f = (p - p.rounded(.down)) * Double(ring.count), i = min(ring.count - 1, Int(f))
    return ring[i] + (ring[(i + 1) % ring.count] - ring[i]) * (f - Double(i))
  }
}

/// A picture made of one line: M, L, C and Z, as written in Arrangement.swift.
struct LineArt: Equatable {
  enum Step: Equatable { case move(Double, Double), line(Double, Double), curve(Double, Double, Double, Double, Double, Double), close }
  let steps: [Step]
  init(_ d: String) {
    var out: [Step] = [], kind = Character("M"), n: [Double] = []
    for w in d.split(separator: " ") {
      var word = w
      if let c = word.first, c.isLetter {
        kind = c
        n = []
        word = word.dropFirst()
        if kind == "Z" { out.append(.close) }
      }
      guard let v = Double(word) else { continue }
      n.append(v)
      if kind == "M", n.count == 2 { out.append(.move(n[0], n[1])) } else if kind == "L", n.count == 2 { out.append(.line(n[0], n[1])) } else if kind == "C", n.count == 6 { out.append(.curve(n[0], n[1], n[2], n[3], n[4], n[5])) } else { continue }
      n = []
    }
    steps = out
  }
}
