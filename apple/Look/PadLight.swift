// The look of both apps – the pads you play: what each looks like at rest, and the light a finger makes on them.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// A pad is a key cap: it stands on a dark foot and goes down as it is played. The home note has warm light in it and a
// cream edge; the other notes of the scale are the brighter the nearer to home they feel. Drums have the colour of their
// part of the kit. How near was measured with listeners (C. Krumhansl and E. Kessler, "Tracing the dynamic
// changes in perceived tonal organization in a spatial representation of musical keys", 1982): the profile of the minor
// keys for a scale with the minor third, of the major keys for the others. A touch is halftone light: its size and
// heat are how hard it presses. A slide leaves a short trail; a finger that lifts leaves a ring that opens; the notes a
// chord adds are rings. The pad that plays is lit as a whole under that light, and goes out after it (PadLamp). The pads
// stay readable under all of it.

import Foundation

/// How close a note is to home, 0 ... 1, by its distance in semitones from the key (0 ..< 12).
enum Home {
  private static let minor = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]
  private static let major = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88]
  static func strength(_ semitone: Int, minor isMinor: Bool) -> Double {
    let v = (isMinor ? minor : major)[((semitone % 12) + 12) % 12]
    return min(1, max(0, (v - 2.2) / 4.15))
  }
}

/// The parts of a kit, in the order of Ink.parts.
enum DrumPart: Int, CaseIterable {
  case kick, tom, snare, percussion, hat, cymbal

  /// By a drum's name, as the engine or a pack writes it.
  static func of(_ name: String) -> DrumPart {
    let words: [(String, DrumPart)] = [
      ("COW", .percussion), ("KICK", .kick), ("BOOM", .kick), ("SUB", .kick), ("808", .kick), ("BASS DR", .kick), ("BD", .kick), ("TOM", .tom),
      ("HAT", .hat), ("HH", .hat), ("OPEN", .hat), ("CLOSED", .hat), ("PEDAL", .hat), ("CRASH", .cymbal), ("CYM", .cymbal), ("RIDE", .cymbal),
      ("SPLASH", .cymbal), ("CHINA", .cymbal), ("SNARE", .snare), ("CLAP", .snare), ("RIM", .snare), ("STICK", .snare), ("SNAP", .snare), ("SD", .snare)
    ]
    let n = name.uppercased()
    return words.first { n.contains($0.0) }?.1 ?? .percussion
  }
}

// (here, not in Ink.swift: ATELIER Synth has that file and not this one)
extension Ink {
  static func part(_ p: DrumPart) -> Ink { parts[p.rawValue] }
}

/// A pad at rest.
struct PadTile: Equatable {
  enum Kind: Equatable {
    /// The home note; a note of the scale; one outside it (it plays all the same); no note.
    case home, scale, outside, none
    /// A drum, by how heavy it is, 0 ... 1.
    case drum(Double)
  }
  var kind: Kind = .none
  /// How close to home, 0 ... 1.
  var strength = 0.0
  var label = ""

  /// A drum's weight from its name, as the engine writes it (KICK, OPEN HAT ...).
  static func weight(ofDrum name: String) -> Double {
    let words: [(String, Double)] = [
      ("KICK", 1), ("BOOM", 1), ("SUB", 1), ("808", 1), ("SNARE", 0.72), ("CRASH", 0.8), ("CYM", 0.75), ("RIDE", 0.6), ("CLAP", 0.55), ("LOW TOM", 0.72),
      ("LO TOM", 0.72), ("TOM", 0.6), ("OPEN", 0.45), ("CONGA", 0.5), ("BONGO", 0.45), ("RIM", 0.3), ("STICK", 0.3), ("HAT", 0.28), ("COW", 0.35),
      ("SHAK", 0.22), ("TAMB", 0.25), ("CLAV", 0.25), ("SNAP", 0.35)
    ]
    let n = name.uppercased()
    return words.first { n.contains($0.0) }?.1 ?? 0.4
  }
}

/// How a pad looks at rest: its cap, the light in the middle of it and how strong that is, and what it is lit with.
extension PadTile {
  func face(_ ink: Ink) -> (fill: RGB, light: RGB, glow: Double, lit: RGB) {
    switch kind {
    case .home: return (ink.rest.mix(Ink.cream, 0.1), Ink.cream, 0.62, ink.main)
    case .scale: return (ink.deep.mix(ink.rest, 0.2 + 0.5 * strength), ink.main, 0.1 + 0.3 * strength, ink.main)
    case .outside: return (Ink.board.mix(Ink.raised, 0.5), Ink.edge, 0, ink.main)
    case .none: return (Ink.board.mix(Ink.raised, 0.5), Ink.edge, 0, ink.main)
    case .drum(let heavy):
      let own = Ink.part(DrumPart.of(label))
      return (own.deep.mix(own.rest, 0.62 + 0.18 * heavy), own.main, 0.14 + 0.16 * heavy, own.main)
    }
  }
  var isDrum: Bool { if case .drum = kind { return true } else { return false } }
}

/// A finger on the pads, or a note a loop, a chord or the arp plays there. Points from the pads' top left.
struct PadTouch {
  struct Step {
    let x: Double
    let y: Double
    /// Seconds ago.
    var age: Double
  }
  var x: Double
  var y: Double
  /// 0 ... 1
  var press: Double
  /// Seconds since it landed.
  var age: Double
  /// 1 a finger, less for what plays by itself.
  var weight = 1.0
  var trail: [Step] = []
}

/// A ring on the pads: a finger that lifted (it opens and fades), or a note a chord adds (it stays while it is held).
struct PadRing {
  var x: Double
  var y: Double
  /// Seconds since the finger lifted; nil: held.
  var age: Double?
  var press = 0.0
  static let life = 0.55
}

/// How strongly a pad's own ground is lit while it plays, 0 ... 1: the halftone over it says where the finger is, this says
/// which pad it is.
enum PadLamp {
  /// The tiles' matte shape at rest (LightList.box).
  static let lift = 0.08, rim = 0.12
  /// The most any pad is lit: white-hot dots still stand out from it.
  static let most = 0.78

  /// Under a finger: at once, a flash as it lands, and more the harder it presses.
  static func finger(press: Double, age: Double, calm: Bool = false) -> Double {
    min(most, 0.38 + 0.32 * min(1, max(0, press)) + (calm ? 0 : 0.22 * max(0, 1 - age / 0.08)))
  }
  /// Played by a loop, the arp, an instrument or a chord: the same light, weaker. `sounds`: how loud, 0 ... 1.
  static func other(sounds: Double) -> Double { 0.12 + 0.28 * min(1, max(0, sounds)) }
  /// Up at once, out within a third of a second.
  static func next(_ was: Double, to now: Double, dt: Double) -> Double {
    let v = max(now, was * exp(-dt / 0.09))
    return v < 0.02 ? 0 : v
  }
}

struct PadScene {
  var side = 5
  var tiles: [PadTile] = []          // [row * side + column], row 0 at the bottom
  var ink = Ink.sun
  /// The pads' square, points.
  var size = 408.0
  /// How strongly each pad is lit, as `tiles` (PadLamp); a short list: the rest are not.
  var lit: [Double] = []
  /// How far the pads have stepped back behind a touch, 0 ... 1.
  var dim = 0.0
  /// Beats to go before a loop is laid (0: none), and how far into this beat it is, 0 ... 1.
  var count = 0
  var beat = 0.0
  /// No movement that is not a finger's own (the device's Reduce Motion).
  var calm = false

  var cell: Double { size / Double(max(1, side)) }

  /// The middle of a pad.
  func middle(_ i: Int) -> (x: Double, y: Double) {
    let c = i % side, r = i / side
    return ((Double(c) + 0.5) * cell, (Double(side - 1 - r) + 0.5) * cell)
  }
}

enum PadLight {
  /// Lights a side of the pads' square: the dots of light stand on this lattice.
  static let lattice = 36
  /// The most shapes a scene comes to.
  static let room = 4 * 25 + lattice * lattice + 96

  /// 3 x 5 numbers for the count-in, on the pads' middle columns.
  private static let digit: [Int: [Character]] = [
    4: Array("101101111001001"), 3: Array("111001111001111"), 2: Array("111001111100111"), 1: Array("010110010010111")
  ]

  /// A pad: its foot, its cap and the light in it. `on`: how strongly it is lit (PadLamp); it goes down as much. `back`: how
  /// far it has stepped back behind a touch, 0 ... 1.
  static func cap(_ t: PadTile, x: Double, y: Double, width w: Double, height h: Double, corner: Double, ink: Ink, on: Double = 0, back: Double = 0, in list: inout LightList) {
    let face = t.face(ink), small = min(w, h), deep = min(5, max(1.5, small * 0.06)), fill = back > 0.01 ? face.fill.mix(ink.panel, min(1, back * 1.15)) : face.fill
    list.box(x: x, y: y, width: w, height: h, corner: corner, fill.darker(0.42))
    var (cx, cy, cw, ch) = (x, y + 0.8 * deep * min(1, on / PadLamp.most), w, h - deep)
    if t.kind == .home {
      let edge = min(2.5, max(1, small * 0.032))
      list.box(x: cx, y: cy, width: cw, height: ch, corner: corner, Ink.cream.mix(ink.main, 0.18))
      (cx, cy, cw, ch) = (cx + edge, cy + edge, cw - 2 * edge, ch - 2 * edge)
    }
    list.box(x: cx, y: cy, width: cw, height: ch, corner: corner * 0.92, fill.mix(face.lit, on), lift: PadLamp.lift + 0.05, rim: PadLamp.rim + 0.06)
    list.glow(cx + cw / 2, cy + ch / 2, small * 0.47, face.light, alpha: face.glow * (t.kind == .home ? 1 : 1 - 0.6 * back))
  }

  static func draw(_ s: PadScene, touches: [PadTouch], rings: [PadRing], at origin: (x: Double, y: Double), in list: inout LightList) {
    let ink = s.ink, cell = s.cell, n = s.side
    let gap = max(2, cell * 0.0725), w = cell - gap, z = cell / 82.8 * Double(n) / 5
    let number = n == 5 ? digit[s.count] : nil
    for i in 0..<(n * n) {
      let t = i < s.tiles.count ? s.tiles[i] : PadTile(), c = i % n, r = i / n
      let x = origin.x + Double(c) * cell + gap / 2, y = origin.y + Double(n - 1 - r) * cell + gap / 2
      let corner = w * 0.17
      if let number = number, c > 0, c < 4, number[(n - 1 - r) * 3 + c - 1] == "1" {
        list.box(x: x, y: y, width: w, height: w, corner: corner, ink.main.mix(ink.hot, s.calm ? 0.5 : 0.9 - 0.75 * s.beat))
        continue
      }
      cap(t, x: x, y: y, width: w, height: w, corner: corner, ink: ink, on: i < s.lit.count ? s.lit[i] : 0, back: s.dim, in: &list)
    }
    light(touches, rings, columns: lattice, rows: lattice, pitch: s.size / Double(lattice), z: z, ink: ink, calm: s.calm, at: origin, in: &list)
  }

  /// The halftone: every light of a lattice as strong as the strongest that reaches it. `z`: how large a touch is, 1 on
  /// an iPhone's pads.
  static func light(_ touches: [PadTouch], _ rings: [PadRing], columns: Int, rows: Int, pitch: Double, z: Double, ink: Ink, calm: Bool,
                    at o: (x: Double, y: Double), in list: inout LightList) {
    guard !touches.isEmpty || !rings.isEmpty, columns > 0, rows > 0, pitch > 0 else { return }
    var v = [Double](repeating: 0, count: columns * rows)
    /// Every light within `reach` of a point, with how far it is.
    func near(_ x: Double, _ y: Double, _ reach: Double, _ f: (Double) -> Double) {
      let a = max(0, Int((x - reach) / pitch)), b = min(columns - 1, Int((x + reach) / pitch))
      let c = max(0, Int((y - reach) / pitch)), d = min(rows - 1, Int((y + reach) / pitch))
      guard a <= b, c <= d else { return }
      for j in c...d {
        let dy = (Double(j) + 0.5) * pitch - y
        for i in a...b {
          let dx = (Double(i) + 0.5) * pitch - x
          let e = f((dx * dx + dy * dy).squareRoot())
          if e > v[j * columns + i] { v[j * columns + i] = e }
        }
      }
    }
    for t in touches {
      let hit = max(0, 1 - t.age / 0.16)
      let reach = (27 + 36 * t.press + 10 * hit) * z, a = (0.72 + 0.5 * t.press + 0.4 * hit) * t.weight
      list.glow(o.x + t.x, o.y + t.y, reach * 2.6, ink.main, alpha: 0.5 * min(1, a))
      near(t.x, t.y, reach * 2.2) { a * exp(-0.8 * ($0 / reach) * ($0 / reach)) }
      for p in t.trail {
        let old = p.age / 0.5
        guard old < 1 else { continue }
        let r = (17 + 8 * (1 - old)) * z
        near(p.x, p.y, r * 2) { (1 - old) * 0.75 * exp(-($0 / r) * ($0 / r)) }
      }
    }
    for q in rings {
      let r: Double, a: Double
      if let age = q.age {
        let u = min(1, age / PadRing.life)
        r = calm ? 34 * z : (22 + 60 * u) * z
        a = 0.8 * (1 - u)
      } else {
        r = (25 + 8 * q.press) * z
        a = 0.95
      }
      guard a > 0.07 else { continue }
      near(q.x, q.y, r + 18 * z) { a * exp(-(($0 - r) / (9 * z)) * (($0 - r) / (9 * z))) }
    }
    let most = pitch * 0.545, warm = ink.high.mix(ink.hot, 0.35)
    for j in 0..<rows {
      for i in 0..<columns where v[j * columns + i] > 0.07 {
        let e = v[j * columns + i]
        list.dot(o.x + (Double(i) + 0.5) * pitch, o.y + (Double(j) + 0.5) * pitch, min(most, pitch * 0.56 * pow(min(1, e), 0.8)),
                 e > 0.78 ? ink.hot : e > 0.55 ? warm : e > 0.33 ? ink.high : ink.main)
      }
    }
  }

  /// The five touches, each as the light it leaves.
  enum Gesture: CaseIterable { case strike, press, glide, slide, lift }

  /// A small picture of one of them, in a square of `size` points.
  static func draw(_ g: Gesture, size: Double, at o: (x: Double, y: Double), ink: Ink, in list: inout LightList) {
    let n = 9, pitch = size / Double(n), c = size / 2, z = size / 132
    for i in 0..<(n * n) { list.dot(o.x + (Double(i % n) + 0.5) * pitch, o.y + (Double(i / n) + 0.5) * pitch, 0.7, ink.rest.mix(Ink.ground, 0.35)) }
    func tail(_ dx: Double, _ dy: Double) -> [PadTouch.Step] {
      (1..<6).map { (i: Int) -> PadTouch.Step in
        let k: Double = 1 - Double(i) / 3
        return PadTouch.Step(x: c + dx * k, y: c + dy * k, age: 0.08 * Double(i))
      }
    }
    var touches: [PadTouch] = [], rings: [PadRing] = []
    switch g {
    case .strike:
      touches = [PadTouch(x: c, y: c, press: 0, age: 1, weight: 0.8)]
      rings = [PadRing(x: c, y: c, age: nil, press: 3.2)]
    case .press: touches = [PadTouch(x: c, y: c, press: 1, age: 1)]
    case .glide: touches = [PadTouch(x: c + size * 0.28, y: c, press: 0, age: 1, trail: tail(size * 0.28, 0))]
    case .slide: touches = [PadTouch(x: c, y: c - size * 0.28, press: 0, age: 1, trail: tail(0, -size * 0.28))]
    case .lift: rings = [PadRing(x: c, y: c, age: nil, press: 2.6)]
    }
    light(touches, rings, columns: n, rows: n, pitch: pitch, z: z, ink: ink, calm: true, at: o, in: &list)
  }
}
