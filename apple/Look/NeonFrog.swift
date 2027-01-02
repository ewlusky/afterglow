// The look of both apps – the frogs of Dub Delay, in neon (NeonLine.swift): each sits on a lily pad, looks at whoever plays,
// and opens its mouth wide to sing.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

/// Its lines are in hundredths of the size it is drawn in, from between its feet, down is more.
enum NeonFrog {
  typealias Point = NeonLine.Point
  typealias Stroke = NeonLine.Stroke

  /// (half of its body from the top of its head; of what comes in pairs, the one at the right)
  private struct Lines {
    let half, thigh, web, arms, hand, ring, joy, grin, maw, tongue: [[Point]]

    init(half: String, thigh: String, web: String, arms: String, hand: String, ring: String, joy: String, grin: String, maw: String, tongue: String) {
      func l(_ s: String) -> [[Point]] { NeonLine.lines(s) }
      (self.half, self.thigh, self.web, self.arms, self.hand) = (l(half), l(thigh), l(web), l(arms), l(hand))
      (self.ring, self.joy, self.grin, self.maw, self.tongue) = (l(ring), l(joy), l(grin), l(maw), l(tongue))
    }
  }

  private static let near = Lines(
    half: 
      "0 -148 15 -150 22 -153 27 -158 28 -170 30 -179 33 -186 40 -193 45 -196 51 -198 62 -199 72 -196 80 -189 84 -182 86 -175 87 -168 86 -160 94 "
      + "-155 108 -141 112 -133 114 -126 115 -118 114 -109 112 -101 108 -93 103 -87 88 -76 95 -59 97 -40 94 -21 91 -13 85 -3 83 -1 79 0 0 0",
    thigh: "90 -62 100 -64 110 -63 118 -60 126 -54 131 -46 134 -37 136 -27 134 -15 132 -10 129 -5 120 0 80 0",
    web: "112 0 114 -6 118 -9 123 -9 128 -7 132 -10 138 -11 142 -9 144 -5 150 -6 155 -5 158 -2 158 0 112 0",
    arms: "52 -66 56 -51 56 -36 53 -21 46 -8; 30 -58 33 -32 31 -20 28 -10",
    hand: "14 0 15 -6 19 -9 23 -10 28 -8 31 -11 37 -12 41 -11 44 -8 49 -10 53 -8 57 -5 58 0 14 0",
    ring: 
      "58 -178 64 -177 69 -173 73 -168 74 -162 73 -156 69 -151 64 -147 58 -146 52 -147 47 -151 43 -156 42 -162 43 -168 47 -173 52 -177 58 -178",
    joy: "44 -158 51 -165 58 -167 65 -165 72 -158",
    grin: "-72 -116 -58 -106 -46 -101 -26 -96 0 -94 26 -96 46 -101 58 -106 72 -116",
    maw: 
      "-58 -112 -46 -115 0 -118 46 -115 58 -112 57 -101 54 -92 49 -83 42 -76 27 -67 12 -63 -4 -62 -12 -63 -23 -66 -36 -72 -44 -78 -49 -83 -54 -92 "
      + "-56 -98 -58 -112",
    tongue: "-34 -76 -28 -81 -20 -84 -10 -86 10 -86 20 -84 28 -81 34 -76")
  /// (a small one needs fewer corners)
  private static let small = Lines(
    half: 
      "0 -148 22 -153 27 -158 33 -186 45 -196 62 -199 72 -196 80 -189 86 -175 86 -160 108 -141 115 -118 108 -93 88 -76 95 -59 97 -40 94 -21 85 -3 "
      + "79 0 0 0",
    thigh: "90 -62 110 -63 126 -54 136 -27 132 -10 120 0 80 0",
    web: "112 0 118 -9 128 -7 138 -11 144 -5 155 -5 158 -2 112 0",
    arms: "52 -66 56 -36 53 -21 46 -8; 30 -58 33 -32 28 -10",
    hand: "14 0 19 -9 28 -8 37 -12 53 -8 58 0 14 0",
    ring: "58 -178 69 -173 74 -162 69 -151 58 -146 47 -151 42 -162 47 -173 58 -178",
    joy: "44 -158 58 -167 72 -158",
    grin: "-72 -116 -46 -101 0 -94 46 -101 72 -116",
    maw: "-58 -112 0 -118 58 -112 54 -92 42 -76 27 -67 -4 -62 -23 -66 -44 -78 -54 -92 -58 -112",
    tongue: "-34 -76 -28 -81 -10 -86 20 -84 34 -76")

  private static func turned(_ all: [[Point]]) -> [[Point]] { all.map { $0.map { Point(-$0.x, $0.y) } } }

  /// It sits. `open`: its mouth, 0 ... 1. `breath`: -1 ... 1.
  static func sitting(open: Double, shut: Bool, breath: Double, far: Bool) -> NeonLine.Figure {
    let g = far ? small : near, wide: Double = 1 - 0.02 * breath, tall: Double = 1 + 0.05 * open + 0.012 * breath, k = Point(wide, tall)
    func both(_ l: [[Point]]) -> [[Point]] { (l + turned(l)).map { $0.map { $0 * k } } }
    let half: [Point] = g.half[0].map { $0 * k }, other: [Point] = half.dropLast().reversed().map { Point(-$0.x, $0.y) }, body = half + other
    let thighs = both(g.thigh), webs = both(g.web), hands = both(g.hand)
    var f = NeonLine.Figure(bodies: [body] + thighs + webs)
    func add(_ l: [[Point]], _ line: Double, _ run: NeonLine.Run? = nil) { f.strokes += l.map { Stroke(points: $0, line: line, run: run) } }
    add(thighs.flatMap { NeonLine.seen($0, behind: [body]) }, 1)
    add(NeonLine.seen(body, behind: hands), 1)
    add(webs + hands, 0.9)
    add(both(g.arms), 0.8)
    // (it shuts its eyes to sing, and they smile)
    if open > 0.12 { add(both(g.joy), 0.95) } else if shut { add(both(g.joy.map { $0.map { Point($0.x, -322 - $0.y) } }), 0.95) } else {
      add(both(g.ring), 0.7)
      for x in [-58.0, 58] { f.dots.append(.init(at: Point(x, -161) * k, size: 9.5)) }
    }
    add(both([[Point(7, -133), Point(10, -131)]]), 0.7)
    for x in [-89.5, 89.5] { f.dots.append(.init(at: Point(x, -110) * k, size: 7.5, run: NeonLine.rose)) }
    if open > 0.05 {
      let broad: Double = 0.72 + 0.28 * open
      func opened(_ p: Point) -> Point {
        let y: Double = -112 + (p.y + 112) * open
        return Point(p.x * broad, y) * k
      }
      add(g.maw.map { $0.map(opened) }, 0.95)
      if open > 0.35 { add(g.tongue.map { $0.map(opened) }, 0.8, NeonLine.rose) }
    } else { add(g.grin.map { $0.map { $0 * k } }, 0.95) }
    return f
  }

  private static func round(_ rx: Double, _ ry: Double, _ from: Double, _ to: Double, _ n: Int, down: Double = 0) -> [Point] {
    (0...n).map { i in
      let a = from + (to - from) * Double(i) / Double(n)
      return Point(rx * cos(a), down + ry * sin(a))
    }
  }

  /// What it sits on, with the cut that a lily's leaf has, and its edge in the water.
  static let pad: NeonLine.Figure = {
    var rim = round(188, 50, 0.3, 2 * Double.pi + 0.08, 28)
    rim += [Point(40, 6), rim[0]]
    var f = NeonLine.Figure(strokes: [Stroke(points: rim, line: 0.9), Stroke(points: round(188, 50, 0.34, Double.pi - 0.05, 13, down: 13), line: 0.7, far: true)], bodies: [rim])
    for a in [0.9, 1.9, 2.8, 3.7, 4.6, 5.5] {
      let c = cos(a), s = sin(a), inner = Point(26 * c, 4 + 8 * s), outer = Point(140 * c, 37 * s)
      f.strokes.append(Stroke(points: [inner, outer], line: 0.5, far: true))
    }
    return f
  }()

  /// A flower at the edge of one of the pads.
  static let lotus: NeonLine.Figure = {
    var f = NeonLine.Figure()
    for (a, long, wide) in [(-2.75, 44.0, 10.0), (-0.4, 44, 10), (-2.25, 50, 12), (-0.9, 50, 12), (-Double.pi / 2, 54, 14)] {
      let leaf: [(Double, Double)] = [(0, 0), (0.45, -1), (0.8, -0.55), (1, 0), (0.8, 0.55), (0.45, 1), (0, 0)], along = Point(cos(a), sin(a)) * long, across = Point(-sin(a), cos(a)) * wide
      let p: [Point] = leaf.map { Point(150, -2) + along * $0.0 + across * $0.1 }
      f.strokes.append(Stroke(points: p, line: 0.75))
      f.bodies.append(p)
    }
    return f
  }()

  /// One of them on its pad, so large, its feet there.
  static func draw(at m: Point, size r: Double, open: Double, shut: Bool, breath: Double, flower: Bool, thick: Double, on: Double, in list: inout LightList) {
    func put(_ f: NeonLine.Figure, _ m: Point, _ a: Point, _ b: Point, _ run: NeonLine.Run, _ thick: Double, _ on: Double) {
      NeonLine.draw(f.placed(at: m, r / 100), from: m + a * r, to: m + b * r, run: run, thick: thick, on: on, fine: false, in: &list)
    }
    put(pad, m, Point(-1.9, -0.5), Point(1.9, 0.5), NeonLine.pond, thick, on * 0.8)
    if flower { put(lotus, m, Point(0.9, -0.5), Point(1.9, 0.1), NeonLine.rose, thick * 0.9, on) }
    put(sitting(open: open, shut: shut, breath: breath, far: r < 26), m - Point(0, 0.02 * r), Point(-1.3, -2.1), Point(1.5, 0.1), NeonLine.lime, thick, on)
  }
}
