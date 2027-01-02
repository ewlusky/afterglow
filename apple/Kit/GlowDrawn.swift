// GlowKit – a face that a module draws itself (modules/agm.h, "A face the module draws itself"): what its list holds, as plain
// values, and the sums that painting it takes. The screens paint with these, and modules/kit/list.js paints the same way: the curve
// through corners, a sheet that is moved, words too long for their box.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).

import Foundation

public enum GlowDrawn {
  /// What an entry is (agm.h, AGM_PICTURE ...). A handle and what the face turns are not painted, and are not here.
  public enum What: Int32 { case picture = 1, shape, line, move, window, back, words, value, oval = 11, number = 12 }
  /// The units of a number (agm.h, AGM_AS_...), as a row of module.json names them.
  public static let units = ["", "s", "ms", "hz", "db", "semis", "percent", "deg", "count", "norm", "pan", "gain"]
  public struct Flags: OptionSet {
    public let rawValue: UInt32
    public init(rawValue: UInt32) { self.rawValue = rawValue }
    public static let add = Flags(rawValue: 1), smooth = Flags(rawValue: 2), closed = Flags(rawValue: 4), round = Flags(rawValue: 8)
    public static let run = Flags(rawValue: 16), center = Flags(rawValue: 32), right = Flags(rawValue: 64), other = Flags(rawValue: 128)
    public static let pairs = Flags(rawValue: 512), edge = Flags(rawValue: 1024)
  }
  public struct Entry {
    public let what: What
    /// Which picture, which words, or which row.
    public let id: Int
    /// Its corners: the first, and how many.
    public let first: Int, count: Int
    public let flags: Flags
    /// 0xRRGGBBAA.
    public let colour: UInt32, colour2: UInt32
    public let x: Double, y: Double, w: Double, h: Double, a: Double
    public let p: (Double, Double, Double, Double)
    public init(what: What, id: Int, first: Int, count: Int, flags: Flags, colour: UInt32, colour2: UInt32, x: Double, y: Double, w: Double, h: Double, a: Double, p: (Double, Double, Double, Double)) {
      (self.what, self.id, self.first, self.count, self.flags, self.colour, self.colour2) = (what, id, first, count, flags, colour, colour2)
      (self.x, self.y, self.w, self.h, self.a, self.p) = (x, y, w, h, a, p)
    }
  }
  public typealias Point = (x: Double, y: Double)

  /// 0xRRGGBBAA as four parts, each 0 ... 1.
  public static func parts(_ c: UInt32) -> (r: Double, g: Double, b: Double, a: Double) {
    (Double(c >> 24) / 255, Double((c >> 16) & 255) / 255, Double((c >> 8) & 255) / 255, Double(c & 255) / 255)
  }

  /// The smooth line through corners: for each piece its two inner points and where it ends (a cubic; the line starts at the first
  /// corner). The inner points of the piece from a to b are a + (b - before) / 6 and b - (after - a) / 6; at the ends of an open
  /// line the end counts twice. Closed, it has a piece more, back to the first corner.
  public static func smooth(_ p: [Point], closed: Bool) -> [(c1: Point, c2: Point, to: Point)] {
    let n = p.count
    guard n >= 2 else { return [] }
    func at(_ k: Int) -> Point { p[closed ? (k + n) % n : Swift.min(n - 1, Swift.max(0, k))] }
    return (0..<(closed ? n : n - 1)).map { k in
      let a = at(k), b = at(k + 1), before = at(k - 1), after = at(k + 2)
      return (c1: (a.x + (b.x - before.x) / 6, a.y + (b.y - before.y) / 6), c2: (b.x - (after.x - a.x) / 6, b.y - (after.y - a.y) / 6), to: b)
    }
  }

  /// A part of an oval round (cx, cy), rx to each side and ry up and down: from the angle `from` to the angle `to`, in degrees,
  /// clockwise on the screen, 0 at the right (`to` more than `from`, by a whole turn at the most). Where it starts, and a cubic
  /// for each quarter turn or less of it: the inner points lie 4/3 tan(a quarter of the piece's angle) along the rim's direction.
  public static func arc(cx: Double, cy: Double, rx: Double, ry: Double, from: Double, to: Double) -> (start: Point, pieces: [(c1: Point, c2: Point, to: Point)]) {
    let turn = Swift.min(360, Swift.max(0, to - from)), n = Swift.max(1, Int((turn / 90).rounded(.up))), each = turn / Double(n) * .pi / 180, k = 4.0 / 3 * tan(each / 4)
    func at(_ a: Double) -> Point { (cx + rx * cos(a), cy + ry * sin(a)) }
    func along(_ a: Double, _ by: Double) -> Point { (cx + rx * (cos(a) - by * sin(a)), cy + ry * (sin(a) + by * cos(a))) }
    let first = from * .pi / 180
    return (at(first), (0..<n).map { i in
      let a = first + Double(i) * each, b = a + each
      return (c1: along(a, k), c2: along(b, -k), to: at(b))
    })
  }
  /// Where the letters of an edge round letters stand (AGM_EDGE): eight times round their place, a fourteenth of their size away.
  public static func edge(size: Double) -> [Point] { (0..<8).map { q in (cos(Double(q) * .pi / 4) * size / 14, sin(Double(q) * .pi / 4) * size / 14) } }

  /// Where a sheet lies that AGM_MOVE has put at (x, y), turned by `turn` degrees there, leant by `lean` degrees and grown w times
  /// across and h times down: a point (px, py) on it is seen at (a px + c py + tx, b px + d py + ty). modules/kit/list.h works out
  /// the same to find where a handle lies.
  public static func sheet(x: Double, y: Double, turn: Double, lean: Double, w: Double, h: Double) -> (a: Double, b: Double, c: Double, d: Double, tx: Double, ty: Double) {
    let t = turn * .pi / 180, cs = cos(t), sn = sin(t), k = tan(-lean * .pi / 180)
    return (cs * w, sn * w, (cs * k - sn) * h, (sn * k + cs) * h, x, y)
  }

  /// How much smaller words are written that are `wide` at their size and have a box of `box`: 1 when they fit.
  public static func fit(wide: Double, box: Double) -> Double { wide > box && box > 0 && wide > 0 ? box / wide : 1 }

  /// The part of a picture's file that is shown, and the box it fills: where the whole file would lie so that the part fills the
  /// box. (A sheet of frames is one file; what lies outside the box is cut off.)
  public static func whole(part: (l: Double, t: Double, r: Double, b: Double), box: (x: Double, y: Double, w: Double, h: Double)) -> (x: Double, y: Double, w: Double, h: Double) {
    let pw = part.r - part.l, ph = part.b - part.t
    guard pw > 0, ph > 0 else { return box }
    return (box.x - part.l / pw * box.w, box.y - part.t / ph * box.h, box.w / pw, box.h / ph)
  }
}
