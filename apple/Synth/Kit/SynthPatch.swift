// SynthKit - a patch: a sound's settings with a name, as a small JSON file a person can read.
// SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
//
//   { "format": "synth-patch", "version": 1, "name": "Glass", "params": { "amp.attack": 0.005, "play.strike_curve": "Soft" },
//     "routes": [ { "place": 1, "from": "press", "from_sides": 1, "to": "filter1.cutoff", "depth": 2.5 } ] }
//
// Values are the things themselves (seconds, decibels, a choice by its name), so a patch still means the same when a
// range has grown or a list has another choice. A parameter the patch does not name is at its start: that is how a patch
// from before the parameter was there sounded. One this version does not know is passed over.
//
// A route is what it says: a finger's press takes the cutoff up to 2.5 octaves higher. "from_sides" is 1 for a source read
// from 0 to 1, 2 for one read from -1 to 1; "by" and "by_sides" name a second source that the first is multiplied with. A
// route that names something this version does not know is passed over as a whole: half of it would be another sound.
//
// "waves" has what an oscillator plays as "Own", whole, so that a sound needs no other file: { "osc1": { "name": "Cello",
// "forms": 64, "size": 1024, "samples": "..." } }, the samples form after form, whole numbers of 16 bits, the low byte
// first, in base64. One that is spoiled is passed over, and "Own" is a sine then.
//
// A sound that a person has kept may say two things more: "tempo", in beats a minute, for where no host has one, and "like",
// the sound of ours it was made from, whose colour and whose phrase it goes on having.

import Foundation

public struct SynthPatch: Equatable {
  public enum Unreadable: Error, Equatable {
    case notAPatch
    /// Written by a later version whose patches read another way.
    case newer(Int)
  }

  public static let format = "synth-patch"
  /// Goes up only when a patch written before has to be read another way, and then the old way stays here too.
  public static let version = 1

  public var name: String
  /// In the order of `SynthParam.all`.
  public var values: [Float]
  /// In their places, `SynthRoute.places` of them; nil where there is none. The order does not matter to the sound.
  public var routes: [SynthRoute?]
  /// What each of the two oscillators has as its own wave.
  public var waves: [SynthWave?]
  public var tempo: Double?
  public var like: String?

  /// The sound a new synth has.
  public init(name: String = "Init", values: [Float] = SynthParam.all.map { $0.start },
              routes: [SynthRoute?] = SynthRoute.none, waves: [SynthWave?] = [nil, nil]) {
    self.name = name
    self.values = values
    self.routes = routes
    self.waves = waves
  }

  public init(data: Data) throws {
    guard let file = try? JSONDecoder().decode(File.self, from: data), file.format == SynthPatch.format else { throw Unreadable.notAPatch }
    guard file.version <= SynthPatch.version else { throw Unreadable.newer(file.version) }
    name = file.name
    values = SynthParam.all.map { p in
      switch file.params[p.key] {
      case .number(let v)? where p.kind != .choice: return p.fit(v)
      case .choice(let c)?: return p.choices.firstIndex(of: c).map(Float.init) ?? p.start
      default: return p.start
      }
    }
    if case .number(let t)? = file.tempo, t >= 10, t <= 1000 { tempo = Double(t) }
    if case .choice(let l)? = file.like { like = l }
    waves = [file.waves?.osc1?.wave, file.waves?.osc2?.wave]
    routes = SynthRoute.none
    for r in file.routes?.list ?? [] {
      guard let from = r.from.flatMap(SynthSource.named), let to = r.to.flatMap(SynthTarget.named), let depth = r.depth,
            r.by == nil || SynthSource.named(r.by!) != nil else { continue }
      // (a place that is not said, taken or not there: the first free one)
      let said = r.place.flatMap { (1...routes.count).contains($0) && routes[$0 - 1] == nil ? $0 - 1 : nil }
      guard let place = said ?? routes.firstIndex(of: nil) else { break }
      routes[place] = SynthRoute(from, bothWays: r.fromSides == 2, by: r.by.flatMap(SynthSource.named), byBothWays: r.bySides == 2,
                                 to: to, depth: depth).fitted
    }
  }

  public func data() -> Data {
    var params: [String: Value] = [:]
    for (p, v) in zip(SynthParam.all, values) { params[p.key] = p.kind == .choice ? .choice(p.choices[Int(p.fit(v))]) : .number(p.fit(v)) }
    let ways = zip(1..., routes).compactMap { place, route in route.map { Route($0.fitted, place: place) } }
    let coder = JSONEncoder()
    coder.outputFormatting = [.prettyPrinted, .sortedKeys]
    // (numbers and names: there is nothing in it that could not be written)
    return try! coder.encode(File(format: SynthPatch.format, version: SynthPatch.version, name: name, params: params,
                                  routes: ways.isEmpty ? nil : Routes(list: ways), waves: waves.contains { $0 != nil } ? Waves(waves) : nil, tempo: tempo.map { .number(Float($0)) }, like: like.map { .choice($0) }))
  }

  private struct File: Codable {
    let format: String
    let version: Int
    let name: String
    let params: [String: Value]
    let routes: Routes?                              // (not written where there are none, nor in files from before them)
    let waves: Waves?
    let tempo, like: Value?
  }

  /// Whatever stands there, reading it never fails: one route that is spoiled does not cost a person the patch.
  private struct Routes: Codable {
    let list: [Route]
    init(list: [Route]) { self.list = list }
    init(from decoder: Decoder) throws { list = (try? decoder.singleValueContainer().decode([Route].self)) ?? [] }
    func encode(to encoder: Encoder) throws {
      var box = encoder.singleValueContainer()
      try box.encode(list)
    }
  }

  /// The same here: a wave that is spoiled costs nothing but itself.
  private struct Waves: Codable {
    enum CodingKeys: String, CodingKey { case osc1, osc2 }
    struct Wave: Codable {
      let name: String
      let forms, size: Int
      let samples: Data
      init(_ w: SynthWave) { (name, forms, size, samples) = (w.name, w.forms, w.size, w.samples) }
      var wave: SynthWave? { SynthWave(name: SynthWave.fit(name), forms: forms, size: size, samples: samples) }
    }
    var osc1, osc2: Wave?

    init(_ all: [SynthWave?]) { (osc1, osc2) = (all[0].map(Wave.init), all[1].map(Wave.init)) }
    init(from decoder: Decoder) throws {
      guard let box = try? decoder.container(keyedBy: CodingKeys.self) else { return }
      osc1 = try? box.decode(Wave.self, forKey: .osc1)
      osc2 = try? box.decode(Wave.self, forKey: .osc2)
    }
  }

  private struct Route: Codable {
    enum CodingKeys: String, CodingKey { case place, from, fromSides = "from_sides", by, bySides = "by_sides", to, depth }
    var place, fromSides, bySides: Int?
    var from, by, to: String?
    var depth: Float?

    init(_ r: SynthRoute, place: Int) {
      self.place = place
      from = r.from.key
      fromSides = r.bothWays ? 2 : 1
      by = r.by?.key
      bySides = r.by.map { _ in r.byBothWays ? 2 : 1 }
      to = r.to.key
      depth = r.depth
    }

    init(from decoder: Decoder) throws {
      guard let box = try? decoder.container(keyedBy: CodingKeys.self) else { return }
      func number(_ key: CodingKeys) -> Int? { try? box.decode(Int.self, forKey: key) }
      func name(_ key: CodingKeys) -> String? {
        // (something there that is no name is a name nobody knows, not a route without it)
        if !box.contains(key) || (try? box.decodeNil(forKey: key)) == true { return nil }
        return (try? box.decode(String.self, forKey: key)) ?? "?"
      }
      place = number(.place)
      fromSides = number(.fromSides)
      bySides = number(.bySides)
      from = name(.from)
      by = name(.by)
      to = name(.to)
      depth = try? box.decode(Float.self, forKey: .depth)
    }
  }

  private enum Value: Codable {
    case number(Float)
    case choice(String)
    case neither                                     // (something else stands there: as if it were not there)

    init(from decoder: Decoder) throws {
      let box = try decoder.singleValueContainer()
      if let v = try? box.decode(Float.self) { self = .number(v) }
      else if let c = try? box.decode(String.self) { self = .choice(c) }
      else { self = .neither }
    }

    func encode(to encoder: Encoder) throws {
      var box = encoder.singleValueContainer()
      switch self {
      case .number(let v): try box.encode(v)
      case .choice(let c): try box.encode(c)
      case .neither: try box.encodeNil()
      }
    }
  }
}
