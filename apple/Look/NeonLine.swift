// The look of both apps – neon: a drawing made of lines, each a glowing tube. Pink runs into blue from one corner of the
// drawing to the other, the middle of the tube is nearly white, and its light falls on what is near. What stands in front
// hides the lines behind it, and through its body one sees the room, dimmed.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

enum NeonLine {
  typealias Point = SIMD2<Double>

  /// One line of a drawing.
  struct Stroke {
    var points: [Point]
    /// How thick, in lines of the scene around it.
    var line = 1.0
    /// A line far behind is fainter.
    var far = false
    /// An eye, a nose: full of light instead.
    var full = false
    /// Colours of its own.
    var run: Run?
  }

  /// A round spot full of light.
  struct Dot {
    var at: Point
    var size: Double
    var run: Run?
  }

  /// A drawing: its lines, and the outlines of what one sees only dimly through.
  struct Figure {
    var strokes: [Stroke] = []
    var bodies: [[Point]] = []
    var dots: [Dot] = []

    /// There, so many times as large.
    func placed(at m: Point, _ k: Double) -> Figure {
      var f = self
      for i in strokes.indices { f.strokes[i].points = strokes[i].points.map { m + $0 * k } }
      for i in bodies.indices { f.bodies[i] = bodies[i].map { m + $0 * k } }
      for i in dots.indices { (f.dots[i].at, f.dots[i].size) = (m + dots[i].at * k, dots[i].size * k) }
      return f
    }
  }

  // MARK: its colours

  /// Colours that run into each other, each at its place from 0 to 1.
  typealias Run = [(Double, RGB)]
  static let pink: Run = [(0, RGB(0xFF3D9A)), (0.42, RGB(0xFF6AD5)), (0.66, RGB(0x8FA0FF)), (1, RGB(0x2BE8FF))]
  static let lime: Run = [(0, RGB(0xFFF25A)), (0.3, RGB(0xA6FF5C)), (0.62, RGB(0x35F0A8)), (1, RGB(0x28C8FF))]
  static let pond: Run = [(0, RGB(0x28C8FF)), (1, RGB(0x7A5CFF))]
  static let rose: Run = [(0, RGB(0xFF7AC8)), (1, RGB(0xFF4F9E))]

  /// The colour that far along, 0 (pink, as long as it is that run) ... 1 (blue).
  static func colour(_ t: Double, of stops: Run = pink) -> RGB {
    let t = min(1, max(0, t)), i = stops.firstIndex { t <= $0.0 } ?? stops.count - 1
    if i == 0 { return stops[0].1 }
    let a = stops[i - 1], b = stops[i]
    return a.1.mix(b.1, (t - a.0) / (b.0 - a.0))
  }

  // MARK: making lines

  /// Lines from their numbers: x y x y ..., the next line after a semicolon.
  static func lines(_ words: String) -> [[Point]] {
    words.split(separator: ";").map { part in
      let n = part.split(separator: " ").compactMap { Double($0) }
      return stride(from: 0, to: n.count - 1, by: 2).map { Point(n[$0], n[$0 + 1]) }
    }
  }

  static func inside(_ p: Point, _ outline: [Point]) -> Bool {
    var c = false
    var b = outline[outline.count - 1]
    for a in outline {
      if (a.y > p.y) != (b.y > p.y), p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x { c.toggle() }
      b = a
    }
    return c
  }

  /// What is seen of a line behind these outlines.
  static func seen(_ line: [Point], behind front: [[Point]]) -> [[Point]] {
    func under(_ p: Point) -> Bool { front.contains { inside(p, $0) } }
    guard let first = line.first else { return [] }
    var all: [[Point]] = [], hidden = under(first), now = hidden ? [] : [first]
    for i in 1..<line.count {
      let next = under(line[i])
      if next != hidden {
        // (where it goes under, or comes out)
        var a = line[i - 1], b = line[i]
        for _ in 0..<6 {
          let m = (a + b) / 2
          if under(m) == hidden { a = m } else { b = m }
        }
        if hidden { now = [b] } else {
          now.append(a)
          all.append(now)
          now = []
        }
      }
      if !next { now.append(line[i]) }
      hidden = next
    }
    if now.count > 1 { all.append(now) }
    return all
  }

  // MARK: drawing it

  /// From `from` (where the colours begin) to `to`. `thick`: a line of the scene around it. `on`: 0 a tube without power ... 1 lit.
  /// `fine`: one large figure; where there are many, fewer shapes do.
  static func draw(_ f: Figure, from: Point, to: Point, run: Run = pink, thick: Double, on: Double, fine: Bool = true, in list: inout LightList) {
    let way = to - from, long = max(1e-6, (way * way).sum()), lit = 0.45 + 0.55 * on, unit = thick / 2.5
    func tint(_ p: Point, _ own: Run? = nil) -> RGB { own.map { colour(0.4, of: $0) } ?? colour(((p - from) * way).sum() / long, of: run) }
    func lines(_ s: Stroke, _ width: Double, _ c: (RGB) -> RGB) {
      for i in 1..<s.points.count {
        let a = s.points[i - 1], b = s.points[i]
        list.string(a.x, a.y, b.x, b.y, line: width, c(tint((a + b) / 2, s.run)))
      }
    }
    let high = fine ? 1.0 : 2
    for (y, a, b) in rows(f.bodies, high) {
      list.box(x: a, y: y, width: b - a, height: high, corner: 0, Ink.board.mix(tint(Point((a + b) / 2, y + high / 2)), (fine ? 0.37 : 0.3) * lit), alpha: 0.7)
    }
    // (its light, far and near, in patches so close that no eye finds one)
    for (r, gap, strong) in fine ? [(26.0, 11.0, 0.1), (8.5, 3.6, 0.2)] : [(26.0, 19.0, 0.12), (9.5, 7.2, 0.22)] {
      for s in f.strokes where !s.full && s.line > 0.65 {
        along(s.points, gap * unit) { list.glow($0.x, $0.y, r * unit, tint($0, s.run), alpha: strong * (s.far ? 0.5 : 1) * on) }
      }
    }
    for s in f.strokes {
      if s.full { full(s.points, in: &list) { Ink.board.mix(tint($0), lit).mix(.white, 0.5 * on) } } else {
        lines(s, max(1, thick * 1.15 * s.line)) { Ink.board.mix($0, lit * (s.far ? 0.62 : 1)) }
      }
    }
    for d in f.dots { list.dot(d.at.x, d.at.y, d.size, Ink.board.mix(tint(d.at, d.run), lit).mix(.white, (d.run == nil ? 0.5 : 0.1) * on)) }
    for s in f.strokes where !s.full && (fine || !s.far) {
      lines(s, max(0.6, thick * 0.42 * s.line)) { Ink.board.mix($0, lit).mix(.white, (s.far ? 0.25 : 0.8) * on) }
    }
  }

  /// A place every so many points along a line.
  static func along(_ line: [Point], _ gap: Double, _ at: (Point) -> Void) {
    var left = gap / 2
    for i in 1..<max(1, line.count) {
      let a = line[i - 1], d = line[i] - a, long = (d * d).sum().squareRoot()
      while left <= long {
        at(a + d * (left / max(long, 1e-6)))
        left += gap
      }
      left -= long
    }
  }

  /// Where an outline is crossed at this height, from the left.
  private static func crossings(_ outline: [Point], _ y: Double) -> [Double] {
    var all: [Double] = [], b = outline[outline.count - 1]
    for a in outline {
      if (a.y > y) != (b.y > y) { all.append(a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)) }
      b = a
    }
    return all.sorted()
  }

  /// All of them together in rows a point high, or a few, which meet on whole points, so that no seam shows.
  private static func rows(_ bodies: [[Point]], _ high: Double) -> [(y: Double, from: Double, to: Double)] {
    var all: [(y: Double, from: Double, to: Double)] = []
    guard let top = bodies.joined().map(\.y).min(), let foot = bodies.joined().map(\.y).max() else { return all }
    for y in stride(from: (top / high).rounded(.down) * high, to: foot, by: high) {
      var spans: [(Double, Double)] = []
      for b in bodies {
        let c = crossings(b, y + high / 2)
        for i in stride(from: 0, to: c.count - 1, by: 2) { spans.append((c[i], c[i + 1])) }
      }
      spans.sort { $0.0 < $1.0 }
      var now: (Double, Double)?
      func put() { if let n = now, n.1 - n.0 > 0.4 { all.append((y, n.0, n.1)) } }
      for s in spans {
        if let n = now, s.0 <= n.1 + 0.01 { now = (n.0, max(n.1, s.1)) } else {
          put()
          now = s
        }
      }
      put()
    }
    return all
  }

  private static func full(_ outline: [Point], in list: inout LightList, _ c: (Point) -> RGB) {
    guard let top = outline.map(\.y).min(), let foot = outline.map(\.y).max() else { return }
    let middle = outline.reduce(Point.zero, +) / Double(outline.count), colour = c(middle)
    for y in stride(from: top + 0.3, to: foot, by: 0.6) {
      let x = crossings(outline, y)
      if let a = x.first, let b = x.last, x.count > 1 { list.string(a, y, b, y, line: 0.9, colour) }
    }
  }
}
