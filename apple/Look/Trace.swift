// The look of both apps – Trace, the readout at the top: what a control does to the sound, as a line over 0 ... 1. The line from before
// stands behind the line of now, so what a finger changes is seen and not only read.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift). TraceViews.swift draws it.

import Foundation

/// One control and where it stands.
struct TraceReading: Equatable {
  var name: String
  var value: String
  var unit = ""
  /// Along its travel, 0 ... 1.
  var at: Double
  var plot = TracePlot.level
  /// One of so many that can be picked (0: it is turned, not picked), and which.
  var choices = 0
  var pick = 0

  init(name: String, value: String, unit: String = "", at: Double, plot: TracePlot? = nil, choices: Int = 0, pick: Int = 0) {
    (self.name, self.value, self.unit, self.choices, self.pick) = (name, value, unit, choices, pick)
    self.at = at >= 0 ? min(at, 1) : 0
    self.plot = plot ?? TracePlot.of(name)
  }

  /// A value that has its unit in it ("1.8 kHz").
  init(name: String, said: String, at: Double, plot: TracePlot? = nil, choices: Int = 0, pick: Int = 0) {
    let parts = said.split(separator: " ", maxSplits: 1).map(String.init), two = parts.count == 2 && TraceReading.units.contains(parts[1])
    self.init(name: name, value: two ? parts[0] : said, unit: two ? parts[1] : "", at: at, plot: plot, choices: choices, pick: pick)
  }
  private static let units: Set<String> = ["Hz", "kHz", "ms", "s", "dB", "%", "bpm"]

  static func percent(_ name: String, _ v: Double, _ plot: TracePlot? = nil) -> TraceReading { TraceReading(name: name, value: "\(Int((v * 100).rounded()))", unit: "%", at: v, plot: plot) }
  static func flag(_ name: String, _ on: Bool) -> TraceReading { TraceReading(name: name, value: on ? "On" : "Off", at: on ? 1 : 0, choices: 2, pick: on ? 1 : 0) }
  static func one(_ name: String, _ words: String, _ i: Int, of n: Int) -> TraceReading { TraceReading(name: name, value: words, at: n > 1 ? Double(i) / Double(n - 1) : 0, choices: max(2, n), pick: i) }
}

/// What it draws: the sound as this kind of control changes it.
enum TracePlot: String, CaseIterable {
  case level, comb, peak, lfo, depth, cut, lowcut, env, tail, echo, busy, mix, growl, glide, octave

  /// Which colour it has: tone, time, movement, loudness.
  enum Kind { case tone, time, move, level }
  var kind: Kind {
    switch self {
    case .peak, .cut, .lowcut, .growl, .octave: return .tone
    case .comb, .lfo, .tail, .echo, .busy, .env: return .time
    case .depth, .glide: return .move
    case .level, .mix: return .level
    }
  }

  /// How high the line is at u (both 0 ... 1) when the control stands at p.
  func line(_ u: Double, _ p: Double) -> Double {
    func bell(_ x: Double, _ k: Double) -> Double { pow(abs(cos(.pi * x)), k) }
    switch self {
    case .level: return u < p ? u * 0.9 : p * 0.9
    case .comb: return 0.1 + 0.75 * abs(cos(.pi * u * (2 + 7 * p)))
    case .peak: return 0.1 + (0.28 + 0.6 * p) * bell(u * 5, 1 + 15 * p * p)
    case .lfo: return 0.5 + 0.38 * sin(u * 2 * .pi * (1 + 6 * p))
    case .depth: return 0.5 + 0.46 * p * sin(u * 4 * .pi)
    case .cut: return u < p * 0.9 + 0.05 ? 0.72 : 0.72 * exp(-(u - p * 0.9 - 0.05) * 9)
    case .lowcut: return u > p * 0.9 ? 0.72 : 0.72 * exp((u - p * 0.9) * 9)
    case .env:
      let a = 0.04 + 0.4 * p
      return u < a ? u / a * 0.85 : 0.85 * exp(-(u - a) * 2.4)
    case .tail: return 0.88 * exp(-u * (9 - 8 * p))
    case .echo:
      let d = 0.08 + 0.3 * p, k = (u / d).rounded(.down)
      return u / d - k < 0.16 ? 0.86 * pow(0.68, k) : 0.06
    case .busy:
      let x = u * (2 + (p * 14).rounded())
      return x - x.rounded(.down) < 0.5 ? 0.7 : 0.14
    case .mix: return 0.5 + 0.4 * ((1 - p) * sin(u * 25) + p * sin(u * 12.5) * cos(u * 60))
    case .growl: return 0.5 + 0.42 * tanh((1 + 8 * p) * sin(u * 4 * .pi)) / tanh(1 + 8 * p)
    case .glide: return 0.2 + 0.6 * min(1, max(0, (u - 0.3) / (0.03 + 0.6 * p)))
    case .octave: return 0.5 + 0.38 * sin(u * 2 * .pi * pow(2, (p * 4).rounded()))
    }
  }

  /// The place on the line that is the control's own, where a small ring rides.
  func ring(_ p: Double) -> (u: Double, v: Double) {
    switch self {
    case .lfo: return (0.25 / (1 + 6 * p), 0.88)
    case .depth: return (0.125, 0.5 + 0.46 * p)
    case .comb: return (min(1, 2 / (2 + 7 * p)), 0.85)
    case .peak: return (0.4, 0.38 + 0.6 * p)
    case .cut: return (p * 0.9 + 0.05, 0.72)
    case .lowcut: return (p * 0.9, 0.72)
    case .env: return (0.04 + 0.4 * p, 0.85)
    case .tail: return (0.25, 0.88 * exp(-0.25 * (9 - 8 * p)))
    case .echo: return (0.08 + 0.3 * p, 0.58)
    case .busy: return (0.5 / (2 + (p * 14).rounded()), 0.7)
    case .growl: return (0.125, 0.92)
    case .glide: return (min(1, 0.33 + 0.6 * p), 0.8)
    case .octave: return (0.25 / pow(2, (p * 4).rounded()), 0.88)
    case .mix, .level: return (p, line(p, p))
    }
  }

  /// By the name a control has: what it does, as near as its name says.
  static func of(_ name: String) -> TracePlot { known(name) ?? .level }
  /// Nil: its name says nothing that there is a drawing for.
  static func known(_ name: String) -> TracePlot? {
    let n = name.lowercased(), words = Set(n.split { !$0.isLetter }.map(String.init))
    func has(_ parts: [String]) -> Bool { parts.contains { n.contains($0) } }
    func says(_ whole: [String]) -> Bool { whole.contains { words.contains($0) } }
    if has(["low cut", "high pass", "highpass", "dry below", "thin"]) { return .lowcut }
    if has(["feedback", "repeat", "echo", "delay"]) || says(["time"]) { return .echo }
    if has(["reson", "peak", "squelch"]) || says(["res", "q", "ring", "bell"]) { return .peak }
    if has(["cutoff", "bright", "tone", "filter", "dark", "warm", "color", "colour", "high", "air", "open"]) || says(["cut", "lows"]) { return .cut }
    if has(["drive", "growl", "dirt", "grit", "bite", "crush", "fuzz", "distort", "satur", "fold", "harsh"]) || says(["fm", "edge"]) { return .growl }
    if has(["attack", "swell", "fade", "soft", "bow"]) { return .env }
    if has(["release", "tail", "decay", "room", "space", "reverb", "sustain", "length", "size", "wash", "damp"]) { return .tail }
    if has(["glide", "slide", "bend", "portament"]) { return .glide }
    if has(["octave", "pitch", "tune", "semi", "sub"]) { return .octave }
    if has(["rate", "speed", "wobble", "tempo", "phase"]) { return .lfo }
    if has(["vibrato", "trem", "depth", "motion", "chorus", "width", "spread", "detune", "wide", "drift", "shimmer", "swirl"]) { return .depth }
    if has(["comb", "position", "flang"]) { return .comb }
    if has(["busy", "density", "chop", "stutter", "gate", "grain", "pulse"]) { return .busy }
    if has(["mix", "blend", "morph", "wave", "shape"]) || says(["wet"]) { return .mix }
    if has(["level", "volume", "gain", "loud", "amount", "output"]) { return .level }
    return nil
  }
}

/// What the readout was last told of a control, and where that one stood when the finger came.
struct TraceTold: Equatable {
  let reading: TraceReading
  let was: Double
  let time: Double
  /// How long it shows after the last change.
  static let stays = 1.8

  /// The next change: of the same control soon after, it goes on from where that began.
  static func next(_ r: TraceReading, from before: Double, after last: TraceTold?, at time: Double) -> TraceTold {
    if let l = last, l.reading.name == r.name, time - l.time < stays { return TraceTold(reading: r, was: l.was, time: time) }
    return TraceTold(reading: r, was: before, time: time)
  }
}
