// The look of both apps – the cat of Variverb, in neon (NeonLine.swift): it sits, looks at whoever plays, gets up now and then
// and walks to another place in the room, and calls when something is played.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here.

import Foundation

/// Its lines are in hundredths of the size it is drawn in, from between its feet, down is more.
enum NeonCat {
  typealias Point = NeonLine.Point

  // (its head, as it looks at you; of what comes in pairs, the one at the right)
  private static let head = NeonLine.lines(
      "0 -283 16 -282 28 -279 36 -297 46 -313 57 -327 69 -338 75 -318 78 -298 79 -276 77 -254 82 -246 88 -235 91 -223 92 -212 90 -198 86 -187 76 "
      + "-174 64 -163 50 -155 34 -150 17 -147 0 -146 -17 -147 -34 -150 -50 -155 -64 -163 -76 -174 -86 -187 -90 -198 -92 -212 -91 -223 -88 -235 -82 "
      + "-246 -77 -254 -79 -276 -78 -298 -75 -318 -69 -338 -57 -327 -46 -313 -36 -297 -28 -279 -16 -282 0 -283")
  private static let ear = NeonLine.lines("45 -277 53 -296 63 -311 66 -290 65 -268")
  private static let lid = NeonLine.lines("24 -213 30 -209 35 -208 40 -209 46 -213")
  private static let smile = NeonLine.lines("24 -211 30 -216 35 -218 41 -217 47 -213")
  private static let eye = NeonLine.lines(
      "35 -226 39 -225 43 -222 45 -218 46 -212 45 -207 43 -202 40 -200 35 -199 30 -200 27 -202 25 -207 24 -212 25 -218 27 -222 31 -225 35 -226")
  private static let whisker = NeonLine.lines("54 -194 84 -198 116 -199; 53 -183 82 -178 112 -171")
  private static let nose = NeonLine.lines("-9 -197 0 -199 9 -197 6 -190 2 -186 0 -185 -1 -186 -6 -190 -9 -197")
  private static let lips = NeonLine.lines("-20 -180 -18 -177 -16 -175 -10 -173 -4 -176 0 -182 4 -176 10 -173 16 -175 18 -177 20 -180")
  private static let maw = NeonLine.lines("-11 -173 -10 -164 -7 -156 -4 -152 0 -150 4 -152 7 -156 10 -164 11 -173")
  private static let tail = NeonLine.lines(
      "62 -8 75 -5 87 -4 99 -4 111 -5 123 -7 133 -11 143 -16 151 -23 158 -30 164 -40 168 -50 170 -62 170 -70 168 -81 164 -90 158 -100 151 -110 147 "
      + "-118 146 -127 146 -136 149 -142 154 -148 161 -151 168 -150")
  // (as it sits)
  private static let body = NeonLine.lines(
      "-44 -164 -53 -137 -76 -84 -86 -72 -90 -64 -95 -53 -97 -42 -97 -31 -95 -20 -91 -11 -87 -6 -82 -3 -78 -1 -73 0 70 0 77 -1 82 -3 89 -9 93 -14 95 "
      + "-20 97 -27 98 -34 97 -46 94 -57 89 -68 82 -78 76 -84 53 -137 44 -164 -44 -164")
  private static let haunch = NeonLine.lines(
      "-62 -74 -56 -70 -50 -65 -46 -58 -43 -51 -41 -42 -40 -33 -41 -24 -43 -14; 62 -74 56 -70 50 -65 46 -58 43 -51 41 -42 40 -33 41 -24 43 -14")
  private static let paws = NeonLine.lines(
      "-40 0 -40 -6 -36 -10 -31 -12 -24 -14 -17 -13 -11 -10 -6 -6 -3 0; 40 0 40 -6 36 -10 31 -12 24 -14 17 -13 11 -10 6 -6 3 0; 0 -84 0 -14")
  // (as it walks to the right: its tail, the legs of the far side, and the rest)
  private static let raised = NeonLine.lines(
      "-118 -128 -133 -134 -145 -141 -154 -150 -162 -161 -167 -173 -169 -186 -170 -200 -168 -214 -163 -226 -158 -234 -146 -247 -143 -252 -142 -258")
  private static let far = NeonLine.lines(
      "-60 -70 -47 -43 -39 -31 -28 -18 -26 -13 -24 -8 -26 -3 -30 0 -52 0 -56 -1 -58 -3 -58 -8 -56 -12 -70 -31 -79 -45 -85 -58 -88 -70; 58 -74 55 -63 "
      + "49 -50 29 -17 27 -9 28 -4 32 -1 54 0 57 -1 60 -3 60 -6 60 -9 56 -14 70 -34 79 -50 84 -64 88 -80")
  private static let side = NeonLine.lines(
      "50 -166 33 -161 9 -157 -58 -153 -81 -150 -92 -148 -101 -145 -109 -141 -116 -136 -122 -130 -126 -124 -129 -117 -131 -110 -132 -103 -132 -91 "
      + "-129 -81 -126 -74 -125 -63 -130 -48 -142 -20 -144 -11 -142 -5 -139 -2 -134 0 -111 0 -106 -2 -105 -4 -104 -8 -107 -12 -110 -14 -104 -29 -96 "
      + "-42 -78 -64 -73 -63 -48 -58 -16 -56 16 -58 44 -62 57 -41 87 -4 92 -1 97 0 115 0 119 -2 121 -4 120 -7 118 -11 114 -14 109 -24 105 -37 102 -51 "
      + "102 -63 102 -73 104 -84 108 -100 110 -114 108 -134 104 -150 50 -166")

  private static func turned(_ all: [[Point]]) -> [[Point]] { all.map { $0.map { Point(-$0.x, $0.y) } } }

  /// How far its mouth is open, so long after it began to call.
  static func call(_ seconds: Double) -> Double { seconds < 0 || seconds > 0.75 ? 0 : pow(sin(Double.pi * seconds / 0.75), 0.6) }

  /// Its head, `at` that place and so large. It lifts its chin and shuts its eyes to call.
  private static func face(open: Double, shut: Bool, at: Point, size: Double) -> (strokes: [NeonLine.Stroke], outline: [Point]) {
    let a = -0.1 * open, c = cos(a), s = sin(a), up = -13 * open
    var all: [NeonLine.Stroke] = []
    func place(_ p: Point, _ lift: Double) -> Point {
      let y = p.y + lift + 164
      return Point(p.x * c - y * s, p.x * s + y * c - 164) * size + at
    }
    func add(_ lines: [[Point]], _ line: Double, lift: Double = 0, far: Bool = false, full: Bool = false) {
      for l in lines { all.append(NeonLine.Stroke(points: l.map { place($0, lift) }, line: line, far: far, full: full)) }
    }
    add(head, 1)
    for left in [false, true] {
      func side(_ l: [[Point]]) -> [[Point]] { left ? turned(l) : l }
      add(side(ear), 0.7)
      if open > 0.12 { add(side(smile), 0.95, lift: -6) } else if shut { add(side(lid), 0.9) } else { add(side(eye), 0.3, full: true) }
      add(side(whisker), 0.6, lift: -9 * open, far: true)
    }
    add(nose, 0.4, lift: up, full: true)
    add(lips, 0.85, lift: up)
    if open > 0.04 { add(maw.map { $0.map { Point($0.x, -173 + ($0.y + 173) * open) } }, 0.8, lift: up) }
    return (all, head[0].map { place($0, 0) })
  }

  /// It sits. `wag`: its tail, -1 ... 1.
  static func sitting(open: Double, shut: Bool, wag: Double) -> NeonLine.Figure {
    let f = face(open: open, shut: shut, at: .zero, size: 1), b = body[0]
    let t = tail[0].map { p -> Point in
      let u = min(1, max(0, -p.y / 150))
      return Point(p.x + 14 * wag * u * u, p.y)
    }
    var all = NeonLine.seen(t, behind: [b, f.outline]).map { NeonLine.Stroke(points: $0, line: 1.5) }
    all += NeonLine.seen(b, behind: [f.outline]).map { NeonLine.Stroke(points: $0) }
    all += haunch.map { NeonLine.Stroke(points: $0, line: 0.8) }
    all += paws.map { NeonLine.Stroke(points: $0) }
    return NeonLine.Figure(strokes: all + f.strokes, bodies: [b, f.outline])
  }

  /// It walks to the right. `step`: how far through its steps it is, two of them in 2 pi.
  static func walking(open: Double, shut: Bool, wag: Double, step: Double) -> NeonLine.Figure {
    let bob = -2.5 * abs(sin(step))
    // (a leg swings from its hip, and its foot is in the air on the way forward)
    func leg(_ p: Point, _ at: Double, _ way: Double) -> Point {
      let u = min(1, max(0, (p.y + 74) / 62)), y = p.y - 13 * max(0, way * sin(at)) * u
      return Point(p.x + way * 26 * (1 - cos(at)) * u, y + bob * min(1, max(0, -y / 60)))
    }
    let fore = step + Double.pi / 2
    let f = face(open: open, shut: shut, at: Point(84, 22 + bob), size: 0.94)
    let b = side[0].map { $0.x < 0 ? leg($0, step, 1) : leg($0, fore, -1) }
    let behind = [far[0].map { leg($0, step, -1) }, far[1].map { leg($0, fore, 1) }]
    let t = raised[0].map { p -> Point in
      let u = min(1, max(0, (-p.y - 128) / 130))
      return Point(p.x + 16 * wag * u * u, p.y + bob)
    }
    var all = NeonLine.seen(t, behind: [b]).map { NeonLine.Stroke(points: $0, line: 1.5) }
    for l in behind { all += NeonLine.seen(l, behind: [b, f.outline]).map { NeonLine.Stroke(points: $0, line: 0.9, far: true) } }
    all += NeonLine.seen(b, behind: [f.outline]).map { NeonLine.Stroke(points: $0) }
    return NeonLine.Figure(strokes: all + f.strokes, bodies: [b, f.outline] + behind)
  }

  // MARK: where it is

  struct Place {
    /// Its feet, -1 ... 1 across and down the field, and its size, points.
    var x = 0.0
    var y = 0.62
    var size = 24.0
    var walks = false
    var step = 0.0
    var right = true
    /// It gets up and sits down: how tall it is, 1 as it is.
    var tall = 1.0
  }

  /// After so many seconds, in a room whose far wall is that small (0 ... 1), on a field of half that width and height. It starts in
  /// the middle, and is always somewhere on the floor.
  static func place(_ time: Double, deep: Double, halfWidth hw: Double, halfHeight hh: Double) -> Place {
    let round = 9.5, rest = 5.0, sits = 0.16, k = min(hw, hh), back = max(0.5, deep + 0.05), front = 0.84
    func spot(_ i: Int) -> (Double, Double, Double) {
      let v = i <= 0 ? min(1, max(0, (0.62 - back) / (front - back))) : EffectScene.own(i, 22), z = back + (front - back) * v, r = 0.2 * k * z / 0.62
      return ((i <= 0 ? 0 : EffectScene.own(i, 21) * 2 - 1) * max(0, z * 0.97 - 1.75 * r / hw), z, r)
    }
    let i = Int((time / round).rounded(.down)), u = time - Double(i) * round, a = spot(i), b = spot(i + 1)
    let away = (pow((b.0 - a.0) * hw, 2) + pow((b.1 - a.1) * hw * 0.6, 2)).squareRoot()
    // (it has sat down again before the next round begins)
    let long = min(round - rest - 1.5 * sits, max(0.8, away / (0.27 * k)))
    let go = min(1, max(0, (u - rest) / long)), e = go * go * (3 - 2 * go)
    var p = Place(x: a.0 + (b.0 - a.0) * e, y: a.1 + (b.1 - a.1) * e, size: a.2 + (b.2 - a.2) * e)
    // (a place close by: it stays where it is, and only shuffles over)
    p.walks = go > 0 && go < 1 && away > 0.3 * k
    p.step = Double.pi * away * e / (0.208 * k)
    p.right = b.0 >= a.0
    if away > 0.3 * k { p.tall = 0.8 + 0.2 * min(1, abs(u - rest) / sits, abs(u - rest - long) / sits) }
    return p
  }

  static func draw(_ at: Place, foot: Point, open: Double, shut: Bool, wag: Double, thick: Double, on: Double, in list: inout LightList) {
    var f = at.walks ? walking(open: open, shut: shut, wag: wag, step: at.step) : sitting(open: open, shut: shut, wag: wag)
    let r = at.size, k = Point(at.walks && !at.right ? -r / 100 : r / 100, r / 100 * at.tall)
    for i in f.strokes.indices { f.strokes[i].points = f.strokes[i].points.map { foot + $0 * k } }
    for i in f.bodies.indices { f.bodies[i] = f.bodies[i].map { foot + $0 * k } }
    NeonLine.draw(f, from: foot + Point(-1.1, -3.1) * r, to: foot + Point(1.3, 0) * r, thick: thick, on: on, in: &list)
  }
}
