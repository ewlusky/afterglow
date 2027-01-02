// ATELIER for the iPad – what the readout at the top says of a setting that was changed: its name, its value, and what it does to the
// sound (Look/Trace.swift). It looks at the settings before and after, so that whatever a page has to turn them with is heard of.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
//
// Nothing of Apple's here: it is tested on Linux too (KitTests/DeskTests.swift).

import Foundation
import GlowKit

enum Told {
  typealias Change = (reading: TraceReading, was: Double)
  /// The names that the engine has.
  struct Names {
    /// A player's knob.
    var knob: (Int, Int) -> String
    /// An effect of the page, and one of its three knobs.
    var effect: (Int) -> String
    var effectKnob: (Int, Int) -> String
    var key: (Int) -> String
    var scale: (Int) -> String
  }

  /// What changed most; nil: nothing did. (A finger on a field moves two knobs at once.)
  static func change(_ o: Dials, _ n: Dials, _ names: Names) -> Change? {
    var all: [Change] = []
    func add(_ r: TraceReading, _ was: Double) { all.append((r, was)) }
    func flag(_ name: String, _ a: Bool, _ b: Bool) { if a != b { add(.flag(name, b), b ? 0 : 1) } }
    func one(_ name: String, _ a: Int, _ b: Int, _ words: [String]) {
      if a != b { add(.one(name, HandWords.of(words, b), b, of: words.count), Double(a) / Double(max(1, words.count - 1))) }
    }
    func share(_ name: String, _ a: Double, _ b: Double, _ plot: TracePlot? = nil) { if a != b { add(.percent(name, b, plot), a) } }

    for t in n.tracks.indices where o.tracks.indices.contains(t) {
      let a = o.tracks[t], b = n.tracks[t]
      guard a != b else { continue }
      for i in b.knobs.indices where a.knobs.indices.contains(i) { share(names.knob(t, i), a.knobs[i], b.knobs[i]) }
      flag("Chords", a.chords, b.chords)
      one("Kind of chord", a.type, b.type, HandWords.kinds)
      one("Shape", a.shape, b.shape, HandWords.shapes)
      if a.strum != b.strum { add(TraceReading(name: "Strum", value: HandWords.strum(b.strum), at: Double(b.strum + 100) / 200, plot: .glide), Double(a.strum + 100) / 200) }
      flag("Low note", a.bass, b.bass)
      one("Voicing", a.voicing, b.voicing, HandWords.voicings)
      if a.slide != b.slide { add(TraceReading(name: "Into the next", value: HandWords.slide(b.slide), at: Double(b.slide) / 100, plot: .glide), Double(a.slide) / 100) }
      flag("Press adds notes", a.lean ?? false, b.lean ?? false)
      flag("Arp", a.arp, b.arp)
      one("Rhythm", a.rhythm, b.rhythm, HandWords.rhythm)
      one("Order", a.order, b.order, HandWords.order)
      share("Busy", Double(a.busy) / 100, Double(b.busy) / 100, .busy)
      if a.octaves != b.octaves { add(.one("Octaves", "\(b.octaves)", max(0, b.octaves - 1), of: max(3, b.octaves)), 0) }
      flag("Notes stay", a.stays, b.stays)
    }
    for i in n.slots.indices where o.slots.indices.contains(i) {
      let a = o.slots[i], b = n.slots[i], name = names.effect(b.kind)
      if a.kind != b.kind {
        add(.one("Effect", name, b.kind, of: Effects.count), 0)
        continue
      }
      for (k, v) in [(a.x, b.x), (a.y, b.y), (a.z, b.z)].enumerated() { share(names.effectKnob(b.kind, k), v.0, v.1) }
      flag("\(name) stays on", a.stays, b.stays)
    }
    if o.key != n.key { add(.one("Key", names.key(n.key), n.key, of: 12), 0) }
    if o.scale != n.scale { add(TraceReading(name: "Scale", value: names.scale(n.scale), at: 1, choices: 1), 1) }
    share("Whole mix", o.volume, n.volume, .level)
    share("Tone", o.tone, n.tone, .cut)
    share("Room", o.space, n.space, .tail)
    if o.tempo != n.tempo { add(TraceReading(name: "Speed", value: "\(Int(n.tempo.rounded()))", unit: "bpm", at: (n.tempo - 40) / 200, plot: .lfo), (o.tempo - 40) / 200) }
    return all.max { abs($0.reading.at - $0.was) < abs($1.reading.at - $1.was) }
  }

  /// A knob of a module, from one value to another.
  static func change(_ row: GlowInstrument.Row, from a: Double, to b: Double) -> Change {
    if row.unit == "bool" { return (.flag(row.name, b > 0.5), row.travel(a)) }
    if row.steps, row.max - row.min < 12 { return (.one(row.name, row.says(b), Int(b - row.min), of: Int(row.max - row.min) + 1), row.travel(a)) }
    var r = TraceReading(name: row.name, said: row.says(b), at: row.travel(b))
    if row.unit == "norm" { r.unit = "%" }
    return (r, row.travel(a))
  }

  /// How loud a player is.
  static func level(_ name: String, from a: Double, to b: Double) -> Change { (.percent(name, b, .level), a) }
}
