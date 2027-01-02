// ATELIER for the iPad – the shapes on the wiring table: the three kinds of instrument and every module, each as a small thing
// made of line that shows what it does: a key goes down when it is played, a bell swings when it is struck, a press comes down
// as hard as it presses. This is the table's draft in Swift, number for number (the models of its wire.js): WiringWireTests
// holds one against the other, so a change is made there first.
// SPDX-License-Identifier: MIT – Copyright (c) 2027 Evan (ewlusky).

import Foundation

/// What moves a shape.
struct WireLife {
  /// A finger on an instrument: across and away (-1 ... 1), and how hard it presses (0 ... 1).
  struct Finger {
    var x: Double, y: Double, z: Double
  }
  /// Seconds.
  var t = 0.0
  /// How loud it is now, 0 ... 1.
  var l = 0.0
  /// Something reaches it.
  var on = false
  /// A hit that fades, 0 ... 1, and which note or piece it was.
  var h = 0.0
  var n = 0
  /// Which side is louder, -1 ... 1.
  var p = 0.0
  var f: [Finger] = []
  /// The keys that are down, counted from the lowest of the two octaves.
  var keys: [Int: Double] = [:]
  /// How far each of the six strings on the Pencil's glass swings.
  var str: [Double] = []
  /// What it sounds like, band by band; nil: nothing to show.
  var b: [Double]?
}

/// A shape by its name: it draws itself into a Wire. Each stands on a foot of 88 by 88 (the instruments on their own size) and is
/// at most about 80 tall.
enum WireShape: String, CaseIterable {
  case pad, keys, pencil
  case prism, bellows, knell, tine, larynx, flock, chops
  case chords, arp
  case owl, press, organ, funnel, scales
  case flask, burst, blocks
  case ribbons, waist, gyro
  case leaps, tape, glass, lyre
  case stage, dome, button

  typealias V = Wire.V
  private static let tau = 2 * Double.pi

  /// Where the mark sits that says "you can drag this": on the thing itself, mostly at the front of its foot. (The mark itself is
  /// being drawn anew in the draft, and the app draws none until it is.)
  var grip: V {
    switch self {
    case .pad: return V(0, -50, 4.5)
    case .keys: return V(0, -38, 3)
    case .pencil: return V(0, -42, 2.5)
    case .prism: return V(0, -18, 6)
    case .bellows: return V(0, -24, 12)
    case .knell: return V(0, -32, 7)
    case .tine: return V(0, -30, 7)
    case .larynx: return V(0, -15, 17)
    case .flock: return V(0, -34, 2)
    case .chops: return V(15, -33, 20)
    case .chords: return V(-22, -27, 20)
    case .arp: return V(0, 0, 77)
    case .owl: return V(0, -27, 12)
    case .press: return V(0, -20, 2.5)
    case .organ: return V(0, -12, 3.5)
    case .funnel: return V(0, -5, 9)
    case .scales: return V(0, -18, 2)
    case .flask: return V(0, -35, 4)
    case .burst: return V(0, 0, 39)
    case .blocks: return V(0, -34, 7)
    case .ribbons: return V(0, -14, 28)
    case .waist: return V(0, -34, 2)
    case .gyro: return V(0, 0, 40)
    case .leaps: return V(0, 0, 0)
    case .tape: return V(0, -9, 9)
    case .glass: return V(0, -31, 1.5)
    case .lyre: return V(0, -10, 9)
    case .stage: return V(0, -32, 0)
    case .dome: return V(0, -42, 2)
    case .button: return V(0, -36, 8)
    }
  }

  func draw(_ w: inout Wire, _ a: WireLife) {
    switch self {
    case .pad: WireShape.pad(&w, a)
    case .keys: WireShape.keys(&w, a)
    case .pencil: WireShape.pencil(&w, a)
    case .prism: WireShape.prism(&w, a)
    case .bellows: WireShape.bellows(&w, a)
    case .knell: WireShape.knell(&w, a)
    case .tine: WireShape.tine(&w, a)
    case .larynx: WireShape.larynx(&w, a)
    case .flock: WireShape.flock(&w, a)
    case .chops: WireShape.chops(&w, a)
    case .chords: WireShape.chords(&w, a)
    case .arp: WireShape.arp(&w, a)
    case .owl: WireShape.owl(&w, a)
    case .press: WireShape.press(&w, a)
    case .organ: WireShape.organ(&w, a)
    case .funnel: WireShape.funnel(&w, a)
    case .scales: WireShape.scales(&w, a)
    case .flask: WireShape.flask(&w, a)
    case .burst: WireShape.burst(&w, a)
    case .blocks: WireShape.blocks(&w, a)
    case .ribbons: WireShape.ribbons(&w, a)
    case .waist: WireShape.waist(&w, a)
    case .gyro: WireShape.gyro(&w, a)
    case .leaps: WireShape.leaps(&w, a)
    case .tape: WireShape.tape(&w, a)
    case .glass: WireShape.glass(&w, a)
    case .lyre: WireShape.lyre(&w, a)
    case .stage: WireShape.stage(&w, a)
    case .dome: WireShape.dome(&w, a)
    case .button: WireShape.button(&w, a)
    }
  }

  // MARK: what several are made of

  /// A solid of twenty faces: the nearest thing to a ball that is still made of line.
  private static let ico: (v: [V], f: [[Int]]) = {
    let p: Double = (1 + sqrt(5.0)) / 2
    let long: Double = sqrt(1 + p * p)
    let raw: [V] = [V(-1, p, 0), V(1, p, 0), V(-1, -p, 0), V(1, -p, 0), V(0, -1, p), V(0, 1, p), V(0, -1, -p), V(0, 1, -p), V(p, 0, -1), V(p, 0, 1), V(-p, 0, -1), V(-p, 0, 1)]
    let f: [[Int]] = [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8],
                      [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]
    return (raw.map { V($0.x / long, $0.y / long, $0.z / long) }, f)
  }()
  private static func ball(_ w: inout Wire, _ x: Double, _ y: Double, _ z: Double, _ r: Double, near: Double = 0) {
    w.solid(ico.v.map { V(x + $0.x * r, y + $0.y * r, z + $0.z * r) }, ico.f, near: near)
  }

  // MARK: the instruments

  /// A pad: lights on a soft square. A finger raises the surface under it, as high as it presses.
  private static func pad(_ w: inout Wire, _ a: WireLife) {
    let q = 50.0, c = 8.0
    let edge: [(Double, Double)] = [(-q + c, -q), (q - c, -q), (q, -q + c), (q, q - c), (q - c, q), (-q + c, q), (-q, q - c), (-q, -q + c)]
    w.slab(edge, 0, 9, lying: true, w: 1.25)
    let rows = 9, size = 41.0
    func height(_ x: Double, _ y: Double) -> Double {
      var z = 0.0
      for f in a.f {
        let dx: Double = x - f.x * size, dy: Double = y - f.y * size
        let d: Double = (dx * dx + dy * dy) / 210
        z += f.z * 30 * exp(-d)
      }
      return z
    }
    for j in 0..<rows {
      for turned in [false, true] {
        var p: [V] = [], hot: [Double] = []
        let n = 18
        for i in 0...n {
          let u: Double = (Double(i) / Double(n) * 2 - 1) * size
          let v: Double = (1 - Double(j) / Double(rows - 1) * 2) * size
          let x = turned ? v : u, y = turned ? u : v
          let z = height(x, y)
          p.append(V(x, y, 9.5 + z))
          hot.append(z / 30)
        }
        w.warm(p, hot, 0.3, near: 30 + Double(j) * 0.1)
      }
    }
  }

  /// Keys: two octaves. A key that is played goes down and lights.
  private static func keys(_ w: inout Wire, _ a: WireLife) {
    let wide = 250.0, deep = 76.0
    let k: Double = wide / 14, x0: Double = -wide / 2
    w.slab([(x0, -deep / 2), (x0 + wide, -deep / 2), (x0 + wide, deep / 2), (x0, deep / 2)], 0, 6, lying: true, w: 1.25)
    let black: Set<Int> = [1, 3, 6, 8, 10]
    var i = 0
    for n in 0..<24 where !black.contains(n % 12) {
      let d: Double = a.keys[n] ?? 0
      w.box(x0 + Double(i) * k + 1, -deep / 2 + 2, 6, k - 2, deep - 16, 6 - d * 4, bright: 0.5 + d * 0.9, near: d != 0 ? 8 : 0, face: d)
      i += 1
    }
    i = 0
    for n in 0..<24 {
      if !black.contains(n % 12) {
        i += 1
        continue
      }
      let d: Double = a.keys[n] ?? 0
      w.box(x0 + Double(i) * k - 5, -deep / 2 + 24, 10, 10, deep - 40, 7 - d * 5, bright: 0.75 + d * 0.8, near: 26, face: d)
    }
    w.line([V(x0 + 6, deep / 2 - 6, 8), V(x0 + wide - 6, deep / 2 - 6, 8)], a: 0.35, near: 20)
  }

  /// The Apple Pencil, on a sheet of glass with six strings. It leans where it slides, it presses rings into the glass, and it
  /// hovers when it isn't played.
  private static func pencil(_ w: inout Wire, _ a: WireLife) {
    let wide = 71.0, high = 42.0, b = 7.0
    let f: WireLife.Finger? = a.f.first
    let z: Double = f?.z ?? 0
    w.slab([(-wide + b, -high), (wide - b, -high), (wide, -high + b), (wide, high - b), (wide - b, high), (-wide + b, high), (-wide, high - b), (-wide, -high + b)],
           0, 5, lying: true, w: 1.25, near: -40)
    for s in 0..<6 {
      let q: Double = s < a.str.count ? a.str[s] : 0
      let x: Double = -50 + Double(s) * 20
      var p: [V] = []
      for i in 0...14 {
        let u: Double = Double(i) / 14
        let sway: Double = sin(u * Double.pi) * sin(a.t * 62 + Double(s)) * q * 5
        p.append(V(x + sway, -high + 8 + u * (high * 2 - 16), 5.5))
      }
      w.line(p, a: 0.42 + q, w: 1 + q, near: -20)
    }
    // where its tip is, and which way it leans: along `d`, with `u` and `v` across it
    let hover: Double = 13 + 2 * sin(a.t * 1.6) * (a.on ? 1 : 0)
    let tip: V = f.map { V($0.x * 62, $0.y * 24, 6 + 5 * (1 - min(1, z * 4))) } ?? V(8, -12, hover)
    let lean = V(0.34 + (f?.x ?? 0) * 0.3, 0.3 - (f?.y ?? 0) * 0.25, 1)
    let long: Double = (lean.x * lean.x + lean.y * lean.y + lean.z * lean.z).squareRoot()
    let d: V = lean / long
    let side = V(d.z, 0, -d.x)
    let u: V = side / (side.x * side.x + side.y * side.y + side.z * side.z).squareRoot()
    let v = V(d.y * u.z - d.z * u.y, d.z * u.x - d.x * u.z, d.x * u.y - d.y * u.x)
    if z > 0.03 {
      for k in [1, 1.9] { w.ring((6 + z * 7) * k, 5.6, sides: 18, at: (tip.x, tip.y), a: z * 1.5 / k, near: 10) }
    }
    let n = 8
    var corners: [V] = [], faces: [[Int]] = []
    for (r, t) in [(0.7, 0.0), (4.6, 15), (4.8, 18), (4.8, 82), (3.4, 86)] {
      for i in 0..<n {
        let q: Double = Double(i) / Double(n) * tau
        let c: Double = cos(q) * r, s: Double = sin(q) * r
        corners.append(tip + d * t + u * c + v * s)
      }
    }
    for j in 1..<5 {
      for i in 0..<n {
        let k = (i + 1) % n, from = (j - 1) * n, to = j * n
        faces.append([from + i, from + k, to + k, to + i])
      }
    }
    faces.append(Array((0..<n).reversed()))
    faces.append((0..<n).map { $0 + 4 * n })
    w.solid(corners, faces, a: 1.1, w: 1.2, near: 60)
  }

  // MARK: what plays

  /// Crystals standing in a fan, one for each band of the choir.
  private static func prism(_ w: inout Wire, _ a: WireLife) {
    let n = 9
    for i in 0..<n {
      let q: Double = Double.pi * (0.1 + 0.8 * Double(i) / Double(n - 1))
      var long: Double = 56 + 14 * sin(Double(i) / Double(n - 1) * Double.pi)
      if let b = a.b { long += b[i * 3 % 16] * 16 } else { long += a.l * 9 * sin(a.t * 5 + Double(i)) }
      let c = cos(q), s = sin(q), wide = 5.5, r = 15.0
      func p(_ d: Double, _ e: Double, _ y: Double) -> V { V(c * d - s * e, y, 4 + s * d + c * e) }
      let far: Double = r + long * 0.72
      w.solid([p(r, 0, -5), p(far, wide, 0), p(far, -wide, 0), p(r + long, 0, 0), p(far, 0, -wide), p(far, 0, wide)],
              [[0, 4, 1], [0, 2, 4], [3, 1, 4], [3, 4, 2], [0, 1, 5], [0, 5, 2], [3, 5, 1], [3, 2, 5]], near: Double(i % 2))
    }
    w.lathe([(24, 0), (24, 5), (15, 11)], sides: 14, near: 14)
  }

  /// A squeezebox that breathes.
  private static func bellows(_ w: inout Wire, _ a: WireLife) {
    let breath: Double = 1 + 0.1 * sin(a.t * 2.2) * (a.on ? 1 : 0.25) + a.l * 0.12
    let n = 7, wide: Double = 25 * breath
    var v: [V] = [], f: [[Int]] = []
    for i in 0...(n * 2) {
      let x: Double = -wide + Double(i) / Double(n * 2) * 2 * wide
      let q: Double = i % 2 != 0 ? 1 : 0.8
      v.append(V(x, -25 * q, 30 - 28 * q))
      v.append(V(x, 25 * q, 30 - 28 * q))
      v.append(V(x, 25 * q, 30 + 28 * q))
      v.append(V(x, -25 * q, 30 + 28 * q))
      if i > 0 {
        for j in 0..<4 {
          let low = (i - 1) * 4, high = i * 4, k = (j + 1) % 4
          f.append([high + j, high + k, low + k, low + j])
        }
      }
    }
    w.solid(v, f)
    w.box(-wide - 13, -27, 0, 12, 54, 60, near: -4)
    w.box(wide + 1, -27, 0, 12, 54, 60, near: 6)
    for i in 0..<4 { w.ring(3, 14 + Double(i) * 11, sides: 8, at: (wide + 7, -27.5), up: true, a: 0.8, near: 12) }
  }

  /// A bell in its yoke. It swings when it is struck.
  private static func knell(_ w: inout Wire, _ a: WireLife) {
    let q: Double = sin(a.t * 7) * ((a.on ? 0.05 : 0) + a.h * 0.3)
    let r: [(Double, Double)] = [(6, 62), (13, 60), (17, 50), (19, 34), (23, 20), (31, 8), (33, 4)]
    w.line([V(-40, 0, 0), V(-34, 0, 70), V(34, 0, 70), V(40, 0, 0)], w: 1.3, near: -12)
    w.line([V(-34, 0, 74), V(34, 0, 74)], near: -12)
    let n = 14
    var v: [V] = [], f: [[Int]] = []
    for (radius, z) in r {
      for i in 0..<n {
        let t: Double = Double(i) / Double(n) * tau
        let x: Double = cos(t) * radius, d: Double = z - 70
        v.append(V(x * cos(q) - d * sin(q), sin(t) * radius, 70 + d * cos(q) + x * sin(q)))
      }
    }
    for j in 1..<r.count {
      for i in 0..<n {
        let k = (i + 1) % n
        f.append([(j - 1) * n + i, j * n + i, j * n + k, (j - 1) * n + k])
      }
    }
    f.append(Array(0..<n))
    f.append((0..<n).map { $0 + (r.count - 1) * n }.reversed())
    w.solid(v, f)
    guard a.h > 0.05 else { return }
    for k in [-1.0, 1.0] {
      var p: [V] = []
      for i in 0..<5 {
        let off: Double = Double(i - 2)
        p.append(V(k * (42 + a.h * 4 - off * off * 1.4), -6, 24 + Double(i) * 7))
      }
      w.line(p, a: a.h, near: 20)
    }
  }

  /// A thumb piano: seven tongues, and the one that is plucked shakes.
  private static func tine(_ w: inout Wire, _ a: WireLife) {
    w.box(-38, -30, 0, 76, 60, 14)
    w.ring(9, 14.4, sides: 16, at: (0, -17), near: 30)
    w.box(-34, 8, 14, 68, 5, 6, near: 20)
    for i in 0..<7 {
      let k: Double = Double(abs(i - 3))
      let long: Double = 46 - k * 6, x: Double = -27 + Double(i) * 9
      let q: Double = a.h * (a.n % 7 == i ? 1 : 0.18) * sin(a.t * 70) * 6
      let y = 24.0
      let v: [V] = [V(x - 2.6, y, 17), V(x + 2.6, y, 17), V(x + 2.6, y - long, 30 + q), V(x - 2.6, y - long, 30 + q),
                    V(x - 2.6, y, 16), V(x + 2.6, y, 16), V(x + 2.6, y - long, 28 + q), V(x - 2.6, y - long, 28 + q)]
      w.solid(v, [[0, 3, 2, 1], [4, 5, 6, 7], [3, 7, 6, 2], [0, 4, 7, 3], [1, 2, 6, 5]], near: 34)
    }
  }

  /// A mouth that opens as it sings.
  private static func larynx(_ w: inout Wire, _ a: WireLife) {
    let open: Double = 4 + a.l * 20 + (a.on ? 2 * sin(a.t * 3) : 0)
    let n = 28, mid = 38.0
    func lip(_ up: Double, _ down: Double, _ wide: Double, _ cup: Double) -> [(Double, Double)] {
      (0..<n).map { i in
        let t: Double = Double(i) / Double(n) * tau
        let c = cos(t), s = sin(t)
        let q: Double = pow(abs(s), 0.85)
        let x: Double = (c < 0 ? -1 : 1) * pow(abs(c), 0.9) * wide
        let z: Double = s > 0 ? mid + q * up * (1 - cup * exp(-c * c * 22)) : mid - q * down
        return (x, z)
      }
    }
    let outer = lip(24 + open * 0.5, 27 + open * 0.7, 43, 0.3), inner = lip(open * 0.7, open, 32, 0.12)
    w.slab(outer, -4, 9, w: 1.3)
    var v: [V] = []
    for i in 0..<n {
      let mx: Double = (outer[i].0 + inner[i].0) / 2, mz: Double = (outer[i].1 + inner[i].1) / 2
      v.append(V(outer[i].0, -4.5, outer[i].1))
      v.append(V(mx, -15, mz))
      v.append(V(inner[i].0, -8, inner[i].1))
    }
    w.line((0..<n).map { v[$0 * 3 + 1] }, a: 0.7, near: 14, shut: true)
    for i in stride(from: 0, to: n, by: 2) { w.line([v[i * 3], v[i * 3 + 1], v[i * 3 + 2]], a: 0.5, near: 14) }
    w.slab(inner, -9, -8, w: 1.3, near: 16)
    guard open > 7 else { return }
    var teeth: [V] = []
    for i in 0..<11 {
      let off: Double = Double(abs(i - 5)) / 7
      let z: Double = mid + open * 0.7 * (1 - off * off) - 4 - Double(i % 2) * 1.5
      teeth.append(V(-22 + Double(i) * 4.4, -9.5, z))
    }
    w.line(teeth, a: 0.9, near: 20)
  }

  /// A flock over its ring, each bird a voice.
  private static func flock(_ w: inout Wire, _ a: WireLife) {
    w.lathe([(34, 0), (34, 4), (28, 6)], sides: 18, near: -30)
    for i in 0..<15 {
      let n = Double(i)
      let q: Double = a.t * (0.5 + a.l) + n * 2.4
      let r: Double = 10 + Double(i * 7 % 30)
      let x: Double = cos(q + n) * r, y: Double = sin(q * 0.8 + n) * r * 0.8
      let z: Double = 22 + Double(i * 11 % 50) + 5 * sin(q * 1.3)
      let d: Double = 0.6 * sin(q * 9 + n) * (a.on ? 1 : 0.3)
      let t: Double = q + n + 1.57
      let c = cos(t), s = sin(t), wing = 8.0
      w.line([V(x - s * wing, y + c * wing, z + d * 6), V(x + c * 2.5, y + s * 2.5, z), V(x + s * wing, y - c * wing, z + d * 6)], w: 1.25, near: 10)
      w.line([V(x + c * 4, y + s * 4, z), V(x - c * 4, y - s * 4, z)], a: 0.7, near: 10)
    }
  }

  /// A drum, cut into pieces that jump.
  private static func chops(_ w: inout Wire, _ a: WireLife) {
    let gap: Double = 3 + a.h * 5
    for k in 0..<4 {
      let n = 5
      let q: Double = Double(k) * Double.pi / 2 + Double.pi / 4
      let ox: Double = cos(q) * gap, oy: Double = sin(q) * gap
      let oz: Double = a.h * (a.n % 4 == k ? 15 : 0)
      var v: [V] = [], f: [[Int]] = []
      for z in [0.0, 42.0] {
        v.append(V(ox, oy, z + oz))
        for i in 0...n {
          let t: Double = Double(k) * Double.pi / 2 + Double(i) / Double(n) * Double.pi / 2
          v.append(V(ox + cos(t) * 34, oy + sin(t) * 34, z + oz))
        }
      }
      let m = n + 2
      f.append(Array((0..<m).reversed()))
      f.append((0..<m).map { $0 + m })
      for i in 0..<m {
        let j = (i + 1) % m
        f.append([i, j, j + m, i + m])
      }
      w.solid(v, f)
      var skin: [V] = []
      for i in 0..<6 {
        let t: Double = Double(k) * Double.pi / 2 + Double(i) / 5 * Double.pi / 2
        skin.append(V(ox + cos(t) * 34.5, oy + sin(t) * 34.5, oz + (i % 2 != 0 ? 8 : 34)))
      }
      w.line(skin, a: k > 1 ? 0.8 : 0.1, near: 8)
    }
    w.line([V(6, -8, 50 + a.h * 4), V(44, -18, 70)], w: 1.6, near: 60)
    ball(&w, 6, -8, 50 + a.h * 4, 3.5, near: 62)
  }

  // MARK: what happens to the notes

  /// Three notes that stand together.
  private static func chords(_ w: inout Wire, _ a: WireLife) {
    let p: [V] = [V(-22, -12, 20), V(22, -12, 20), V(0, 14, 52)]
    for (i, j) in [(0, 1), (1, 2), (2, 0)] { w.line([p[i], p[j]], w: 2.2, near: -6) }
    for q in p { ball(&w, q.x, q.y, q.z, 15 + a.h * 3, near: 4) }
    w.line([V(-36, -30, 0), V(36, -30, 0), V(36, 32, 0), V(-36, 32, 0)], a: 0.25, near: -60, shut: true)
  }

  /// A winding stair: each step is a note.
  private static func arp(_ w: inout Wire, _ a: WireLife) {
    let n = 9
    w.lathe([(3, 0), (3, 74)], sides: 6)
    for i in 0..<n {
      let q: Double = -2.3 + Double(i) * 0.62, z: Double = 4 + Double(i) * 7.5, d = 0.25
      let lit = a.on && Int(floor(a.t * 6.7)) % n == i
      func p(_ r: Double, _ t: Double) -> (Double, Double) { (cos(t) * r, sin(t) * r) }
      w.slab([p(4, q - d), p(36, q - d), p(36, q + d), p(4, q + d)], z, z + 4.5, lying: true, a: lit ? 1.5 : 0.85, w: lit ? 1.5 : 1, face: lit ? 1 : 0)
    }
  }

  // MARK: effects: dynamics and tone

  /// The owl from the Noise Gate's own face: its eyes open when the gate does.
  private static func owl(_ w: inout Wire, _ a: WireLife) {
    let open: Double = a.on ? min(1, 0.12 + a.l * 2.4) : 0.1
    w.lathe([(16, 0), (25, 8), (29, 24), (27, 42), (24, 52), (17, 64), (6, 68)], sides: 14)
    for s in [-1.0, 1.0] {
      let ear: [V] = [V(s * 8, -8, 62), V(s * 22, -8, 58), V(s * 22, -2, 76), V(s * 14, 4, 61)]
      w.solid(ear, s > 0 ? [[0, 1, 2], [1, 3, 2], [0, 2, 3]] : [[1, 0, 2], [3, 1, 2], [2, 0, 3]], near: 20)
      w.ring(11.5, 47, sides: 18, at: (s * 11.5, -26), up: true, w: 1.3, near: 40)
      var lid: [V] = []
      for i in 0..<15 {
        let t: Double = Double(i) / 14 * tau
        lid.append(V(s * 11.5 + cos(t) * 7.5, -26.5, 47 + sin(t) * 7.5 * open))
      }
      w.line(lid, a: 1.3, near: 41)
      w.line([V(s * 27, -8, 42), V(s * 31, -12, 24), V(s * 20, -18, 8)], a: 0.8, near: 30)
    }
    w.line([V(-3.5, -27, 43), V(0, -30, 36), V(3.5, -27, 43)], near: 42, shut: true)
    for i in 0..<3 {
      let n = Double(i)
      w.line([V(-9 + n * 2, -29, 27 - n * 7), V(0, -30, 23 - n * 7), V(9 - n * 2, -29, 27 - n * 7)], a: 0.6, near: 40)
    }
  }

  /// A screw press on a soft lump.
  private static func press(_ w: inout Wire, _ a: WireLife) {
    let d: Double = a.on ? a.l * 15 : 0
    let z: Double = 34 - d
    for s in [-1.0, 1.0] { w.box(s * 36 - 4, -5, 0, 8, 10, 68, near: s) }
    w.box(-40, -8, 62, 80, 16, 9, near: 4)
    w.box(-40, -20, 0, 80, 40, 5, near: -40)
    w.lathe([(15 + d * 0.9, 5), (22 + d, (z + 5) / 2), (15 + d * 0.9, z)], sides: 12, a: 0.9)
    w.box(-28, -18, z, 56, 36, 6, near: 8)
    var screw: [V] = []
    for i in 0...26 {
      let n = Double(i)
      screw.append(V(cos(n * 1.2) * 4.5, sin(n * 1.2) * 4.5 - 2, z + 6 + n / 26 * (58 - z)))
    }
    w.line(screw, a: 0.9, near: 20)
    w.line([V(-18, 0, 78), V(18, 0, 78)], w: 2, near: 30)
    w.line([V(0, 0, 71), V(0, 0, 78)], near: 30)
  }

  /// Glass pipes, one for each band.
  private static func organ(_ w: inout Wire, _ a: WireLife) {
    let n = 9
    for i in 0..<n {
      let odd = i % 2 != 0
      let k: Double = Double(abs(i - 4))
      let h: Double = 70 - k * 9 + Double(i % 2) * -5
      let x: Double = -36 + Double(i) * 9
      let v: Double = a.b.map { $0[Int(floor(Double(i) * 1.6))] } ?? 0
      w.lathe([(4, 0), (4, h)], sides: 6, at: V(x, odd ? 5 : -2, 6), near: odd ? -3 : 3)
      if v > 0.03 { w.line([V(x, odd ? 3 : -6, 7), V(x, odd ? 3 : -6, 7 + v * h)], a: 1.1, w: 3, near: 26) }
    }
    w.box(-44, -12, 0, 88, 24, 7, near: 8)
  }

  /// A funnel: wide on top, little comes through.
  private static func funnel(_ w: inout Wire, _ a: WireLife) {
    w.lathe([(5, 0), (5, 20), (11, 27), (40, 62), (41, 68)], sides: 16)
    w.ring(41, 68, near: 30)
    w.ring(27, 66 - a.l * 8, a: 0.6, near: 31)
    for i in 0..<3 {
      let q: Double = (a.t * 0.9 + Double(i) / 3).truncatingRemainder(dividingBy: 1)
      let r: Double = 36 * (1 - q) + 4
      if a.on { w.ring(r, 70 - q * 42, sides: 20, a: 0.9 * sin(q * Double.pi), near: 32) }
    }
  }

  /// A balance with two moons, which leans to the louder side.
  private static func scales(_ w: inout Wire, _ a: WireLife) {
    let q: Double = a.on ? a.p * 0.6 + sin(a.t * 1.1) * 0.05 : 0.12
    let c = cos(q), s = sin(q)
    w.lathe([(18, 0), (16, 4), (3, 8), (2.5, 58), (5, 62), (1, 68)], sides: 10)
    w.line([V(-36 * c, 0, 60 - 36 * s), V(36 * c, 0, 60 + 36 * s)], w: 2, near: 12)
    for k in [-1.0, 1.0] {
      let x: Double = k * 36 * c, z: Double = 60 + k * 36 * s
      w.line([V(x, 0, z), V(x - 9, 0, z - 22), V(x + 9, 0, z - 22)], a: 0.7, near: 8, shut: true)
      w.lathe([(1, 0), (8, 2), (13, 7)], sides: 10, at: V(x, 0, z - 30), near: 8)
      ball(&w, x, 0, z - 19, 8, near: 12)
    }
  }

  // MARK: dirt

  /// A flask on the boil.
  private static func flask(_ w: inout Wire, _ a: WireLife) {
    w.lathe([(34, 0), (35, 5), (9, 46), (9, 64), (12, 67)], sides: 14)
    w.ring(26 - a.l * 3, 18, w: 1.3, near: 40)
    for i in 0..<6 {
      let n = Double(i)
      let pace: Double = 0.4 + (0.15 * n).truncatingRemainder(dividingBy: 0.3) + a.l
      let q: Double = (a.t * pace * (a.on ? 1 : 0.15) + n * 0.37).truncatingRemainder(dividingBy: 1)
      let r: Double = 2.5 + Double(i % 3)
      let x: Double = sin(n * 2.3 + q * 4) * 14 * (1 - q * 0.8)
      w.ring(r, 5 + q * (a.on ? 76 : 10), sides: 8, at: (x, -12), up: true, a: a.on ? 1 - q : 0.5, near: 42)
    }
  }

  /// A shard of something broken.
  private static func burst(_ w: inout Wire, _ a: WireLife) {
    let grow: Double = 1 + a.l * 0.5 + a.h * 0.12
    let mid = 39.0
    w.solid(ico.v.map { V($0.x * 15, $0.y * 15, mid + $0.z * 15) }, ico.f, a: 0.7)
    for (i, v) in ico.v.enumerated() {
      let long: Double = (31 + Double(i * 7 % 4) * 5) * grow
      var beside: [Int] = []
      for f in ico.f where f.contains(i) { for j in f where j != i && !beside.contains(j) { beside.append(j) } }
      var ring: [V] = beside.map { j in
        let c = ico.v[j]
        return V((v.x * 2.2 + c.x) / 3.2 * 16, (v.y * 2.2 + c.y) / 3.2 * 16, (v.z * 2.2 + c.z) / 3.2 * 16)
      }
      let u: V = abs(v.z) < 0.9 ? V(-v.y, v.x, 0) : V(1, 0, 0)
      let side = V(v.y * u.z - v.z * u.y, v.z * u.x - v.x * u.z, v.x * u.y - v.y * u.x)
      func angle(_ p: V) -> Double {
        let up: Double = p.x * side.x + p.y * side.y + p.z * side.z
        let along: Double = p.x * u.x + p.y * u.y + p.z * u.z
        return atan2(up, along)
      }
      let turned = ring.enumerated().sorted { one, two in
        let first = angle(one.element), second = angle(two.element)
        return first != second ? first < second : one.offset < two.offset
      }
      ring = turned.map { $0.element }
      let m = ring.count
      var corners: [V] = ring.map { V($0.x, $0.y, $0.z + mid) }
      corners.append(V(v.x * long, v.y * long, v.z * long + mid))
      w.solid(corners, (0..<m).map { [$0, ($0 + 1) % m, m] }, w: 1.15, near: v.z * 20 - v.y * 20)
    }
  }

  /// A hill made of too few blocks.
  private static func blocks(_ w: inout Wire, _ a: WireLife) {
    let q = 17.0
    let h: [[Double]] = [[1, 2, 1, 1], [2, 4, 3, 1], [1, 3, 2, 2], [1, 1, 2, 1]]
    for j in 0..<4 {
      for i in 0..<4 {
        // (a half goes up, as the draft's rounding does)
        let more: Double = a.b.map { floor($0[j * 4 + i] * 2 + 0.5) } ?? 0
        let k: Double = h[j][i] + more
        w.box(-34 + Double(i) * q, 17 - Double(j) * q, 0, q, q, k * 13, near: -Double(j) * 0.01)
      }
    }
  }

  // MARK: what wanders

  /// Three ribbons, never quite together.
  private static func ribbons(_ w: inout Wire, _ a: WireLife) {
    for k in 0..<3 {
      let n = 12, row = Double(k)
      var v: [V] = [], f: [[Int]] = []
      for i in 0...n {
        let x: Double = -40 + Double(i) / Double(n) * 80
        let phase: Double = Double(i) * 0.55 + row * 1.1 + a.t * (1 + row * 0.13) * (a.on ? 1.6 : 0.2)
        let z: Double = 28 + row * 10 + sin(phase) * (9 + a.l * 9)
        v.append(V(x, -20 + row * 20, z))
        v.append(V(x, -8 + row * 20, z))
        if i > 0 { f.append([i * 2 - 2, i * 2, i * 2 + 1, i * 2 - 1]) }
      }
      w.solid(v, f + f.map { $0.reversed() }, a: 1)
    }
    for s in [-1.0, 1.0] { w.line([V(s * 42, -22, 0), V(s * 42, -22, 62)], a: 0.3, near: -40) }
  }

  /// Two rings of straight lines, twisted: the waist moves as the comb does.
  private static func waist(_ w: inout Wire, _ a: WireLife) {
    let n = 20
    let q: Double = 1.9 + 0.5 * sin(a.t * (a.on ? 1.2 : 0.2))
    for i in 0..<n {
      let t: Double = Double(i) / Double(n) * tau + a.t * 0.1
      for s in [-1.0, 1.0] {
        let low = V(cos(t) * 34, sin(t) * 34, 2), high = V(cos(t + s * q) * 34, sin(t + s * q) * 34, 70)
        w.line([low, high], a: s > 0 ? 0.8 : 0.35, near: -sin(t) * 10)
      }
    }
    w.ring(34, 2, w: 1.4)
    w.ring(34, 70, w: 1.4, near: 20)
  }

  /// Rings inside rings, each turning at its own pace.
  private static func gyro(_ w: inout Wire, _ a: WireLife) {
    for k in 0..<4 {
      let row = Double(k)
      let r: Double = 36 - row * 8.5
      let q: Double = a.t * (a.on ? 0.5 + row * 0.32 + a.l : 0.06) + row * 0.9
      var outer: [V] = [], inner: [V] = []
      for i in 0..<26 {
        let t: Double = Double(i) / 26 * tau
        let x = cos(t), y = sin(t)
        func place(_ radius: Double) -> V {
          let across: Double = x * radius * cos(q) + y * radius * sin(q) * 0.3
          let away: Double = y * radius * 0.8 - x * radius * sin(q) * 0.5
          let up: Double = 40 + x * radius * sin(q) * 0.6 + y * radius * 0.55
          return V(across, away, up)
        }
        outer.append(place(r))
        inner.append(place(r - 4))
      }
      w.line(outer, w: 1.3, shut: true)
      w.line(inner, a: 0.45, shut: true)
    }
    ball(&w, 0, 0, 40, 5)
    w.lathe([(14, 0), (12, 3)], sides: 12, near: -40)
  }

  // MARK: what comes back

  /// One ball, and the lower and lower leaps it makes: each echo is an arch.
  private static func leaps(_ w: inout Wire, _ a: WireLife) {
    var x = -42.0, gone = 0.0
    let radii: [Double] = [15, 11, 7.5, 5, 3]
    let q: Double = (a.t * 0.55).truncatingRemainder(dividingBy: 1)
    let all = 83.0
    for (i, r) in radii.enumerated() {
      let n = Double(i)
      var p: [V] = []
      for j in 0..<13 {
        let u: Double = Double(j) / 12
        p.append(V(x + u * 2 * r, 0, 4 * u * (1 - u) * r * 4.1))
      }
      let wide: Double = 2 * r
      w.line(p, a: 1 - n * 0.13, w: 1.5 - n * 0.15)
      w.line([V(x, -7, 0), V(x, 7, 0)], a: 0.5)
      if a.on && q * all >= gone && q * all < gone + wide {
        let u: Double = (q * all - gone) / wide
        ball(&w, x + u * wide, 0, 4 * u * (1 - u) * r * 4.1 + 4, 5.5 - n * 0.6, near: 20)
      }
      gone += wide
      x += wide
    }
    if !a.on { ball(&w, -27, 0, 65, 5.5) }
    w.line([V(-44, -14, 0), V(44, -14, 0), V(44, 14, 0), V(-44, 14, 0)], a: 0.3, near: -30, shut: true)
  }

  /// A tape machine with two reels.
  private static func tape(_ w: inout Wire, _ a: WireLife) {
    let turn: Double = a.t * (a.on ? 2.2 : 0)
    w.box(-42, -9, 0, 84, 20, 60)
    for s in [-1.0, 1.0] {
      w.ring(15.5, 38, at: (s * 20, -10), up: true, w: 1.3, near: 40)
      w.ring(4, 38, sides: 8, at: (s * 20, -10), up: true, near: 40)
      for i in 0..<3 {
        let q: Double = -turn + Double(i) * tau / 3
        w.line([V(s * 20 + cos(q) * 4, -10, 38 + sin(q) * 4), V(s * 20 + cos(q) * 15, -10, 38 + sin(q) * 15)], a: 0.85, near: 40)
      }
    }
    w.line([V(-32, -10, 27), V(-14, -10, 12), V(14, -10, 12), V(32, -10, 27)], near: 41)
    w.box(-7, -13, 8, 14, 4, 9, near: 44)
  }

  /// An hourglass: the grains fall, and some fall up.
  private static func glass(_ w: inout Wire, _ a: WireLife) {
    w.lathe([(27, 3), (26, 12), (3.5, 36), (26, 60), (27, 69)], sides: 12)
    let plate: [(Double, Double)] = [(-31, -31), (31, -31), (31, 31), (-31, 31)]
    w.slab(plate, 0, 3, lying: true, near: -30)
    w.slab(plate, 69, 72, lying: true, near: 20)
    for i in 0..<16 {
      let n = Double(i)
      let up = i % 4 == 3
      let pace: Double = a.on ? 0.5 + Double(i % 5) * 0.1 : 0.05
      let q: Double = (a.t * pace + n * 0.618).truncatingRemainder(dividingBy: 1)
      let z: Double = up ? 8 + q * 56 : 64 - q * 56
      let r: Double = abs(z - 36) / 26 * 14
      let x: Double = sin(n * 9.1) * r, y: Double = cos(n * 5.3) * r - 6
      let s: Double = 1.8 + a.l * 2
      w.line([V(x - s, y, z), V(x, y, z + s), V(x + s, y, z), V(x, y, z - s)], a: 1, near: 42, shut: true)
    }
  }

  /// Strings over a round belly, which ring along.
  private static func lyre(_ w: inout Wire, _ a: WireLife) {
    var left: [(Double, Double)] = [], right: [(Double, Double)] = []
    let e = 14
    for i in 0...e {
      let u: Double = Double(i) / Double(e)
      let wide: Double = 17 + 20 * sin(u * Double.pi * 0.95) - 10 * u + (u > 0.8 ? (u - 0.8) * 60 : 0)
      let z: Double = 12 + u * 66
      left.append((-wide, z))
      right.append((wide, z))
    }
    for arm in [left, right] {
      var v: [V] = [], f: [[Int]] = []
      for (i, at) in arm.enumerated() {
        let t: Double = 3.4 - Double(i) * 0.1
        v.append(V(at.0 - t, -3, at.1))
        v.append(V(at.0 + t, -3, at.1))
        v.append(V(at.0 + t, 4, at.1))
        v.append(V(at.0 - t, 4, at.1))
        if i > 0 {
          for j in 0..<4 {
            let low = (i - 1) * 4, high = i * 4, k = (j + 1) % 4
            f.append([low + j, low + k, high + k, high + j])
          }
        }
      }
      w.solid(v, f, w: 0.9)
    }
    w.box(-33, -3, 62, 66, 6, 5, near: 6)
    w.lathe([(9, 0), (21, 5), (23, 13), (14, 22)], sides: 12, near: 4)
    for i in 0..<7 {
      let x: Double = -15 + Double(i) * 5
      let q: Double = (a.on ? a.l : 0) * 4
      var p: [V] = []
      for j in 0..<13 {
        let u: Double = Double(j) / 12
        let sway: Double = sin(u * Double.pi) * sin(a.t * (50 + Double(i) * 9)) * q
        p.append(V(x * (0.6 + u * 0.8) + sway, -5, 18 + u * 45))
      }
      w.line(p, a: 0.85, near: 24)
    }
  }

  // MARK: rooms

  /// A small theatre whose back wall moves away.
  private static func stage(_ w: inout Wire, _ a: WireLife) {
    let n = 5
    let gap: Double = 12 + a.l * 9
    var frames: [[V]] = []
    for k in 0..<n {
      let q: Double = pow(0.8, Double(k))
      let y: Double = -32 + Double(k) * gap, wide: Double = 44 * q, z0: Double = (1 - q) * 20, h: Double = 66 * q
      frames.append([V(-wide, y, z0), V(-wide, y, z0 + h), V(wide, y, z0 + h), V(wide, y, z0)])
    }
    for k in (0..<n).reversed() {
      let row = Double(k)
      w.line(frames[k], a: 1.1 - row * 0.15, w: 1.7 - row * 0.2, near: 40 - row, shut: true)
    }
    for i in 0..<4 { w.line(frames.map { $0[i] }, a: 0.55, near: 30) }
    for s in [-1.0, 1.0] {
      for i in 0..<4 {
        let fold = Double(i)
        let x: Double = s * (44 - fold * 4.5)
        var p: [V] = []
        for j in 0..<9 {
          let u: Double = Double(j) / 8
          p.append(V(x + s * sin(u * Double.pi) * fold * 1.6 - s * (1 - u) * fold * 2.2, -33, u * 66))
        }
        w.line(p, a: 0.8, near: 50)
      }
    }
    var swag: [V] = []
    for i in 0..<25 {
      let u: Double = Double(i) / 24
      swag.append(V(-44 + u * 88, -33.5, 66 - 8 * abs(sin(u * Double.pi * 4))))
    }
    w.line(swag, near: 51)
  }

  /// A dome as wide as the sky.
  private static func dome(_ w: inout Wire, _ a: WireLife) {
    let grow: Double = 1 + a.l * 0.1
    var r: [(Double, Double)] = []
    for i in 0...5 {
      let q: Double = Double(i) / 5 * Double.pi / 2
      r.append((max(2, cos(q) * 42 * grow), sin(q) * 52 * grow))
    }
    w.lathe(r, sides: 16)
    w.ring(44, 0, a: 0.6)
    guard a.on else { return }
    for k in 0..<2 {
      let q: Double = (a.t * 0.35 + Double(k) / 2).truncatingRemainder(dividingBy: 1)
      w.ring(44 + q * 14, 0, a: (1 - q) * 0.7, near: -60)
    }
  }

  /// One big button, made to be hit.
  private static func button(_ w: inout Wire, _ a: WireLife) {
    w.slab([(-36, -36), (36, -36), (36, 36), (-36, 36)], 0, 16, lying: true)
    w.lathe([(29, 16), (29, 20)], sides: 18, near: 10)
    let d: Double = a.h * 9
    w.lathe([(24, 20), (24, 34 - d), (20, 42 - d), (10, 47 - d)], sides: 18, a: 1 + a.h * 0.5, near: 16)
    for (x, y) in [(-30.0, -30.0), (30.0, -30.0), (30.0, 30.0), (-30.0, 30.0)] { w.ring(2.5, 16.4, sides: 6, at: (x, y), a: 0.6, near: 30) }
  }
}
