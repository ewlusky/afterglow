// AFTERGLOW for the iPhone – "Learn": a phrase made for the sound in front, which a light shows on the pads. One hears it
// once, then follows the light, which waits at every note until it is played the way it asks for. A kit: a bar of a beat.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: which pads, when and how, and how it is drawn. It is tested on Linux too (KitTests/LookTests.swift).

import Foundation

struct Lesson: Equatable {
  enum Touch: Equatable {
    /// A note as it comes; one to lean into; one that is reached by gliding there; one to slide up on.
    case tap, press, glide, slide
  }
  struct Step: Equatable {
    /// The pad it lands on, and the one it ends on (another one: it glides there).
    var pad: Int
    var ends: Int
    var beats: Double
    var touch = Touch.tap
  }
  var side = 5
  var steps: [Step] = []
  var beats: Double { steps.reduce(0) { $0 + $1.beats } }

  // MARK: the phrases

  /// By the engine's categories (keys, pluck, bass, lead, pad, effect): steps of the scale from a home note, each with its beats and
  /// how it is played (p: lean in, g: glide there, s: slide up).
  private static let phrases: [[String]] = [
    ["0:1 2:.5 4:.5 7:1.5p 6:.5 4:.5 2:.5 4:2p", "4:.5 4:.5 5:1 4:.5 2:.5 0:1 1:1 2:2p", "0:.5 4:.5 7:1 5:.5 4:.5 2:1 1:1 0:2s"],
    ["0:.5 2:.5 4:.5 7:.5 4:.5 2:.5 5:.5 4:1.5p", "7:.5 4:.5 2:.5 4:.5 5:.5 2:.5 0:1.5s", "0:.5 4:.5 2:.5 5:.5 4:.5 7:.5 4:.5 0:1.5p"],
    ["0:1p 0:.5 4:.5 3:1 2:.5 0:1.5g", "0:.5 0:.5 2:1 4:.5 3:.5 0:2p", "0:1.5s 4:.5 5:1 4:.5 2:.5 0:2g"],
    ["4:.5 5:.5 7:1.5g 5:.5 4:.5 2:.5 4:2p", "7:1p 6:.5 4:.5 2:1g 4:.5 5:.5 4:2s", "0:.5 2:.5 4:1g 7:.5 5:1 4:.5 2:.5 0:2p"],
    ["0:2p 4:2p 2:2s 5:2p 4:3s", "2:2p 4:2s 7:3p 5:2p 4:3p", "4:2s 2:2p 0:2p 3:2g 2:3p"],
    ["0:2s 4:2p 7:3s 0:3p", "7:2p 4:2s 0:2p 2:3g", "0:2p 2:2g 4:2s 7:3p"],
  ]
  /// A kit's bar: the pads of a square of sixteen (ShowMe's), and the beats to the next one.
  private static let beats: [(pad: Int, beats: Double)] = [(0, 0.5), (6, 0.5), (2, 0.5), (6, 0.5), (0, 0.25), (0, 0.25), (6, 0.5), (2, 0.5), (10, 0.5)]

  /// Always the same one for the same name.
  static func pick(_ name: String, of n: Int) -> Int {
    Int(name.unicodeScalars.reduce(UInt32(5381)) { ($0 &* 33) ^ $1.value } % UInt32(max(1, n)))
  }

  /// The phrase of a sound on the pads as they are. `notes`: what each plays, from the bottom left (-1: nothing). nil: there is no
  /// room for one.
  static func of(_ name: String, category: Int, side: Int, notes: [Int], kit: Bool, home: (Int) -> Bool, scale: (Int) -> Bool) -> Lesson? {
    guard side > 0, notes.count >= side * side else { return nil }
    if kit {
      let steps = beats.filter { notes.indices.contains($0.pad) && notes[$0.pad] >= 0 }.map { Step(pad: $0.pad, ends: $0.pad, beats: $0.beats) }
      return steps.count > 3 ? Lesson(side: side, steps: steps) : nil
    }
    let all = Set(notes.filter { $0 >= 0 && scale($0) }).sorted()
    // (from the lowest home note that has the whole octave above it)
    let roots = all.indices.filter { home(all[$0]) }
    guard let from = roots.first(where: { $0 + 7 < all.count }) ?? roots.first, all.count - from > 4 else { return nil }
    let list = phrases[min(phrases.count - 1, max(0, category))], words = list[pick(name, of: list.count)]
    var lesson = Lesson(side: side), last = Double(side - 1) / 2, row = last
    func far(_ i: Int) -> Double { hypot(Double(i % side) - last, 1.2 * (Double(i / side) - row)) }
    for w in words.split(separator: " ") {
      let part = w.split(separator: ":"), how = part[1].last, touch: Touch = how == "p" ? .press : how == "g" ? .glide : how == "s" ? .slide : .tap
      let note = all[min(all.count - 1, from + (Int(part[0]) ?? 0))], long = Double(part[1].filter { $0.isNumber || $0 == "." }) ?? 1
      guard let pad = notes.indices.filter({ $0 < side * side && notes[$0] == note }).min(by: { far($0) < far($1) }) else { continue }
      var step = Step(pad: pad, ends: pad, beats: long, touch: touch)
      if touch == .glide {
        // (it lands beside the note, and glides in from there: a pad is a semitone)
        if pad % side > 1 { step.pad = pad - 2 } else { step.pad = pad + 2 }
        if pad % side < 2 && pad % side > side - 3 { (step.pad, step.touch) = (pad, .press) }
      }
      lesson.steps.append(step)
      (last, row) = (Double(pad % side), Double(pad / side))
    }
    return lesson.steps.count > 3 ? lesson : nil
  }

  // MARK: as it is heard first

  /// So many beats in: which step it is at, and the finger there, 0 ... 1 of the pads' square from the top left (nil: between two).
  func finger(_ beat: Double) -> (step: Int, at: (x: Double, y: Double), press: Double, down: Bool)? {
    var from = 0.0
    for (i, s) in steps.enumerated() {
      if beat < from + s.beats {
        let u = (beat - from) / s.beats, e = min(1, max(0, (u - 0.15) / 0.45)), go = e * e * (3 - 2 * e)
        let a = middle(s.pad), b = middle(s.ends)
        let y = a.y + (b.y - a.y) * go - (s.touch == .slide ? 0.8 * go / Double(side) : 0)
        // (it lifts a moment before the next one, so that each is struck)
        return (i, (a.x + (b.x - a.x) * go, y), s.touch == .press ? 0.3 + 0.65 * go : 0.45, (1 - u) * s.beats > 0.09)
      }
      from += s.beats
    }
    return nil
  }

  /// The middle of a pad, 0 ... 1 of the square, from the top left.
  func middle(_ i: Int) -> (x: Double, y: Double) {
    let n = Double(max(1, side))
    return ((Double(i % side) + 0.5) / n, (n - 0.5 - Double(i / side)) / n)
  }

  // MARK: as it is played

  /// What the person's hand does on the pad that is asked for. `right` and `up` in pads from where it landed, `held` in seconds.
  struct Hand: Equatable {
    var press = 0.0
    var right = 0.0
    var up = 0.0
    var held = 0.0
    /// It plays on an instrument that is connected: only that it sounds is known.
    var away = false
  }

  /// Whether that hand did what the step asks for. Who holds a note for long has done enough: it waits, but it does not insist.
  func played(_ i: Int, _ h: Hand) -> Bool {
    guard steps.indices.contains(i) else { return false }
    let s = steps[i], patience = h.away ? 0.5 : 2.2
    if h.held > patience { return true }
    if h.away { return s.touch == .tap }
    switch s.touch {
    case .tap: return true
    case .press: return h.press > 0.55 && h.held > 0.12
    case .glide: return abs(h.right - Double(s.ends % side - s.pad % side)) < 0.55
    case .slide: return h.up > 0.45
    }
  }

  /// What to do at a step, in words.
  static func says(_ t: Touch) -> String {
    switch t {
    case .tap: return "Follow the light. It waits for you."
    case .press: return "Hold this one, and lean in."
    case .glide: return "Land here, and glide along the line."
    case .slide: return "Hold this one, and slide up."
    }
  }
}

/// How far a person is with it.
struct Learning: Equatable {
  let lesson: Lesson
  /// It is heard first; then it is their turn.
  var listens = true
  var step = 0
  var done: Bool { step >= lesson.steps.count }
}

/// The light that shows the way: where it has been as a glowing line, the pad it waits at with rings round it, and the next ones
/// with a thinner line that leads there.
enum LessonLight {
  /// The most shapes it comes to.
  static let room = 700

  /// `size`: the pads' square, points, `at` its top left. `time`: seconds, for what breathes. `calm`: nothing does.
  static func draw(_ l: Learning, size: Double, at o: (x: Double, y: Double), time: Double, calm: Bool, in list: inout LightList) {
    let all = l.lesson.steps, n = all.count, cell = size / Double(max(1, l.lesson.side)), w = cell * 0.95
    guard n > 1 else { return }
    func place(_ pad: Int) -> NeonLine.Point { let m = l.lesson.middle(pad); return NeonLine.Point(o.x + m.x * size, o.y + m.y * size) }
    func colour(_ i: Double) -> RGB { NeonLine.colour(i / Double(n - 1)) }
    let now = min(l.step, n - 1), from = max(0, l.step - 3), to = min(n - 1, now + 2)
    // (from pad to pad, rounded: where the line has been, and where it goes)
    func way(_ i: Int, _ draw: (NeonLine.Point, NeonLine.Point, Double, Int) -> Void) {
      let a = place(all[i].ends), b = place(all[i + 1].pad), d = b - a, long = (d * d).sum().squareRoot()
      guard long > 1 else { return }
      let side = NeonLine.Point(-d.y, d.x) * (i % 2 == 0 ? 0.13 : -0.13), pieces = max(6, Int(long / 11))
      var last = a
      for k in 1...pieces {
        let u = Double(k) / Double(pieces), p = a + d * u + side * (4 * u * (1 - u))
        draw(last, p, Double(i) + u, k)
        last = p
      }
    }
    for i in from..<max(from, l.step) where i + 1 < n {
      let old = Double(l.step - i - 1), strong = 1 - 0.3 * old
      if all[i].touch == .glide {
        let a = place(all[i].pad), b = place(all[i].ends)
        list.string(a.x, a.y, b.x, b.y, line: 4.4, colour(Double(i)), alpha: strong)
        list.string(a.x, a.y, b.x, b.y, line: 1.6, colour(Double(i)).mix(.white, 0.85), alpha: strong)
      }
      way(i) { a, b, u, _ in list.glow(b.x, b.y, 17, colour(u), alpha: 0.2 * strong) }
      way(i) { a, b, u, _ in list.string(a.x, a.y, b.x, b.y, line: 4.4, colour(u), alpha: strong) }
      way(i) { a, b, u, _ in list.string(a.x, a.y, b.x, b.y, line: 1.6, colour(u).mix(.white, 0.85), alpha: strong) }
    }
    guard !l.done else { return }
    for i in now..<max(now, to) {
      way(i) { a, b, u, k in if k % 2 == 1 { list.string(a.x, a.y, b.x, b.y, line: 2.2, colour(u), alpha: i == now ? 0.75 : 0.4) } }
    }
    // the pads to come, the furthest first
    for i in stride(from: to, through: now, by: -1) {
      let p = place(all[i].pad), c = colour(Double(i)), off = i - now
      if off > 0 {
        frame(p, w, 2.4, c, alpha: off == 1 ? 0.7 : 0.38, in: &list)
        continue
      }
      let breath = calm ? 0.5 : 0.5 + 0.5 * sin(time * 3.4)
      list.glow(p.x, p.y, w * 0.95, c, alpha: 0.34)
      frame(p, w + 20 - 8 * breath, 1.4, c, alpha: 0.28, in: &list)
      frame(p, w + 9 - 4 * breath, 2, c, alpha: 0.55, in: &list)
      frame(p, w, 4.4, c, alpha: 1, in: &list)
      frame(p, w, 1.5, c.mix(.white, 0.85), alpha: 1, in: &list)
      hint(all[i], p, place(all[i].ends), cell, c, breath, in: &list)
    }
  }

  /// A pad's edge, as a line.
  private static func frame(_ m: NeonLine.Point, _ side: Double, _ line: Double, _ c: RGB, alpha: Double, in list: inout LightList) {
    let h = side / 2, r = h * 0.36
    var all: [NeonLine.Point] = []
    for q in 0..<4 {
      let x = q == 0 || q == 3 ? 1.0 : -1.0, y = q < 2 ? 1.0 : -1.0
      for k in 0...4 {
        let a = Double.pi / 2 * (Double(q) + Double(k) / 4)
        all.append(NeonLine.Point(m.x + x * (h - r) + r * cos(a), m.y + y * (h - r) + r * sin(a)))
      }
    }
    for i in all.indices {
      let a = all[i], b = all[(i + 1) % all.count]
      list.string(a.x, a.y, b.x, b.y, line: line, c, alpha: alpha)
    }
  }

  /// How the note is played: rings that go in, an arrow to where it ends, arrows up.
  private static func hint(_ s: Lesson.Step, _ p: NeonLine.Point, _ end: NeonLine.Point, _ cell: Double, _ c: RGB, _ breath: Double, in list: inout LightList) {
    func arrow(_ tip: NeonLine.Point, _ way: NeonLine.Point, _ alpha: Double) {
      let across = NeonLine.Point(-way.y, way.x), back = tip - way * 9
      for d in [-1.0, 1.0] {
        let e = back + across * (8 * d)
        list.string(tip.x, tip.y, e.x, e.y, line: 4, c.mix(.white, 0.5), alpha: alpha)
      }
    }
    switch s.touch {
    case .tap: list.dot(p.x, p.y, cell * 0.07, .white)
    case .press: for k in 0..<3 { list.ring(p.x, p.y, cell * (0.1 + 0.09 * Double(k)) * (1.12 - 0.24 * breath), line: 2.6, c.mix(.white, 0.7 - 0.25 * Double(k))) }
    case .glide:
      let d = end - p, long = max(1, (d * d).sum().squareRoot()), way = d / long
      list.string(p.x, p.y, end.x, end.y, line: 4, c.mix(.white, 0.5))
      arrow(end, way, 1)
      frame(end, cell * 0.95, 2.4, c, alpha: 0.8, in: &list)
    case .slide: for k in 0..<3 { arrow(NeonLine.Point(p.x, p.y - cell * (0.05 + 0.2 * Double(k)) + 8), NeonLine.Point(0, -1), 1 - 0.28 * Double(k)) }
    }
  }

  /// The phrase, small: each note as high as its pad and as long as it lasts, those that were played in colour.
  static func small(_ l: Learning, notes: [Int], width: Double, height: Double, ink: Ink, in list: inout LightList) {
    let all = l.lesson.steps, whole = l.lesson.beats, heights = all.map { notes.indices.contains($0.ends) ? notes[$0.ends] : 0 }
    guard let low = heights.min(), let high = heights.max(), whole > 0 else { return }
    var x = 2.5
    for (i, s) in all.enumerated() {
      let w = s.beats / whole * (width - 5), y = height - 4 - (height - 8) * Double(heights[i] - low) / Double(max(1, high - low))
      let c = i < l.step ? NeonLine.colour(Double(i) / Double(max(1, all.count - 1))) : i == l.step ? .white : ink.high.mix(ink.panel, 0.62)
      list.string(x, y, x + max(0.1, w - 7), y, line: 5, c)
      x += w
    }
  }
}
