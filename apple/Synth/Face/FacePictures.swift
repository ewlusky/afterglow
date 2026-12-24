// The synth's face - its pictures: each shows what a part does to the sound, and is what a finger drags.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
// All are fields of dots. In the sound's colour: what is there. In white: how far the mover that is chosen takes it. Faint:
// where nothing is.

import Foundation
import SynthCore

/// A setting under a finger in a picture: which one, what moves it, and how many points take it through its whole range.
struct FaceGrip: Equatable {
  let param: Int
  let target: SynthTarget?
  let way: Double

  init(_ key: String, _ way: Double, by target: String? = nil) {
    param = FaceTable.at(key)
    self.target = target.map { FaceTable.targets[$0]! } ?? FaceTable.target[param]
    self.way = way
  }
}

/// The waves an LFO has, one turn from 0 to 1, and an oscillator's, as they look (the core makes them without steps).
enum FaceWave {
  static func value(_ shape: String, _ x: Double) -> Double {
    let u = x - x.rounded(.down)
    switch shape {
    case "Triangle": return 1 - 4 * abs((u + 0.25).truncatingRemainder(dividingBy: 1) - 0.5)
    case "Saw": return 2 * (u + 0.5).truncatingRemainder(dividingBy: 1) - 1
    case "Square": return u < 0.5 ? 1 : -1
    case "Steps": return [0.3, -0.7, 0.9, -0.2, 0.5, -1, 0.1, 0.8][((Int((x * 4).rounded(.down)) % 8) + 8) % 8]
    case "Drift": return 0.55 * sin(5.1 * x + 1) + 0.45 * sin(11.7 * x)
    default: return sin(2 * Double.pi * u)
    }
  }

  static let points = 128
  /// An oscillator's: what the core says it is. Width and morph in percent.
  static func turn(_ shape: Double, width: Double, morph: Double) -> [Float] {
    var all = [Float](repeating: 0, count: points)
    synth_picture_wave(Int32(shape), width, morph, Int32(points), &all)
    return all
  }
  /// One of the person's own.
  static func turn(_ table: SynthTable, morph: Double) -> [Float] {
    var all = [Float](repeating: 0, count: points)
    synth_table_picture(table.raw, morph, Int32(points), &all)
    return all
  }
}

/// What the effects do to a sound, as the core says it.
enum FaceTone {
  /// Tones from 20 Hz to 20 kHz, each as far from the next (FaceFilter.hertz).
  static let tones = 128
  static func at(_ u: Double) -> Int { Int((bounded(u) * Double(tones - 1)).rounded()) }

  /// A sine as the drive leaves it.
  static func driven(_ kind: Double, _ amount: Double, highCut: Double) -> [Float] {
    var all = [Float](repeating: 0, count: FaceWave.points)
    synth_picture_drive(Int32(kind), amount, highCut, Int32(FaceWave.points), &all)
    return all
  }
  /// In decibels.
  static func equalized(_ edit: FaceEdit, middle: Double) -> [Float] {
    var all = [Float](repeating: 0, count: tones)
    synth_picture_eq(edit["eq.low"], edit["eq.low_at"], edit["eq.mid"], middle, edit["eq.mid_width"], edit["eq.high"], edit["eq.high_at"], Int32(tones), &all)
    return all
  }
  static func phased(_ edit: FaceEdit, mix: Double, at: Double) -> [Float] {
    var all = [Float](repeating: 0, count: tones)
    synth_picture_phaser(mix, at, Int32(edit["phaser.notches"]), edit["phaser.feedback"], Int32(tones), &all)
    return all
  }
}

/// What the filter lets through, in decibels: the simple curves that its kinds are named after.
enum FaceFilter {
  static func sharpness(_ resonance: Double) -> Double { 0.7 + 14 * pow(bounded(resonance / 100), 2.2) }

  static func response(_ type: String, _ f: Double, cutoff: Double, _ q: Double) -> Double {
    let x = f / cutoff, a = 1 - x * x, d = sqrt(a * a + (x / q) * (x / q))
    func db(_ v: Double) -> Double { 20 * log10(v + 1e-6) }
    switch type {
    case "Low 12": return db(1 / d)
    case "Low 24": return db(1 / d) + db(1 / sqrt(a * a + (x / 0.7) * (x / 0.7)))
    case "High": return db(x * x / d)
    case "Band": return db(x / min(q, 2) / d * (q > 2 ? sqrt(q / 2) : 1))
    case "Notch": return db(abs(a) / d)
    default: return 0
    }
  }
  /// Across: 20 Hz to 20 kHz. Down: +26 dB to -48 dB.
  static func hertz(_ u: Double) -> Double { 20 * pow(1000, u) }
  static func across(_ f: Double) -> Double { log(f / 20) / log(1000) }
  static func down(_ db: Double) -> Double { bounded((26 - db) / 74) }
}

struct FaceArt {
  let edit: FaceEdit
  let ink: FaceInk
  /// The one that is chosen: what it does is white.
  let mover: FaceMover?
  /// Something sounds: what is there glows.
  let lit: Bool

  private var k: Ink { ink.ink }

  func depth(_ t: SynthTarget?) -> Double {
    guard let m = mover, let t = t else { return 0 }
    return edit.depth(m.source, t)
  }
  private func depth(_ key: String) -> Double { depth(FaceTable.targets[key]) }

  /// Light, more of it nearer the edge of what is there.
  func glow(_ t: Double) -> RGB { lit ? k.main.mix(k.high, t) : k.rest.mix(k.main, mover == nil ? t : t * 0.4) }

  // MARK: which setting a finger holds

  /// What a finger that goes along a wave turns.
  private static func along(_ shape: String) -> String {
    switch shape {
    case "Pulse", "Triangle": return "width"
    case "Sine", "Saw": return "fine"
    default: return "morph"
    }
  }

  func grips(_ p: FacePicture, at x: Double, w: Double, h: Double) -> (x: FaceGrip?, y: FaceGrip?) {
    let g = p.group
    switch p {
    case .osc1, .osc2:
      let along = FaceArt.along(edit.choice(g + ".shape"))
      return (along == "fine" ? FaceGrip(g + ".fine", 260, by: g + ".pitch") : FaceGrip("\(g).\(along)", 200), FaceGrip(g + ".level", 110))
    case .copies1, .copies2: return (FaceGrip(g + ".spread", 220), FaceGrip(g + ".unison", 100))
    case .filter1: return (FaceGrip("filter1.cutoff", 235), FaceGrip("filter1.resonance", 170))
    case .amp, .env2:
      let e = envelope(g, w)
      if x < (e.attack + e.decay) / 2 { return (FaceGrip(g + ".attack", w * 0.3), nil) }
      if x < (e.decay + e.held) / 2 + w * 0.05 { return (FaceGrip(g + ".decay", w * 0.3), FaceGrip(g + ".sustain", h * 0.8)) }
      return (FaceGrip(g + ".release", w * 0.3), nil)
    case .drive: return (FaceGrip("drive.high_cut", 200), FaceGrip("drive.amount", 110))
    case .eq:
      // (the nearest of its three; the middle is the one that a mover can move)
      let near = mover != nil ? "mid" : ["low", "mid", "high"].min { abs(node($0, w, h).x - x) < abs(node($1, w, h).x - x) }!, p = FaceTable.params[FaceTable.at("eq.\(near)_at")]
      return (FaceGrip("eq.\(near)_at", w * log(Double(p.range.upperBound / p.range.lowerBound)) / log(1000)), FaceGrip("eq." + near, h * 36 / FaceArt.lifts))
    case .phaser: return (FaceGrip("phaser.at", w * log(50) / log(1000)), FaceGrip("phaser.feedback", 160))
    case .comp: return (FaceGrip("comp.threshold", w * 48 / 60), FaceGrip("comp.ratio", 110))
    case .chorus: return (FaceGrip("chorus.rate", 200), FaceGrip("chorus.detune", 90))
    // (echoes further apart lie further right; the list of notes runs from long to short)
    case .delay: return (edit.choice("delay.note") == "Free" ? FaceGrip("delay.time", 200) : FaceGrip("delay.note", -260), FaceGrip("delay.feedback", 90))
    case .reverb: return (FaceGrip("reverb.size", 200), FaceGrip("reverb.decay", 90))
    }
  }

  func draw(_ p: FacePicture, _ pen: inout FacePen) {
    switch p {
    case .osc1, .osc2: wave(p.rawValue, &pen)
    case .copies1, .copies2: copies(p.group, &pen)
    case .filter1: filter(&pen)
    case .amp, .env2: curve(p.rawValue, &pen)
    case .drive: drive(&pen)
    case .eq: equalizer(&pen)
    case .phaser: phaser(&pen)
    case .comp: compressor(&pen)
    case .chorus: chorus(&pen)
    case .delay: delay(&pen)
    case .reverb: reverb(&pen)
    }
  }

  // MARK: a wave

  private func wave(_ o: String, _ pen: inout FacePen) {
    let shape = edit[o + ".shape"], width = edit[o + ".width"], morph = edit[o + ".morph"], loud = FaceEdit.share(edit[o + ".level"])
    let loud2 = bounded(loud + depth(o + ".level") / 100)
    // (two turns; of those that have a way through them, which are full of teeth, one)
    let turns: Double = FaceArt.along(edit.choice(o + ".shape")) == "morph" ? 1 : 2
    let own = FaceTable.owns(edit.values, FaceTable.oscillator(o)) ? edit.waves[FaceTable.oscillator(o)]?.table() : nil
    func turn(_ width: Double, _ morph: Double) -> [Float] { own.map { FaceWave.turn($0, morph: morph) } ?? FaceWave.turn(shape, width: width, morph: morph) }
    let one = turn(width, morph), two = turn(bounded(width + depth(o + ".width"), 5, 95), bounded(morph + depth(o + ".morph"), 0, 100))
    func inside(_ z: Double, _ here: Double, _ amp: Double) -> Bool { (z < 0) == (here < 0) && abs(here) <= abs(z) * amp * 0.94 + 0.02 }
    pen.field(6.6) { pen, u, v, x, y, r in
      let here = 1 - 2 * v, t = Int(u * turns * Double(FaceWave.points)) % FaceWave.points
      let was = inside(Double(one[t]), here, loud), now = inside(Double(two[t]), here, loud2)
      let c: RGB = was && now ? glow(abs(here)) : now ? .white : was ? k.rest.mix(k.panel, 0.4) : ink.faint
      pen.dot(x, y, was || now ? r * (0.38 + 0.6 * abs(here)) : 1, c)
    }
  }

  /// Its copies: a dot for each, further right or left as they stand, further up or down as they are out of tune.
  private func copies(_ o: String, _ pen: inout FacePen) {
    let many = Int(edit[o + ".unison"]), spread = edit[o + ".spread"], apart = edit[o + ".apart"], d = depth(o + ".spread"), moves = d != 0 && many > 1
    pen.fill(corner: 12, k.button)
    let x = pen.w / 2, y = (pen.h - 18) / 2 + 2, wide = pen.w / 2 - 7, high = (pen.h - 18) / 2 - 3
    func dots(_ spread: Double, _ r: Double, _ c: RGB) {
      var at = [Float](repeating: 0, count: 16)
      synth_picture_copies(Int32(many), spread, apart, &at)
      for i in 0..<many {
        // (a few cents are much to an ear: the height is the root)
        let off = Double(at[2 * i + 1]) / 100
        pen.dot(x + Double(at[2 * i]) * wide, y - (off < 0 ? -1 : 1) * abs(off).squareRoot() * high, r, c)
      }
    }
    dots(spread, many == 1 ? 3.2 : 2.6, moves ? k.main : many == 1 ? k.main : k.high)
    if moves { dots(bounded(spread + d, 0, 100), 2.6, .white) }
    pen.write("×\(many)", 13, .semibold, Ink.cream, .middle, in: FaceBox(pen.box.x, pen.box.bottom - 19, pen.w, 16))
  }

  // MARK: the filter

  private func filter(_ pen: inout FacePen) {
    let type = edit.choice("filter1.type"), cutoff = edit["filter1.cutoff"], resonance = edit["filter1.resonance"]
    let d = depth("filter1.cutoff"), dr = depth("filter1.resonance"), moves = d != 0 || dr != 0
    let q = FaceFilter.sharpness(resonance), q2 = FaceFilter.sharpness(resonance + dr), cutoff2 = bounded(cutoff * exp2(d), 10, 22_000)
    // (one height for each column of dots)
    func edge(_ u: Double, _ c: Double, _ q: Double) -> Double { FaceFilter.down(FaceFilter.response(type, FaceFilter.hertz(u), cutoff: c, q)) }
    var column = -1.0, top = 0.0, top2 = 0.0
    pen.field(8.6) { pen, u, v, x, y, r in
      if u != column {
        column = u
        top = edge(u, cutoff, q)
        top2 = moves ? edge(u, cutoff2, q2) : top
      }
      let was = v >= top, now = v >= top2
      func near(_ t: Double) -> Double { 1 - bounded((v - t) * 2.2) }
      if was && now {
        pen.dot(x, y, r * (0.3 + 0.66 * near(top)), glow(near(top)))
      } else if now {
        pen.dot(x, y, r * (0.34 + 0.62 * near(top2)), .white)
      } else {
        pen.dot(x, y, was ? r * 0.4 : 1, was ? k.rest.mix(k.panel, 0.35) : ink.faint)
      }
    }
    guard type != "Off" else { return }
    let (w, h) = (pen.w, pen.h)
    func spot(_ c: Double, _ q: Double) -> (Double, Double) {
      let y = FaceFilter.down(FaceFilter.response(type == "Notch" ? "High" : type, c, cutoff: c, q))
      return (bounded(FaceFilter.across(c), 0.03, 0.97) * w, bounded(y, 0.07, 0.93) * h)
    }
    let a = spot(cutoff, q)
    pen.ring(a.0, a.1, 11, Ink.cream, line: moves ? 2 : 3.5)
    pen.dot(a.0, a.1, 4, Ink.cream)
    if moves {
      let b = spot(cutoff2, q2)
      pen.ring(b.0, b.1, 13, .white, line: 3.5)
      pen.dot(b.0, b.1, 5, .white)
    } else if mover == nil {                         // (as far as all that moves it can open it)
      let up = edit.all(to: FaceTable.targets["filter1.cutoff"]!).reduce(0) { $0 + max(0, Double($1.depth)) }
      if up > 0 {
        let b = spot(bounded(cutoff * exp2(up), 10, 22_000), q)
        pen.ring(b.0, b.1, 6, .white, line: 1.6)
      }
    }
  }

  // MARK: a curve that runs once for each note

  /// Where it turns, in points: the top, where it settles, where the key is let go, the end.
  private func envelope(_ e: String, _ w: Double) -> (attack: Double, decay: Double, held: Double, end: Double) {
    func knob(_ n: String) -> Double { edit.knob(FaceTable.at("\(e).\(n)")) }
    let a = 0.02 + 0.3 * knob("attack"), d = a + 0.03 + 0.3 * knob("decay"), s = d + 0.1, r = s + 0.03 + 0.3 * knob("release")
    return (a * w, d * w, s * w, r * w)
  }

  private func curve(_ e: String, _ pen: inout FacePen) {
    let (w, h) = (pen.w, pen.h), at = envelope(e, w), hold = edit[e + ".sustain"] / 100, room = 0.9
    func fall(_ x: Double, _ a: Double, _ b: Double) -> Double { pow(1 - (x - a) / (b - a), 2.4) }
    func height(_ x: Double) -> Double {
      if x < at.attack { return x / at.attack }
      if x < at.decay { return hold + (1 - hold) * fall(x, at.attack, at.decay) }
      return x < at.held ? hold : x < at.end ? hold * fall(x, at.held, at.end) : 0
    }
    pen.field(8.2) { pen, _, v, x, y, r in
      let z = height(x), here = (1 - v) / room, t = here / max(0.2, z)
      pen.dot(x, y, here <= z ? r * (0.34 + 0.6 * t) : 1, here <= z ? glow(t) : ink.faint)
    }
    for (x, z) in [(at.attack, 1.0), (at.decay, hold), (at.end, 0.0)] {
      let px = bounded(x, 12, w - 12), py = bounded(h * (1 - z * room), 12, max(12, h - 12))
      pen.ring(px, py, 9, Ink.cream)
      pen.dot(px, py, 3, Ink.cream)
    }
  }

  // MARK: the effects

  /// How much of one there is, 0 to 1, and how much there would be.
  private func share(_ key: String) -> (now: Double, then: Double) {
    let v = edit[key] / 100
    return (v, bounded(v + depth(key) / 100))
  }

  /// One turn after the other of a sine, as it comes out.
  private func drive(_ pen: inout FacePen) {
    let mix = share("drive.mix"), kind = edit["drive.kind"], amount = edit["drive.amount"], cut = edit["drive.high_cut"], more = depth("drive.amount")
    let one = FaceTone.driven(kind, amount, highCut: cut), two = more == 0 ? one : FaceTone.driven(kind, bounded(amount + more, 0, 36), highCut: cut)
    func inside(_ z: Double, _ here: Double) -> Bool { (z < 0) == (here < 0) && abs(here) <= abs(z) * 0.9 + 0.02 }
    pen.field(6.6) { pen, u, v, x, y, r in
      let here = 1 - 2 * v, t = Int(u * 2 * Double(FaceWave.points)) % FaceWave.points, was = inside(Double(one[t]), here), now = inside(Double(two[t]), here)
      let there: RGB = mix.now != mix.then ? .white : mix.now > 0 ? k.rest.mix(glow(abs(here)), 0.3 + 0.7 * mix.now) : ink.off
      pen.dot(x, y, was || now ? r * (0.38 + 0.6 * abs(here)) : 1, was && now ? there : now ? .white : was ? k.rest.mix(k.panel, 0.4) : ink.faint)
    }
  }

  /// From top to bottom: so many decibels.
  private static let lifts = 44.0
  /// Where one of the equalizer's three stands.
  private func node(_ n: String, _ w: Double, _ h: Double, by octaves: Double = 0) -> (x: Double, y: Double) {
    (bounded(FaceFilter.across(edit["eq.\(n)_at"] * exp2(octaves)), 0.03, 0.97) * w, h * (0.5 - edit["eq." + n] / FaceArt.lifts))
  }
  private func equalizer(_ pen: inout FacePen) {
    let d = depth("eq.mid_at"), middle = edit["eq.mid_at"], there = edit.heard("eq"), (w, h) = (pen.w, pen.h)
    let one = FaceTone.equalized(edit, middle: middle), two = d == 0 ? one : FaceTone.equalized(edit, middle: bounded(middle * exp2(d), 20, 20_000))
    // (between the middle and the curve: what it adds and what it takes)
    pen.field(8) { pen, u, v, x, y, r in
      let z = (0.5 - v) * FaceArt.lifts, a = Double(one[FaceTone.at(u)]), here = z * a > 0 && abs(z) < abs(a)
      pen.dot(x, y, here ? r * (0.3 + 0.4 * z / a) : 1, here ? (there ? k.rest.mix(glow(z / a), 0.6) : ink.off) : ink.faint)
    }
    func line(_ all: [Float], _ c: RGB, _ pen: inout FacePen) {
      for i in 0..<Int(w / 5.2) {
        let x = (Double(i) + 0.5) * 5.2
        pen.dot(x, h * (0.5 - Double(all[FaceTone.at(x / w)]) / FaceArt.lifts), 2.3, c)
      }
    }
    line(one, !there ? k.rest : d != 0 ? k.main : glow(0.9), &pen)
    if d != 0 { line(two, .white, &pen) }
    for n in ["low", "mid", "high"] {
      let (x, y) = node(n, w, h), at = bounded(y, 12, max(12, h - 12))
      pen.ring(x, at, 9, Ink.cream, line: d != 0 && n == "mid" ? 2 : 3)
      pen.dot(x, at, 3, Ink.cream)
    }
    if d != 0 {
      let (x, y) = node("mid", w, h, by: d), at = bounded(y, 13, max(13, h - 13))
      pen.ring(x, at, 11, .white, line: 3.5)
      pen.dot(x, at, 4, .white)
    }
  }

  /// What it lets through in the middle of its way, and how far that goes.
  private func phaser(_ pen: inout FacePen) {
    let mix = share("phaser.mix"), d = depth("phaser.at"), at = edit["phaser.at"], sweep = edit["phaser.sweep"], (w, h) = (pen.w, pen.h)
    let on = max(mix.now, mix.then) > 0, white = mix.now != mix.then
    let one = FaceTone.phased(edit, mix: on ? 100 * mix.then : 50, at: at), two = d == 0 ? one : FaceTone.phased(edit, mix: on ? 100 * mix.then : 50, at: bounded(at * exp2(d), 20, 20_000))
    func top(_ db: Float) -> Double { bounded((20 - Double(db)) / 52, 0.03, 0.97) }
    pen.field(7.6) { pen, u, v, x, y, r in
      let a = top(one[FaceTone.at(u)]), b = top(two[FaceTone.at(u)]), was = v >= a, now = v >= b
      func near(_ t: Double) -> Double { 1 - bounded((v - t) * 2.2) }
      let c: RGB = was && now ? (white ? .white : on ? k.rest.mix(glow(near(a)), 0.4 + 0.6 * bounded(2 * mix.now)) : ink.off) : now ? .white : was ? k.rest.mix(k.panel, 0.35) : ink.faint
      pen.dot(x, y, was || now ? r * (0.3 + 0.66 * near(now ? b : a)) : 1, c)
    }
    func spot(_ f: Double) -> Double { bounded(FaceFilter.across(f), 0.03, 0.97) * w }
    let y = max(12, 0.14 * h)
    for x in stride(from: spot(at * exp2(-sweep / 2)), through: spot(at * exp2(sweep / 2)), by: 6) { pen.dot(x, y, 1.5, Ink.cream) }
    pen.ring(spot(at), y, 9, Ink.cream, line: d != 0 ? 2 : 3)
    pen.dot(spot(at), y, 3, Ink.cream)
    if d != 0 {
      pen.ring(spot(at * exp2(d)), y, 11, .white, line: 3.5)
      pen.dot(spot(at * exp2(d)), y, 4, .white)
    }
  }

  /// Across: how loud the sound comes, from -60 dB to 0. Up: how loud it goes. What is held down is gone, what is lifted is
  /// bright.
  private func compressor(_ pen: inout FacePen) {
    let mix = edit["comp.mix"] / 100, threshold = edit["comp.threshold"], ratio = edit["comp.ratio"], (w, h) = (pen.w, pen.h), much = mix > 0 ? mix : 1
    func out(_ level: Double) -> Double { 20 * log10(much * pow(10, synth_picture_comp(level, threshold, ratio) / 20) + (1 - much) * pow(10, level / 20)) }
    var column = -1.0, comes = 0.0, goes = 0.0
    pen.field(8) { pen, u, v, x, y, r in
      if u != column { (column, comes, goes) = (u, 60 * (u - 1), out(60 * (u - 1))) }
      let z = -60 * v, t = 1 - bounded((goes - z) / 22)
      if z <= goes {
        let lifted = z > comes
        pen.dot(x, y, r * (lifted ? 0.9 : 0.3 + 0.5 * t), mix == 0 ? ink.off : lifted ? glow(1) : glow(0.55 * t))
      } else {
        pen.dot(x, y, z <= comes ? r * 0.4 : 1, z <= comes ? k.rest.mix(k.panel, 0.35) : ink.faint)
      }
    }
    let (x, y) = (bounded((threshold + 60) / 60 * w, 12, w - 12), bounded(-out(threshold) / 60 * h, 12, max(12, h - 12)))
    pen.ring(x, y, 9, Ink.cream)
    pen.dot(x, y, 3, Ink.cream)
  }

  private func chorus(_ pen: inout FacePen) {
    let mix = share("chorus.mix"), copies = Int(edit["chorus.voices"]), (w, h) = (pen.w, pen.h)
    let swing = min(h / 2 - 4, 5 + edit["chorus.detune"] * 0.7), turns = 1.2 + edit.knob(FaceTable.at("chorus.rate")) * 5
    let c: RGB = mix.then != mix.now ? .white : mix.now > 0 ? k.rest.mix(k.high, 0.75 * mix.now) : ink.off
    for i in 0..<Int(w / 5.4) {
      let x = (Double(i) + 0.5) * 5.4
      for j in 0..<copies {
        let y = sin(x / w * turns * 2 * Double.pi + Double(j) * Double.pi / Double(copies)) * swing
        for side in [1.0, -1.0] { pen.dot(x, h / 2 + side * y, 1 + 1.5 * max(mix.now, mix.then), c) }
      }
      pen.dot(x, h / 2, 2.2, glow(0.6))
    }
  }

  /// How far apart the echoes are, in seconds.
  var echo: Double {
    guard let beats = FaceTable.beats(edit.choice("delay.note")) else { return edit["delay.time"] }
    return 60 / max(10, edit.synth.tempo) * beats
  }

  private func delay(_ pen: inout FacePen) {
    let mix = share("delay.mix"), again = share("delay.feedback"), apart = echo, zigzag = edit.choice("delay.way") == "Ping-pong", (w, h) = (pen.w, pen.h)
    func bar(_ pen: inout FacePen, _ x: Double, _ height: Double, _ c: RGB, _ side: Int) {
      let n = Int((height * h / 2 / 6.4).rounded())
      for j in 0...max(0, n) {
        let r = 2.6 - 1.2 * Double(j) / Double(n + 1), y = Double(j) * 6.4
        if side >= 0 { pen.dot(x, h / 2 - y, r, c) }
        if side <= 0 { pen.dot(x, h / 2 + y, r, c) }
      }
    }
    for i in 0..<Int(w / 6.4) { pen.dot(4 + Double(i) * 6.4, h / 2, 1, ink.faint) }
    bar(&pen, 8, 0.92, glow(0.8), 0)
    var a = mix.now > 0 ? 0.3 + 0.6 * mix.now : 0, b = mix.then > 0 ? 0.3 + 0.6 * mix.then : 0
    let white = mix.now != mix.then || again.now != again.then
    for n in 1..<40 {
      let x = 8 + (w - 16) * Double(n) * apart / 1.9, side = zigzag ? (n % 2 == 1 ? 1 : -1) : 0
      if x > w - 4 { break }
      if white, b > 0.03 {
        bar(&pen, x, b, .white, side)
      } else if a > 0.03 {
        bar(&pen, x, a, k.rest.mix(k.high, a), side)
      } else if mix.now == 0 {
        bar(&pen, x, 0.5 * pow(again.now, Double(n - 1)), ink.off, side)
      }
      a *= again.now
      b *= again.then
    }
  }

  private func reverb(_ pen: inout FacePen) {
    let mix = share("reverb.mix"), rings = edit["reverb.decay"], size = edit.knob(FaceTable.at("reverb.size"))
    var seed: UInt64 = 7                             // (the same grains every time)
    pen.field(7) { pen, u, v, x, y, r in
      seed = seed * 16807 % 2_147_483_647
      let grain = Double(seed) / 2_147_483_647
      if u < 0.03 {
        pen.dot(x, y, r * 0.8, glow(0.8))
        return
      }
      let t = max(0, u - 0.04 - 0.1 * size) * 5, live = pow(10, -3 * t / rings)
      let open = abs(v - 0.5) * 2 < 0.2 + (u - 0.1 * size) * (2.6 - 1.4 * size)
      guard t > 0, open, live > 0.015 + 0.12 * grain else {
        pen.dot(x, y, 1, ink.faint)
        return
      }
      let c: RGB = mix.now != mix.then ? .white : mix.now > 0 ? k.rest.mix(k.high, sqrt(mix.now) * live) : ink.off
      pen.dot(x, y, r * (0.25 + 0.7 * pow(live, 0.6) * (0.6 + 0.4 * grain)) * (0.7 + 0.3 * max(mix.now, mix.then)), c)
    }
  }

  // MARK: a line of dots, for any setting that is a number

  /// `to`: what a mover would move here; `plain`: this is a mover's own setting, no mover's business.
  /// What a finger has hold of on a setting's line. (On a line of notes "Free" is no stop.)
  static func grip(_ i: Int, w: Double) -> FaceGrip {
    let p = FaceTable.params[i], all = Double(p.choices.count - 1)
    return FaceGrip(p.key, (w - 16) * (p.kind == .choice ? all / (all - 1) : 1))
  }

  /// A line of notes: a dot for each.
  private func notes(_ i: Int, _ pen: inout FacePen) {
    let n = FaceTable.params[i].choices.count - 1, now = Int(edit.values[i]) - 1, y = pen.h / 2, w = pen.w - 16
    for j in 0..<n { pen.dot(8 + w * Double(j) / Double(n - 1), y, 1.2 + 2.4 * Double(j) / Double(n - 1), j <= now ? ink.ink.main : ink.off) }
    pen.dot(8 + w * Double(max(0, now)) / Double(n - 1), y, 7, Ink.cream)
  }

  func line(_ i: Int, _ to: SynthTarget?, plain: Bool, _ pen: inout FacePen) {
    if FaceTable.params[i].kind == .choice { return notes(i, &pen) }
    let choosing = mover != nil && !plain, d = plain ? 0 : depth(to), now = edit.knob(i), then = to.map { d == 0 ? now : edit.knob(i, $0, by: d) } ?? now
    let n = max(8, Int((pen.w / 13).rounded())), y = pen.h / 2, w = pen.w - 16
    // (what goes both ways is lit from the middle)
    let p = FaceTable.params[i], both = p.range.lowerBound == -p.range.upperBound
    for j in 0..<n {
      let u = Double(j) / Double(n - 1), white = d != 0 && u >= min(now, then) - 0.001 && u <= max(now, then) + 0.001
      let there = both ? u >= min(now, 0.5) && u <= max(now, 0.5) && now != 0.5 : u <= now
      pen.dot(8 + w * u, y, both ? 1.4 + 5.6 * abs(u - 0.5) : 1.2 + 3.2 * u, white ? .white : there ? (choosing ? k.rest : k.main) : ink.off)
    }
    pen.dot(8 + w * now, y, d == 0 ? 7 : 5, Ink.cream)
    if d != 0 {
      pen.dot(8 + w * then, y, 7, .white)
    } else if !choosing, let to = to {
      let all = edit.all(to: to).reduce(0) { $0 + Double($1.depth) }
      if all != 0 { pen.ring(8 + w * edit.knob(i, to, by: all), y, 4.5, .white, line: 1.6) }
    }
  }

  /// A line for what only a mover can move: it stands in the middle, and goes both ways from there.
  func line(_ to: SynthTarget, _ pen: inout FacePen) {
    let d = depth(to), then = 0.5 + 0.5 * Double(to.knob(Float(d)))
    let n = max(9, Int((pen.w / 13).rounded())) | 1, y = pen.h / 2, w = pen.w - 16
    for j in 0..<n {
      let u = Double(j) / Double(n - 1), white = d != 0 && u >= min(then, 0.5) && u <= max(then, 0.5)
      pen.dot(8 + w * u, y, 1.4 + 5.6 * abs(u - 0.5), white ? .white : ink.off)
    }
    pen.dot(8 + w / 2, y, mover == nil ? 5 : 4, mover == nil ? k.rest : Ink.cream)
    if d != 0 { pen.dot(8 + w * then, y, 7, .white) }
    guard mover == nil else { return }
    let all = edit.all(to: to).reduce(0) { $0 + $1.depth }
    if all != 0 { pen.ring(8 + w * (0.5 + 0.5 * Double(to.knob(all))), y, 4.5, .white, line: 1.6) }
  }

  // MARK: a choice as a small picture

  /// The kinds that have one; the others are words.
  static func icon(_ choice: String) -> [(Double, Double)]? { icons[choice] }

  /// Corners of a line in a square of 32, as drawn on the page: from there dots along it.
  private static let icons: [String: [(Double, Double)]] = {
    func sampled(_ f: (Double) -> Double, _ a: Double = 4, _ b: Double = 28) -> [(Double, Double)] { stride(from: a, through: b, by: 1).map { ($0, f($0)) } }
    return [
      "Sine": sampled { 16 - 7.5 * sin(($0 - 4) / 24 * 2 * Double.pi) },
      "Triangle": [(4, 16), (10, 8), (22, 24), (28, 16)],
      "Saw": [(4, 22), (16, 9), (16, 22), (28, 9)],
      "Pulse": [(4, 22), (4, 10), (12, 10), (12, 22), (19, 22), (19, 10), (27, 10)],
      "Square": [(4, 22), (4, 10), (16, 10), (16, 22), (28, 22), (28, 10)],
      "Sync": [(4, 22), (11, 9), (11, 22), (16, 13), (16, 22), (23, 9), (23, 22), (28, 13)],
      "Fold": sampled { 16 - 8 * sin(4.4 * sin(($0 - 4) / 24 * 2 * Double.pi)) },
      "Glass": sampled { 16 - 6 * sin(($0 - 4) / 24 * 2 * Double.pi) - 3 * sin(($0 - 4) / 24 * 10 * Double.pi) },
      "Organ": [(7, 14), (7, 24)],
      "Own": [(16, 4), (16, 28)],
      "Voice": stride(from: 0.0, through: 1, by: 1 / 24).map { (16 + 11 * cos(2 * Double.pi * $0), 16 + (sin(2 * Double.pi * $0) > 0 ? 7 : 5) * sin(2 * Double.pi * $0)) },
      "Steps": [(4, 20), (10, 20), (10, 11), (16, 11), (16, 16), (22, 16), (22, 8), (28, 8)],
      "Drift": sampled { 16 - 5 * sin(($0 - 4) / 3.4) - 3 * sin(($0 - 4) / 1.9 + 1) },
      "Off": [(4, 16), (28, 16)],
      "Low 24": sampled { $0 < 16 ? 11 : 11 + 13 * pow(($0 - 16) / 7, 1.5) }.filter { $0.0 <= 23 },
      "Low 12": sampled { $0 < 13 ? 11 : 11 + 13 * pow(($0 - 13) / 15, 1.5) },
      "Band": sampled { 23 - 13 * exp(-pow(($0 - 16) / 5.5, 2)) },
      "High": sampled { $0 > 16 ? 11 : 11 + 13 * pow((16 - $0) / 7, 1.5) }.filter { $0.0 >= 9 },
      "Notch": sampled { 11 + 13 * exp(-pow(($0 - 16) / 3, 2)) },
      "Straight": [(7, 9), (7, 22)],
      "Ping-pong": [(7, 6), (7, 16)],
      // the drive's kinds: a sine as each leaves it
      "Soft": sampled { 16 - 7.5 * tanh(2.4 * sin(($0 - 4) / 24 * 2 * Double.pi)) },
      "Tube": sampled { let z = sin(($0 - 4) / 24 * 2 * Double.pi); return z > 0 ? 16 - 5 * tanh(4 * z) : 16 - 10 * z },
      "Hard": sampled { 16 - 7.5 * max(-1, min(1, 2.6 * sin(($0 - 4) / 24 * 2 * Double.pi))) },
      // the effects
      "drive": [(3, 24), (11, 24), (21, 8), (29, 8)],
      "eq": sampled { 16 - 8 * exp(-pow(($0 - 10) / 4, 2)) + 8 * exp(-pow(($0 - 22) / 4, 2)) },
      "phaser": sampled { x in 9 + 15 * [8.0, 16, 24].reduce(0) { $0 + exp(-pow((x - $1) / 1.7, 2)) } },
      "comp": [(4, 25), (16, 13), (28, 9)]
    ]
  }()
  /// Those of more than one line: two waves side by side, a room that rings.
  private static let lines: [String: [[(Double, Double)]]] = [
    "chorus": [1.0, -1.0].map { way in stride(from: 4.0, through: 28, by: 1).map { ($0, 16 - way * 7 * sin(($0 - 4) / 24 * 2 * Double.pi)) } },
    "reverb": [6.0, 14, 22].map { r in stride(from: -0.85, through: 0.86, by: 0.17).map { (5 + r * cos($0), 16 + r * sin($0)) } }
  ]
  /// Strokes that are not one line: echoes that get smaller, on one side or from side to side, an organ's pipes, a recording.
  private static let bars: [String: [(Double, Double, Double)]] = [
    "Straight": [(7, 9, 23), (14, 13, 23), (21, 16, 23), (28, 19, 23)], "delay": [(6, 7, 24), (13, 12, 24), (20, 16, 24), (27, 20, 24)], "Ping-pong": [(7, 6, 16), (14, 16, 24), (21, 10, 16), (28, 16, 20)],
    "Organ": [(6, 15, 24), (11, 11, 24), (16, 7, 24), (21, 11, 24), (26, 15, 24)],
    "Own": [(4, 14.5, 17.5), (9, 10, 22), (14, 5.5, 26.5), (19, 11.5, 20.5), (24, 8.5, 23.5), (29, 14.5, 17.5)]
  ]

  static func draw(_ choice: String, _ c: RGB, _ pen: inout FacePen) {
    let k = 26.0 / 32, x0 = pen.w / 2 - 13, y0 = pen.h / 2 - 13
    if let bars = bars[choice] {
      for (x, a, b) in bars { for y in stride(from: a, through: b, by: 3) { pen.dot(x0 + x * k, y0 + y * k, 1.35, c) } }
      return
    }
    for line in lines[choice] ?? icons[choice].map({ [$0] }) ?? [] {
      // (dots as far apart along the line, whatever its corners are)
      var left = 0.0
      for (a, b) in zip(line, line.dropFirst()) {
        let long = hypot(b.0 - a.0, b.1 - a.1)
        var at = left
        while at <= long {
          pen.dot(x0 + (a.0 + (b.0 - a.0) * at / long) * k, y0 + (a.1 + (b.1 - a.1) * at / long) * k, 1.25, c)
          at += 2.6
        }
        left = at - long
      }
    }
  }
}
